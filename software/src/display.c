#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int zybo_display_open(ZyboDisplay *d, const char *path) {
    memset(d, 0, sizeof(*d)); d->fd = -1;
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) { perror(path); return -1; }
    struct fb_fix_screeninfo fix;
    struct fb_var_screeninfo var;
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) || ioctl(fd, FBIOGET_VSCREENINFO, &var)) {
        perror("framebuffer information"); close(fd); return -1;
    }
    if (var.bits_per_pixel != 16 || var.red.offset != 11 || var.red.length != 5 ||
        var.green.offset != 5 || var.green.length != 6 || var.blue.offset != 0 || var.blue.length != 5 ||
        var.red.msb_right || var.green.msb_right || var.blue.msb_right ||
        fix.type != FB_TYPE_PACKED_PIXELS || fix.visual != FB_VISUAL_TRUECOLOR ||
        var.xres < 256 || var.yres < 384 || fix.line_length % 2 ||
        ((uint64_t)var.xoffset + var.xres) * 2 > fix.line_length ||
        ((uint64_t)var.yoffset + var.yres) * fix.line_length > fix.smem_len) {
        fprintf(stderr, "Framebuffer must be packed RGB565 and at least 256x384 with a valid stride.\n");
        close(fd); return -1;
    }
    void *memory = mmap(NULL, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) { perror("framebuffer mmap"); close(fd); return -1; }
    d->fd = fd; d->memory = memory; d->memory_size = fix.smem_len;
    d->width = var.xres; d->height = var.yres; d->stride = fix.line_length;
    d->xoffset = var.xoffset; d->yoffset = var.yoffset; d->bytes_per_pixel = 2;
    fprintf(stderr, "Display: %ux%u RGB565, stride %u; baseline single scanout buffer\n", d->width, d->height, d->stride);
    return 0;
}
void zybo_display_close(ZyboDisplay *d) {
    if (d->memory) munmap(d->memory, d->memory_size);
    if (d->fd >= 0) close(d->fd);
    memset(d, 0, sizeof(*d)); d->fd = -1;
}
void zybo_display_present(ZyboDisplay *d, const uint32_t *top, const uint32_t *bottom) {
    uint16_t *dst = (uint16_t *)(d->memory + (size_t)d->yoffset * d->stride + d->xoffset * 2);
    zybo_compose_rgb565(dst, d->width, d->height, d->stride / 2, top, bottom);
}
