#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/wait.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc > 1) {
        // Spawned as a fake aplay: verify the argv and stereo bytes over stdin.
        assert(argc == 13 && !strcmp(argv[3], "test-device"));
        assert(!strcmp(argv[5], "raw") && !strcmp(argv[7], "S16_LE"));
        assert(!strcmp(argv[9], "2") && !strcmp(argv[11], "48000"));
        int16_t values[4]; assert(read(STDIN_FILENO, values, sizeof(values)) == sizeof(values));
        assert(values[0] == 12 && values[1] == -34 && values[2] == 56 && values[3] == -78);
        return 0;
    }
    ZyboAudio a;
    assert(zybo_audio_open(&a, NULL) == 0);
    unsigned long total = 0;
    for (unsigned i = 0; i < 59826; ++i) {
        unsigned frames = zybo_audio_frame_samples(&a);
        assert(frames == 802 || frames == 803);
        total += frames;
    }
    assert(total == 48000000ul && a.remainder == 0);
    int16_t pcm[803 * 2] = {123, -456};
    assert(zybo_audio_write(&a, pcm, 803) == 0);
    int pipefd[2]; assert(pipe(pipefd) == 0);
    a.fd = pipefd[1];
    assert(fcntl(a.fd, F_SETFL, O_NONBLOCK) == 0);
    assert(zybo_audio_write(&a, pcm, 803) == 0);
    int16_t received[803 * 2];
    assert(read(pipefd[0], received, sizeof(received)) == sizeof(received));
    assert(memcmp(pcm, received, sizeof(pcm)) == 0);
    for (unsigned i = 0; i < 1000 && !a.dropped; ++i) assert(zybo_audio_write(&a, pcm, 803) == 0);
    assert(a.dropped > 0);
    signal(SIGPIPE, SIG_IGN);
    close(pipefd[0]);
    assert(zybo_audio_write(&a, pcm, 803) == -1);
    zybo_audio_close(&a);
    char directory[] = "/tmp/zybo-audio-test.XXXXXX", executable[4096], helper[256];
    assert(mkdtemp(directory));
    ssize_t n = readlink("/proc/self/exe", executable, sizeof(executable)-1); assert(n > 0);
    executable[n] = 0;
    snprintf(helper, sizeof(helper), "%s/aplay", directory); assert(symlink(executable, helper) == 0);
    assert(setenv("PATH", directory, 1) == 0);
    assert(zybo_audio_open(&a, "test-device") == 0);
    int16_t values[] = {12, -34, 56, -78};
    assert(zybo_audio_write(&a, values, 2) == 0);
    close(a.fd); a.fd = -1;
    int status; assert(waitpid(a.child, &status, 0) == a.child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0); a.child = 0;
    unlink(helper); assert(rmdir(directory) == 0);
    return 0;
}
