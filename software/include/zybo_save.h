#ifndef ZYBO_SAVE_H
#define ZYBO_SAVE_H
#include <stdbool.h>
#include <stdint.h>
bool zybo_save_atomic(const char *path, const void *data, uint32_t size);
#endif
