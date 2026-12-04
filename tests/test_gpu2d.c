// Compare the optimized compositor with the pinned upstream implementation.
#include "gpu2d.h"
#include "zybo_gpu2d_worker.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_vram_banks;
const uint32_t g_vram_bank_offset[9]={0,0x20000,0x40000,0x60000,0x80000,0x90000,0x94000,0x98000,0xa0000};
const uint32_t g_vram_bank_size[9]={0x20000,0x20000,0x20000,0x20000,0x10000,0x4000,0x4000,0x8000,0x4000};
extern void ref_gpu2d_render(const FrameSnapshot *,const uint32_t *,uint32_t *,uint32_t *,int);
extern void ref_gpu2d_render_split(const FrameSnapshot *,uint32_t *,uint32_t *,uint32_t *,int,int);
extern void ref_gpu2d_render_part(const FrameSnapshot *,bool,unsigned,uint32_t *,uint32_t *,int);
extern void (*ref_g_capture_done)(void);
static void capture_done(void) {}
static uint32_t seed=0x1742cafe;
static uint32_t random32(void) { seed^=seed<<13; seed^=seed>>17; seed^=seed<<5; return seed; }
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;++i) p[i]=(uint8_t)(v>>(i*8)); }
static void check(const uint32_t *a,const uint32_t *b,size_t n,unsigned frame,const char *which) {
    for(size_t i=0;i<n;++i) if(a[i]!=b[i]) {
        fprintf(stderr,"case=%u %s pixel=%zu optimized=%08x reference=%08x\n",frame,which,i,a[i],b[i]);
        abort();
    }
}
int main(void) {
    FrameSnapshot *f=calloc(1,sizeof(*f)); assert(f);
    const size_t count=GPU2D_MAX_W*192, bytes=count*sizeof(uint32_t);
    uint32_t *a=malloc(bytes*3),*b=malloc(bytes*3),*layer=malloc(256*192*4);
    uint8_t *capture=malloc(0xa4000); g_vram_banks=malloc(0xa4000);
    assert(a&&b&&layer&&capture&&g_vram_banks);
    g_capture_done=ref_g_capture_done=capture_done;
    Zybo2dWorker *worker=zybo_2d_worker_create(); assert(worker);
    for(unsigned i=0;i<sizeof(f->vram);++i) f->vram[i]=(uint8_t)random32();
    for(unsigned trial=0;trial<160;++trial) {
        memset(f->io,0,sizeof(f->io));
        for(unsigned i=0;i<sizeof(f->palette);++i) f->palette[i]=(uint8_t)random32();
        for(unsigned i=0;i<sizeof(f->oam);++i) f->oam[i]=(uint8_t)random32();
        for(unsigned i=0;i<256*192;++i) layer[i]=(random32()&0xffffff)|((i%32)<<24);
        // Map text/bitmap backgrounds, sprites and extended palettes on both engines.
        const uint8_t banks[10]={0x81,0x82,0x84,0x84,0x84,0x85,0x80,0,0x82,0x83};
        memcpy(f->vramcnt,banks,sizeof(banks));
        for(unsigned engine=0;engine<2;++engine) {
            uint8_t *io=f->io+engine*0x1000;
            for(unsigned i=8;i<0x60;++i) io[i]=(uint8_t)random32();
            uint32_t disp=(1u<<16)|((random32()&0x1f)<<8)|(trial%7)|((trial&7)<<13);
            if(trial&1) disp|=8; // 3D only on engine A
            if(trial&2) disp|=0xc0000000u; // extended palettes
            if(trial%19==0) disp=(disp&~0x30000u)|0x20000u; // VRAM display
            if(trial%23==0) disp|=0x80; // forced blank
            put32(io,disp);
            io[0x6c]=(uint8_t)(trial%32); io[0x6d]=(uint8_t)((trial%4)<<6);
        }
        f->io[0x305]=(trial&2)?0x80:0; // screen swap
        f->scene=(trial%3==0)?2:0;
        int margin=trial%5==0?384:trial%3==0?12:0;
        if(trial>=128) {
            // Race compositor specialization, including windows, OBJ priority
            // ties, transparent 3D and the nearby generic fallback conditions.
            margin=0;
            put32(f->io,0x11108u|((trial&7)<<13));
            f->io[0x50]=trial&0x3f; f->io[0x51]=0;
            if(trial&8) f->io[0x51]=1; // alpha target requires generic blending
            if(trial&16) f->io[0x50]|=0x80; // brightness requires generic effects
        }
        // Include capture side effects, not just visible output.
        if(trial%4==0) put32(f->io+0x64,0x80000000u|(random32()&0x6f3f1f1fu));
        memset(a,0xa5,bytes*3); memset(b,0xa5,bytes*3);
        memset(g_vram_banks,0x3c,0xa4000);
        gpu2d_render(f,trial%5?layer:NULL,a,a+count,margin);
        memcpy(capture,g_vram_banks,0xa4000);
        memset(g_vram_banks,0x3c,0xa4000);
        ref_gpu2d_render(f,trial%5?layer:NULL,b,b+count,margin);
        check(a,b,count*2,trial,"screens");
        assert(!memcmp(capture,g_vram_banks,0xa4000));
        if (!margin) {
            memset(a,0xa5,bytes*3); memset(g_vram_banks,0x3c,0xa4000);
            bool a_top=gpu2d_engine_a_on_top(f);
            zybo_2d_worker_submit(worker,f,a_top?a+count:a);
            zybo_gpu2d_render_engine(f,true,trial%5?layer:NULL,a_top?a:a+count);
            zybo_2d_worker_wait(worker);
            check(a,b,count*2,trial,"parallel engines");
            assert(!memcmp(capture,g_vram_banks,0xa4000));
        }
        f->io[0x67]=0;
        memset(a,0xa5,bytes*3); memset(b,0xa5,bytes*3);
        gpu2d_render_split(f,a,a+count,a+count*2,margin,margin);
        ref_gpu2d_render_split(f,b,b+count,b+count*2,margin,margin);
        check(a,b,count*3,trial,"split");
        for(unsigned engine=0;engine<2;++engine) {
            unsigned keep=random32()&GPU2D_KEEP_ALL;
            memset(a,0xa5,bytes*3); memset(b,0xa5,bytes*3);
            gpu2d_render_part(f,engine,keep,a,a+count,margin);
            ref_gpu2d_render_part(f,engine,keep,b,b+count,margin);
            check(a,b,count*2,trial,"part");
        }
    }
    zybo_2d_worker_submit(worker,f,a);
    zybo_2d_worker_destroy(worker); // also drains a pending frame
    zybo_gpu2d_render_engine(f,false,NULL,b);
    check(a,b,256*192,160,"worker shutdown");
    puts("PASS: 160 compositor cases, exact pixels/capture and parallel engine ownership; windows, priorities, alpha, modes, split, partial and wide output");
    free(g_vram_banks); free(capture); free(layer); free(a); free(b); free(f);
    return 0;
}
