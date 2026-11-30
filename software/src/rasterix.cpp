// DS snapshot -> RasterIX fixed-function pipeline, offscreen color/coverage.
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
    GLuint color = 0, coverage = 0;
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
    std::vector<Texture> textures;
    std::array<int, GX_MAX_POLYGONS> textureIndex{};
    std::array<uint16_t, N> color{}, coverage{};
    bool faulted = false;
    void releaseTextures() {
        for (auto &t : textures) {
            if (t.color) glDeleteTextures(1, &t.color);
            if (t.coverage) glDeleteTextures(1, &t.coverage);
        }
        textures.clear();
    }
    const char *prepare(const FrameSnapshot &f) {
        const auto &g = f.frame3d;
        if (g.polygon_count > GX_MAX_POLYGONS || g.vertex_count > GX_MAX_VERTICES) throw std::runtime_error("invalid geometry counts");
        unsigned ca = (g.clear_color >> 16) & 31;
        if (ca && ca != 31) return "translucent clear";
        // First milestone follows the software reference's Z-buffer path.
        // Effects beyond opaque/cutout geometry remain on that reference path.
        VramMap map; vram_map_build(&map, f.vramcnt);
        unsigned bytes = 0;
        for (unsigned i = 0; i < g.polygon_count; ++i) {
            const auto &p = g.polygons[i]; textureIndex[i] = -1;
            if (p.hidden) continue;
            if ((p.count != 3 && p.count != 4) || p.first > g.vertex_count || p.count > g.vertex_count - p.first)
                throw std::runtime_error("invalid polygon indices");
            if (p.viewport[0] > p.viewport[2] || p.viewport[1] > p.viewport[3] || p.viewport[3] > 191)
                return "unsupported viewport";
            if (((p.attr >> 16) & 31) != 31) return "translucent or wireframe polygon";
            if (((p.attr >> 4) & 3) > 1) return "toon or shadow polygon";
            if (p.attr & (1u << 14)) return "equal-depth polygon";
            if (!(g.disp3dcnt & 1) || !((p.teximage >> 26) & 7)) continue;
            unsigned fmt = (p.teximage >> 26) & 7;
            if (fmt == 1 || fmt == 6) return "fractional-alpha texture";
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
                unsigned allocation = 2*((ew*eh*2+page-1)/page)*page;
                if (textures.size() >= 240 || bytes + allocation > rr::RenderConfig::NUMBER_OF_TEXTURE_PAGES*page) return "texture capacity";
                Texture t{key, p.pltt, w, h, 0, 0, std::vector<uint32_t>(w*h)};
                if (!tex_decode(&map, f.vram, p.teximage, p.pltt, t.pixels.data())) return "texture decode failure";
                for (uint32_t px : t.pixels) if ((px >> 24) != 0 && (px >> 24) != 31) return "fractional decoded alpha";
                if (mirrorS || mirrorT) {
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
    void upload(Texture &t, bool mask) {
        GLuint &id = mask ? t.coverage : t.color;
        glGenTextures(1, &id); glBindTexture(GL_TEXTURE_2D, id);
        std::vector<uint16_t> data(t.pixels.size());
        for (unsigned i = 0; i < data.size(); ++i) {
            uint32_t p = t.pixels[i];
            data[i] = mask ? static_cast<uint16_t>(0xfffe | ((p >> 24) != 0)) :
                static_cast<uint16_t>(((p & 255) >> 3) << 11 | (((p >> 8) & 255) >> 3) << 6 |
                                      (((p >> 16) & 255) >> 3) << 1 | ((p >> 24) != 0));
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB5_A1, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, data.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        // RasterIX only supports clamp/repeat; mirrored tiles are expanded above.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (t.key & (1u<<16)) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (t.key & (1u<<17)) ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        checkGL();
    }
    void pass(const FrameSnapshot &f, bool mask, std::array<uint16_t,N> &pixels) {
        auto &g = f.frame3d;
        unsigned c = g.clear_color;
        float a = ((c >> 16) & 31) / 31.0f;
        glDisable(GL_SCISSOR_TEST); glDepthMask(GL_TRUE);
        glClearColor(mask ? a : (c & 31)/31.0f, mask ? a : ((c >> 5)&31)/31.0f,
                     mask ? a : ((c >> 10)&31)/31.0f, 1);
        glClearDepth(1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        for (unsigned i = 0; i < g.polygon_count; ++i) {
            const auto &p = g.polygons[i]; if (p.hidden) continue;
            glViewport(p.viewport[0], p.viewport[1], p.viewport[2]-p.viewport[0]+1, p.viewport[3]-p.viewport[1]+1);
            const Texture *t = textureIndex[i] < 0 ? nullptr : &textures[textureIndex[i]];
            if (t) {
                glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, mask ? t->coverage : t->color);
                // Binary-alpha decal pixels replace RGB; the alpha test still clips holes.
                glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, !mask && ((p.attr >> 4)&3)==1 ? GL_REPLACE : GL_MODULATE);
            } else glDisable(GL_TEXTURE_2D);
            glBegin(GL_TRIANGLE_FAN);
            for (unsigned k = 0; k < p.count; ++k) {
                const auto &v = g.vertices[p.first+k];
                glColor4f(mask ? 1 : v.r/31.0f, mask ? 1 : v.g/31.0f, mask ? 1 : v.b/31.0f, 1);
                if (t) glTexCoord2f(v.s/(16.0f*t->w), v.t/(16.0f*t->h));
                glVertex4f(v.x/4096.0f, v.y/4096.0f, v.z/4096.0f, v.w/4096.0f);
            }
            glEnd();
        }
        checkGL();
        // This emits commit + fence, uploads, and reads without HDMI buffer swapping.
        if (!rr::RIXGL::getInstance().pipeline().readBackColorBuffer(
                {reinterpret_cast<uint8_t *>(pixels.data()), pixels.size()*2}))
            throw std::runtime_error("RasterIX framebuffer readback failed");
        device.blockUntilDeviceIsIdle();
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
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0);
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
        ctx->releaseTextures();
        if (const char *why = ctx->prepare(*f)) { message(reason, capacity, why); ctx->releaseTextures(); return 0; }
        for (auto &t : ctx->textures) { ctx->upload(t, false); ctx->upload(t, true); }
        ctx->pass(*f, false, ctx->color); ctx->pass(*f, true, ctx->coverage);
        for (unsigned i = 0; i < N; ++i) {
            uint16_t c = ctx->color[i];
            unsigned r = c >> 11, g = (c >> 5)&63, b = c&31;
            out[i] = ((r<<3)|(r>>2)) | ((g<<2)|(g>>4))<<8 | ((b<<3)|(b>>2))<<16 |
                     (ctx->coverage[i] ? 31u : 0u)<<24;
        }
        message(reason, capacity, "opaque/cutout frame"); return 1;
    } catch (const std::exception &e) { ctx->faulted = true; message(reason, capacity, e.what()); return -1; }
}
