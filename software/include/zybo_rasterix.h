#pragma once
#include "frame.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ZyboRasterix ZyboRasterix;
/* One context, one render thread. mode is fixed by ZYBO_RASTERIX_MODEL. */
ZyboRasterix *zybo_rix_create(char *error, unsigned capacity);
void zybo_rix_destroy(ZyboRasterix *ctx);
const char *zybo_rix_mode(void);
/* 1: rendered; 0: unsupported frame, output untouched; -1: fatal device error.
 * Output: top-down 256x192, 0xAABBGGRR with alpha in 0..31. */
int zybo_rix_render(ZyboRasterix *ctx, const FrameSnapshot *frame,
                    uint32_t *out, char *reason, unsigned capacity);
/* Game frontend: explicit per-frame software fallback and summary counters. */
void zybo_render_3d(const Gx3dFrame *gx, const FrameSnapshot *frame, uint32_t *out);
#ifdef __cplusplus
}
#endif
