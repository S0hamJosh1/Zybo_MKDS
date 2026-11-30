#include "zybo_rasterix.h"
#include "gpu2d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ZyboRasterix *ctx;
static unsigned long rendered, fallback;
static char last_reason[160];
static void finish(void) {
    fprintf(stderr, "RasterIX summary: rendered=%lu fallback=%lu mode=%s\n", rendered, fallback, zybo_rix_mode());
    zybo_rix_destroy(ctx); ctx = NULL;
}
void zybo_render_3d(const Gx3dFrame *gx, const FrameSnapshot *f, uint32_t *out) {
    if (!getenv("MKDS_RASTERIX") || strcmp(getenv("MKDS_RASTERIX"), "1")) { soft3d_render(gx, f, out); return; }
    char why[160];
    if (!ctx) {
        ctx = zybo_rix_create(why, sizeof(why));
        if (!ctx) { fprintf(stderr, "RasterIX initialization failed: %s\n", why); exit(1); }
        atexit(finish); fprintf(stderr, "Renderer: %s\n", zybo_rix_mode());
    }
    int status = zybo_rix_render(ctx, f, out, why, sizeof(why));
    if (status < 0) { fprintf(stderr, "RasterIX failed: %s\n", why); exit(1); }
    if (status) { ++rendered; return; }
    ++fallback;
    if (strcmp(last_reason, why)) { fprintf(stderr, "RasterIX frame fallback: %s\n", why); snprintf(last_reason,sizeof(last_reason),"%s",why); }
    soft3d_render(gx, f, out);
}
