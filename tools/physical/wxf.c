// Same dylib and two decoder threads as the integrated default. Only the
// reference path allocates a contiguous staging frame and serializes WXF1.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int xe_profile(const char *);

typedef int (*XeFrame)(void *, void *, int, int, int, int, int, double);
extern int xe_decode(const char *, int, void *, XeFrame);
extern int xe_pack(void *, void *, int, void *, int);

struct Buffer {
    uint8_t *bytes;
    size_t capacity;
};

static int emit(void *ctx, void *frame, int codec, int w, int h, int bits, int matrix, double pts) {
    struct Buffer *buffer = ctx;
    const int stride = w * (bits == 10 ? 2 : 1);
    const size_t luma = (size_t)stride * h, size = luma + luma / 2;
    if (size > buffer->capacity || !(pts >= 0 && pts < 1e10))
        return 1;
    if (xe_pack(frame, buffer->bytes, stride, buffer->bytes + luma, stride))
        return 1;
    const uint64_t stamp = (uint64_t)(pts * 1e6 + 0.5);
    const uint32_t words[8] = {0x31465857, w, h, bits, matrix, codec, (uint32_t)stamp, stamp >> 32};
    return fwrite(words, sizeof(words), 1, stdout) != 1 ||
           fwrite(buffer->bytes, size, 1, stdout) != 1;
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--profile"))
        return xe_profile(argv[2]);
    if (argc != 2)
        return 2;
    struct Buffer buffer = {NULL, 3840 * 2160 * 3};
    buffer.bytes = malloc(buffer.capacity);
    if (!buffer.bytes)
        return 1;
    int rc = xe_decode(argv[1], 2, &buffer, emit);
    free(buffer.bytes);
    const uint32_t end[8] = {0x31444e45};
    return rc || fwrite(end, sizeof(end), 1, stdout) != 1 || fflush(stdout);
}
