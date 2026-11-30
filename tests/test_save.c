#define _POSIX_C_SOURCE 200809L
#include "zybo_save.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    char directory[] = "/tmp/zybo-save-test.XXXXXX";
    assert(mkdtemp(directory));
    char path[256], link[256];
    snprintf(path, sizeof(path), "%s/test.sav", directory);
    snprintf(link, sizeof(link), "%s/test.sav.tmp", directory);
    assert(zybo_save_atomic(path, "original", 8));
    assert(symlink(path, link) == 0); // A stale upstream .tmp must never damage the save.
    assert(zybo_save_atomic(path, "replacement", 11));
    FILE *f = fopen(path, "rb"); assert(f);
    char buf[16] = {0}; assert(fread(buf, 1, sizeof(buf), f) == 11); fclose(f);
    assert(!strcmp(buf, "replacement"));
    assert(!zybo_save_atomic(directory, "bad", 3)); // Failed rename leaves existing directory intact.
    f = fopen(path, "rb"); assert(f); fclose(f);
    assert(!zybo_save_atomic("", "bad", 3));
    unlink(link); unlink(path); assert(rmdir(directory) == 0);
    return 0;
}
