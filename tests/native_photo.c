#include <assert.h>
#include <stdio.h>
#include "../examples/NativePhoto/Image.h"

int main(void) {
    BytePixel data[70] = {0}, result[70], p[3];
    Bitmap b = {0}, layer = {0};
    data[0] = 'B';
    data[1] = 'M';
    put32(data + 10, 54);
    put32(data + 14, 40);
    put32(data + 18, 2);
    put32(data + 22, 2);
    put32(data + 26, 0x180001);
    data[54] = 200;
    data[64] = 255;
    for (int n = 0; n < 70; n++)
        assert(!readBitmap(data, n, &b));
    assert(readBitmap(data, 70, &b));
    assert(b.stride == 8 && b.channels == 3);
    EditState e = initialEdit;
    editedRGB(b, layer, e, 0, 0, p);
    assert(p[0] == 255 && !p[1] && !p[2]);
    renderBMP(b, layer, e, result);
    assert(outputLength(b,e) == 70 && little(result + 2) == 70 &&
           !memcmp(data + 54, result + 54, 16));
    put32(data + 22, 0xfffffffeu);
    assert(readBitmap(data, 70, &b));
    renderBMP(b, layer, e, result);
    assert(result[62] == 200 && result[56] == 255 && little(result + 22) == 2);
    e.gray = 1;
    e.light = 10;
    editedRGB(b, layer, e, 0, 0, p);
    assert(p[0] == 33 && p[1] == 33 && p[2] == 33);
    put32(data + 18, 0xffffffffu);
    assert(!readBitmap(data, 70, &layer));
    put32(data + 18, 2);
    put32(data + 10, 0xffffffffu);
    assert(!readBitmap(data, 70, &layer));
    BytePixel alpha[154] = {0};
    memcpy(alpha, data, 54);
    put32(alpha + 10, 138);
    put32(alpha + 14, 124);
    put32(alpha + 26, 0x200001);
    put32(alpha + 30, 3);
    put32(alpha + 54, 0xff0000);
    put32(alpha + 58, 0xff00);
    put32(alpha + 62, 0xff);
    put32(alpha + 66, 0xff000000u);
    for (int n = 0; n < 154; n++)
        assert(!readBitmap(alpha, n, &layer));
    assert(readBitmap(alpha, 154, &layer));
    alpha[140] = 255;
    e = initialEdit;
    e.layer = 1;
    e.mode = 1;
    editedRGB(b, layer, e, 0, 0, p);
    assert(!p[0] && p[2] == 200);
    alpha[141] = 255;
    editedRGB(b, layer, e, 0, 0, p);
    assert(p[0] == 255 && !p[2]);
    e.opacity = 50;
    editedRGB(b, layer, e, 0, 0, p);
    assert(p[0] == 128 && p[2] == 100);
    e.mode = 9;
    e.opacity = 100;
    editedRGB(b, layer, e, 0, 0, p);
    assert(p[0] == 255 && p[2] == 200);
    alpha[66] = 1;
    assert(!readBitmap(alpha, 154, &layer));
    puts("NativePhoto BMP bounds, orientation, padding, color and alpha passed");
}
