#pragma once
#include "gpu2d.h"

typedef struct Zybo2dWorker Zybo2dWorker;
// Native-width wrapper supplied by the prepared compositor adaptation.
void zybo_gpu2d_render_engine(const FrameSnapshot *frame, bool engine_a,
                             const uint32_t *layer3d, uint32_t *out);
Zybo2dWorker *zybo_2d_worker_create(void);
void zybo_2d_worker_submit(Zybo2dWorker *worker, const FrameSnapshot *frame, uint32_t *out);
void zybo_2d_worker_wait(Zybo2dWorker *worker);
void zybo_2d_worker_destroy(Zybo2dWorker *worker);
