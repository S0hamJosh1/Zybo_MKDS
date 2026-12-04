// Replay one captured gameplay frame through both submission paths. Run alone:
// the FPGA DMA driver must never be shared with a running game process.
#include "zybo_rasterix.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#include <time.h>

extern "C" {
uint8_t *g_vram_banks = nullptr;
extern const uint32_t g_vram_bank_offset[9] = {0,0x20000,0x40000,0x60000,0x80000,0x90000,0x94000,0x98000,0xa0000};
extern const uint32_t g_vram_bank_size[9] = {0x20000,0x20000,0x20000,0x20000,0x10000,0x4000,0x4000,0x8000,0x4000};
}
static uint64_t tick(clockid_t clock) {
    timespec ts; assert(!clock_gettime(clock,&ts));
    return uint64_t(ts.tv_sec)*1000000000ull+ts.tv_nsec;
}
int main(int argc,char **argv) {
    if(argc<2||argc>3) { std::fprintf(stderr,"Usage: %s PROFILE_FRAME [REPEATS]\n",argv[0]); return 2; }
    unsigned repeats=argc==3?std::strtoul(argv[2],nullptr,10):40;
    assert(repeats && repeats<=1000);
    auto f=std::make_unique<FrameSnapshot>();
    std::vector<uint32_t> original(256*192), reference(original.size()), out(original.size());
    FILE *file=std::fopen(argv[1],"rb"); assert(file);
    char magic[8]; uint32_t size;
    assert(std::fread(magic,8,1,file)==1 && !std::memcmp(magic,"ZYB2DS1",8));
    assert(std::fread(&size,4,1,file)==1 && size==sizeof(*f));
    assert(std::fread(f.get(),sizeof(*f),1,file)==1);
    assert(std::fread(original.data(),original.size()*4,1,file)==1);
    assert(std::fgetc(file)==EOF && !std::fclose(file));
    char why[256];
    auto *ctx=zybo_rix_create(why,sizeof(why));
    if(!ctx) { std::fprintf(stderr,"%s\n",why); return 1; }
    const char *names[]={"immediate","batch"};
    uint64_t cpu[2]={},wall[2]={};
    for(unsigned n=0;n<repeats+1;++n) for(unsigned k=0;k<2;++k) {
        unsigned mode=(k+n)%2;
        if(mode) unsetenv("MKDS_IMMEDIATE_MODE"); else setenv("MKDS_IMMEDIATE_MODE","1",1);
        uint64_t start=tick(CLOCK_MONOTONIC),work=tick(CLOCK_PROCESS_CPUTIME_ID);
        int result=zybo_rix_render(ctx,f.get(),out.data(),why,sizeof(why));
        uint64_t used=tick(CLOCK_PROCESS_CPUTIME_ID)-work,elapsed=tick(CLOCK_MONOTONIC)-start;
        if(result!=1) { std::fprintf(stderr,"render failed: %s\n",why); zybo_rix_destroy(ctx); return 1; }
        if(n==0 && k==0) reference=out;
        assert(out==reference);
        if(n) { cpu[mode]+=used; wall[mode]+=elapsed; }
    }
    std::printf("frame=%llu polygons=%u repeats=%u exact_batch_pixels=PASS original_capture_pixels=%s\n",
        (unsigned long long)f->number,f->frame3d.polygon_count,repeats,reference==original?"PASS":"DIFFERENT");
    for(unsigned mode=0;mode<2;++mode)
        std::printf("%s cpu_ms=%.3f wall_ms=%.3f\n",names[mode],cpu[mode]/(1e6*repeats),wall[mode]/(1e6*repeats));
    zybo_rix_destroy(ctx);
    return 0;
}
