#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include "guest_if.h"
#include "hostapi.h"
#include "gpu2d.h"
#ifdef ZYBO_ENABLE_RASTERIX
#include "zybo_rasterix.h"
#define soft3d_render zybo_render_3d
#endif
#include <signal.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static volatile sig_atomic_t stop_requested;
static void on_signal(int signum) { (void)signum; stop_requested = 1; }
float g_host_aspect = 4.0f / 3.0f;
static uint64_t now_ns(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + ts.tv_nsec;
}
int main(int argc, char **argv) {
#ifndef ZYBO_ENABLE_RASTERIX
    if (getenv("MKDS_RASTERIX") && !strcmp(getenv("MKDS_RASTERIX"),"1")) {
        fprintf(stderr,"RasterIX was not compiled into this executable\n"); return 2;
    }
#endif
    const char *rom = NULL, *fb = "/dev/fb0", *event = NULL, *gpio = NULL, *save = "mkds.sav";
    const char *audio_device = NULL;
    unsigned frame_limit = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--rom") && i+1 < argc) rom = argv[++i];
        else if (!strcmp(argv[i], "--fb") && i+1 < argc) fb = argv[++i];
        else if (!strcmp(argv[i], "--input") && i+1 < argc) event = argv[++i];
        else if (!strcmp(argv[i], "--gpio") && i+1 < argc) gpio = argv[++i];
        else if (!strcmp(argv[i], "--save") && i+1 < argc) save = argv[++i];
        else if (!strcmp(argv[i], "--audio") && i+1 < argc) audio_device = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i+1 < argc) frame_limit = (unsigned)strtoul(argv[++i], NULL, 10);
        else { fprintf(stderr, "Unknown/missing option: %s\n", argv[i]); return 2; }
    }
    if (!rom) {
        fprintf(stderr, "Usage: %s --rom GAME.nds [--fb /dev/fb0] [--input /dev/input/eventN] [--gpio /dev/uioN] [--save PATH] [--audio ALSA_DEVICE] [--frames N]\n", argv[0]);
        return 2;
    }
    if (sizeof(void *) != 4) { fprintf(stderr, "ARM32/32-bit process required\n"); return 1; }
    ZyboDisplay display;
    if (zybo_display_open(&display, fb)) return 1;
    ZyboInput input;
    if (zybo_input_open(&input, event, gpio)) { zybo_display_close(&display); return 1; }
    if (!port_mem_init() || !guest_load() || !port_rom_open(rom)) {
        zybo_input_close(&input); zybo_display_close(&display); return 1;
    }
    port_save_set_path(save); guest_set_language(1); guest_set_vblank_rate(59826);
    ZyboAudio audio;
    signal(SIGPIPE, SIG_IGN);
    if (zybo_audio_open(&audio, audio_device)) {
        zybo_input_close(&input); zybo_display_close(&display); return 1;
    }
    void *ready = hapi_sem_new(), *done = hapi_sem_new();
    if (!ready || !done) port_fatal("Could not allocate frame synchronization");
    guest_set_lockstep(ready, done);
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal);
    guest_start_game();
    uint32_t *pixels = calloc(3 * 256 * 192, sizeof(*pixels));
    if (!pixels) port_fatal("No memory for render buffers");
    uint32_t *layer = pixels, *top = pixels + 256 * 192, *bottom = pixels + 2 * 256 * 192;
    uint64_t window_start = now_ns(), render_ns = 0, present_ns = 0;
    unsigned count = 0, window_frames = 0;
    uint64_t deadline = now_ns();
    int failed = 0;
    fprintf(stderr, "Renderer selection: %s\n", getenv("MKDS_RASTERIX") ? "requested RasterIX; see backend log" : "software reference");
    for (;;) {
        hapi_sem_wait(ready);
        const FrameSnapshot *frame = guest_frame_acquire();
        int16_t pcm[804 * 2];
        unsigned samples = zybo_audio_frame_samples(&audio);
        // Advance the sound engine even when muted, as the headless frontend does.
        guest_snd_render(pcm, (int)samples, 48000);
        if (zybo_audio_write(&audio, pcm, samples)) failed = 1;
        if (frame) {
            PortInput state = {0};
            state.buttons = zybo_input_poll(&input, now_ns());
            state.touching = input.touching; state.touch_x = input.touch_x; state.touch_y = input.touch_y;
            guest_input_set(&state);
            uint64_t begin = now_ns();
            soft3d_render(&frame->frame3d, frame, layer);
            gpu2d_render(frame, layer, top, bottom, 0);
            uint64_t composed = now_ns();
            zybo_display_present(&display, top, bottom);
            uint64_t end = now_ns();
            render_ns += composed - begin; present_ns += end - composed;
            ++count; ++window_frames;
            if (end - window_start >= 1000000000u) {
                fprintf(stderr, "frames=%u rendered_fps=%.2f render_ms=%.2f present_ms=%.2f polys=%u\n", count,
                    window_frames * 1e9 / (end - window_start), render_ns / (1e6 * window_frames),
                    present_ns / (1e6 * window_frames), frame->frame3d.polygon_count);
                window_start = end; window_frames = 0; render_ns = present_ns = 0;
            }
        }
        if (failed || stop_requested || input.quit || (frame_limit && count >= frame_limit)) break;
        deadline += 1000000000000ull / 59826u;
        uint64_t current = now_ns();
        if (current < deadline) {
            struct timespec until = {(time_t)(deadline / 1000000000u), (long)(deadline % 1000000000u)};
            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == EINTR && !stop_requested) {}
        } else { deadline = current; } // Slow hardware runs slowly; never speed up to catch up.
        hapi_sem_post(done);
    }
    // The game thread is waiting at the frame barrier, so save flushing cannot race it.
    guest_save_flush(); zybo_audio_close(&audio); free(pixels); zybo_input_close(&input); zybo_display_close(&display);
    return failed ? 1 : 0;
}
