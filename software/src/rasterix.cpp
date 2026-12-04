// DS snapshot -> RasterIX fixed-function pipeline, offscreen RGBA and stencil.
// GPL-3.0-or-later: linked with RasterIX. No Nintendo assets in this source.
#include "zybo_rasterix.h"
#include "tex.h"
#include "RIXGL.hpp"
#include "gl.h"
#include "vertexpipeline/VertexPipeline.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <time.h>
#if ZYBO_RASTERIX_MODEL
#include "threadrunner/NoThreadRunner.hpp"
#include "driver/softwarerasterizerbusconnector/SoftwareRasterizerBusConnector.hpp"
#include "renderer/softwarerasterizer/SoftwareRasterizer.hpp"
#else
#include "rasterix_dma.hpp"
#include "renderer/devicedatauploader/DeviceDataUploader.hpp"
#endif

namespace {
constexpr unsigned N = 256 * 192;
bool active = false;
void message(char *out, unsigned n, const char *text) { if (out && n) std::snprintf(out, n, "%s", text); }
void checkGL() {
    auto e = glGetError();
    if (e) throw std::runtime_error("RasterIX GL operation failed: " + std::to_string(e));
}
struct Texture {
    uint32_t key, palette;
    unsigned w, h;
    std::array<GLuint,32> layers{};
    uint32_t alphas = 0;
    std::vector<uint32_t> pixels;
};
}
struct ZyboRasterix {
#if ZYBO_RASTERIX_MODEL
    std::array<uint8_t, N * 2> unusedDisplay{};
    rr::SoftwareRasterizerBusConnector<> bus{unusedDisplay};
    rr::NoThreadRunner worker;
    std::array<rr::IThreadRunner *, 1> workers{&worker};
    rr::softwarerasterizer::SoftwareRasterizer<1> device{bus, workers};
#else
    ZyboDma bus;
    rr::devicedatauploader::DeviceDataUploader device{bus};
#endif
    std::vector<Texture> textures, cachedTextures;
    VramMap textureMap{};
    std::array<uint8_t, sizeof(FrameSnapshot::vram)> textureVram{};
    bool textureMemoryValid = false;
    std::array<int, GX_MAX_POLYGONS> textureIndex{};
    std::array<uint32_t, N> color{};
    bool faulted = false;
    const bool profiling = std::getenv("MKDS_PROFILE") != nullptr;
    uint64_t profileStart = 0, profileFrames = 0;
    uint64_t prepareNs = 0, uploadNs = 0, commandsNs = 0, finishNs = 0, convertNs = 0;
    uint64_t dmaNs = 0, dmaCopyNs = 0, txBytes = 0, rxBytes = 0, transfers = 0;
    uint64_t textureReuses = 0, textureUploads = 0;
    uint64_t decodeReuses = 0;
    uint64_t stamp() const {
        if (!profiling) return 0;
        timespec ts{}; clock_gettime(CLOCK_MONOTONIC, &ts);
        return uint64_t(ts.tv_sec) * 1000000000ull + ts.tv_nsec;
    }
    void report(const FrameSnapshot &f) {
        if (!profiling) return;
#if !ZYBO_RASTERIX_MODEL
        dmaNs += bus.stats.ioctl_ns; txBytes += bus.stats.tx_bytes;
        dmaCopyNs += bus.stats.copy_ns;
        rxBytes += bus.stats.rx_bytes; transfers += bus.stats.transfers;
#endif
        ++profileFrames;
        const uint64_t now = stamp();
        if (now - profileStart < 1000000000ull) return;
        const double ms = 1e6 * profileFrames, n = double(profileFrames);
        std::fprintf(stderr,
            "rix_profile frames=%llu scene=%u polys=%u prepare_ms=%.3f upload_ms=%.3f commands_ms=%.3f finish_readback_ms=%.3f convert_ms=%.3f dma_ioctl_ms=%.3f dma_copy_ms=%.3f tx_bytes=%.0f rx_bytes=%.0f transfers=%.1f texture_reuses=%.1f texture_uploads=%.1f decode_reuses=%.1f\n",
            (unsigned long long)profileFrames, f.scene, f.frame3d.polygon_count,
            prepareNs/ms, uploadNs/ms, commandsNs/ms, finishNs/ms, convertNs/ms,
            dmaNs/ms, dmaCopyNs/ms, txBytes/n, rxBytes/n, transfers/n, textureReuses/n, textureUploads/n, decodeReuses/n);
        profileStart = now; profileFrames = 0;
        prepareNs = uploadNs = commandsNs = finishNs = convertNs = 0;
        dmaNs = dmaCopyNs = txBytes = rxBytes = transfers = 0;
        textureReuses = textureUploads = decodeReuses = 0;
    }
    static void releaseTextures(std::vector<Texture> &list) {
        for (auto &t : list) {
            for (auto id:t.layers) if (id) glDeleteTextures(1, &id);
        }
        list.clear();
    }
    void releaseTextures() {
        releaseTextures(textures);
        releaseTextures(cachedTextures);
    }
    void reuseTextures() {
        // Decode the current snapshot before comparing: VRAM, palettes and bank
        // mappings can change without the polygon's texture key changing.
        // Exact expanded-pixel equality avoids stale textures and hash collisions.
        for (auto &t : textures) {
            auto it = std::find_if(cachedTextures.begin(), cachedTextures.end(),
                [&](const Texture &old) { return old.key == t.key && old.palette == t.palette; });
            if (it != cachedTextures.end() && it->w == t.w && it->h == t.h && it->pixels == t.pixels) {
                t.layers.swap(it->layers);
                if (profiling) ++textureReuses;
            }
        }
        // Evict everything absent or changed before allocating new GPU images.
        // Only the preceding frame is retained, keeping the existing capacity bound.
        releaseTextures(cachedTextures);
    }
    bool unchangedTextureMemory(const FrameSnapshot &f, const VramMap &map) {
        bool unchanged = textureMemoryValid;
        // Exact comparisons, including bank mappings. Comparing every mapped
        // texture/palette page also covers compressed-texture index tables and
        // palette wraparound without format-specific dependency assumptions.
        std::array<bool, sizeof(FrameSnapshot::vram) / 0x4000> checked{};
        for (int region : {VR_TEX, VR_TEXPAL}) {
            if (std::memcmp(map.page[region], textureMap.page[region], sizeof(map.page[region]))) unchanged = false;
            for (int32_t offset : map.page[region]) {
                if (offset < 0) continue;
                if (static_cast<size_t>(offset) + 0x4000 > textureVram.size())
                    throw std::runtime_error("invalid texture VRAM mapping");
                if (checked[offset / 0x4000]) continue;
                checked[offset / 0x4000] = true;
                if (!textureMemoryValid || std::memcmp(textureVram.data() + offset, f.vram + offset, 0x4000)) {
                    unchanged = false;
                    std::memcpy(textureVram.data() + offset, f.vram + offset, 0x4000);
                }
            }
        }
        textureMap = map; textureMemoryValid = true;
        return unchanged;
    }
    const char *prepare(const FrameSnapshot &f) {
        const auto &g = f.frame3d;
        if (g.polygon_count > GX_MAX_POLYGONS || g.vertex_count > GX_MAX_VERTICES) throw std::runtime_error("invalid geometry counts");
        if (g.disp3dcnt & (1u<<5)) return "edge marking is not implemented";
        if (g.disp3dcnt & (1u<<14)) return "clear-image mode is not implemented";
        VramMap map; vram_map_build(&map, f.vramcnt);
        const bool memoryUnchanged = g.polygon_count && (g.disp3dcnt & 1) && unchangedTextureMemory(f, map);
        unsigned bytes = 0, images = 0;
        for (unsigned i = 0; i < g.polygon_count; ++i) {
            const auto &p = g.polygons[i]; textureIndex[i] = -1;
            if (p.hidden) continue;
            if ((p.count != 3 && p.count != 4) || p.first > g.vertex_count || p.count > g.vertex_count - p.first)
                throw std::runtime_error("invalid polygon indices");
            if (p.viewport[0] > p.viewport[2] || p.viewport[1] > p.viewport[3] || p.viewport[3] > 191)
                return "unsupported viewport";
            if (((p.attr >> 16) & 31) == 0 && ((p.attr>>4)&3)!=3) return "wireframe polygon";
            if (p.attr & (1u << 14)) return "equal-depth polygon";
            if (!(g.disp3dcnt & 1) || !((p.teximage >> 26) & 7)) continue;
            unsigned w = TEX_WIDTH(p.teximage), h = TEX_HEIGHT(p.teximage);
            bool mirrorS = (p.teximage & (1u<<16)) && (p.teximage & (1u<<18));
            bool mirrorT = (p.teximage & (1u<<17)) && (p.teximage & (1u<<19));
            unsigned ew = w*(mirrorS ? 2:1), eh = h*(mirrorT ? 2:1);
            if (ew > rr::RenderConfig::TEXTURE_BUFFER_MAX_TEXTURE_SIZE || eh > rr::RenderConfig::TEXTURE_BUFFER_MAX_TEXTURE_SIZE)
                return "texture exceeds configured TMU size after mirror expansion";
            uint32_t key = p.teximage & 0x3fffffff;
            auto it = std::find_if(textures.begin(), textures.end(), [&](const Texture &t) { return t.key == key && t.palette == p.pltt; });
            if (it == textures.end()) {
                constexpr unsigned page = rr::RenderConfig::TEXTURE_PAGE_SIZE;
                Texture t{key, p.pltt, w, h, {}, 0, {}};
                auto old = memoryUnchanged ? std::find_if(cachedTextures.begin(), cachedTextures.end(),
                    [&](const Texture &cached) { return cached.key == key && cached.palette == p.pltt; }) : cachedTextures.end();
                const bool decoded = old != cachedTextures.end();
                if (decoded) {
                    t.w = old->w; t.h = old->h; t.alphas = old->alphas;
                    t.pixels.swap(old->pixels); t.layers.swap(old->layers);
                    if (profiling) { ++decodeReuses; ++textureReuses; }
                } else {
                    t.pixels.resize(w*h);
                    if (!tex_decode(&map, f.vram, p.teximage, p.pltt, t.pixels.data())) return "texture decode failure";
                    for (uint32_t px : t.pixels) t.alphas |= 1u << (px>>24);
                }
                unsigned layers=0; for(unsigned a=0;a<32;++a) layers += (t.alphas>>a)&1;
                unsigned allocation = layers*((ew*eh*2+page-1)/page)*page;
                images += layers;
                if (images >= rr::RenderConfig::NUMBER_OF_TEXTURES || bytes + allocation > rr::RenderConfig::NUMBER_OF_TEXTURE_PAGES*page) return "texture capacity";
                if (!decoded && (mirrorS || mirrorT)) {
                    std::vector<uint32_t> expanded(ew*eh);
                    for(unsigned y=0;y<eh;++y) for(unsigned x=0;x<ew;++x)
                        expanded[y*ew+x] = t.pixels[(y<h ? y:2*h-1-y)*w + (x<w ? x:2*w-1-x)];
                    t.pixels=std::move(expanded); t.w=ew; t.h=eh;
                }
                textures.push_back(std::move(t)); bytes += allocation;
                textureIndex[i] = static_cast<int>(textures.size() - 1);
            } else textureIndex[i] = static_cast<int>(it - textures.begin());
        }
        return nullptr;
    }
    void upload(Texture &t, unsigned alpha) {
        if (profiling) ++textureUploads;
        GLuint &id = t.layers[alpha];
        glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D, id);
        std::vector<uint16_t> data(t.pixels.size());
        for (unsigned i = 0; i < data.size(); ++i) {
            uint32_t p = t.pixels[i];
            data[i] = static_cast<uint16_t>(((p & 255) >> 3) << 11 | (((p >> 8) & 255) >> 3) << 6 |
                                      (((p >> 16) & 255) >> 3) << 1 | ((p >> 24) == alpha));
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB5_A1, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, data.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        // RasterIX only supports clamp/repeat; mirrored tiles are expanded above.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (t.key & (1u<<16)) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (t.key & (1u<<17)) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        checkGL();
    }
    void pass(const FrameSnapshot &f) {
        const uint64_t begin = stamp();
        const bool immediate = std::getenv("MKDS_IMMEDIATE_MODE") != nullptr;
        auto &g = f.frame3d;
        rr::FogLutStreamCmd::FogLutDesc tables{};
        for(unsigned i=0;i<32;++i) tables[i*2]=((g.toon_table[i]&32767)<<8)|(g.fog_table[i]&127);
        tables[1]=(g.fog_offset&32767)|(((g.disp3dcnt>>8)&15)<<16);
        if (!rr::RIXGL::getInstance().pipeline().fog().setDsTables(tables))
            throw std::runtime_error("DS table upload failed");
        const unsigned fc=g.fog_color;
        const GLfloat fogColor[4]={(fc&31)/31.0f,((fc>>5)&31)/31.0f,((fc>>10)&31)/31.0f,((fc>>16)&31)/31.0f};
        glFogfv(GL_FOG_COLOR,fogColor);
        unsigned c = g.clear_color;
        float a = ((c >> 16) & 31) / 31.0f;
        GLfloat clear[4]={(c&31)/31.0f,((c>>5)&31)/31.0f,((c>>10)&31)/31.0f,a};
        rr::RIXGL::getInstance().pipeline().featureEnable().setDsShading((c&(1u<<15)) ? 32:0);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(clear[0],clear[1],clear[2],clear[3]);
        glStencilMask(0xff); glClearStencil((c>>24)&63);
        glClearDepth(((g.clear_depth&0x7fff)*2+1)/65535.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glEnable(GL_STENCIL_TEST);
        for (unsigned translucent=0;translucent<2;++translucent) for (unsigned i = 0; i < g.polygon_count; ++i) {
            const auto &p = g.polygons[i]; if (p.hidden) continue;
            const unsigned pa=(p.attr>>16)&31, fmt=(p.teximage>>26)&7, mode=(p.attr>>4)&3;
            const unsigned id=(p.attr>>24)&63;
            bool trans=pa<31 || (mode!=1 && (fmt==1 || fmt==6)) || mode==3;
            if (trans != bool(translucent)) continue;
            rr::RIXGL::getInstance().pipeline().featureEnable().setDsShading(
                (mode==2 ? 1:0) | ((g.disp3dcnt&2) ? 2:0) |
                ((g.disp3dcnt&64) ? 4:0) | ((g.swap_param&2) ? 8:0));
            if((g.disp3dcnt&128) && (p.attr&(1u<<15))) glEnable(GL_FOG); else glDisable(GL_FOG);
            if (trans && (g.disp3dcnt&8)) glEnable(GL_BLEND); else glDisable(GL_BLEND);
            glDepthMask(!trans || (p.attr&(1u<<11)) ? GL_TRUE:GL_FALSE);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glViewport(p.viewport[0], p.viewport[1], p.viewport[2]-p.viewport[0]+1, p.viewport[3]-p.viewport[1]+1);
            const Texture *t = textureIndex[i] < 0 ? nullptr : &textures[textureIndex[i]];
            std::array<rr::VertexParameter,4> vertices{};
            if (!immediate) for (unsigned k = 0; k < p.count; ++k) {
                const auto &v = g.vertices[p.first+k];
                auto &dst = vertices[k];
                dst.vertex = rr::Vec4{{v.x/4096.0f, v.y/4096.0f, v.z/4096.0f, v.w/4096.0f}};
                dst.color = rr::Vec4{{v.r/31.0f, v.g/31.0f, v.b/31.0f, 1.0f}};
                dst.normal = rr::Vec3{{0.0f, 0.0f, 0.0f}};
                dst.pointSize = 1.0f; dst.sourceIndex = k;
                for (auto &coord : dst.tex) coord = rr::Vec4{{0.0f, 0.0f, 0.0f, 1.0f}};
                if (t) dst.tex[0] = rr::Vec4{{v.s/(16.0f*t->w), v.t/(16.0f*t->h), 0.0f, 1.0f}};
            }
            // Alpha slices retain all 32 DS alpha levels and RGB555 on a 16-bit
            // TMU. Each texel belongs to exactly one slice; FPGA alpha testing
            // discards the others. This costs extra draws, not CPU rasterization.
            for(unsigned ta=t ? 0:31;ta<32;++ta) {
            if(t && (!(t->alphas&(1u<<ta)) || (ta==0 && mode!=1))) continue;
            unsigned alpha=mode==1 ? pa : (((ta+1)*(pa+1)-1)>>5);
            if(mode==3 && id==0) alpha=31;
            if(!alpha || ((g.disp3dcnt&4) && alpha<=g.alpha_ref)) continue;
            if(mode!=3) {
                glDepthMask(alpha==31 || (p.attr&(1u<<11)) ? GL_TRUE:GL_FALSE);
                glStencilMask(0x7f);
                glStencilFunc(alpha<31 ? GL_NOTEQUAL:GL_ALWAYS, id | (alpha<31 ? 0x40:0),0x7f);
                glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE);
            }
            if (t) {
                glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,t->layers[ta]);
                glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                if(mode==1) {
                    const GLfloat constant[4]={0,0,0,ta/31.0f};
                    glTexEnvfv(GL_TEXTURE_ENV,GL_TEXTURE_ENV_COLOR,constant);
                    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_COMBINE);
                    glTexEnvi(GL_TEXTURE_ENV,GL_COMBINE_RGB,GL_INTERPOLATE);
                    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE0_RGB,GL_TEXTURE);
                    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE1_RGB,GL_PRIMARY_COLOR);
                    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE2_RGB,GL_CONSTANT);
                    glTexEnvi(GL_TEXTURE_ENV,GL_OPERAND2_RGB,GL_SRC_ALPHA);
                    glTexEnvi(GL_TEXTURE_ENV,GL_COMBINE_ALPHA,GL_MODULATE);
                    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE0_ALPHA,GL_TEXTURE);
                    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE1_ALPHA,GL_PRIMARY_COLOR);
                }
            } else glDisable(GL_TEXTURE_2D);
            auto draw=[&]() {
            if (!immediate) {
                for (unsigned k = 0; k < p.count; ++k) vertices[k].color[3] = alpha/31.0f;
                if (!rr::RIXGL::getInstance().pipeline().drawVertices(
                        {vertices.data(), p.count}, rr::DrawMode::TRIANGLE_FAN))
                    throw std::runtime_error("RasterIX vertex batch failed");
                return;
            }
            glBegin(GL_TRIANGLE_FAN);
            for (unsigned k = 0; k < p.count; ++k) {
                const auto &v = g.vertices[p.first+k];
                glColor4f(v.r/31.0f, v.g/31.0f, v.b/31.0f, alpha/31.0f);
                if (t) glTexCoord2f(v.s/(16.0f*t->w), v.t/(16.0f*t->h));
                glVertex4f(v.x/4096.0f, v.y/4096.0f, v.z/4096.0f, v.w/4096.0f);
            }
            glEnd();
            };
            if(mode==3) {
                glDepthMask(GL_FALSE); glStencilMask(0x80);
                glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
                if(id==0) {
                    glStencilFunc(GL_ALWAYS,0x80,0xff);
                    glStencilOp(GL_KEEP,GL_REPLACE,GL_KEEP);
                    draw(); // record only where the shadow volume fails depth
                } else {
                    glStencilFunc(GL_EQUAL,0x80|id,0xbf);
                    glStencilOp(GL_KEEP,GL_KEEP,GL_ZERO);
                    draw(); // prevent a surface from shadowing its own ID
                    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                    glStencilFunc(GL_EQUAL,0x80,0x80);
                    glStencilOp(GL_KEEP,GL_KEEP,GL_ZERO);
                    draw();
                }
            } else draw();
            }
        }
        if(g.disp3dcnt&128) {
            // One GPU fullscreen pass reads the completed framebuffer and its
            // retained fog metadata. Color readback happens only afterwards.
            glViewport(0,0,256,192); glDisable(GL_TEXTURE_2D); glDisable(GL_FOG);
            glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);
            glEnable(GL_BLEND); glEnable(GL_STENCIL_TEST); // enable destination fetches
            glStencilMask(0); glStencilFunc(GL_ALWAYS,0,255); glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            rr::RIXGL::getInstance().pipeline().featureEnable().setDsShading(16|((g.disp3dcnt&64) ? 4:0));
            glColor4f(1,1,1,1); glBegin(GL_TRIANGLE_FAN);
            glVertex4f(-1,-1,0,1); glVertex4f(1,-1,0,1);
            glVertex4f(1,1,0,1); glVertex4f(-1,1,0,1); glEnd();
        }
        checkGL();
        // This emits commit + fence, uploads, and reads without HDMI buffer swapping.
        const uint64_t readBegin = stamp();
        commandsNs += readBegin - begin;
        if (!rr::RIXGL::getInstance().pipeline().readBackColorBuffer(
                {reinterpret_cast<uint8_t *>(color.data()), color.size()*4}))
            throw std::runtime_error("RasterIX framebuffer readback failed");
        device.blockUntilDeviceIsIdle();
        finishNs += stamp() - readBegin;
    }
};

