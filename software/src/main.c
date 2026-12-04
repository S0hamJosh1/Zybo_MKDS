#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include "guest_if.h"
#include "hostapi.h"
#include "gpu2d.h"
#include "zybo_gpu2d_worker.h"
#ifdef ZYBO_ENABLE_RASTERIX
#include "zybo_rasterix.h"
#define soft3d_render zybo_render_3d
#endif
#include <signal.h>
#include <pthread.h>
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
static void capture_profile_frame(const char *path, const FrameSnapshot *frame, const uint32_t *layer) {
    FILE *file = fopen(path, "wbx");
    if (!file) { perror("profile capture"); return; }
    const uint32_t size = sizeof(*frame);
    int ok = fwrite("ZYB2DS1", 8, 1, file) == 1 && fwrite(&size, sizeof(size), 1, file) == 1 &&
             fwrite(frame, sizeof(*frame), 1, file) == 1 && fwrite(layer, 256 * 192 * 4, 1, file) == 1;
    if (fclose(file)) ok = 0;
    fprintf(stderr, "Profile capture %s: %s\n", ok ? "saved" : "failed", path);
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
    port_save_set_path(save); guest_set_language(1);
    // Lockstep rendering blocks the guest at every VBlank. A wall clock keeps
    // raising overdue VBlanks when rendering takes longer than one DS frame,
    // starving lower-priority work such as the logo scene's save reader.
    // Advance guest time only when its threads wait; pace the host loop below.
    guest_set_vblank_rate(0);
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
    Zybo2dWorker *worker2d = getenv("MKDS_SERIAL_2D") ? NULL : zybo_2d_worker_create();
    fprintf(stderr, "2D compositor: %s\n", worker2d ? "parallel engines" : "serial engines");
    const int profile = getenv("MKDS_PROFILE") != NULL;
    const int serial_frames = getenv("MKDS_SERIAL_FRAMES") != NULL;
    const char *capture_path = profile ? getenv("MKDS_PROFILE_CAPTURE") : NULL;
    int profile_captured = 0;
    sigset_t stop_signals;
    sigemptyset(&stop_signals); sigaddset(&stop_signals, SIGINT); sigaddset(&stop_signals, SIGTERM);
    uint64_t window_start = now_ns(), render_ns = 0, present_ns = 0;
    uint64_t render3d_ns = 0, compose2d_ns = 0, guest_wait_ns = 0, audio_ns = 0;
    unsigned count = 0, window_frames = 0, overlap_frames = 0;
    uint64_t deadline = now_ns();
    int failed = 0;
    fprintf(stderr, "Renderer selection: %s\n", getenv("MKDS_RASTERIX") ? "requested RasterIX; see backend log" : "software reference");
    for (;;) {
        uint64_t wait_begin = profile ? now_ns() : 0;
        hapi_sem_wait(ready);
        const FrameSnapshot *frame = guest_frame_acquire();
        int guest_released = 0;
        uint64_t audio_begin = profile ? now_ns() : 0;
        int16_t pcm[804 * 2];
        unsigned samples = zybo_audio_frame_samples(&audio);
        // Advance the sound engine even when muted, as the headless frontend does.
        guest_snd_render(pcm, (int)samples, 48000);
        if (zybo_audio_write(&audio, pcm, samples)) failed = 1;
        if (profile) {
            guest_wait_ns += audio_begin - wait_begin;
            audio_ns += now_ns() - audio_begin;
        }
        if (frame) {
            PortInput state = {0};
            state.buttons = zybo_input_poll(&input, now_ns());
            state.touching = input.touching; state.touch_x = input.touch_x; state.touch_y = input.touch_y;
            guest_input_set(&state);
            // The triple-buffer reader owns this immutable snapshot until the
            // next acquire. Let the guest produce ONE following frame while
            // rendering it, then it waits at the next lockstep barrier. Display
            // capture writes live VRAM and must finish before releasing the guest.
            if (!serial_frames && !(frame->io[0x67] & 0x80) &&
                !failed && !stop_requested && !input.quit) {
                hapi_sem_post(done); guest_released = 1; ++overlap_frames;
            }
            uint64_t begin = now_ns();
            const int a_on_top = gpu2d_engine_a_on_top(frame);
            if (worker2d) zybo_2d_worker_submit(worker2d, frame, a_on_top ? bottom : top);
            // The driver aborts an interruptible WAIT when a signal arrives.
            // Defer stop delivery on this thread until the complete DMA frame.
            sigset_t previous_signals;
            if (pthread_sigmask(SIG_BLOCK, &stop_signals, &previous_signals))
                port_fatal("Could not defer stop signals during DMA");
            soft3d_render(&frame->frame3d, frame, layer);
            if (pthread_sigmask(SIG_SETMASK, &previous_signals, NULL))
                port_fatal("Could not restore stop signals after DMA");
            if (capture_path && !profile_captured && frame->driving) {
                capture_profile_frame(capture_path, frame, layer);
                profile_captured = 1;
            }
            uint64_t rendered3d = profile ? now_ns() : 0;
            if (worker2d) {
                zybo_gpu2d_render_engine(frame, true, layer, a_on_top ? top : bottom);
                zybo_2d_worker_wait(worker2d);
            } else gpu2d_render(frame, layer, top, bottom, 0);
            uint64_t composed = now_ns();
            zybo_display_present(&display, top, bottom);
            uint64_t end = now_ns();
            render_ns += composed - begin; present_ns += end - composed;
            if (profile) { render3d_ns += rendered3d - begin; compose2d_ns += composed - rendered3d; }
            ++count; ++window_frames;
            if (end - window_start >= 1000000000u) {
                fprintf(stderr, "frames=%u rendered_fps=%.2f render_ms=%.2f present_ms=%.2f polys=%u\n", count,
                    window_frames * 1e9 / (end - window_start), render_ns / (1e6 * window_frames),
                    present_ns / (1e6 * window_frames), frame->frame3d.polygon_count);
                if (profile) fprintf(stderr,
                    "profile frames=%u scene=%u driving=%u guest_wait_ms=%.3f audio_ms=%.3f render3d_ms=%.3f compose2d_ms=%.3f present_ms=%.3f overlap_frames=%u capture=%u\n",
                    window_frames, frame->scene, frame->driving,
                    guest_wait_ns / (1e6 * window_frames), audio_ns / (1e6 * window_frames),
                    render3d_ns / (1e6 * window_frames), compose2d_ns / (1e6 * window_frames),
                    present_ns / (1e6 * window_frames), overlap_frames, !!(frame->io[0x67] & 0x80));
                window_start = end; window_frames = 0; render_ns = present_ns = 0;
                render3d_ns = compose2d_ns = guest_wait_ns = audio_ns = 0;
                overlap_frames = 0;
            }
        }
        if (failed || stop_requested || input.quit || (frame_limit && count >= frame_limit)) {
            // Quiesce the prefetched frame before flushing shared save state.
            if (guest_released) hapi_sem_wait(ready);
            break;
        }
        deadline += 1000000000000ull / 59826u;
        uint64_t current = now_ns();
        if (current < deadline) {
            struct timespec until = {(time_t)(deadline / 1000000000u), (long)(deadline % 1000000000u)};
            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL) == EINTR && !stop_requested) {}
        } else { deadline = current; } // Slow hardware runs slowly; never speed up to catch up.
        if (!guest_released) hapi_sem_post(done);
    }
    // The game thread is waiting at the frame barrier, so save flushing cannot race it.
    zybo_2d_worker_destroy(worker2d);
    guest_save_flush(); zybo_audio_close(&audio); free(pixels); zybo_input_close(&input); zybo_display_close(&display);
    return failed ? 1 : 0;
}
