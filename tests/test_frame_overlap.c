// Exercise the actual upstream triple buffer with one guest frame in flight.
#define _GNU_SOURCE
#include "port.h"
#include "frame.h"
#include "hostapi.h"
#include <assert.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

uint64_t g_frame_count;
static uint8_t banks[VRAM_TOTAL_SIZE];
static Gx3dFrame geometry;
static atomic_uint published;
static sem_t ready, done;
static pthread_mutex_t input_mutex=PTHREAD_MUTEX_INITIALIZER;
uint8_t *hapi_vram_banks(void) { return banks; }
const Gx3dFrame *gx3d_displayed(void) { return &geometry; }
void gx3d_vblank(void) {}
void port_tp_vblank(void) {}
void port_save_flush(void) {}
int GetCurrentSceneNumber(void) { return 2; }
int port_race_driving(void) { return 1; }
bool port_wm7_active(void) { return false; }
uint64_t hapi_now_ns(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts);
    return (uint64_t)ts.tv_sec*1000000000ull+ts.tv_nsec;
}
void *hapi_mutex_new(void) { return &input_mutex; }
void hapi_mutex_lock(void *m) { assert(!pthread_mutex_lock(m)); }
void hapi_mutex_unlock(void *m) { assert(!pthread_mutex_unlock(m)); }
void hapi_sem_post(void *s) {
    if(s==&ready) atomic_fetch_add_explicit(&published,1,memory_order_release);
    assert(!sem_post(s));
}
void hapi_sem_wait(void *s) { assert(!sem_wait(s)); }
static void map_region(uintptr_t address,size_t size) {
    void *p=mmap((void*)address,size,PROT_READ|PROT_WRITE,
                 MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(p==(void*)address);
}
enum { FRAMES=128 };
static void *producer(void *unused) {
    (void)unused;
    for(unsigned n=1;n<=FRAMES;++n) {
        memset(banks,(uint8_t)n,sizeof(banks));
        IO8(0x60)=(uint8_t)n;
        port_frame_vblank();
        ++g_frame_count;
    }
    return NULL;
}
int main(void) {
    alarm(15);
    map_region(DS_MAIN_BASE,DS_MAIN_SIZE);
    map_region(DS_IO_BASE,DS_IO_SIZE);
    map_region(DS_PLTT_BASE,0x1000);
    map_region(DS_OAM_BASE,0x1000);
    assert(!sem_init(&ready,0,0) && !sem_init(&done,0,0));
    g_lockstep_ready=&ready; g_lockstep_done=&done;
    pthread_t guest; assert(!pthread_create(&guest,NULL,producer,NULL));
    for(unsigned n=1;n<=FRAMES;++n) {
        hapi_sem_wait(&ready);
        const FrameSnapshot *f=port_frame_acquire();
        assert(f && f->number==n && f->io[0x60]==(uint8_t)n);
        hapi_sem_post(&done);
        // Force the following capture to finish before checking the reader's
        // old snapshot. The producer must stop at its next semaphore barrier.
        if(n<FRAMES) while(atomic_load_explicit(&published,memory_order_acquire)<n+1) sched_yield();
        assert(f->number==n && f->io[0x60]==(uint8_t)n);
        for(unsigned i=0;i<sizeof(f->vram);++i) assert(f->vram[i]==(uint8_t)n);
        if(n<FRAMES) assert(atomic_load(&published)==n+1);
    }
    assert(!pthread_join(guest,NULL));
    puts("PASS: immutable snapshots and bounded one-frame overlap across 128 actual triple-buffer exchanges");
    return 0;
}
