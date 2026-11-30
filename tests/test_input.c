#define _POSIX_C_SOURCE 200809L
#include "zybo_platform.h"
#include <assert.h>
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>

static void event(int fd, unsigned type, unsigned code, int value) {
    struct input_event ev = {0}; ev.type = type; ev.code = code; ev.value = value;
    assert(write(fd, &ev, sizeof(ev)) == sizeof(ev));
}
int main(void) {
    ZyboInput in; assert(!zybo_input_open(&in, NULL, NULL));
    int pipefd[2]; assert(!pipe(pipefd));
    in.event_fd = pipefd[0]; assert(!fcntl(in.event_fd, F_SETFL, O_NONBLOCK));
    event(pipefd[1], EV_KEY, KEY_Z, 1); event(pipefd[1], EV_KEY, KEY_RIGHT, 1);
    assert(zybo_input_poll(&in, 0) == 17);
    event(pipefd[1], EV_KEY, KEY_Z, 0); event(pipefd[1], EV_KEY, KEY_RIGHT, 0);
    event(pipefd[1], EV_ABS, ABS_HAT0Y, -1); assert(zybo_input_poll(&in, 0) == 64);
    event(pipefd[1], EV_KEY, KEY_SPACE, 1); event(pipefd[1], EV_KEY, KEY_L, 1);
    zybo_input_poll(&in, 0); assert(in.touching && in.touch_x == 136);
    event(pipefd[1], EV_SYN, SYN_DROPPED, 0); event(pipefd[1], EV_KEY, KEY_Z, 1);
    assert(zybo_input_poll(&in, 0) == 0 && !in.touching && in.sync_lost);
    event(pipefd[1], EV_SYN, SYN_REPORT, 0); assert(zybo_input_poll(&in, 0) == 0 && !in.sync_lost);
    // Real-device recovery ioctl is hardware-tested later; a pipe has no saved key state.
    event(pipefd[1], EV_KEY, KEY_X, 1); assert(zybo_input_poll(&in, 0) == 2);
    close(pipefd[1]); assert(zybo_input_poll(&in, 0) == 0 && in.event_fd == -1);
    zybo_input_close(&in);
    return 0;
}
