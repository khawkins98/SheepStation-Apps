#include "../examples/NativePhoto/Codec.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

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
    assert(!decodePhoto(png, length - 1, &decoded));
    png[70] ^= 1;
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
    raw = decodePhoto(jpg, length, &decoded);
    assert(raw && decoded.channels == 3 && decoded.w == 257 && decoded.h == 113);
    for (int i = 0; i < 3; i++)
        assert(raw[i] > 245);
    free(raw);
    free(jpg);
    free(input.pixels);
    puts("NativePhoto PNG alpha, rotated crop, JPEG matte and damaged input passed");
}
