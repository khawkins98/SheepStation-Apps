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
    int light, gray, mode, opacity, layer, contrast, saturation, turns, flip, crop;
} EditState;
static const EditState initialEdit = {.mode = 9, .opacity = 100};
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
static void outputSize(Bitmap base, EditState e, int *w, int *h) {
    *w = e.turns & 1 ? base.h : base.w;
    *h = e.turns & 1 ? base.w : base.h;
    const int ratios[][2] = {{0, 0}, {1, 1}, {4, 3}, {3, 2}, {16, 9}};
    if (e.crop) {
        int a = ratios[e.crop][0], b = ratios[e.crop][1];
        if (*w * b > *h * a)
            *w = (*h * a + b / 2) / b;
        else
            *h = (*w * b + a / 2) / a;
        if (!*h)
            *h = 1;
    }
}
static void editedRGBA(Bitmap base, Bitmap over, EditState e, int x, int y, BytePixel *rgb) {
    int w, h;
    outputSize(base, e, &w, &h);
    int rw = e.turns & 1 ? base.h : base.w, rh = e.turns & 1 ? base.w : base.h;
    x += (rw - w) / 2;
    y += (rh - h) / 2;
    if (e.flip)
        x = rw - 1 - x;
    int u = x;
    switch (e.turns) {
    case 1:
        x = y;
        y = base.h - 1 - u;
        break;
    case 2:
        x = base.w - 1 - x;
        y = base.h - 1 - y;
        break;
    case 3:
        x = base.w - 1 - y;
        y = u;
        break;
    }
    const BytePixel *p = pixelAt(base, x, y);
    rgb[3] = base.channels == 4 ? p[3] : 255;
    int r = p[2], g = p[1], b = p[0];
    if (e.layer && e.opacity) {
        const BytePixel *q = pixelAt(over, x, y);
        BytePixel pair[] = {r,
                            g,
                            b,
                            rgb[3],
                            q[2],
                            q[1],
                            q[0],
                            over.channels == 4 ? q[3] : 255,
                            (255 * e.opacity + 50) / 100};
        float result[4];
        native_pixel(e.mode, pair, result);
        rgb[3] = byteValue(result[3] * 255 + 0.5f);
        r = byteValue(result[0] * 255 + 0.5f);
        g = byteValue(result[1] * 255 + 0.5f);
        b = byteValue(result[2] * 255 + 0.5f);
    }
    if (e.saturation) {
        int lum = (77 * r + 150 * g + 29 * b + 128) >> 8;
        r += e.saturation * (r - lum) / 100;
        g += e.saturation * (g - lum) / 100;
        b += e.saturation * (b - lum) / 100;
    }
    if (e.contrast) {
        r += e.contrast * (r - 128) / 100;
        g += e.contrast * (g - 128) / 100;
        b += e.contrast * (b - 128) / 100;
    }
    if (e.gray)
        r = g = b = (77 * r + 150 * g + 29 * b + 128) >> 8;
    rgb[0] = byteValue(r + e.light);
    rgb[1] = byteValue(g + e.light);
    rgb[2] = byteValue(b + e.light);
}
static void editedRGB(Bitmap base, Bitmap over, EditState e, int x, int y, BytePixel *rgb) {
    BytePixel rgba[4];
    editedRGBA(base, over, e, x, y, rgba);
    for (int i = 0; i < 3; i++)
        rgb[i] = 255 - ((255 - rgba[i]) * rgba[3] + 127) / 255;
}
static long outputLength(Bitmap b, EditState e) {
    int w, h;
    outputSize(b, e, &w, &h);
    return Header + h * strideFor(w);
}
static void renderBMP(Bitmap b, Bitmap over, EditState e, BytePixel *out) {
    int w, h;
    outputSize(b, e, &w, &h);
    long n = outputLength(b, e);
    memset(out, 0, n);
    out[0] = 'B';
    out[1] = 'M';
    put32(out + 2, n);
    put32(out + 10, Header);
    put32(out + 14, 40);
    put32(out + 18, w);
    put32(out + 22, h);
    put32(out + 26, 0x180001);
    put32(out + 34, n - Header);
    Bitmap dest = {out + Header, w, h, strideFor(w), 0, 3};
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            BytePixel rgb[3], *p = pixelAt(dest, x, y);
            editedRGB(b, over, e, x, y, rgb);
            p[0] = rgb[2];
            p[1] = rgb[1];
            p[2] = rgb[0];
        }
}
