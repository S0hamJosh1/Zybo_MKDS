#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

/* Diagnostic only: shell passes open DMA channels as fd 8 (TX) and 9 (RX).
 * Duplicate them on each renderer open; keep the kernel file descriptions alive. */
int open(const char *path, int flags, ...)
{
    int inherited = -1;
    if (!strcmp(path, "/dev/zybo_rix_tx")) inherited = 8;
    if (!strcmp(path, "/dev/zybo_rix_rx")) inherited = 9;
    if (inherited >= 0) {
        int fd = fcntl(inherited, F_DUPFD_CLOEXEC, 10);
        if (fd >= 0) fprintf(stderr, "Reusing open DMA channel %s\n", path);
        return fd;
    }
    mode_t mode = 0;
    if ((flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    return syscall(SYS_openat, AT_FDCWD, path, flags, mode);
}
