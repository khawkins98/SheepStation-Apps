#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../examples/NativePhoto/Image.h"
#include "../examples/NativePhoto/modes.h"

/* Base RGBA, layer RGBA, opacity. The results come from running composite() in
   PhotoCraft 0.24.6 crates/color/src/blend.rs (MIT, see LICENSE-MIT), not from
   the C port under test. */
static const BytePixel pairs[][9] = {
    {200, 100, 40, 255, 60, 150, 220, 255, 255}, {30, 120, 250, 255, 240, 20, 130, 255, 255},
    {90, 180, 10, 255, 101, 70, 30, 255, 255},   {0, 255, 128, 255, 255, 0, 64, 255, 255},
    {250, 200, 240, 255, 12, 40, 250, 255, 255}, {180, 60, 20, 128, 40, 210, 90, 200, 128},
    {100, 100, 0, 255, 255, 0, 0, 255, 255},     {255, 0, 255, 255, 255, 90, 90, 255, 255},
    {70, 62, 230, 255, 136, 136, 136, 255, 255},
};
static const uint32_t blended[CountModes][9] = {
    [1] = {0x3c96dcff, 0xf01482ff, 0x65461eff, 0xff0040ff, 0x0c28faff,
           0x65913bb2, 0xff0000ff, 0xff5a5aff, 0x888888ff}, /* Normal */
    [3] = {0x3c6428ff, 0x1e1482ff, 0x5a460aff, 0x000040ff, 0x0c28f0ff,
           0x656628b2, 0x640000ff, 0xff005aff, 0x463e88ff}, /* Darken */
    [4] = {0x2f3b23ff, 0x1c097fff, 0x243101ff, 0x000020ff, 0x0c1febff,
           0x626324b2, 0x640000ff, 0xff005aff, 0x25217bff}, /* Multiply */
    [5] = {0x150006ff, 0x1000f5ff, 0x000000ff, 0x00ff00ff, 0x9500f0ff,
           0x5a5a22b2, 0x640000ff, 0xff00ffff, 0x0000d0ff}, /* ColorBurn */
    [6] = {0x050005ff, 0x0f007dff, 0x000000ff, 0x000000ff, 0x0700ebff,
           0x5a5922b2, 0x640000ff, 0xff005aff, 0x00006fff}, /* LinearBurn */
    [7] = {0xc86428ff, 0xf01482ff, 0x65461eff, 0xff0040ff, 0x0c28faff,
           0x8d6628b2, 0xff0000ff, 0xff00ffff, 0x463ee6ff}, /* DarkerColor */
    [8] = {0xc896dcff, 0xf078faff, 0x65b41eff, 0xffff80ff, 0xfac8faff,
           0x8d913bb2, 0xff6400ff, 0xff5affff, 0x8888e6ff}, /* Lighten */
    [9] = {0xd5bfe1ff, 0xf283fdff, 0x9bc927ff, 0xffffa0ff, 0xfad1ffff,
           0x90943fb2, 0xff6400ff, 0xff5affff, 0xa9a5f3ff}, /* Screen */
    [10] = {0xfff3ffff, 0xff82ffff, 0x95f80bff, 0x00ffabff, 0xffedffff,
           0x969d2bb2, 0xff6400ff, 0xff00ffff, 0x9685ffff}, /* ColorDodge */
    [11] = {0xfffaffff, 0xff8cffff, 0xbffa28ff, 0xffffc0ff, 0xfff0ffff,
           0x989d41b2, 0xff6400ff, 0xff5affff, 0xcec6ffff}, /* LinearDodge */
    [12] = {0x3c96dcff, 0x1e78faff, 0x5ab40aff, 0x00ff80ff, 0xfac8f0ff,
           0x65913bb2, 0x646400ff, 0xff5a5aff, 0x888888ff}, /* LighterColor */
    [13] = {0xab7645ff, 0x3813faff, 0x479202ff, 0x00ff41ff, 0xf5a2feff,
           0x7e7126b2, 0xc80000ff, 0xff00ffff, 0x4b42e8ff}, /* Overlay */
    [14] = {0xb16f54ff, 0x4e42faff, 0x4e9c03ff, 0x00ff60ff, 0xf6aaf7ff,
           0x827226b2, 0xa02700ff, 0xff00ffff, 0x4a42e7ff}, /* SoftLight */
    [15] = {0x5e7fc4ff, 0xe513faff, 0x476302ff, 0xff0040ff, 0x183ffeff,
           0x6a8a26b2, 0xff0000ff, 0xff00b4ff, 0x524be8ff}, /* HardLight */
    [16] = {0x8a7992ff, 0xff00ffff, 0x2f7600ff, 0xff0002ff, 0xca50ffff,
           0x5e8522b2, 0xff0000ff, 0xff00ffff, 0x4b42f6ff}, /* VividLight */
    [17] = {0x4191e1ff, 0xff00ffff, 0x254100ff, 0xff0001ff, 0x1319ffff,
           0x5b9522b2, 0xff0000ff, 0xff00b4ff, 0x574ff7ff}, /* LinearLight */
    [18] = {0x7864b9ff, 0xe128faff, 0x5a8c0aff, 0xff0080ff, 0x1850f5ff,
           0x708428b2, 0xff0000ff, 0xff00b4ff, 0x463ee6ff}, /* PinLight */
    [19] = {0xff00ffff, 0xff00ffff, 0x000000ff, 0x00ff00ff, 0xff00ffff,
           0x5a9d22b2, 0xff0000ff, 0xff00ffff, 0x0000ffff}, /* HardMix */
    [20] = {0x8c32b4ff, 0xd26478ff, 0x0b6e14ff, 0xffff40ff, 0xeea00aff,
           0x818036b2, 0x9b6400ff, 0x005aa5ff, 0x424a5eff}, /* Difference */
    [21] = {0xa684bfff, 0xd6797dff, 0x789726ff, 0xffff80ff, 0xeeb113ff,
           0x88863db2, 0x9b6400ff, 0x005aa5ff, 0x838479ff}, /* Exclusion */
    [22] = {0x8c0000ff, 0x006478ff, 0x006e00ff, 0x00ff40ff, 0xeea000ff,
           0x815522b2, 0x006400ff, 0x0000a5ff, 0x00005eff}, /* Subtract */
    [23] = {0xffaa2eff, 0x20ffffff, 0xe3ff55ff, 0x00ffffff, 0xfffff5ff,
           0xa26a32b2, 0x64ff00ff, 0xff00ffff, 0x8374ffff}, /* Divide */
    [24] = {0x358fd5ff, 0xf91d8bff, 0xc57b1bff, 0xff789aff, 0xd4d9ffff,
           0x5a7f2eb2, 0x9f3b3bff, 0xff2828ff, 0x535353ff}, /* Hue */
    [25] = {0xc86428ff, 0x1e78faff, 0x749952ff, 0x00ff80ff, 0xffc5f3ff,
           0x8e6626b2, 0x646400ff, 0xca25caff, 0x535353ff}, /* Saturation */
    [26] = {0x358fd5ff, 0xf91d8bff, 0xa08159ff, 0xff789aff, 0xd4d9ffff,
           0x5a7f2eb2, 0xff1212ff, 0xdc3737ff, 0x535353ff}, /* Color */
    [27] = {0xcf6b2fff, 0x156ff1ff, 0x306600ff, 0x008141ff, 0x55234bff,
           0x9c7537b2, 0x565600ff, 0xff3bffff, 0x7e77ffff}, /* Luminosity */
    [28] = {0xcd5f2eff, 0x3c3dffff, 0x35af00ff, 0xffff56ff, 0xffbaffff,
           0x846c23b2, 0xff2700ff, 0xff00ffff, 0x2920ffff}, /* Reflect */
    [29] = {0x4191e1ff, 0xff03ffff, 0x3e4104ff, 0xffff20ff, 0x1d1dffff,
           0x60952cb2, 0xff0000ff, 0xff20ffff, 0x6460ffff}, /* Glow */
    [30] = {0xfafafaff, 0xf08c82ff, 0xbffa28ff, 0xffffc0ff, 0xf8f014ff,
           0x989941b2, 0x9b6400ff, 0x005aa5ff, 0xcec690ff}, /* Negation */
    [31] = {0xf4f2f4ff, 0xee6c78ff, 0x3ff214ff, 0xffffc0ff, 0xf6e00aff,
           0x869938b2, 0x9b6400ff, 0x005aa5ff, 0xceb66eff}, /* Xor */
    [32] = {0x150006ff, 0x1000f5ff, 0x000000ff, 0x000000ff, 0x9500f0ff,
           0x5a5a22b2, 0x640000ff, 0xff00ffff, 0x0000d0ff}, /* PaintNetColorBurn */
    [33] = {0xfff3ffff, 0xff82ffff, 0x95f80bff, 0xffffabff, 0xffedffff,
           0x969d2bb2, 0xff6400ff, 0xff00ffff, 0x9685ffff}, /* PaintNetColorDodge */
};
static void checkBlends(void) {
    for (int mode = 1; mode < CountModes; mode++)
        for (int i = 0; i < 9 && mode != Dissolve; i++) {
            float out[4];
            native_pixel(mode, pairs[i], out);
            uint32_t got = 0;
            for (int c = 0; c < 4; c++)
                got = got << 8 | (uint32_t)byteValue(out[c] * 255 + 0.5f);
            if (got != blended[mode][i])
                printf("mode %d pair %d: %08x, expected %08x\n", mode, i, (unsigned)got,
                       (unsigned)blended[mode][i]);
            assert(got == blended[mode][i]);
        }
}

