// Link-wrapped kernel calls exercise the real ZyboDma transport without hardware.
#include "rasterix_dma.hpp"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <vector>

static std::vector<uint8_t> mapped[2], submitted;
static int pendingFd;
static unsigned pendingIndex, waits, starts;
extern "C" int __wrap_open(const char *path,int,...) {
    if(!std::strcmp(path,"/dev/zybo_rix_tx")) return 101;
    assert(!std::strcmp(path,"/dev/zybo_rix_rx")); return 102;
}
extern "C" int __wrap_close(int fd) { assert(fd==101||fd==102); return 0; }
extern "C" void *__wrap_mmap(void *,size_t length,int,int,int fd,off_t offset) {
    assert(offset==0 && length==ZYBO_DMA_BYTES*ZYBO_DMA_BUFFERS);
    assert(fd==101||fd==102); mapped[fd-101].assign(length,0); return mapped[fd-101].data();
}
extern "C" int __wrap_munmap(void *ptr,size_t length) {
    assert(!pendingFd && length==ZYBO_DMA_BYTES*ZYBO_DMA_BUFFERS);
    assert(ptr==mapped[0].data()||ptr==mapped[1].data()); return 0;
}
extern "C" int __wrap_ioctl(int fd,unsigned long request,...) {
    va_list args; va_start(args,request);
    if(request==ZYBO_DMA_INFO) {
        auto *info=va_arg(args,zybo_dma_info*);
        *info={ZYBO_DMA_ABI,ZYBO_DMA_BUFFERS,ZYBO_DMA_BYTES};
    } else if(request==ZYBO_DMA_START) {
        auto *transfer=va_arg(args,zybo_dma_transfer*);
        assert(!pendingFd && transfer->index<ZYBO_DMA_BUFFERS);
        pendingFd=fd; pendingIndex=transfer->index; ++starts;
        auto *bytes=mapped[fd-101].data()+pendingIndex*ZYBO_DMA_BYTES;
        if(fd==102) std::memset(bytes,0x7b,transfer->length);
        submitted.assign(bytes,bytes+transfer->length);
    } else {
        assert(request==ZYBO_DMA_WAIT && pendingFd==fd);
        // In-flight coherent memory must not be overwritten by subsequent
        // command construction, even when it reuses the same buffer index.
        assert(!std::memcmp(mapped[fd-101].data()+pendingIndex*ZYBO_DMA_BYTES,
                            submitted.data(),submitted.size()));
        pendingFd=0; ++waits;
    }
    va_end(args); return 0;
}
int main() {
    setenv("MKDS_STAGED_DMA","1",1);
    {
        ZyboDma bus;
        auto staging=bus.requestWriteBuffer(0);
        assert(staging.data()!=mapped[0].data());
        std::memset(staging.data(),0x21,64);
        assert(mapped[0][0]==0);
        bus.writeData(0,64,0);
        assert(pendingFd==101 && mapped[0][0]==0x21);
        staging[0]=0x99;
        assert(mapped[0][0]==0x21);
        bus.writeData(0,64,0); // waits for the old payload before overwriting it
        assert(waits==1 && mapped[0][0]==0x99);
        auto other=bus.requestWriteBuffer(2);
        std::memset(other.data(),0x42,128);
        bus.writeData(2,128,0);
        assert(waits==2 && mapped[0][2*ZYBO_DMA_BYTES]==0x42);
        bus.readData(2,64);
        auto result=bus.requestReadBuffer(2);
        for(unsigned i=0;i<64;++i) assert(result[i]==0x7b);
        assert(!pendingFd);
        unsigned rejected=0;
        try { bus.writeData(0,3,0); } catch(const std::runtime_error &) { ++rejected; }
        try { bus.writeData(0,4,4); } catch(const std::runtime_error &) { ++rejected; }
        try { bus.requestWriteBuffer(3); } catch(const std::runtime_error &) { ++rejected; }
        assert(rejected==3 && starts==4);
        bus.writeData(0,64,0); // destructor drains before unmapping
    }
    assert(!pendingFd);
    unsetenv("MKDS_STAGED_DMA");
    {
        ZyboDma direct;
        assert(direct.requestWriteBuffer(0).data()==mapped[0].data());
        assert(direct.requestWriteBuffer(0).size()==ZYBO_DMA_BYTES);
    }
    setenv("MKDS_COMMAND_KB","32",1);
    {
        ZyboDma chunks;
        assert(chunks.requestWriteBuffer(0).size()==32768);
        assert(chunks.requestWriteBuffer(1).size()==32768);
        assert(chunks.requestWriteBuffer(2).size()==ZYBO_DMA_BYTES);
        assert(chunks.requestReadBuffer(2).size()==ZYBO_DMA_BYTES);
        auto first=chunks.requestWriteBuffer(0),second=chunks.requestWriteBuffer(1);
        std::memset(first.data(),0x65,first.size());
        chunks.writeData(0,first.size(),0);
        std::memset(second.data(),0x76,second.size());
        chunks.writeData(1,second.size(),0); // first stays intact until WAIT
    }
    for(const char *invalid : {"", "0", "3", "1025", "32junk", "-1"}) {
        setenv("MKDS_COMMAND_KB",invalid,1);
        bool rejected=false;
        try { ZyboDma invalidBus; } catch(const std::runtime_error &) { rejected=true; }
        assert(rejected);
    }
    unsetenv("MKDS_COMMAND_KB");
    puts("PASS: cached staging, pending-buffer ownership, RX, validation, destruction and direct-DMA fallback");
}
