#include "zybo_gpu2d_worker.h"
#include <pthread.h>
#include <stdlib.h>

struct Zybo2dWorker {
    pthread_t thread;
    pthread_mutex_t mutex;
    pthread_cond_t ready, finished;
    const FrameSnapshot *frame;
    uint32_t *out;
    int pending, stop;
};
static void *run(void *arg) {
    Zybo2dWorker *w = arg;
    pthread_mutex_lock(&w->mutex);
    for (;;) {
        while (!w->pending && !w->stop) pthread_cond_wait(&w->ready, &w->mutex);
        if (w->stop) break;
        const FrameSnapshot *frame = w->frame;
        uint32_t *out = w->out;
        pthread_mutex_unlock(&w->mutex);
        // Engine B reads only the immutable snapshot and has no display-capture
        // writes. Engine A and capture remain on the main rendering thread.
        zybo_gpu2d_render_engine(frame, false, NULL, out);
        pthread_mutex_lock(&w->mutex);
        w->pending = 0;
        pthread_cond_broadcast(&w->finished);
    }
    pthread_mutex_unlock(&w->mutex);
    return NULL;
}
Zybo2dWorker *zybo_2d_worker_create(void) {
    Zybo2dWorker *w = calloc(1, sizeof(*w));
    if (!w) return NULL;
    if (pthread_mutex_init(&w->mutex, NULL)) goto fail;
    if (pthread_cond_init(&w->ready, NULL)) goto mutex;
    if (pthread_cond_init(&w->finished, NULL)) goto ready;
    if (pthread_create(&w->thread, NULL, run, w)) goto finished;
    return w;
finished: pthread_cond_destroy(&w->finished);
ready: pthread_cond_destroy(&w->ready);
mutex: pthread_mutex_destroy(&w->mutex);
fail: free(w); return NULL;
}
void zybo_2d_worker_submit(Zybo2dWorker *w, const FrameSnapshot *frame, uint32_t *out) {
    pthread_mutex_lock(&w->mutex);
    while (w->pending) pthread_cond_wait(&w->finished, &w->mutex);
    w->frame = frame; w->out = out; w->pending = 1;
    pthread_cond_signal(&w->ready);
    pthread_mutex_unlock(&w->mutex);
}
void zybo_2d_worker_wait(Zybo2dWorker *w) {
    pthread_mutex_lock(&w->mutex);
    while (w->pending) pthread_cond_wait(&w->finished, &w->mutex);
    pthread_mutex_unlock(&w->mutex);
}
void zybo_2d_worker_destroy(Zybo2dWorker *w) {
    if (!w) return;
    zybo_2d_worker_wait(w);
    pthread_mutex_lock(&w->mutex);
    w->stop = 1; pthread_cond_signal(&w->ready);
    pthread_mutex_unlock(&w->mutex);
    pthread_join(w->thread, NULL);
    pthread_cond_destroy(&w->finished); pthread_cond_destroy(&w->ready);
    pthread_mutex_destroy(&w->mutex); free(w);
}
