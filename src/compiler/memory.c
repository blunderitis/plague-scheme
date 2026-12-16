#include "memory.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void out_of_memory(void) {
    fputs("Out of memory\n", stderr);
    exit(1);
}

void *compiler_zalloc(size_t size) {
    void *ptr = calloc(1, size ? size : 1);
    if (!ptr) out_of_memory();
    return ptr;
}

void *compiler_reserve(void *array, size_t *capacity, size_t used, size_t extra, size_t width) {
    size_t max = SIZE_MAX / width;
    if (used > max || extra > max - used) out_of_memory();
    size_t needed = used + extra;
    if (needed <= *capacity) return array;
    size_t next = *capacity ? *capacity : 16;
    while (next < needed && next <= max / 2) next *= 2;
    if (next < needed || next > max) next = needed;
    void *ptr = realloc(array, next * width);
    if (!ptr) out_of_memory();
    *capacity = next;
    return ptr;
}

char *compiler_copy_string(const char *source, size_t length) {
    if (length == SIZE_MAX) out_of_memory();
    char *copy = compiler_zalloc(length + 1);
    memcpy(copy, source, length);
    copy[length] = '\0';
    return copy;
}

char *compiler_strdup(const char *source) {
    return compiler_copy_string(source, strlen(source));
}
