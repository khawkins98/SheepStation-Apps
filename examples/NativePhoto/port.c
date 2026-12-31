/* Scalar C port of generic blend::composite for finite, normalized 8-bit RGBA.
   Adapted from PhotoCraft v0.24.6 crates/color/src/blend.rs.
   Copyright (c) 2026 ArtCraft Team and the PhotoCraft contributors.
   MIT, see LICENSE-MIT. */
#include <math.h>
#include "modes.h"
static float min2(float x, float y) { return x < y ? x : y; }
static float max2(float x, float y) { return x > y ? x : y; }
static float sat01(float x) { return min2(max2(x, 0), 1); }
static float reflect(float x, float y) { return y >= 1 ? 1 : min2(x * x / (1 - y), 1); }
static float burn(float x, float y) { return x >= 1 ? 1 : y <= 0 ? 0 : 1 - min2((1 - x) / y, 1); }
static float dodge(float x, float y) { return x <= 0 ? 0 : y >= 1 ? 1 : min2(x / (1 - y), 1); }
static float hard(float x, float y) {
    float v = 2 * y - 1;
    return y <= 0.5f ? x * 2 * y : x + v - x * v;
}
static float mix(float x, float y) {
    if (y <= 0.5f)
        return x >= 1 - 1e-4f ? 1 : y <= 0 ? 0 : 1 - min2((1 - x) / (2 * y), 1);
    return x <= 1e-4f ? 0 : y >= 1 ? 1 : min2(x / (2 * (1 - y)), 1);
}
static float channel(unsigned mode, float x, float y) {
    switch (mode) {
    case Darken:
        return min2(x, y);
    case Multiply:
        return x * y;
    case ColorBurn:
        return burn(x, y);
    case LinearBurn:
        return max2(x + y - 1, 0);
    case Lighten:
        return max2(x, y);
    case Screen:
        return x + y - x * y;
    case ColorDodge:
        return dodge(x, y);
    case LinearDodge:
        return min2(x + y, 1);
    case Overlay:
        return hard(y, x);
    case SoftLight: {
        if (y <= 0.5f)
            return 2 * x * y + x * x * (1 - 2 * y);
        float d = x <= 0.25f ? ((16 * x - 12) * x + 4) * x : (float)sqrt((double)x);
        return 2 * x * (1 - y) + d * (2 * y - 1);
    }
    case HardLight:
        return hard(x, y);
    case VividLight:
        return y <= 0 ? 0 : y >= 1 ? 1 : y <= 0.5f ? burn(x, 2 * y) : dodge(x, 2 * (y - 0.5f));
    case LinearLight:
        return sat01(x + 2 * y - 1);
    case PinLight:
        return y <= 0.5f ? min2(x, 2 * y) : max2(x, 2 * y - 1);
    case HardMix:
        return mix(x, y) >= 0.5f - 1e-6f ? 1 : 0;
    case Difference:
        return x >= y ? x - y : y - x;
    case Exclusion:
        return x + y - 2 * x * y;
    case Subtract:
        return max2(x - y, 0);
    case Divide:
        return y <= 0 ? (x <= 0 ? 0 : 1) : min2(x / y, 1);
    case Reflect:
        return reflect(x, y);
    case Glow:
        return reflect(y, x);
    case Negation: {
        float d = 1 - x - y;
        return 1 - (d < 0 ? -d : d);
    }
    case Xor:
        return ((int)(x * 255 + 0.5f) ^ (int)(y * 255 + 0.5f)) / 255.0f;
    case PaintNetColorBurn:
        return y <= 0 ? 0 : max2(1 - (1 - x) / y, 0);
    case PaintNetColorDodge:
        return y >= 1 ? 1 : min2(x / (1 - y), 1);
    default:
        return y;
    }
}
static float lum(const float *c) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }
static float low(const float *c) { return min2(min2(c[0], c[1]), c[2]); }
static float high(const float *c) { return max2(max2(c[0], c[1]), c[2]); }
static void blend(unsigned m, const float *x, const float *y, float *c) {
    if (m == DarkerColor || m == LighterColor) {
        const float *z = (m == DarkerColor ? lum(y) < lum(x) : lum(y) > lum(x)) ? y : x;
        for (int i = 0; i < 3; i++)
            c[i] = z[i];
        return;
    }
    if (m < Hue || m > Luminosity) {
        for (int i = 0; i < 3; i++)
            c[i] = channel(m, x[i], y[i]);
        return;
    }
    const float *a = (m == Hue || m == Color) ? y : x;
    const float *b = a == x ? y : x;
    if (m == Hue || m == Saturation) {
        float s = high(b) - low(b), n = low(a), v = high(a);
        int order[] = {0, 1, 2};
        for (int i = 1; i < 3; i++)
            for (int j = i; j > 0 && a[order[j - 1]] > a[order[j]]; j--) {
                int temp = order[j];
                order[j] = order[j - 1];
                order[j - 1] = temp;
            }
        c[order[0]] = 0;
        c[order[1]] = v > n ? (a[order[1]] - n) * s / (v - n) : 0;
        c[order[2]] = v > n ? s : 0;
    } else
        for (int i = 0; i < 3; i++)
            c[i] = a[i];
    float d = lum(m == Luminosity ? y : x) - lum(c);
    for (int i = 0; i < 3; i++)
        c[i] += d;
    float l = lum(c), n = low(c), v = high(c);
    if (n < 0)
        for (int i = 0; i < 3; i++)
            c[i] = l > 0 && l - n > 0 ? l + (c[i] - l) * l / (l - n) : l;
    if (v > 1)
        for (int i = 0; i < 3; i++)
            c[i] = l < 1 && v - l > 0 ? l + (c[i] - l) * (1 - l) / (v - l) : l;
}
void native_pixel(unsigned mode, const unsigned char *p, float *out) {
    float x[4], y[4], b[3];
    for (int i = 0; i < 4; i++) {
        x[i] = p[i] / 255.0f;
        y[i] = p[i + 4] / 255.0f;
    }
    float ab = x[3], as = y[3] * (p[8] / 255.0f);
    if (as <= 0) {
        for (int i = 0; i < 4; i++)
            out[i] = x[i];
        return;
    }
    blend(mode, x, y, b);
    float ao = as + ab * (1 - as);
    for (int i = 0; i < 3; i++)
        out[i] = ((1 - as) * ab * x[i] + (1 - ab) * as * y[i] + as * ab * b[i]) / ao;
    out[3] = ao;
}
