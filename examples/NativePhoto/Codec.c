#include "Codec.h"
#include <stdlib.h>

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 4096
/* A damaged JPEG can end before every block is decoded. stb then returns the
   rest of its buffers as they came from the heap, which would show parts of an
   earlier picture, so give it cleared memory. realloc needs no clearing: stb
   grows only PNG data and reads back no more than it has written. */
#define STBI_MALLOC(n) calloc(1, n)
#define STBI_REALLOC(p, n) realloc(p, n)
#define STBI_FREE(p) free(p)
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

/* Stored DEFLATE blocks keep peak memory predictable on the classic heap.
   Each block has five bytes of framing in addition to the zlib envelope. */
static unsigned char *storeBlocks(unsigned char *data, int n, int *length, int quality) {
    (void)quality;
    if (n <= 0 || n > MaxBytes)
        return NULL;
    BytePixel *out = malloc(n + 6 + 5 * ((n + 65534) / 65535));
    if (!out)
        return NULL;
    BytePixel *dst = out;
    *dst++ = 0x78;
    *dst++ = 1;
    unsigned a = 1, b = 0;
    while (n) {
        int count = n > 65535 ? 65535 : n;
        *dst++ = n == count;
        *dst++ = count;
        *dst++ = count >> 8;
        *dst++ = 255 - (count & 255);
        *dst++ = 255 - (count >> 8);
        for (int i = 0; i < count; i++) {
            a += data[i];
            if (a >= 65521)
                a -= 65521;
            b += a;
            if (b >= 65521)
                b -= 65521;
        }
        memcpy(dst, data, count);
        dst += count;
        data += count;
        n -= count;
    }
    *dst++ = b >> 8;
    *dst++ = b;
    *dst++ = a >> 8;
    *dst++ = a;
    *length = dst - out;
    return out;
}
#define STBIW_ZLIB_COMPRESS storeBlocks
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

static uint32_t big32(const BytePixel *p) {
    return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}
static int intactPNG(const BytePixel *data, int n) {
    for (int i = 8; i <= n - 12;) {
        uint32_t len = big32(data + i);
        if (len > (uint32_t)(n - i - 12))
            return 0;
        if (stbiw__crc32((unsigned char *)data + i + 4, len + 4) != big32(data + i + 8 + len))
            return 0;
        if (!memcmp(data + i + 4, "IEND", 4))
            return !len;
        i += 12 + len;
    }
    return 0;
}
BytePixel *decodePhoto(const BytePixel *data, int n, Bitmap *image) {
    if (n < 12 || n > MaxBytes)
        return NULL;
    /* stb itself refuses a JPEG without its end marker. Cameras and web servers
       can add bytes after a complete picture, so both formats ignore them. */
    if (!memcmp(data, "\211PNG\r\n\032\n", 8) && !intactPNG(data, n))
        return NULL;
    int w, h, c;
    if (!stbi_info_from_memory(data, n, &w, &h, &c) || w < 1 || h < 1 || w > 4096 || h > 4096 ||
        w * h > MaxPixels)
        return NULL;
    int channels = c == 2 || c == 4 ? 4 : 3;
    BytePixel *pixels = stbi_load_from_memory(data, n, &w, &h, &c, channels);
    if (!pixels)
        return NULL;
    for (int i = 0; i < w * h * channels; i += channels) {
        BytePixel r = pixels[i];
        pixels[i] = pixels[i + 2];
        pixels[i + 2] = r;
    }
    *image = (Bitmap){pixels, w, h, w * channels, 1, channels};
    return pixels;
}

typedef struct {
    BytePixel *bytes;
    int used;
} JPEGOutput;
static void appendJPEG(void *context, void *data, int size) {
    JPEGOutput *out = context;
    if (out->used < 0 || size < 0 || size > MaxBytes - out->used) {
        out->used = -1;
        return;
    }
    memcpy(out->bytes + out->used, data, size);
    out->used += size;
}
BytePixel *encodePhoto(Bitmap base, Bitmap layer, EditState edit, int jpeg, int *length) {
    int w, h;
    outputSize(base, edit, &w, &h);
    int channels = jpeg || base.channels != 4 ? 3 : 4;
    BytePixel *raw = malloc(w * h * channels);
    if (!raw)
        return NULL;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            BytePixel *out = raw + (y * w + x) * channels;
            if (channels == 4)
                editedRGBA(base, layer, edit, x, y, out);
            else
                editedRGB(base, layer, edit, x, y, out);
        }
    BytePixel *result = NULL;
    if (jpeg) {
        JPEGOutput out = {malloc(MaxBytes), 0};
        if (out.bytes && stbi_write_jpg_to_func(appendJPEG, &out, w, h, 3, raw, 92) &&
            out.used > 0) {
            *length = out.used;
            result = out.bytes;
        } else
            free(out.bytes);
    } else {
        stbi_write_force_png_filter = 0;
        result = stbi_write_png_to_mem(raw, w * channels, w, h, channels, length);
    }
    free(raw);
    return result;
}
