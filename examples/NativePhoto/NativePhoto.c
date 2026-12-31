#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "Codec.h"
#include <stdio.h>
#include <stdlib.h>

enum {
    OpenBase = 1,
    AddImage,
    SaveImage,
    SaveJPEG,
    SaveBMP,
    TurnPhoto,
    FlipPhoto,
    CropPhoto,
    LessContrast,
    MoreContrast,
    LessColor,
    MoreColor,
    UndoEdit,
    RedoEdit,
    ShowBase,
    ResetEdit,
    Dimmer,
    Brighter,
    ToggleGray,
    PrevMode,
    NextMode,
    Fade,
    Boost,
    RemoveImage
};
static const LabItem menu[] = {{"Open Photo...", 'O', OpenBase},
                               {"Add Layer...", 'D', AddImage},
                               {"Save PNG Copy...", 'S', SaveImage},
                               {"Save JPEG Copy...", 'C', SaveJPEG},
                               {"Save BMP Copy...", 'M', SaveBMP},
                               {"Rotate Right", 'J', TurnPhoto},
                               {"Flip Horizontal", 'F', FlipPhoto},
                               {"Cycle Crop", 'K', CropPhoto},
                               {"Less Contrast", '3', LessContrast},
                               {"More Contrast", '4', MoreContrast},
                               {"Less Saturation", '5', LessColor},
                               {"More Saturation", '6', MoreColor},
                               {"Undo", 'Z', UndoEdit},
                               {"Redo", 'Y', RedoEdit},
                               {"Compare", 'B', ShowBase},
                               {"Reset", 'R', ResetEdit},
                               {"Darker", '1', Dimmer},
                               {"Brighter", '2', Brighter},
                               {"Grayscale", 'G', ToggleGray},
                               {"Previous Blend", '[', PrevMode},
                               {"Next Blend", ']', NextMode},
                               {"Less Opacity", '9', Fade},
                               {"More Opacity", '0', Boost},
                               {"Remove Layer", 0, RemoveImage},
                               {"Quit", 'Q', LabQuit},
                               {0}};
/* IDs correspond to the scalar implementation in modes.h. Skip group
   pass-through and dissolve, which need more than a single pixel pair. */
static const char *names[] = {"",
                              "Normal",
                              "",
                              "Darken",
                              "Multiply",
                              "Color Burn",
                              "Linear Burn",
                              "Darker Color",
                              "Lighten",
                              "Screen",
                              "Color Dodge",
                              "Linear Dodge",
                              "Lighter Color",
                              "Overlay",
                              "Soft Light",
                              "Hard Light",
                              "Vivid Light",
                              "Linear Light",
                              "Pin Light",
                              "Hard Mix",
                              "Difference",
                              "Exclusion",
                              "Subtract",
                              "Divide",
                              "Hue",
                              "Saturation",
                              "Color",
                              "Luminosity",
                              "Reflect",
                              "Glow",
                              "Negation",
                              "Xor",
                              "Paint Burn",
                              "Paint Dodge"};
