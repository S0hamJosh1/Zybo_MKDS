#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;

// aplay owns ALSA negotiation/recovery. No shell or board-specific ALSA ABI is
// linked into the game. A nonblocking pipe bounds audio latency if playback stalls.
int zybo_audio_open(ZyboAudio *a, const char *device) {
    memset(a, 0, sizeof(*a)); a->fd = -1;
    if (!device) return 0;
    int pipefd[2];
    if (pipe(pipefd)) { perror("audio pipe"); return -1; }
    if (fcntl(pipefd[1], F_SETFD, FD_CLOEXEC) < 0 ||
        fcntl(pipefd[1], F_SETFL, O_NONBLOCK) < 0) {
        perror("audio pipe flags"); close(pipefd[0]); close(pipefd[1]); return -1;
    }
    posix_spawn_file_actions_t actions;
    int error = posix_spawn_file_actions_init(&actions);
    if (error) { close(pipefd[0]); close(pipefd[1]); return -1; }
    error = posix_spawn_file_actions_adddup2(&actions, pipefd[0], STDIN_FILENO);
    if (!error && pipefd[0] != STDIN_FILENO) error = posix_spawn_file_actions_addclose(&actions, pipefd[0]);
    if (!error) error = posix_spawn_file_actions_addclose(&actions, pipefd[1]);
    char *args[] = {"aplay", "-q", "-D", (char *)device, "-t", "raw", "-f", "S16_LE",
                    "-c", "2", "-r", "48000", "--buffer-time=50000", NULL};
    pid_t child = 0;
    if (!error) error = posix_spawnp(&child, "aplay", &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    close(pipefd[0]);
    if (error) { fprintf(stderr, "aplay: %s\n", strerror(error)); close(pipefd[1]); return -1; }
    a->fd = pipefd[1]; a->child = (int)child;
    fprintf(stderr, "Audio: aplay device %s, stereo S16_LE 48000 Hz\n", device);
    return 0;
}

unsigned zybo_audio_frame_samples(ZyboAudio *a) {
    // The guest's virtual clock and the host frame pacer both use 59.826 Hz.
    a->remainder += 48000000u;
    unsigned samples = a->remainder / 59826u;
    a->remainder %= 59826u;
    return samples;
}

int zybo_audio_write(ZyboAudio *a, const int16_t *pcm, unsigned frames) {
    if (a->fd < 0) return 0;
    // <= PIPE_BUF makes writes atomic: discard a whole frame on backpressure,
    // never half a stereo sample. Callers ignore SIGPIPE and flush saves on error.
    if (frames > 1024) { errno = EINVAL; return -1; }
    size_t size = frames * 2 * sizeof(*pcm);
    ssize_t n;
    do { n = write(a->fd, pcm, size); } while (n < 0 && errno == EINTR);
    if (n == (ssize_t)size) return 0;
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { ++a->dropped; return 0; }
    perror("audio playback stopped"); return -1;
}

void zybo_audio_close(ZyboAudio *a) {
    if (a->fd >= 0) close(a->fd);
    if (a->child > 0) {
        int status;
        // Closing the pipe normally drains playback. Bound shutdown when the
        // device has disappeared so a service stop can still preserve the save.
        for (int i = 0; i < 100; ++i) {
            pid_t result = waitpid((pid_t)a->child, &status, WNOHANG);
            if (result == (pid_t)a->child || (result < 0 && errno == ECHILD)) { a->child = 0; break; }
            struct timespec delay = {0, 10000000}; nanosleep(&delay, NULL);
        }
        if (a->child > 0) { kill((pid_t)a->child, SIGKILL); while (waitpid((pid_t)a->child, &status, 0) < 0 && errno == EINTR) {} }
        fprintf(stderr, "Audio: dropped_frames=%u (playback backpressure)\n", a->dropped);
    }
    a->fd = -1; a->child = 0;
}
