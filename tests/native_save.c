/* Run the real NativePhoto commands against a disk that holds one saved copy.
   "Saved" must mean the copy reached the disk, and quitting without a question
   must mean nothing is lost. */
#include <assert.h>
#include <stdio.h>
#include <Multiverse.h>
#include "../examples/NativePhoto/modes.h"

enum { PhotoVolume = 7, PhotoFile = 1, CopyFile };
static unsigned char photo[154];
static int photoSize, exists, isOpen, flushed;
static OSErr flushError;

static OSErr NewGWorld(GWorldPtr *out, int depth, const Rect *r, void *table, void *device,
                       int flags) {
    static PixMap map;
    static GWorld world = {&map};
    (void)depth, (void)table, (void)device, (void)flags;
    map = (PixMap){r->right * 4, malloc(r->right * 4 * r->bottom)};
    *out = &world;
    return map.base ? noErr : memFullErr;
}
#define NavGetFile(a, reply, ...) ((reply)->validRecord = 1, noErr)
#define NavPutFile(a, reply, ...) ((reply)->validRecord = 1, (void)type, noErr)
#define LabSelection(reply, file) (*(file) = (FSSpec){PhotoVolume, {1, 'A'}}, noErr)
#define FSpCreate(...) (assert(!exists), exists = 1, flushed = 0, noErr)
#define FSpDelete(file) (assert(exists && !isOpen), exists = 0)
#define FSpOpenDF(file, mode, ref) \
    (*(ref) = (mode) == fsRdPerm ? PhotoFile : CopyFile, isOpen = *(ref) == CopyFile, noErr)
#define GetEOF(ref, n) (*(n) = photoSize, noErr)
#define FSRead(ref, n, to) (memcpy(to, photo, *(n)), noErr)
#define FSWrite(ref, n, from) (assert(isOpen && *(n) > 0), noErr)
#define FSClose(ref) (isOpen = 0, noErr)
static OSErr FlushVol(void *name, short volume) {
    assert(!name && volume == PhotoVolume && exists && !isOpen);
    flushed = !flushError;
    return flushError;
}
#define main photoMain
#include "../examples/NativePhoto/NativePhoto.c"
#undef main

int LabBeginSized(const char *t, short *w, short *h, short sw, short sh, const LabItem *items) {
    (void)t, (void)w, (void)h, (void)sw, (void)sh, (void)items;
    return 1;
}
int LabButton(int id, const char *s, int x, int y, int w) {
    (void)s, (void)x, (void)y, (void)w;
    return id;
}
void LabTitle(int id, const char *s) { (void)id, (void)s; }
void LabEnable(int id, int on) { (void)id, (void)on; }
void LabRefresh(void) {}
WindowPtr LabWindow(void) {
    static GrafPort port;
    return &port;
}
unsigned long LabSurface(void) { return 0; }
unsigned long LabText(void) { return 0; }
int LabAskSave(const char *title) {
    (void)title;
    return LabKeepEditing;
}
/* Photos are BMP files here, so this test does not need the stb download. */
BytePixel *decodePhoto(const BytePixel *data, int n, Bitmap *image) {
    (void)data, (void)n, (void)image;
    return NULL;
}
BytePixel *encodePhoto(Bitmap b, Bitmap layer, EditState e, int jpeg, int *length) {
    (void)b, (void)layer, (void)e, (void)jpeg;
    *length = 100;
    return calloc(100, 1);
}

static void openPhoto(int transparent) {
    memset(photo, 0, sizeof photo);
    photoSize = transparent ? 154 : 70;
    photo[0] = 'B';
    photo[1] = 'M';
    put32(photo + 10, transparent ? 138 : 54);
    put32(photo + 14, transparent ? 124 : 40);
    put32(photo + 18, 2);
    put32(photo + 22, 2);
    put32(photo + 26, transparent ? 0x200001 : 0x180001);
    if (transparent) {
        put32(photo + 30, 3);
        put32(photo + 54, 0xff0000);
        put32(photo + 58, 0xff00);
        put32(photo + 62, 0xff);
        put32(photo + 66, 0xff000000u);
    }
    saved = history[cursor]; /* Discard the previous photo. */
    command(OpenBase);
    assert(sourceData && base.channels == (transparent ? 4 : 3) && LabMayClose(0));
    command(FlipPhoto);
    assert(!LabMayClose(0) && !LabMayClose(1));
}
/* Save, then report whether the app would quit without a question. */
static int quitsAfter(int format) {
    exists = 0;
    command(format);
    assert(exists && flushed && !strncmp(status, "Saved", 5));
    return LabMayClose(1);
}
void LabRun(LabActions actions) {
    assert(actions.command == command);
    static const int formats[] = {SaveImage, SaveJPEG, SaveBMP};
    for (int i = 0; i < 3; i++) {
        openPhoto(0);
        assert(quitsAfter(formats[i]));
        /* JPEG and BMP copies lose the transparency, so the edit still needs a PNG. */
        openPhoto(1);
        assert(quitsAfter(formats[i]) == (formats[i] == SaveImage));
        assert(quitsAfter(SaveImage));
        openPhoto(0);
        exists = 0;
        flushError = ioErr;
        command(formats[i]);
        flushError = noErr;
        assert(!exists && !strncmp(status, "Save failed", 11) && !LabMayClose(1));
    }
    /* Labels follow the order in modes.h on both sides of the skipped modes. */
    assert(sizeof names / sizeof *names == PaintNetColorDodge + 1);
    assert(!strcmp(names[Normal], "Normal") && !strcmp(names[Multiply], "Multiply") &&
           !strcmp(names[Luminosity], "Luminosity"));
}
int main(void) {
    assert(!photoMain());
    puts("NativePhoto saves, failed saves and unsaved transparency passed");
}
