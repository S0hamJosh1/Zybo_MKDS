#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

/* Same twelve bits as DS KEYINPUT/EXTKEYIN, positive logic. */
static uint16_t key_mask(unsigned code) {
    switch (code) {
    case KEY_Z: case BTN_SOUTH: return 1;
    case KEY_X: case BTN_EAST: return 2;
    case KEY_RIGHTSHIFT: case BTN_SELECT: return 4;
    case KEY_ENTER: case BTN_START: return 8;
    case KEY_RIGHT: case BTN_DPAD_RIGHT: return 16;
    case KEY_LEFT: case BTN_DPAD_LEFT: return 32;
    case KEY_UP: case BTN_DPAD_UP: return 64;
    case KEY_DOWN: case BTN_DPAD_DOWN: return 128;
    case KEY_S: case BTN_TR: return 256;
    case KEY_A: case BTN_TL: return 512;
    case KEY_C: case BTN_NORTH: return 1024;
    case KEY_V: case BTN_WEST: return 2048;
    default: return 0;
    }
}
static void recover_keys(ZyboInput *in) {
    // Linux event-codes: after SYN_DROPPED ignore through SYN_REPORT, then query
    // current state instead of treating stale queued events as fresh presses.
    unsigned char down[(KEY_MAX + 8) / 8] = {0};
    in->keys = 0; in->touching = false;
    if (ioctl(in->event_fd, EVIOCGKEY(sizeof(down)), down) >= 0) {
        for (unsigned code = 0; code <= KEY_MAX; ++code)
            if (down[code / 8] & (1u << (code % 8))) in->keys |= key_mask(code);
        in->touching = (down[KEY_SPACE / 8] & (1u << (KEY_SPACE % 8))) != 0;
    }
    struct input_absinfo hat;
    if (ioctl(in->event_fd, EVIOCGABS(ABS_HAT0X), &hat) >= 0)
        in->keys |= hat.value < 0 ? 32u : hat.value > 0 ? 16u : 0u;
    if (ioctl(in->event_fd, EVIOCGABS(ABS_HAT0Y), &hat) >= 0)
        in->keys |= hat.value < 0 ? 64u : hat.value > 0 ? 128u : 0u;
}
uint16_t zybo_gpio_buttons(uint32_t raw) {
    static const uint16_t map[12] = {64,128,32,16,1,2,512,256,8,4,1024,2048};
    uint32_t pressed = (raw ^ 0xffu) & 0xfffu;
    uint16_t out = 0;
    for (unsigned bit = 0; bit < 12; ++bit) if (pressed & (1u << bit)) out |= map[bit];
    return out;
}
int zybo_input_open(ZyboInput *in, const char *event, const char *gpio) {
    memset(in, 0, sizeof(*in)); in->event_fd = in->gpio_fd = -1;
    in->touch_x = 128; in->touch_y = 96;
    if (event) {
        in->event_fd = open(event, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (in->event_fd < 0) { perror(event); return -1; }
    }
    if (gpio) {
        in->gpio_fd = open(gpio, O_RDWR | O_CLOEXEC);
        if (in->gpio_fd < 0) { perror(gpio); zybo_input_close(in); return -1; }
        void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, in->gpio_fd, 0);
        if (p == MAP_FAILED) { perror("GPIO mmap"); zybo_input_close(in); return -1; }
        in->gpio = p;
    }
    return 0;
}
void zybo_input_close(ZyboInput *in) {
    if (in->gpio) munmap((void *)in->gpio, 4096);
    if (in->event_fd >= 0) close(in->event_fd);
    if (in->gpio_fd >= 0) close(in->gpio_fd);
    in->gpio = NULL; in->event_fd = in->gpio_fd = -1;
}
uint16_t zybo_input_poll(ZyboInput *in, uint64_t now) {
    if (in->event_fd >= 0) {
        struct input_event ev;
        ssize_t n;
        while ((n = read(in->event_fd, &ev, sizeof(ev))) == sizeof(ev)) {
            if (in->sync_lost) {
                if (ev.type == EV_SYN && ev.code == SYN_REPORT) { recover_keys(in); in->sync_lost = false; }
                continue;
            }
            if (ev.type == EV_KEY) {
                uint16_t mask = key_mask(ev.code);
                if (ev.value) in->keys |= mask; else in->keys &= (uint16_t)~mask;
                if (ev.code == KEY_ESC && ev.value) in->quit = true;
                if (ev.code == KEY_SPACE) in->touching = ev.value != 0;
                /* WASD shoulder keys are above; IJKL move the virtual stylus. */
                if (ev.value) {
                    if (ev.code == KEY_J && in->touch_x >= 8) in->touch_x -= 8;
                    if (ev.code == KEY_L && in->touch_x < 248) in->touch_x += 8;
                    if (ev.code == KEY_I && in->touch_y >= 8) in->touch_y -= 8;
                    if (ev.code == KEY_K && in->touch_y < 184) in->touch_y += 8;
                }
            } else if (ev.type == EV_ABS && ev.code == ABS_HAT0X) {
                in->keys = (uint16_t)((in->keys & ~48u) | (ev.value < 0 ? 32u : ev.value > 0 ? 16u : 0u));
            } else if (ev.type == EV_ABS && ev.code == ABS_HAT0Y) {
                in->keys = (uint16_t)((in->keys & ~192u) | (ev.value < 0 ? 64u : ev.value > 0 ? 128u : 0u));
            } else if (ev.type == EV_SYN && ev.code == SYN_DROPPED) {
                in->keys = 0; in->touching = false; in->sync_lost = true;
            }
        }
        if (n >= 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            close(in->event_fd); in->event_fd = -1; in->keys = 0; in->touching = false;
        }
    }
    if (in->gpio) {
        uint16_t candidate = zybo_gpio_buttons(in->gpio[0]);
        if (candidate != in->gpio_candidate) { in->gpio_candidate = candidate; in->gpio_change_ns = now; }
        if (now - in->gpio_change_ns >= 5000000u) in->gpio_buttons = candidate;
    }
    return in->keys | in->gpio_buttons;
}