static const char *crops[] = {"Crop Off", "Crop 1:1", "Crop 4:3", "Crop 3:2", "Crop 16:9"};
static Bitmap base, over;
static BytePixel *sourceData, *layerData;
static EditState history[33], saved;
static int cursor, last, before, busy;
static char filename[64], status[100];
static GWorldPtr preview;
static Rect bounds;
static short windowWidth = 756, windowHeight = 482;
static int extraX, extraY, viewWidth, viewHeight;
static unsigned long histogram[152], peak;
static int same(EditState a, EditState b) {
    return a.contrast == b.contrast && a.saturation == b.saturation && a.turns == b.turns &&
           a.flip == b.flip && a.crop == b.crop && a.light == b.light && a.gray == b.gray &&
           a.layer == b.layer && (!a.layer || (a.mode == b.mode && a.opacity == b.opacity));
}
static int dirty(void) { return sourceData && !same(history[cursor], saved); }
static void syncControls(const char *s) {
    EditState e = history[cursor];
    snprintf(status, sizeof status, "%s", s);
    for (int id = AddImage; id <= RemoveImage; id++) {
        int on = sourceData != NULL;
        if (id == AddImage)
            on = on && !e.layer;
        if (id >= PrevMode)
            on = on && e.layer;
        if (id == Fade)
            on = on && e.opacity > 0;
        if (id == Boost)
            on = on && e.opacity < 100;
        if (id == UndoEdit)
            on = cursor > 0;
        if (id == RedoEdit)
            on = cursor < last;
        if (id == ResetEdit || id == ShowBase)
            on = on && !same(e, initialEdit);
        if (id == LessContrast)
            on = on && e.contrast > -100;
        if (id == MoreContrast)
            on = on && e.contrast < 100;
        if (id == LessColor)
            on = on && e.saturation > -100;
        if (id == MoreColor)
            on = on && e.saturation < 100;
        if (id == Dimmer)
            on = on && e.light > -100;
        if (id == Brighter)
            on = on && e.light < 100;
        LabEnable(id, on);
    }
    LabTitle(CropPhoto, crops[e.crop]);
    LabTitle(ToggleGray, e.gray ? "Restore Color" : "Grayscale");
    LabTitle(ShowBase, before ? "Edited" : "Original");
    LabRefresh();
}
static void update(const char *s) {
    PixMapHandle map = GetGWorldPixMap(preview);
    if (!LockPixels(map)) {
        syncControls("Cannot display preview. Close another application.");
        return;
    }
    BytePixel *ptr = (BytePixel *)GetPixBaseAddr(map);
    int row = (**map).rowBytes & 0x3fff;
    EditState e = before ? initialEdit : history[cursor];
    int fullW, fullH;
    outputSize(base, e, &fullW, &fullH);
    int w = fullW, h = fullH;
    memset(histogram, 0, sizeof histogram);
    peak = 0;
    if (w > viewWidth || h > viewHeight) {
        if (w * viewHeight > h * viewWidth) {
            h = (h * viewWidth + w / 2) / w;
            w = viewWidth;
        } else {
            w = (w * viewHeight + h / 2) / h;
            h = viewHeight;
        }
    }
    if (!w)
        w = 1;
    if (!h)
        h = 1;
    for (int y = 0; y < viewHeight; y++)
        for (int x = 0; x < viewWidth; x++) {
            int u = x - (viewWidth - w) / 2, v = y - (viewHeight - h) / 2;
            BytePixel *p = ptr + y * row + x * 4;
            p[0] = 0;
            if (u < 0 || v < 0 || u >= w || v >= h) {
                p[1] = 27;
                p[2] = 36;
                p[3] = 56;
            } else {
                editedRGB(base, over, e, (2 * u + 1) * fullW / (2 * w),
                          (2 * v + 1) * fullH / (2 * h), p + 1);
                if (extraX) {
                    unsigned luma = (77 * p[1] + 150 * p[2] + 29 * p[3] + 128) >> 8;
                    unsigned long count = ++histogram[luma * 152 / 256];
                    if (count > peak)
                        peak = count;
                }
            }
        }
    UnlockPixels(map);
    syncControls(s);
}
static void drawEditor(void) {
    boxFill(0, 0, windowWidth, windowHeight, LabSurface());
    font(12, 0, LabText());
    char line[120];
    if (sourceData) {
        int w, h;
        outputSize(base, before ? initialEdit : history[cursor], &w, &h);
        snprintf(line, sizeof line, "%.22s   %d x %d   %s", filename, w, h,
                 before    ? "Original"
                 : dirty() ? "Edited"
                           : "");
        label(12, 57, line);
        PixMapHandle map = GetGWorldPixMap(preview);
        if (LockPixels(map)) {
            Rect dst;
            SetRect(&dst, 12, 66, 412 + extraX, 306 + extraY);
            ForeColor(blackColor);
            BackColor(whiteColor);
            CopyBits((BitMap *)*map, &((GrafPtr)LabWindow())->portBits, &bounds, &dst, srcCopy,
                     NULL);
            UnlockPixels(map);
        }
    } else {
        boxFill(12, 66, viewWidth, viewHeight, 0x1b2438);
        font(14, bold, 0xffffff);
        label(125 + extraX / 2, 178 + extraY / 2, "No photograph open");
        font(12, 0, 0xffffff);
        label(76 + extraX / 2, 203 + extraY / 2, "Open a local JPEG, PNG or BMP photograph.");
    }
    EditState e = history[cursor];
    font(12, bold, LabText());
    label(428 + extraX, 57, "Brightness");
    snprintf(line, sizeof line, "%+d", e.light);
    label(542 + extraX, 57, line);
    label(428 + extraX, 110, "Contrast");
    snprintf(line, sizeof line, "%+d", e.contrast);
    label(542 + extraX, 110, line);
    label(428 + extraX, 163, "Saturation");
    snprintf(line, sizeof line, "%+d", e.saturation);
    label(542 + extraX, 163, line);
    label(428 + extraX, 218, "Layer");
    font(12, 0, LabText());
    label(428 + extraX, 237, e.layer ? names[e.mode] : "None");
    snprintf(line, sizeof line, "Opacity     %d%%", e.opacity);
    label(428 + extraX, 294, e.layer ? line : "");
    if (extraX) {
        font(12, bold, LabText());
        label(428 + extraX, 346, "Histogram");
        boxFill(428 + extraX, 354, 156, 48, 0x1b2438);
        for (int i = 0; i < 152; i++)
            if (peak && histogram[i]) {
                int height = 1 + 43 * histogram[i] / peak;
                boxFill(430 + extraX + i, 400 - height, 1, height, 0xb6dfde);
            }
        font(12, 0, LabText());
        label(428 + extraX, 427, before ? "Original luminance" : "Preview luminance");
    }
    label(12, 371 + extraY, status);
}
static OSErr openBitmap(int layer) {
    NavDialogOptions opt = {0};
    LabReply reply = {0};
    GrafPtr port;
    FSSpec file;
    OSErr err = NavGetDefaultDialogOptions(&opt);
    if (err)
        return err;
    opt.dialogOptionFlags &= ~(1UL << 7);
    LabPString(opt.windowTitle, layer ? "Add a same-size image" : "Open JPEG, PNG or BMP");
    GetPort(&port);
    err = NavGetFile(NULL, &reply.api, &opt, NULL, NULL, NULL, NULL, NULL);
    SetPort(port);
    if (err)
        return err;
    err = reply.api.validRecord ? LabSelection(&reply, &file) : userCanceledErr;
    NavDisposeReply(&reply.api);
    if (err)
        return err;
    short ref;
    err = FSpOpenDF(&file, fsRdPerm, &ref);
    if (err)
        return err;
    LONGINT n = 0;
    err = GetEOF(ref, &n);
    if (!err && (n < Header || n > MaxBytes))
        err = paramErr;
    BytePixel *data = err ? NULL : malloc(n);
    if (!err && !data)
        err = memFullErr;
    LONGINT got = n;
    if (!err)
        err = FSRead(ref, &got, data);
    OSErr closeError = FSClose(ref);
    if (!err)
        err = closeError;
    Bitmap image;
    if (!err && got != n)
        err = ioErr;
    if (!err && !readBitmap(data, n, &image)) {
        BytePixel *pixels = decodePhoto(data, n, &image);
        free(data);
        data = pixels;
        if (!pixels)
            err = paramErr;
    }
    if (!err && layer && (image.w != base.w || image.h != base.h))
        err = -32000;
    if (err) {
        free(data);
        return err;
    }
    if (layer) {
        /* An old removed layer remains reachable from Undo. Start a new
           history when replacing its storage, keeping the base edits. */
        if (layerData) {
            history[0] = history[cursor];
            cursor = last = 0;
            if (saved.layer)
                saved.layer = -1;
            free(layerData);
        }
        over = image;
        layerData = data;
    } else {
        free(sourceData);
        free(layerData);
        base = image;
        sourceData = data;
        layerData = NULL;
        over = (Bitmap){0};
        cursor = last = 0;
        history[0] = saved = initialEdit;
        memcpy(filename, file.name + 1, file.name[0]);
        filename[file.name[0]] = 0;
    }
    return noErr;
}
static OSErr saveBitmap(int format) {
    NavDialogOptions opt = {0};
    LabReply reply = {0};
    GrafPtr port;
    FSSpec file;
    OSErr err = NavGetDefaultDialogOptions(&opt);
    if (err)
        return err;
    opt.dialogOptionFlags |= 1UL;
    int jpg = format == SaveJPEG, bmp = format == SaveBMP;
    LabPString(opt.savedFileName, jpg ? "Edited.jpg" : bmp ? "Edited.bmp" : "Edited.png");
    OSType type = jpg ? 'JPEG' : bmp ? 'BMPf' : 'PNGf';
    LabPString(opt.windowTitle, jpg   ? "Save JPEG on white"
                                : bmp ? "Save BMP on white"
                                      : "Save PNG with transparency");
    GetPort(&port);
    err = NavPutFile(NULL, &reply.api, &opt, NULL, type, 'NPh9', NULL);
    SetPort(port);
    if (err)
        return err;
    err = !reply.api.validRecord ? userCanceledErr
          : reply.api.replacing  ? dupFNErr
                                 : LabSelection(&reply, &file);
    if (!err) {
        EditState e = history[cursor];
        int size = outputLength(base, e);
        BytePixel *out = bmp ? malloc(size) : encodePhoto(base, over, e, jpg, &size);
        LONGINT n = size, count = n;
        if (!out)
            err = memFullErr;
        else {
            if (bmp)
                renderBMP(base, over, e, out);
            err = FSpCreate(&file, 'NPh9', type, smSystemScript);
            if (!err) {
                short ref;
                err = FSpOpenDF(&file, fsWrPerm, &ref);
                if (!err) {
                    err = FSWrite(ref, &count, out);
                    OSErr closed = FSClose(ref);
                    if (!err)
                        err = count != n ? ioErr : closed;
                    /* Closing leaves the copy in the disk cache. */
                    if (!err)
                        err = FlushVol(NULL, file.vRefNum);
                }
                if (err)
                    FSpDelete(&file);
                else
                    err = NavCompleteSave(&reply.api, 0);
            }
            free(out);
        }
    }
    NavDisposeReply(&reply.api);
    return err;
}
static int saveCopy(int format) {
    OSErr err = saveBitmap(format);
    /* A flattened copy of a transparent photo leaves the transparency unsaved. */
    int complete = format == SaveImage || base.channels != 4;
    if (!err && complete)
        saved = history[cursor];
    syncControls(!err && !complete ? "Saved on white. Save a PNG copy to keep the transparency."
                 : !err                   ? "Saved a full-resolution copy. Your original is unchanged."
                 : err == userCanceledErr ? "Save canceled."
                 : err == dupFNErr        ? "Choose a new name. Existing files are protected."
                                          : "Save failed. Check free memory and disk space.");
    return !err;
}
static int mayLeave(void) {
    if (!dirty())
        return 1;
    int answer = LabAskSave(filename);
    return answer == LabDontSave || (answer == LabSaveFirst && saveCopy(SaveImage));
}
int LabMayClose(int interactive) {
    if (busy)
        return 0;
    busy = 1;
    int ok = interactive ? mayLeave() : !dirty();
    busy = 0;
    return ok;
}
void LabDocumentActivate(int front) { (void)front; }
void LabDocumentDispose(void) {
    free(sourceData);
    free(layerData);
    DisposeGWorld(preview);
}
static void change(int id) {
    EditState e = history[cursor];
    if (id == OpenBase || id == AddImage) {
        if (id == OpenBase && !mayLeave())
            return;
        OSErr err = openBitmap(id == AddImage);
        if (err) {
            syncControls(err == userCanceledErr ? "Open canceled."
                         : err == -32000        ? "Layer must match the photo dimensions."
                         : err == memFullErr
                             ? "Not enough memory. Try a smaller image."
                             : "Choose a JPEG, PNG or BMP of up to 1,048,576 pixels.");
            return;
        }
        before = 0;
        if (id == OpenBase) {
            update("Adjust the photo or add a same-size image as a layer.");
            return;
        }
        e.layer = 1;
        e.mode = over.channels == 4 ? 1 : 9;
        e.opacity = 100;
    } else if (id == SaveImage || id == SaveJPEG || id == SaveBMP) {
        saveCopy(id);
        return;
    } else if (id == ShowBase) {
        before = !before;
        update(before ? "Showing original. Save Copy uses your edits." : "Showing edits.");
        return;
    } else if (id == UndoEdit || id == RedoEdit) {
        if (id == UndoEdit && cursor)
            cursor--;
        if (id == RedoEdit && cursor < last)
            cursor++;
        before = 0;
        update("Showing edits.");
        return;
    } else if (id == ResetEdit)
        e = initialEdit;
    else if (id == Dimmer || id == Brighter)
        e.light += id == Dimmer ? -10 : 10;
    else if (id == TurnPhoto)
        e.turns = (e.turns + (e.flip ? 3 : 1)) % 4;
    else if (id == FlipPhoto)
        e.flip = !e.flip;
    else if (id == CropPhoto)
        e.crop = (e.crop + 1) % 5;
    else if (id == LessContrast || id == MoreContrast)
        e.contrast += id == LessContrast ? -10 : 10;
    else if (id == LessColor || id == MoreColor)
        e.saturation += id == LessColor ? -10 : 10;
    else if (id == ToggleGray)
        e.gray = !e.gray;
    else if (id == RemoveImage)
        e.layer = 0;
    else if (id == Fade || id == Boost)
        e.opacity += id == Fade ? -10 : 10;
    else if (id == PrevMode || id == NextMode) {
        do {
            e.mode += id == PrevMode ? -1 : 1;
            if (e.mode < 1)
                e.mode = 33;
            if (e.mode > 33)
                e.mode = 1;
        } while (!names[e.mode][0]);
    } else
        return;
    if (cursor == 32) {
        memmove(history, history + 1, 32 * sizeof *history);
        cursor--;
    }
    history[++cursor] = e;
    last = cursor;
    before = 0;
    update("Save PNG keeps transparency. JPEG and BMP use a white background.");
}
static void command(int id) {
    if (busy)
        return;
    busy = 1;
    change(id);
    busy = 0;
}
int main(void) {
    if (!LabBeginSized("NativePhoto", &windowWidth, &windowHeight, 596, 386, menu))
        return 1;
    extraX = windowWidth - 596;
    extraY = windowHeight - 386;
    viewWidth = 400 + extraX;
    viewHeight = 240 + extraY;
    SetRect(&bounds, 0, 0, viewWidth, viewHeight);
    if (NewGWorld(&preview, 32, &bounds, NULL, NULL, 0))
        return 1;
    if (extraX && !LabButton(SaveBMP, "Save BMP...", 432, 414, 140))
        return 1;
    if (!LabButton(OpenBase, "Open Photo...", 12, 10, 110) ||
        !LabButton(AddImage, "Add Layer...", 130, 10, 108) ||
        !LabButton(SaveImage, "Save PNG...", 246, 10, 110) ||
        !LabButton(UndoEdit, "Undo", 364 + extraX, 10, 66) ||
        !LabButton(RedoEdit, "Redo", 438 + extraX, 10, 66) ||
        !LabButton(ShowBase, "Original", 512 + extraX, 10, 72) ||
        !LabButton(Dimmer, "-", 428 + extraX, 68, 74) ||
        !LabButton(Brighter, "+", 510 + extraX, 68, 74) ||
        !LabButton(LessContrast, "-", 428 + extraX, 121, 74) ||
        !LabButton(MoreContrast, "+", 510 + extraX, 121, 74) ||
        !LabButton(LessColor, "-", 428 + extraX, 174, 74) ||
        !LabButton(MoreColor, "+", 510 + extraX, 174, 74) ||
        !LabButton(PrevMode, "Previous", 428 + extraX, 245, 74) ||
        !LabButton(NextMode, "Next", 510 + extraX, 245, 74) ||
        !LabButton(Fade, "-", 428 + extraX, 302, 74) ||
        !LabButton(Boost, "+", 510 + extraX, 302, 74) ||
        !LabButton(TurnPhoto, "Rotate", 12, 318 + extraY, 72) ||
        !LabButton(FlipPhoto, "Flip", 90, 318 + extraY, 56) ||
        !LabButton(CropPhoto, "Crop Off", 152, 318 + extraY, 94) ||
        !LabButton(ToggleGray, "Grayscale", 252, 318 + extraY, 100) ||
        !LabButton(ResetEdit, "Reset", 358, 318 + extraY, 60) ||
        !LabButton(SaveJPEG, "Save JPEG...", extraX ? 364 : 428, extraX ? 10 : 334,
                   extraX ? 110 : 156))
        return 1;
    syncControls("Open a JPEG, PNG or BMP to begin. All edits run on this Mac.");
    LabRun((LabActions){.paint = drawEditor, .command = command});
    return 0;
}
