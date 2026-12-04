#include "zybo_rasterix.h"
#include "gpu2d.h"
#include "renderer/registers/StencilReg.hpp"
#include "renderer/registers/FeatureEnableReg.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <vector>
#include <string>
// Compare predecoded vertices with immediate mode for each successful frame.
static int render_checked(ZyboRasterix *ctx,const FrameSnapshot *f,uint32_t *out,char *why,unsigned size) {
    int result=zybo_rix_render(ctx,f,out,why,size);
    if(result==1) {
        const char *original=std::getenv("MKDS_IMMEDIATE_MODE");
        std::string saved=original?original:"";
        if(original) unsetenv("MKDS_IMMEDIATE_MODE"); else setenv("MKDS_IMMEDIATE_MODE","1",1);
        std::vector<uint32_t> other(256*192);
        int compared=zybo_rix_render(ctx,f,other.data(),why,size);
        if(original) setenv("MKDS_IMMEDIATE_MODE",saved.c_str(),1); else unsetenv("MKDS_IMMEDIATE_MODE");
        assert(compared==1 && !std::memcmp(out,other.data(),other.size()*sizeof(uint32_t)));
    }
    return result;
}
#define zybo_rix_render render_checked
// Display-side VRAM mapping constants needed by the upstream texture decoder.
extern "C" {
uint8_t *g_vram_banks = nullptr;
extern const uint32_t g_vram_bank_offset[9] = {0,0x20000,0x40000,0x60000,0x80000,0x90000,0x94000,0x98000,0xa0000};
extern const uint32_t g_vram_bank_size[9] = {0x20000,0x20000,0x20000,0x20000,0x10000,0x4000,0x4000,0x8000,0x4000};
}
static void triangle(FrameSnapshot &f, int z, unsigned r, unsigned g, unsigned b) {
    auto &gx = f.frame3d; unsigned n = gx.polygon_count++, v = gx.vertex_count;
    gx.clear_depth=0x7fff;
    auto &p = gx.polygons[n]; p.first=v; p.count=3; p.attr=31u<<16;
    p.viewport[2]=255; p.viewport[3]=191;
    const int xy[3][2]={{-3072,3072},{-3072,0},{0,3072}}; // top-left quarter
    for(unsigned i=0;i<3;i++) {
        auto &a=gx.vertices[gx.vertex_count++];
        a.x=xy[i][0]; a.y=xy[i][1]; a.z=z; a.w=4096; a.r=r; a.g=g; a.b=b;
    }
}
int main(int argc,char **argv) {
    static_assert(sizeof(rr::FeatureEnableReg)==4, "DS feature command must stay one word");
    rr::FeatureEnableReg features; assert(features.serialize()==0);
    features.setDsShading(63); assert(features.serialize()==0x7e00 && features.getDsShading()==63);
    static_assert(sizeof(rr::StencilReg)==4, "DS stencil command must stay one word");
    rr::StencilReg stencilReg;
    stencilReg.setTestFunc(rr::TestFunc::EQUAL); stencilReg.setMask(0xbf);
    stencilReg.setRef(0xad); stencilReg.setOpZPass(rr::StencilOp::REPLACE);
    stencilReg.setOpZFail(rr::StencilOp::ZERO); stencilReg.setClearStencil(0xde);
    stencilReg.setStencilMask(0x80);
    assert(stencilReg.serialize()==(3u|(2u<<3)|(0xadu<<5)|(2u<<13)|(1u<<16)|(0xdeu<<22)|(2u<<30)));
    assert(stencilReg.getMask()==0xbf && stencilReg.getStencilMask()==0x80);
    std::printf("Testing %s\n",zybo_rix_mode());
    char why[160]; auto *ctx=zybo_rix_create(why,sizeof(why));
    if (!ctx) { std::fprintf(stderr,"%s\n",why); return 1; }
    // Clear this heap object in place below. Aggregate assignment temporaries
    // made Clang's ARM Debug main reserve 28 MB of stack before it could run.
    auto f=std::make_unique<FrameSnapshot>(); std::vector<uint32_t> out(256*192), ref(out.size());
    if(argc==2) {
        FILE *file=std::fopen(argv[1],"rb"); assert(file);
        uint32_t size=0; assert(std::fread(&size,sizeof(size),1,file)==1 && size==sizeof(*f));
        assert(std::fread(f.get(),sizeof(*f),1,file)==1); assert(std::fgetc(file)==EOF); std::fclose(file);
        int result=zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why));
        std::printf("Replay frame %llu: status=%d %s\n",(unsigned long long)f->number,result,why);
        zybo_rix_destroy(ctx); return result==1 ? 0:1;
    }
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    for (auto p:out) assert(p==0); // transparent clear
    triangle(*f,0,31,0,0);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]>>24)==31 && (out[40*256+50]&255)>240);
    assert(out[150*256+50]==0); // vertical orientation and coverage
    soft3d_render(&f->frame3d,f.get(),ref.data());
    unsigned mismatches=0;
    for(unsigned i=0;i<out.size();i++) if ((out[i]>>24)!=(ref[i]>>24)) ++mismatches;
    assert(mismatches<300); // edge fill conventions may differ; interior must agree
    triangle(*f,-2048,0,31,0); triangle(*f,2048,0,0,31);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(((out[40*256+50]>>8)&255)>240); // near green occludes far blue
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,31,0,0);
    f->frame3d.polygons[0].attr=15u<<16; f->frame3d.disp3dcnt=8;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]>>24)==15 && (out[40*256+50]&255)>240);
    // Transparent destination preserves source RGB, then alpha=max on overlap.
    f->frame3d.clear_color=(31u<<10)|(31u<<16);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    unsigned blended=out[40*256+50];
    assert((blended>>24)==31 && (blended&255)>=120 && (blended&255)<=130);
    assert(((blended>>16)&255)>=120 && ((blended>>16)&255)<=130);
    f->frame3d.clear_color=7u<<16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[150*256+50]>>24)==7 && (out[40*256+50]>>24)==15);
    f->frame3d.polygons[0].attr=0; // wireframe is still unsupported
    std::fill(out.begin(),out.end(),0xdeadbeef);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==0);
    for(auto p:out) assert(p==0xdeadbeef); // fallback never returns a partial frame
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,31,31,31);
    f->frame3d.disp3dcnt=1; f->vramcnt[0]=0x83; // bank A as texture
    auto &p=f->frame3d.polygons[0]; p.teximage=7u<<26; // 8x8 direct RGB555 + binary alpha
    for (unsigned i=0;i<64;i++) { unsigned c = i%8<4 ? 0x801f : 0x001f; f->vram[i*2]=c; f->vram[i*2+1]=c>>8; }
    for(unsigned i=0;i<3;i++) { f->frame3d.vertices[i].s=16; f->frame3d.vertices[i].t=16; }
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    if ((out[40*256+50]>>24)!=31 || (out[40*256+50]&255)<=240) {
        unsigned covered=0;
        for (auto value:out) if (value>>24) ++covered;
        std::fprintf(stderr,
            "Opaque texture test: expected red/alpha31, pixel=%08x, adjacent=%08x, covered=%u\n",
            out[40*256+50], out[40*256+51], covered);
    }
    assert((out[40*256+50]>>24)==31 && (out[40*256+50]&255)>240);
    for(unsigned i=0;i<3;i++) f->frame3d.vertices[i].s=6*16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]>>24==0); // texture hole survives RGBA readback
    p.teximage |= (1u<<16)|(1u<<18); // mirror S and repeat; texel 14 maps to texel 1
    for(unsigned i=0;i<3;i++) f->frame3d.vertices[i].s=14*16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]>>24==31);
    // S repeats while T clamps: beyond the last row must not wrap to row zero.
    for(unsigned x=0;x<4;++x) { f->vram[(56+x)*2]=0xff; f->vram[(56+x)*2+1]=0x83; }
    for(unsigned i=0;i<3;i++) f->frame3d.vertices[i].t=16*16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(((out[40*256+50]>>8)&255)>240);
    p.viewport[0]=128; p.viewport[2]=255;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]>>24==0 && out[40*256+155]>>24==31);
    // A5I3: verify every original five-bit alpha survives the 16-bit TMU.
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,31,31,31);
    f->frame3d.disp3dcnt=9; f->vramcnt[0]=0x83; f->vramcnt[4]=0x83;
    f->vram[0x80000]=31; // palette index zero = red
    f->frame3d.polygons[0].teximage=6u<<26;
    for(unsigned a=0;a<32;++a) {
        std::fill(f->vram,f->vram+64,uint8_t(a<<3));
        assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
        assert((out[40*256+50]>>24)==a);
        if(a) assert((out[40*256+50]&255)>240);
    }
    // Reusing resident textures must preserve the entire image. Changes to
    // palette contents or VRAM bank mappings must invalidate unchanged keys.
    ref=out;
    for(unsigned repeat=0;repeat<3;++repeat) {
        assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
        assert(out==ref);
    }
    f->vram[0x80000]=0xe0; f->vram[0x80001]=3; // same palette address, now green
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(((out[40*256+50]>>8)&255)>240 && (out[40*256+50]&255)==0);
    f->vramcnt[4]=0; f->vramcnt[5]=0x83; // palette slot zero now bank F
    f->vram[0x90000]=0; f->vram[0x90001]=0x7c;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(((out[40*256+50]>>16)&255)>240 && ((out[40*256+50]>>8)&255)==0);
    f->vramcnt[0]=0; f->vramcnt[1]=0x83; // texture slot zero now bank B
    std::fill(f->vram+0x20000,f->vram+0x20040,uint8_t(249));
    f->vram[0x90002]=31;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>240 && ((out[40*256+50]>>16)&255)==0);
    // Unsupported frames and disappearing textures release the cache safely.
    f->frame3d.polygons[0].attr=0;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==0);
    f->frame3d.polygons[0].attr=31u<<16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>240);
    // Mirror a 512x8 direct texture into 1024x8. Upload must not overrun the
    // upstream texture object's old nine-entry mip-level array.
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,31,31,31);
    f->frame3d.disp3dcnt=1; f->vramcnt[0]=0x83;
    f->frame3d.polygons[0].teximage=(7u<<26)|(6u<<20)|(1u<<16)|(1u<<18);
    for(unsigned i=0;i<512*8;++i) { f->vram[i*2]=31; f->vram[i*2+1]=0x80; }
    for(unsigned i=0;i<3;++i) f->frame3d.vertices[i].s=1014*16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]>>24)==31 && (out[40*256+50]&255)>240);
    // Polygon IDs use all six bits; repeated translucent IDs must not double blend.
    std::memset(f.get(),0,sizeof(*f)); f->frame3d.disp3dcnt=8;
    f->frame3d.clear_color=(31u<<10)|(31u<<16);
    triangle(*f,0,31,0,0); triangle(*f,-1024,31,0,0);
    for(unsigned i=0;i<2;++i) f->frame3d.polygons[i].attr=(15u<<16)|(47u<<24);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>=120 && (out[40*256+50]&255)<=130);
    f->frame3d.polygons[1].attr=(15u<<16)|(48u<<24);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>180); // distinct IDs blend again
    // Shadow mask on depth failure, shadow drawing, and same-ID exclusion.
    std::memset(f.get(),0,sizeof(*f)); f->frame3d.disp3dcnt=8;
    triangle(*f,0,31,31,31); f->frame3d.polygons[0].attr|=33u<<24;
    triangle(*f,2048,0,0,0); f->frame3d.polygons[1].attr=(3u<<4)|(15u<<16);
    triangle(*f,-2048,0,0,0); f->frame3d.polygons[2].attr=(3u<<4)|(15u<<16)|(34u<<24);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>=120 && (out[40*256+50]&255)<=130);
    f->frame3d.polygons[2].attr=(3u<<4)|(15u<<16)|(33u<<24);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>240); // own surface remains unshadowed
    for(unsigned i=3;i<6;++i) f->frame3d.vertices[i].z=-3072;
    f->frame3d.polygons[2].attr=(3u<<4)|(15u<<16)|(34u<<24);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>240); // no depth failure, no shadow
    f->frame3d.clear_depth=0;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]==0); // all geometry is beyond the near clear depth
    // Toon table lookup is per fragment, and retains polygon alpha.
    for(unsigned band=0;band<32;++band) {
        std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,band,31,31);
        f->frame3d.polygons[0].attr=(2u<<4)|(15u<<16);
        f->frame3d.toon_table[band]=31u<<5;
        assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
        assert(out[40*256+50]==0x0f00ff00);
    }
    // Highlight uses red intensity as the modulation color, then adds toon RGB.
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,16,0,31);
    f->frame3d.polygons[0].attr|=2u<<4;
    f->frame3d.toon_table[16]=31u<<5; f->frame3d.disp3dcnt=2;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    unsigned lit=out[40*256+50];
    assert((lit>>24)==31 && ((lit>>8)&255)==255 && (lit&255)>=128 && (lit&255)<=132);
    assert(((lit>>16)&255)==(lit&255));
    // Table lookup follows interpolated red, not per-vertex precomputed RGB.
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,0,0,0);
    f->frame3d.vertices[1].r=31; f->frame3d.polygons[0].attr|=2u<<4;
    for(unsigned i=0;i<32;++i) f->frame3d.toon_table[i]=i&1 ? 31:31u<<5;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    unsigned redBands=0,greenBands=0;
    for(auto px:out) if(px>>24) {
        assert(px==0x1f0000ff || px==0x1f00ff00);
        redBands += px==0x1f0000ff; greenBands += px==0x1f00ff00;
    }
    assert(redBands>100 && greenBands>100);
    // Textured highlight: green texture modulates gray vertex red, then blue
    // toon light is added. The original vertex blue must not enter modulation.
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,16,31,0);
    f->frame3d.polygons[0].attr|=2u<<4;
    f->frame3d.polygons[0].teximage=7u<<26;
    f->frame3d.disp3dcnt=3; f->vramcnt[0]=0x83;
    f->frame3d.toon_table[16]=31u<<10;
    for(unsigned i=0;i<64;++i) { f->vram[i*2]=0xe0; f->vram[i*2+1]=0x83; }
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    lit=out[40*256+50];
    assert((lit&255)==0 && ((lit>>8)&255)>=127 && ((lit>>8)&255)<=132 && ((lit>>16)&255)==255);
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,16,0,31); f->frame3d.polygons[0].attr|=2u<<4;
    // Re-uploaded table and mode changes cannot retain previous highlight state.
    f->frame3d.toon_table[16]=31; f->frame3d.disp3dcnt=0;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]==0x1f0000ff);
    f->frame3d.polygons[0].attr=31u<<16;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(((out[40*256+50]>>16)&255)>240); // ordinary blue vertex component restored
    // Z fog: first boundary is offset+step, so Z=16384 uses entry 15 (60/128).
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,31,0,0);
    f->frame3d.polygons[0].attr|=1u<<15; f->frame3d.disp3dcnt=128;
    f->frame3d.fog_color=(31u<<10)|(31u<<16);
    for(unsigned i=0;i<32;++i) f->frame3d.fog_table[i]=i*4;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    unsigned mist=out[40*256+50];
    assert((mist&255)>=133 && (mist&255)<=137 && ((mist>>16)&255)>=117 && ((mist>>16)&255)<=121);
    // Alpha-only mode leaves RGB untouched; fog can produce alpha zero.
    f->frame3d.disp3dcnt|=64; f->frame3d.fog_color=0;
    for(auto &d:f->frame3d.fog_table) d=127;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]==0x000000ff);
    // An alpha-zero fog result still writes depth: a later blue polygon behind
    // it cannot replace that pixel. Alpha testing happens before fog.
    triangle(*f,2048,0,0,31);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]==0x000000ff);
    f->frame3d.polygons[0].attr&=~(1u<<15);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]==0x1f0000ff); // per-polygon enable
    // W fog is independent of projected Z. W=1024 -> fog depth 8192.
    std::memset(f.get(),0,sizeof(*f)); triangle(*f,0,31,0,0);
    f->frame3d.polygons[0].attr|=1u<<15;
    f->frame3d.disp3dcnt=128; f->frame3d.swap_param=2;
    f->frame3d.fog_color=(31u<<10)|(31u<<16);
    for(unsigned i=0;i<32;++i) f->frame3d.fog_table[i]=i*4;
    for(unsigned i=0;i<3;++i) {
        auto &v=f->frame3d.vertices[i]; v.x*=1024; v.y*=1024; v.w*=1024;
    }
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    mist=out[40*256+50];
    assert((mist&255)>=197 && (mist&255)<=201 && ((mist>>16)&255)>=53 && ((mist>>16)&255)<=57);
    f->frame3d.fog_offset=8192;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert((out[40*256+50]&255)>250 && ((out[40*256+50]>>16)&255)<3);
    f->frame3d.disp3dcnt=0;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[40*256+50]==0x1f0000ff);
    std::memset(f.get(),0,sizeof(*f));
    f->frame3d.clear_color=31u|(31u<<16)|(1u<<15);
    f->frame3d.clear_depth=32767; f->frame3d.disp3dcnt=128;
    f->frame3d.fog_color=(31u<<5)|(31u<<16);
    for(auto &d:f->frame3d.fog_table) d=127;
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[100]==0x1f00ff00); // rear-plane fog flag
    for(auto pixel:out) assert(pixel==0x1f00ff00); // fullscreen final pass, including borders
    f->frame3d.clear_color&=~(1u<<15);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[100]==0x1f0000ff);
    // Fog must be applied AFTER translucent blending, using retained depth.
    std::memset(f.get(),0,sizeof(*f)); f->frame3d.disp3dcnt=128|8;
    f->frame3d.fog_color=(31u<<5)|(31u<<16);
    for(unsigned i=0;i<32;++i) f->frame3d.fog_table[i]=i*4;
    triangle(*f,0,0,0,31); triangle(*f,-2048,31,0,0);
    f->frame3d.polygons[0].attr=(31u<<16)|(1u<<24)|(1u<<15);
    f->frame3d.polygons[1].attr=(15u<<16)|(2u<<24)|(1u<<15);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    mist=out[40*256+50];
    assert((mist&255)>=65 && (mist&255)<=69 && ((mist>>8)&255)>=117 && ((mist>>8)&255)<=121);
    assert(((mist>>16)&255)>=65 && ((mist>>16)&255)<=69);
    f->frame3d.polygons[1].attr|=1u<<11; // translucent depth update selects nearer fog distance
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    mist=out[40*256+50];
    assert((mist&255)>=97 && (mist&255)<=101 && ((mist>>8)&255)>=53 && ((mist>>8)&255)<=57);
    // Translucent fog flags AND the destination flag; neither side can re-enable it.
    for(unsigned disabled=0;disabled<2;++disabled) {
        f->frame3d.polygons[0].attr|=1u<<15; f->frame3d.polygons[1].attr|=1u<<15;
        f->frame3d.polygons[disabled].attr&=~(1u<<15);
        assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
        mist=out[40*256+50];
        assert((mist&255)>=125 && (mist&255)<=129 && ((mist>>8)&255)==0 && ((mist>>16)&255)>=125);
    }
    // Repeated render and destroy/recreate must not retain textures or stale state.
    zybo_rix_destroy(ctx); ctx=zybo_rix_create(why,sizeof(why)); assert(ctx);
    std::memset(f.get(),0,sizeof(*f)); f->frame3d.clear_color=31u | (31u<<16);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[100] == 0x1f0000ff); zybo_rix_destroy(ctx);
    std::puts("PASS RasterIX: alpha, textures, shadows, IDs, toon/highlight, Z/W fog, depth, mirrors, fallback, lifecycle");
}