/* Draw a picture whose pixels are letters, so each expected view can be read. */
static void checkView(int w, int h, const char *letters, EditState e, const char *expected) {
    BytePixel pixels[18] = {0}, p[3];
    Bitmap b = {pixels, w, h, 3 * w, 1, 3};
    for (int i = 0; i < w * h; i++)
        pixels[3 * i] = pixels[3 * i + 1] = pixels[3 * i + 2] = letters[i];
    outputSize(b, e, &w, &h);
    assert(w * h == (int)strlen(expected));
    for (int i = 0; i < w * h; i++) {
        editedRGB(b, (Bitmap){0}, e, i % w, i / w, p);
        assert(p[0] == expected[i]);
    }
}
static void checkGeometry(void) {
    /* abc    Rows of each view after 0 to 3 right turns, then the same
       def    four mirrored left to right. */
    static const char *views[] = {"abcdef", "daebfc", "fedcba", "cfbead",
                                  "cbafed", "adbecf", "defabc", "fcebda"};
    EditState e = initialEdit;
    for (int i = 0; i < 8; i++) {
        e.turns = i % 4;
        e.flip = i / 4;
        checkView(3, 2, "abcdef", e, views[i]);
    }
    e = initialEdit;
    e.crop = 1;
    checkView(5, 1, "abcde", e, "c");
    checkView(1, 5, "abcde", e, "c");
    /* Off, 1:1, 4:3, 3:2 and 16:9, for a 640 x 480 photo and then on its side. */
    static const int sizes[2][5][2] = {{{640, 480}, {480, 480}, {640, 480}, {640, 427}, {640, 360}},
                                       {{480, 640}, {480, 480}, {480, 360}, {480, 320}, {480, 270}}};
    for (e.turns = 0; e.turns < 2; e.turns++)
        for (e.crop = 0; e.crop < 5; e.crop++) {
            int w, h;
            outputSize((Bitmap){.w = 640, .h = 480}, e, &w, &h);
            assert(w == sizes[e.turns][e.crop][0] && h == sizes[e.turns][e.crop][1]);
        }
}

