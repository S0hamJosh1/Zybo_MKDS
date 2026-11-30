#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "Usage: %s framebuffer /dev/fb0 | input /dev/input/eventN [GPIO_UIO]\n", argv[0]); return 2; }
    if (!strcmp(argv[1], "framebuffer")) {
        ZyboDisplay display;
        if (zybo_display_open(&display, argc > 2 ? argv[2] : "/dev/fb0")) return 1;
        uint32_t *screens = calloc(2 * 256 * 192, sizeof(*screens));
        if (!screens) { zybo_display_close(&display); return 1; }
        for (unsigned y = 0; y < 384; ++y) for (unsigned x = 0; x < 256; ++x)
            screens[y * 256 + x] = 0xff000000u | x | ((y % 192) * 255 / 191 << 8) | (y >= 192 ? 0xff0000u : 0u);
        zybo_display_present(&display, screens, screens + 256 * 192);
        puts("Top: red/green gradient. Bottom: same gradient with blue. Black borders.");
        free(screens); zybo_display_close(&display); return 0;
    }
    if (!strcmp(argv[1], "input")) {
        ZyboInput input;
        if (zybo_input_open(&input, argc > 2 && strcmp(argv[2], "-") ? argv[2] : NULL, argc > 3 ? argv[3] : NULL)) return 1;
        uint16_t previous = 0xffff;
        while (!input.quit) {
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            uint16_t value = zybo_input_poll(&input, (uint64_t)ts.tv_sec * 1000000000u + ts.tv_nsec);
            if (value != previous) { printf("DS input: 0x%03x\n", value); fflush(stdout); previous = value; }
            ts.tv_sec = 0; ts.tv_nsec = 1000000; nanosleep(&ts, NULL);
        }
        zybo_input_close(&input); return 0;
    }
    fprintf(stderr, "Unknown diagnostic: %s\n", argv[1]); return 2;
}
