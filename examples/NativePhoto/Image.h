#pragma once
#include <stdint.h>
#include <string.h>

/* Read little-endian BMP fields explicitly on the big-endian Mac. */
enum { MaxPixels = 1024 * 1024, MaxBytes = MaxPixels * 4 + 16384, Header = 54 };
typedef unsigned char BytePixel;
typedef struct {
    BytePixel *pixels;
    int w, h, stride, top, channels;
} Bitmap;
typedef struct {
    int light, gray, mode, opacity, layer;
} EditState;
static const EditState initialEdit = {0, 0, 9, 100, 0};
extern void native_pixel(unsigned, const unsigned char *, float *);
static uint32_t little(const BytePixel *p) {
    return p[0] + (p[1] << 8) + (p[2] << 16) + ((uint32_t)p[3] << 24);
}
static void put32(BytePixel *p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = v & 255;
        v >>= 8;
    }
}
static int strideFor(int w) { return (3 * w + 3) & ~3; }
static int readBitmap(BytePixel *p, long n, Bitmap *result) {
    if (n < Header || n > MaxBytes || p[0] != 'B' || p[1] != 'M')
        return 0;
    int alpha = n >= 138 && little(p + 14) == 124 && little(p + 26) == 0x200001 &&
                little(p + 30) == 3 && little(p + 54) == 0xff0000 && little(p + 58) == 0xff00 &&
                little(p + 62) == 0xff && little(p + 66) == 0xff000000u;
    if (!alpha && (little(p + 14) != 40 || little(p + 26) != 0x180001 || little(p + 30) != 0))
        return 0;
    uint32_t offset = little(p + 10), w = little(p + 18), h = little(p + 22);
    int top = h >> 31;
    if (top)
        h = 0u - h;
    if (!w || !h || w > 4096 || h > 4096 || w * h > MaxPixels || offset < (alpha ? 138u : 54u) ||
        offset > (uint32_t)n)
        return 0;
    int stride = alpha ? 4 * (int)w : strideFor(w);
    if (h * stride > (uint32_t)n - offset)
        return 0;
    *result = (Bitmap){p + offset, w, h, stride, top, alpha ? 4 : 3};
    return 1;
}
static BytePixel *pixelAt(Bitmap b, int x, int y) {
    return b.pixels + (b.top ? y : b.h - 1 - y) * b.stride + b.channels * x;
}
static int byteValue(int x) { return x < 0 ? 0 : x > 255 ? 255 : x; }
static void editedRGB(Bitmap base, Bitmap over, EditState e, int x, int y, BytePixel *rgb) {
    const BytePixel *p = pixelAt(base, x, y);
    int r = p[2], g = p[1], b = p[0];
    if (e.layer && e.opacity) {
        const BytePixel *q = pixelAt(over, x, y);
        BytePixel pair[] = {r,
                            g,
                            b,
                            255,
                            q[2],
                            q[1],
                            q[0],
                            over.channels == 4 ? q[3] : 255,
                            (255 * e.opacity + 50) / 100};
        float result[4];
        native_pixel(e.mode, pair, result);
        r = byteValue(result[0] * 255 + 0.5f);
        g = byteValue(result[1] * 255 + 0.5f);
        b = byteValue(result[2] * 255 + 0.5f);
    }
    if (e.gray)
        r = g = b = (77 * r + 150 * g + 29 * b + 128) >> 8;
    rgb[0] = byteValue(r + e.light);
    rgb[1] = byteValue(g + e.light);
    rgb[2] = byteValue(b + e.light);
}
static long outputLength(Bitmap b) { return Header + b.h * strideFor(b.w); }
static void renderBMP(Bitmap b, Bitmap over, EditState e, BytePixel *out) {
    long n = outputLength(b);
    memset(out, 0, n);
    out[0] = 'B';
    out[1] = 'M';
    put32(out + 2, n);
    put32(out + 10, Header);
    put32(out + 14, 40);
    put32(out + 18, b.w);
    put32(out + 22, b.h);
    put32(out + 26, 0x180001);
    put32(out + 34, n - Header);
    Bitmap dest = {out + Header, b.w, b.h, strideFor(b.w), 0, 3};
    for (int y = 0; y < b.h; y++)
        for (int x = 0; x < b.w; x++) {
            BytePixel rgb[3], *p = pixelAt(dest, x, y);
            editedRGB(b, over, e, x, y, rgb);
            p[0] = rgb[2];
            p[1] = rgb[1];
            p[2] = rgb[0];
        }
}
