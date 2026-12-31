#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Build the codec on a heap that hands out used memory, as a Mac does after
   closing an earlier picture. */
static int leftover = 0x33;
static void *usedMalloc(size_t n) {
    void *p = malloc(n);
    if (p)
        memset(p, leftover, n);
    return p;
}
#define malloc usedMalloc
#include "../examples/NativePhoto/Codec.c"
#undef malloc

/* Splice bytes into a copy of a file. Pixels are compared with the original's. */
static BytePixel *splice(const BytePixel *file, int n, int at, const void *extra, int count) {
    BytePixel *copy = malloc(n + count);
    assert(copy);
    memcpy(copy, file, at);
    memcpy(copy + at, extra, count);
    memcpy(copy + at + count, file + at, n - at);
    return copy;
}
static void checkTail(const BytePixel *file, int n) {
    static const BytePixel tail[1000] = {10, 255, 217};
    Bitmap a, b;
    BytePixel *copy = splice(file, n, n, tail, sizeof tail);
    BytePixel *plain = decodePhoto(file, n, &a);
    assert(plain);
    for (int extra = 1; extra <= 1000; extra += 333) {
        BytePixel *padded = decodePhoto(copy, n + extra, &b);
        assert(padded && !memcmp(plain, padded, a.h * a.stride));
        free(padded);
    }
    free(plain);
    free(copy);
}
static void checkDamagedJPEG(const BytePixel *jpg, int n) {
    Bitmap a, b;
    /* Claim a restart after every block. The data has none, so decoding stops
       after the first block and the rest of the picture is never written. */
    BytePixel *cut = splice(jpg, n, 2, "\xff\xdd\0\4\0\1", 6);
    leftover = 0x33;
    BytePixel *first = decodePhoto(cut, n + 6, &a);
    leftover = 0xa5;
    BytePixel *second = decodePhoto(cut, n + 6, &b);
    assert(first && second && !memcmp(first, second, a.h * a.stride));
    free(first);
    free(second);
    free(cut);
    /* The end marker inside a comment does not complete a shortened file. */
    cut = splice(jpg, n, 2, "\xff\xfe\0\4\xff\xd9", 6);
    for (int length = 0; length < n + 6; length += length < 700 ? 1 : 97)
        assert(!decodePhoto(cut, length, &a));
    first = decodePhoto(cut, n + 6, &a);
    assert(first);
    free(first);
    free(cut);
}
/* Only the size can refuse these, because the encoder accepts any size. */
static int reopens(int w, int h, int jpeg) {
    Bitmap b = {calloc(w * h, 3), w, h, 3 * w, 1, 3}, again;
    int n;
    assert(b.pixels);
    BytePixel *file = encodePhoto(b, (Bitmap){0}, initialEdit, jpeg, &n);
    assert(file);
    BytePixel *raw = decodePhoto(file, n, &again);
    free(b.pixels);
    free(file);
    free(raw);
    return raw != NULL;
}
static void checkLimits(void) {
    for (int jpeg = 0; jpeg < 2; jpeg++) {
        assert(reopens(4096, 1, jpeg) && !reopens(4097, 1, jpeg));
        assert(reopens(1, 4096, jpeg) && !reopens(1, 4097, jpeg));
        assert(reopens(1024, 1024, jpeg) && !reopens(1025, 1024, jpeg));
    }
    /* Noise at this size needs about 2.6 MB, so no picture reaches this guard. */
    BytePixel room[1];
    JPEGOutput full = {room, MaxBytes - 1};
    appendJPEG(&full, "ab", 2);
    assert(full.used == -1);
}

int main(void) {
    /* Odd-width 257 x 113 RGBA crosses a DEFLATE block. */
    Bitmap input = {malloc(257 * 113 * 4), 257, 113, 257 * 4, 1, 4}, empty = {0}, decoded = {0};
    assert(input.pixels);
    for (int y = 0; y < input.h; y++)
        for (int x = 0; x < input.w; x++) {
            BytePixel *p = pixelAt(input, x, y);
            p[0] = x;
            p[1] = y;
            p[2] = x + y;
            p[3] = y * 2;
        }
    int length = 0;
    BytePixel *png = encodePhoto(input, empty, initialEdit, 0, &length);
    assert(png && length > 65535);
    BytePixel *raw = decodePhoto(png, length, &decoded);
    assert(raw && decoded.w == 257 && decoded.h == 113 && decoded.channels == 4);
    assert(!memcmp(raw, input.pixels, 257 * 113 * 4));
    free(raw);
    checkTail(png, length);
    /* Adler-32 of the unfiltered rows, which the decoder does not check. */
    static const int rgba[] = {2, 1, 0, 3};
    uint32_t a = 1, b = 0;
    for (int y = 0; y < 113; y++)
        for (int x = -1; x < 257 * 4; x++) {
            a = (a + (x < 0 ? 0 : pixelAt(input, x / 4, y)[rgba[x % 4]])) % 65521;
            b = (b + a) % 65521;
        }
    assert(big32(png + length - 20) == (b << 16 | a));
    assert(!decodePhoto(png, length - 1, &decoded));
    png[70] ^= 1;
    assert(!decodePhoto(png, length, &decoded));
    png[70] ^= 1;
    png[33] = 127; /* The pixel chunk now claims to be almost 2 GB. */
    assert(!decodePhoto(png, length, &decoded));
    free(png);
    EditState edit = initialEdit;
    edit.turns = 1;
    edit.flip = 1;
    edit.crop = 1;
    png = encodePhoto(input, empty, edit, 0, &length);
    assert(png);
    raw = decodePhoto(png, length, &decoded);
    assert(raw && decoded.w == 113 && decoded.h == 113);
    for (int y = 0; y < 113; y++)
        for (int x = 0; x < 113; x++)
            assert(!memcmp(pixelAt(decoded, x, y), pixelAt(input, y + 72, x), 4));
    free(raw);
    free(png);
    BytePixel *jpg = encodePhoto(input, empty, initialEdit, 1, &length);
    assert(jpg && !decodePhoto(jpg, length - 2, &decoded));
    checkTail(jpg, length);
    checkDamagedJPEG(jpg, length);
    raw = decodePhoto(jpg, length, &decoded);
    assert(raw && decoded.channels == 3 && decoded.w == 257 && decoded.h == 113);
    for (int i = 0; i < 3; i++)
        assert(raw[i] > 245);
    free(raw);
    free(jpg);
    free(input.pixels);
    checkLimits();
    puts("NativePhoto PNG alpha, rotated crop, JPEG matte, size limits and damaged files passed");
}
