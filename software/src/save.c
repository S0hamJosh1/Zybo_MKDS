#define _POSIX_C_SOURCE 200809L
#include "zybo_save.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool zybo_save_atomic(const char *path, const void *data, uint32_t size) {
    if (!path || !*path) return false;
    size_t length = strlen(path);
    char *temporary = malloc(length + 12), *parent = strdup(path);
    if (!temporary || !parent) { free(temporary); free(parent); return false; }
    memcpy(temporary, path, length); memcpy(temporary + length, ".tmp.XXXXXX", 12);
    char *slash = strrchr(parent, '/');
    if (!slash) strcpy(parent, ".");
    else if (slash == parent) slash[1] = 0;
    else *slash = 0;
    int directory = open(parent, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    int fd = directory < 0 ? -1 : mkstemp(temporary);
    bool ok = fd >= 0;
    const unsigned char *bytes = data;
    uint32_t remaining = size;
    while (ok && remaining) {
        ssize_t n = write(fd, bytes, remaining);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        bytes += n; remaining -= (uint32_t)n;
    }
    if (ok && fsync(fd)) ok = false;
    if (fd >= 0 && close(fd)) ok = false;
    if (ok && rename(temporary, path)) ok = false;
    if (ok && fsync(directory)) ok = false;
    if (!ok) { perror("save transaction"); if (fd >= 0) unlink(temporary); }
    if (directory >= 0) close(directory);
    free(temporary); free(parent);
    return ok;
}
