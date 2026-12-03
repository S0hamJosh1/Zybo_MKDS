/* ARM32 Linux: keep ioctl's three register arguments for transparent forwarding.
 * WAIT takes no third argument. The driver ignores it for that request. */
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <time.h>
#include "zybo_rix_dma.h"

int trace_ioctl(int fd, unsigned long request, unsigned long arg) __asm__("ioctl");
int trace_ioctl(int fd, unsigned long request, unsigned long arg)
{
    if (request != ZYBO_DMA_WAIT && request != ZYBO_DMA_START)
        return syscall(SYS_ioctl, fd, request, arg);
    struct timespec start = {0}, end = {0};
    clock_gettime(CLOCK_MONOTONIC, &start);
    int rc = syscall(SYS_ioctl, fd, request, request == ZYBO_DMA_WAIT ? 0UL : arg);
    if (rc < 0) {
        int saved = errno;
        char proc[64], device[128] = "?";
        clock_gettime(CLOCK_MONOTONIC, &end);
        snprintf(proc, sizeof(proc), "/proc/self/fd/%d", fd);
        ssize_t len = readlink(proc, device, sizeof(device)-1);
        if (len >= 0) device[len] = 0;
        long ms = (end.tv_sec-start.tv_sec)*1000+(end.tv_nsec-start.tv_nsec)/1000000;
        fprintf(stderr,"DMA %s %s: errno=%d elapsed_ms=%ld\n",device,
                request == ZYBO_DMA_WAIT ? "WAIT" : "START",saved,ms);
        errno = saved;
    }
    return rc;
}

__attribute__((constructor)) static void trace_ready(void)
{
    fputs("DMA error tracing active\n", stderr);
}
