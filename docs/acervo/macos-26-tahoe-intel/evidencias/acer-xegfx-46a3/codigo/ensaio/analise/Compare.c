#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned char *bytes; size_t width, height; } Image;

static Image readPNG(const char *path) {
    Image result = {0};
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
    CGImageSourceRef source = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (!source) return result;
    CGImageRef image = CGImageSourceCreateImageAtIndex(source, 0, NULL);
    CFRelease(source);
    if (!image) return result;
    result.width = CGImageGetWidth(image);
    result.height = CGImageGetHeight(image);
    if (!result.width || !result.height || result.width > 4096 || result.height > 4096) {
        CGImageRelease(image);
        return (Image){0};
    }
    result.bytes = calloc(result.width * result.height, 4);
    CGColorSpaceRef color = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(result.bytes, result.width, result.height, 8,
        result.width * 4, color, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGContextDrawImage(context, CGRectMake(0, 0, result.width, result.height), image);
    CGContextRelease(context);
    CGColorSpaceRelease(color);
    CGImageRelease(image);
    return result;
}

static void compare(Image a, Image b, const char *label, size_t x0, size_t y0, size_t x1, size_t y1) {
    size_t differing = 0, overTwo = 0, absolute = 0;
    unsigned max = 0;
    for (size_t y = y0; y < y1; y++) for (size_t x = x0; x < x1; x++) {
        size_t p = 4 * (y * a.width + x);
        unsigned error = 0;
        for (size_t c = 0; c < 3; c++) {
            unsigned diff = (unsigned)abs((int)a.bytes[p+c] - b.bytes[p+c]);
            absolute += diff;
            if (diff > error) error = diff;
        }
        if (error) differing++;
        if (error > 2) overTwo++;
        if (error > max) max = error;
    }
    const size_t pixels = (x1-x0)*(y1-y0);
    printf("%s pixels=%zu different=%zu over2=%zu MAE=%.4f max=%u\n",
           label, pixels, differing, overTwo, (double)absolute/(3*pixels), max);
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    Image a = readPNG(argv[1]), b = readPNG(argv[2]);
    if (!a.bytes || !b.bytes || a.width != b.width || a.height != b.height) return 1;
    compare(a, b, "All", 0, 0, a.width, a.height);
    if (a.width == 720 && a.height == 420) {
        compare(a, b, "Glass", 104, 76, 371, 149);
        compare(a, b, "Vibrancy", 399, 76, 614, 149);
        compare(a, b, "Overlap", 381, 234, 477, 325);
    }
    free(a.bytes);
    free(b.bytes);
    return 0;
}