extern "C" const char *zybo_rix_mode(void) {
#if ZYBO_RASTERIX_MODEL
    return "RasterIX software model (no FPGA)";
#else
    return "RasterIX FPGA via DMA proxy";
#endif
}
extern "C" ZyboRasterix *zybo_rix_create(char *error, unsigned capacity) {
    if (active) { message(error, capacity, "Only one RasterIX context is supported"); return nullptr; }
    bool contextCreated = false;
    std::unique_ptr<ZyboRasterix> ctx;
    try {
        ctx = std::make_unique<ZyboRasterix>();
        if (!rr::RIXGL::createInstance(ctx->device)) throw std::runtime_error("Cannot create RasterIX context");
        contextCreated = true;
        if (!rr::RIXGL::getInstance().setRenderResolution(256,192)) throw std::runtime_error("Cannot set DS resolution");
        rr::RIXGL::getInstance().enableVSync(false);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glDepthRange(0,1);
        glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_FOG); glDisable(GL_STENCIL_TEST);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        // The patched pixel pipeline rejects texture holes. The final fog pass
        // can legitimately produce alpha zero without discarding its color.
        glDisable(GL_ALPHA_TEST);
        checkGL(); active = true; return ctx.release();
    } catch (const std::exception &e) {
        message(error, capacity, e.what());
        if (contextCreated) { try { rr::RIXGL::destroy(); } catch (...) {} }
        return nullptr;
    }
}
extern "C" void zybo_rix_destroy(ZyboRasterix *ctx) {
    if (!ctx) return;
    try { ctx->releaseTextures(); rr::RIXGL::destroy(); ctx->device.blockUntilDeviceIsIdle(); } catch (...) {}
    delete ctx; active = false;
}
extern "C" int zybo_rix_render(ZyboRasterix *ctx, const FrameSnapshot *f, uint32_t *out, char *reason, unsigned capacity) {
    if (!ctx || !f || !out) { message(reason, capacity, "Invalid renderer argument"); return -1; }
    if (ctx->faulted) { message(reason, capacity, "Renderer faulted; restart required"); return -1; }
    try {
        const uint64_t begin = ctx->stamp();
        if (!ctx->profileStart) ctx->profileStart = begin;
#if !ZYBO_RASTERIX_MODEL
        ctx->bus.stats = {};
#endif
        ctx->cachedTextures.swap(ctx->textures);
        if (const char *why = ctx->prepare(*f)) { message(reason, capacity, why); ctx->releaseTextures(); return 0; }
        ctx->reuseTextures();
        const uint64_t prepared = ctx->stamp();
        ctx->prepareNs += prepared - begin;
        for (auto &t : ctx->textures) for(unsigned a=0;a<32;++a) if((t.alphas&(1u<<a)) && !t.layers[a]) ctx->upload(t,a);
        ctx->uploadNs += ctx->stamp() - prepared;
        ctx->pass(*f);
        const uint64_t convertBegin = ctx->stamp();
        for (unsigned i = 0; i < N; ++i) {
            uint32_t c = ctx->color[i];
            out[i] = (c>>24) | ((c>>16)&255)<<8 | ((c>>8)&255)<<16 | (((c&255)*31+127)/255)<<24;
        }
        ctx->convertNs += ctx->stamp() - convertBegin;
        ctx->report(*f);
        message(reason, capacity, "RasterIX frame"); return 1;
    } catch (const std::exception &e) { ctx->faulted = true; message(reason, capacity, e.what()); return -1; }
}
