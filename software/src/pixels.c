#include "zybo_platform.h"
#include <string.h>

uint16_t zybo_rgb565(uint32_t rgba) {
    return (uint16_t)(((rgba & 0xf8u) << 8) | ((rgba >> 5) & 0x7e0u) | ((rgba >> 19) & 0x1fu));
}

void zybo_compose_rgb565(uint16_t *dst, unsigned w, unsigned h, unsigned stride,
                        const uint32_t *top, const uint32_t *bottom) {
    if (!dst || !top || !bottom || stride < w || w < 256 || h < 384) return;
    unsigned scale = w / 256 < h / 384 ? w / 256 : h / 384;
    unsigned left = (w - 256 * scale) / 2, upper = (h - 384 * scale) / 2;
    for (unsigned y = 0; y < h; ++y) memset(dst + (size_t)y * stride, 0, w * sizeof(*dst));
    for (unsigned y = 0; y < 384 * scale; ++y) {
        unsigned sy = y / scale;
        const uint32_t *src = sy < 192 ? top + sy * 256 : bottom + (sy - 192) * 256;
        uint16_t *row = dst + (size_t)(upper + y) * stride + left;
        for (unsigned x = 0; x < 256 * scale; ++x) row[x] = zybo_rgb565(src[x / scale]);
    }
}
