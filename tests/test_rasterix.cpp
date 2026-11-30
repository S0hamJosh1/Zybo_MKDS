#include "zybo_rasterix.h"
#include "gpu2d.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <vector>
// Display-side VRAM mapping constants needed by the upstream texture decoder.
extern "C" {
uint8_t *g_vram_banks = nullptr;
extern const uint32_t g_vram_bank_offset[9] = {0,0x20000,0x40000,0x60000,0x80000,0x90000,0x94000,0x98000,0xa0000};
extern const uint32_t g_vram_bank_size[9] = {0x20000,0x20000,0x20000,0x20000,0x10000,0x4000,0x4000,0x8000,0x4000};
}
static void triangle(FrameSnapshot &f, int z, unsigned r, unsigned g, unsigned b) {
    auto &gx = f.frame3d; unsigned n = gx.polygon_count++, v = gx.vertex_count;
    auto &p = gx.polygons[n]; p.first=v; p.count=3; p.attr=31u<<16;
    p.viewport[2]=255; p.viewport[3]=191;
    const int xy[3][2]={{-3072,3072},{-3072,0},{0,3072}}; // top-left quarter
    for(unsigned i=0;i<3;i++) {
        auto &a=gx.vertices[gx.vertex_count++];
        a.x=xy[i][0]; a.y=xy[i][1]; a.z=z; a.w=4096; a.r=r; a.g=g; a.b=b;
    }
}
int main() {
    std::printf("Testing %s\n",zybo_rix_mode());
    char why[160]; auto *ctx=zybo_rix_create(why,sizeof(why));
    if (!ctx) { std::fprintf(stderr,"%s\n",why); return 1; }
    auto f=std::make_unique<FrameSnapshot>(); std::vector<uint32_t> out(256*192), ref(out.size());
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
    *f=FrameSnapshot{}; triangle(*f,0,31,0,0);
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
    *f=FrameSnapshot{}; triangle(*f,0,31,31,31);
    f->frame3d.disp3dcnt=1; f->vramcnt[0]=0x83; // bank A as texture
    auto &p=f->frame3d.polygons[0]; p.teximage=7u<<26; // 8x8 direct RGB555 + binary alpha
    for (unsigned i=0;i<64;i++) { unsigned c = i%8<4 ? 0x801f : 0x001f; f->vram[i*2]=c; f->vram[i*2+1]=c>>8; }
    for(unsigned i=0;i<3;i++) { f->frame3d.vertices[i].s=16; f->frame3d.vertices[i].t=16; }
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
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
    *f=FrameSnapshot{}; triangle(*f,0,31,31,31);
    f->frame3d.disp3dcnt=9; f->vramcnt[0]=0x83; f->vramcnt[4]=0x83;
    f->vram[0x80000]=31; // palette index zero = red
    f->frame3d.polygons[0].teximage=6u<<26;
    for(unsigned a=0;a<32;++a) {
        std::fill(f->vram,f->vram+64,uint8_t(a<<3));
        assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
        assert((out[40*256+50]>>24)==a);
        if(a) assert((out[40*256+50]&255)>240);
    }
    // Repeated render and destroy/recreate must not retain textures or stale state.
    zybo_rix_destroy(ctx); ctx=zybo_rix_create(why,sizeof(why)); assert(ctx);
    *f=FrameSnapshot{}; f->frame3d.clear_color=31u | (31u<<16);
    assert(zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why))==1);
    assert(out[100] == 0x1f0000ff); zybo_rix_destroy(ctx);
    std::puts("PASS RasterIX: coverage, orientation, depth, cutout texture, fallback, context lifecycle");
}
