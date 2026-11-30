#ifndef ZYBO_PLATFORM_H
#define ZYBO_PLATFORM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int fd;
    uint8_t *memory;
    size_t memory_size;
    unsigned width, height, stride, bytes_per_pixel, xoffset, yoffset;
    unsigned red_offset, red_length, green_offset, green_length, blue_offset, blue_length;
} ZyboDisplay;
typedef struct {
    int event_fd, gpio_fd;
    volatile uint32_t *gpio;
    uint16_t keys, gpio_buttons, gpio_candidate;
    uint64_t gpio_change_ns;
    bool quit, touching, sync_lost;
    unsigned touch_x, touch_y;
} ZyboInput;

typedef struct {
    int fd, child;
    unsigned remainder, dropped;
} ZyboAudio;
int zybo_audio_open(ZyboAudio *a, const char *device);
unsigned zybo_audio_frame_samples(ZyboAudio *a);
int zybo_audio_write(ZyboAudio *a, const int16_t *pcm, unsigned frames);
void zybo_audio_close(ZyboAudio *a);

uint16_t zybo_rgb565(uint32_t rgba);
void zybo_compose_rgb565(uint16_t *dst, unsigned width, unsigned height, unsigned stride_pixels,
                        const uint32_t *top, const uint32_t *bottom);
int zybo_display_open(ZyboDisplay *d, const char *path);
void zybo_display_close(ZyboDisplay *d);
void zybo_display_present(ZyboDisplay *d, const uint32_t *top, const uint32_t *bottom);
int zybo_input_open(ZyboInput *in, const char *event_path, const char *gpio_path);
void zybo_input_close(ZyboInput *in);
uint16_t zybo_input_poll(ZyboInput *in, uint64_t now_ns);
uint16_t zybo_gpio_buttons(uint32_t raw);
#endif