static void checkTone(EditState e, int r, int g, int b) {
    BytePixel bgr[] = {40, 100, 200}, p[3];
    e.mode = initialEdit.mode;
    e.opacity = 100;
    editedRGB((Bitmap){bgr, 1, 1, 3, 1, 3}, (Bitmap){0}, e, 0, 0, p);
    assert(p[0] == r && p[1] == g && p[2] == b);
}
static void checkTones(void) {
    /* Luminance of 200, 100, 40 is 123. Contrast turns around 128. */
    checkTone((EditState){.saturation = 50}, 238, 89, 0);
    checkTone((EditState){.saturation = -100}, 123, 123, 123);
    checkTone((EditState){.contrast = 50}, 236, 86, 0);
    checkTone((EditState){.contrast = -50}, 164, 114, 84);
    checkTone((EditState){.light = 60}, 255, 160, 100);
    checkTone((EditState){.light = -60}, 140, 40, 0);
    checkTone((EditState){.saturation = 50, .contrast = -50, .gray = 1, .light = 10}, 135, 135,
              135);
}

/* The file is always long enough, so only the limit itself can refuse it. */
static int opens(int alpha, int offset, int w, int h, long n) {
    static BytePixel data[MaxBytes + 1];
    Bitmap b;
    memset(data, 0, 138);
    data[0] = 'B';
    data[1] = 'M';
    put32(data + 10, offset);
    put32(data + 14, alpha ? 124 : 40);
    put32(data + 18, w);
    put32(data + 22, h);
    put32(data + 26, alpha ? 0x200001 : 0x180001);
    if (alpha) {
        put32(data + 30, 3);
        put32(data + 54, 0xff0000);
        put32(data + 58, 0xff00);
        put32(data + 62, 0xff);
        put32(data + 66, 0xff000000u);
    }
    return readBitmap(data, n, &b);
}
static void checkLimits(void) {
    assert(opens(0, 54, 4096, 1, MaxBytes) && !opens(0, 54, 4097, 1, MaxBytes));
    assert(opens(0, 54, 1, 4096, MaxBytes) && !opens(0, 54, 1, 4097, MaxBytes));
    assert(opens(0, 54, 1024, 1024, MaxBytes) && !opens(0, 54, 1025, 1024, MaxBytes));
    assert(opens(1, 138, 1024, 1024, MaxBytes) && !opens(1, 138, 1024, 1024, MaxBytes + 1));
    assert(!opens(0, 53, 2, 2, MaxBytes) && !opens(1, 137, 2, 2, MaxBytes));
    assert(!opens(0, 54, 0, 2, MaxBytes) && !opens(0, 54, 2, 0, MaxBytes));
}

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
    checkBlends();
    checkGeometry();
    checkTones();
    checkLimits();
    puts("NativePhoto BMP files and limits, 32 blend modes, geometry and tone passed");
}
