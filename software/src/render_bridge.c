#include "zybo_rasterix.h"
#include "gpu2d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ZyboRasterix *ctx;
static unsigned long rendered, fallback;
static unsigned long geometry, clears;
static unsigned long driving;
static unsigned long toon_frames, fog_frames;
static char last_reason[160];
static void trace_frame(const FrameSnapshot *f) {
    if (!getenv("MKDS_RIX_TRACE")) return;
    const Gx3dFrame *g=&f->frame3d;
    unsigned modes[4]={0}, formats[8]={0}, fractional=0, equal=0, fog=0;
    for (unsigned i=0;i<g->polygon_count;i++) {
        const GxPolygon *p=&g->polygons[i]; if(p->hidden) continue;
        ++modes[(p->attr>>4)&3]; ++formats[(p->teximage>>26)&7];
        fractional += ((p->attr>>16)&31)!=31;
        equal += !!(p->attr&(1u<<14)); fog += !!(p->attr&(1u<<15));
    }
    fprintf(stderr,"RIX frame=%llu scene=%u driving=%u disp=%04x swap=%x modes=%u,%u,%u,%u formats=%u,%u,%u,%u,%u,%u,%u,%u fractional=%u equal=%u fog=%u\n",
        (unsigned long long)f->number,f->scene,f->driving,g->disp3dcnt,g->swap_param,
        modes[0],modes[1],modes[2],modes[3],formats[0],formats[1],formats[2],formats[3],
        formats[4],formats[5],formats[6],formats[7],fractional,equal,fog);
}
static void finish(void) {
    fprintf(stderr, "RasterIX summary: rendered=%lu geometry=%lu clears=%lu driving=%lu fallback=%lu mode=%s\n", rendered, geometry, clears, driving, fallback, zybo_rix_mode());
    fprintf(stderr, "RasterIX effects: toon_frames=%lu fog_frames=%lu\n",toon_frames,fog_frames);
    zybo_rix_destroy(ctx); ctx = NULL;
}
void zybo_render_3d(const Gx3dFrame *gx, const FrameSnapshot *f, uint32_t *out) {
    if (!getenv("MKDS_RASTERIX") || strcmp(getenv("MKDS_RASTERIX"), "1")) { soft3d_render(gx, f, out); return; }
    char why[160];
    trace_frame(f);
    const char *capture=getenv("MKDS_RIX_CAPTURE");
    if(capture) {
        FILE *file=fopen(capture,"wb");
        uint32_t size=sizeof(*f);
        if(!file) { perror("RasterIX snapshot capture"); exit(1); }
        int ok=fwrite(&size,sizeof(size),1,file)==1 && fwrite(f,sizeof(*f),1,file)==1;
        if(fclose(file)) ok=0;
        if(!ok) { fprintf(stderr,"RasterIX snapshot write failed\n"); exit(1); }
    }
    if (!ctx) {
        ctx = zybo_rix_create(why, sizeof(why));
        if (!ctx) { fprintf(stderr, "RasterIX initialization failed: %s\n", why); exit(1); }
        atexit(finish); fprintf(stderr, "Renderer: %s\n", zybo_rix_mode());
    }
    int status = zybo_rix_render(ctx, f, out, why, sizeof(why));
    if (status < 0) { fprintf(stderr, "RasterIX failed: %s\n", why); exit(1); }
    if (status) {
        ++rendered;
        driving += !!f->driving;
        unsigned visible=0;
        unsigned toon=0,fog=0;
        for(unsigned i=0;i<gx->polygon_count;i++) {
            const GxPolygon *p=&gx->polygons[i];
            if(p->hidden) continue;
            ++visible;
            toon |= ((p->attr>>4)&3)==2;
            fog |= !!((gx->disp3dcnt&128) && (p->attr&(1u<<15)));
        }
        toon_frames += toon; fog_frames += fog;
        if (visible) ++geometry; else ++clears;
        return;
    }
    ++fallback;
    const char *strict=getenv("MKDS_RIX_STRICT");
    if (strict && (!strcmp(strict,"1") || (!strcmp(strict,"driving") && f->driving))) {
        fprintf(stderr,"RasterIX strict failure at frame %llu: %s\n",(unsigned long long)f->number,why);
        exit(1);
    }
    if (strcmp(last_reason, why)) { fprintf(stderr, "RasterIX frame fallback: %s\n", why); snprintf(last_reason,sizeof(last_reason),"%s",why); }
    soft3d_render(gx, f, out);
}
