#include "zybo_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
int main(void) {
    assert(zybo_rgb565(0xff0000ff) == 0xf800);
    assert(zybo_rgb565(0xff00ff00) == 0x07e0);
    assert(zybo_rgb565(0xffff0000) == 0x001f);
    assert(zybo_gpio_buttons(0xff) == 0);
    assert(zybo_gpio_buttons(0xfe) == 64);
    assert(zybo_gpio_buttons(0x1ff) == 8);
    uint32_t *top = malloc(256 * 192 * sizeof(*top)), *bottom = malloc(256 * 192 * sizeof(*bottom));
    const unsigned stride = 648, height = 480;
    uint16_t *out = malloc((stride * height + 2) * sizeof(*out));
    assert(top && bottom && out);
    for (unsigned i = 0; i < 256*192; ++i) {top[i] = 0xff0000ff; bottom[i] = 0xffff0000;}
    for (unsigned i = 0; i < stride*height+2; ++i) out[i] = 0x1234;
    zybo_compose_rgb565(out+1, 640, height, stride, top, bottom);
    assert(out[0] == 0x1234 && out[stride*height+1] == 0x1234);
    assert(out[1+48*stride+192] == 0xf800);
    assert(out[1+240*stride+192] == 0x001f);
    assert(out[1+48*stride+191] == 0);
    assert(out[1+47*stride+192] == 0);
    assert(out[1+48*stride+640] == 0x1234); // row padding untouched
    free(out); free(top); free(bottom);
    puts("pixel conversion, screen layout, stride bounds and GPIO mapping: PASS");
    return 0;
}
