#define _POSIX_C_SOURCE 200809L
#include "zybo_gpu2d_worker.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

uint8_t *g_vram_banks;
const uint32_t g_vram_bank_offset[9]={0,0x20000,0x40000,0x60000,0x80000,0x90000,0x94000,0x98000,0xa0000};
const uint32_t g_vram_bank_size[9]={0x20000,0x20000,0x20000,0x20000,0x10000,0x4000,0x4000,0x8000,0x4000};
extern void ref_gpu2d_render(const FrameSnapshot *,const uint32_t *,uint32_t *,uint32_t *,int);
extern void (*ref_g_capture_done)(void);
static void capture_done(void) {}
static uint64_t tick(clockid_t clock) {
    struct timespec ts; assert(!clock_gettime(clock,&ts));
    return (uint64_t)ts.tv_sec*1000000000ull+ts.tv_nsec;
}
static void render(unsigned mode,Zybo2dWorker *worker,const FrameSnapshot *f,const uint32_t *layer,uint32_t *out) {
    if(mode==0) ref_gpu2d_render(f,layer,out,out+256*192,0);
    else if(mode==1) gpu2d_render(f,layer,out,out+256*192,0);
    else {
        bool a_top=gpu2d_engine_a_on_top(f);
        zybo_2d_worker_submit(worker,f,a_top?out+256*192:out);
        zybo_gpu2d_render_engine(f,true,layer,a_top?out:out+256*192);
        zybo_2d_worker_wait(worker);
    }
}
int main(int argc,char **argv) {
    if(argc<2||argc>3) { fprintf(stderr,"Usage: %s PROFILE_FRAME [REPEATS]\n",argv[0]); return 2; }
    unsigned repeats=argc==3?(unsigned)strtoul(argv[2],NULL,10):20;
    assert(repeats && repeats<=1000);
    FrameSnapshot *f=malloc(sizeof(*f));
    uint32_t *layer=malloc(256*192*4), *out=malloc(2*256*192*4), *reference=malloc(2*256*192*4);
    uint8_t *capture=malloc(0xa4000); g_vram_banks=malloc(0xa4000);
    assert(f&&layer&&out&&reference&&capture&&g_vram_banks);
    FILE *file=fopen(argv[1],"rb"); assert(file);
    char magic[8]; uint32_t size;
    assert(fread(magic,8,1,file)==1 && !memcmp(magic,"ZYB2DS1",8));
    assert(fread(&size,4,1,file)==1 && size==sizeof(*f));
    assert(fread(f,sizeof(*f),1,file)==1 && fread(layer,256*192*4,1,file)==1);
    assert(fgetc(file)==EOF && !fclose(file));
    g_capture_done=ref_g_capture_done=capture_done;
    Zybo2dWorker *worker=zybo_2d_worker_create(); assert(worker);
    memcpy(g_vram_banks,f->vram,0xa4000);
    render(0,worker,f,layer,reference); memcpy(capture,g_vram_banks,0xa4000);
    for(unsigned mode=1;mode<3;++mode) {
        memcpy(g_vram_banks,f->vram,0xa4000); render(mode,worker,f,layer,out);
        assert(!memcmp(reference,out,2*256*192*4) && !memcmp(capture,g_vram_banks,0xa4000));
    }
    uint64_t cpu[3]={0},wall[3]={0};
    // Alternate order to limit warm-cache and scheduling bias. CPU time includes
    // both benchmark threads; wall time includes contention with the live game.
    for(unsigned n=0;n<repeats;++n) for(unsigned k=0;k<3;++k) {
        unsigned mode=(k+n)%3;
        memcpy(g_vram_banks,f->vram,0xa4000);
        uint64_t start=tick(CLOCK_MONOTONIC),work=tick(CLOCK_PROCESS_CPUTIME_ID);
        render(mode,worker,f,layer,out);
        cpu[mode]+=tick(CLOCK_PROCESS_CPUTIME_ID)-work;
        wall[mode]+=tick(CLOCK_MONOTONIC)-start;
        assert(!memcmp(reference,out,2*256*192*4));
    }
    const char *names[]={"upstream", "optimized_serial", "optimized_parallel"};
    printf("frame=%llu scene=%u driving=%u polygons=%u repeats=%u exact_pixels_and_capture=PASS\n",
           (unsigned long long)f->number,f->scene,f->driving,f->frame3d.polygon_count,repeats);
    for(unsigned mode=0;mode<3;++mode) printf("%s cpu_ms=%.3f wall_ms=%.3f\n",names[mode],cpu[mode]/(1e6*repeats),wall[mode]/(1e6*repeats));
    zybo_2d_worker_destroy(worker); free(f); free(layer); free(out); free(reference); free(capture); free(g_vram_banks);
    return 0;
}
