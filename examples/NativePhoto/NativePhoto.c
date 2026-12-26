#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include "Image.h"
#include <stdio.h>
#include <stdlib.h>

enum {
    OpenBase = 1,
    AddImage,
    SaveImage,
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
static const LabItem menu[] = {{"Open BMP...", 'O', OpenBase},
                               {"Add Layer...", 'D', AddImage},
                               {"Save BMP Copy...", 'S', SaveImage},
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
static Bitmap base, over;
static BytePixel *sourceData, *layerData;
static EditState history[33], saved;
static int cursor, last, before, busy;
static char filename[64], status[100];
static GWorldPtr preview;
static Rect bounds;
static int same(EditState a, EditState b) {
    return a.light == b.light && a.gray == b.gray && a.layer == b.layer &&
           (!a.layer || (a.mode == b.mode && a.opacity == b.opacity));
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
        if (id == Dimmer)
            on = on && e.light > -100;
        if (id == Brighter)
            on = on && e.light < 100;
        LabEnable(id, on);
    }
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
    int w = base.w, h = base.h;
    if (w > 400 || h > 240) {
        if (w * 240 > h * 400) {
            h = (h * 400 + w / 2) / w;
            w = 400;
        } else {
            w = (w * 240 + h / 2) / h;
            h = 240;
        }
    }
    if (!w)
        w = 1;
    if (!h)
        h = 1;
    EditState e = before ? initialEdit : history[cursor];
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 400; x++) {
            int u = x - (400 - w) / 2, v = y - (240 - h) / 2;
            BytePixel *p = ptr + y * row + x * 4;
            p[0] = 0;
            if (u < 0 || v < 0 || u >= w || v >= h) {
                p[1] = 27;
                p[2] = 36;
                p[3] = 56;
            } else
                editedRGB(base, over, e, (2 * u + 1) * base.w / (2 * w),
                          (2 * v + 1) * base.h / (2 * h), p + 1);
        }
    UnlockPixels(map);
    syncControls(s);
}
static void drawEditor(void) {
    boxFill(0, 0, 596, 354, LabSurface());
    font(12, 0, LabText());
    char line[120];
    if (sourceData) {
        snprintf(line, sizeof line, "%.20s   %d x %d   %s", filename, base.w, base.h,
                 before    ? "Original"
                 : dirty() ? "Edited"
                           : "");
        label(12, 57, line);
        PixMapHandle map = GetGWorldPixMap(preview);
        if (LockPixels(map)) {
            Rect dst;
            SetRect(&dst, 12, 66, 412, 306);
            ForeColor(blackColor);
            BackColor(whiteColor);
            CopyBits((BitMap *)*map, &((GrafPtr)LabWindow())->portBits, &bounds, &dst, srcCopy,
                     NULL);
            UnlockPixels(map);
        }
    } else {
        boxFill(12, 66, 400, 240, 0x1b2438);
        font(14, bold, 0xffffff);
        label(125, 178, "No photograph open");
        font(12, 0, 0xffffff);
        label(90, 203, "Choose Open BMP to load a local file.");
    }
    EditState e = history[cursor];
    font(12, bold, LabText());
    label(428, 57, "Brightness");
    snprintf(line, sizeof line, "%+d", e.light);
    label(542, 57, line);
    label(428, 155, "Layer");
    font(12, 0, LabText());
    label(428, 176, e.layer ? names[e.mode] : "None");
    snprintf(line, sizeof line, "Opacity     %d%%", e.opacity);
    label(428, 237, e.layer ? line : "");
    label(12, 338, status);
}
static OSErr openBitmap(int layer) {
    LabOptions opt = {0};
    LabReply reply = {0};
    GrafPtr port;
    FSSpec file;
    OSErr err = NavGetDefaultDialogOptions(&opt.api);
    if (err)
        return err;
    opt.api.dialogOptionFlags &= ~(1UL << 7);
    LabPString(opt.api.windowTitle, layer ? "Add a BMP of the same size" : "Open 24-bit BMP");
    GetPort(&port);
    err = NavGetFile(NULL, &reply.api, &opt.api, NULL, NULL, NULL, NULL, NULL);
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
    if (!err && (got != n || !readBitmap(data, n, &image)))
        err = paramErr;
    if (!err && !layer && image.channels != 3)
        err = paramErr;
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
static OSErr saveBitmap(void) {
    LabOptions opt = {0};
    LabReply reply = {0};
    GrafPtr port;
    FSSpec file;
    OSErr err = NavGetDefaultDialogOptions(&opt.api);
    if (err)
        return err;
    opt.api.dialogOptionFlags |= 1UL;
    LabPString(opt.api.savedFileName, "Edited.bmp");
    LabPString(opt.api.windowTitle, "Save a new 24-bit BMP");
    GetPort(&port);
    err = NavPutFile(NULL, &reply.api, &opt.api, NULL, 'BMPf', 'NPh9', NULL);
    SetPort(port);
    if (err)
        return err;
    err = !reply.api.validRecord ? userCanceledErr
          : reply.api.replacing  ? dupFNErr
                                 : LabSelection(&reply, &file);
    if (!err) {
        LONGINT n = outputLength(base), count = n;
        BytePixel *out = malloc(n);
        if (!out)
            err = memFullErr;
        else {
            renderBMP(base, over, history[cursor], out);
            err = FSpCreate(&file, 'NPh9', 'BMPf', smSystemScript);
            if (!err) {
                short ref;
                err = FSpOpenDF(&file, fsWrPerm, &ref);
                if (!err) {
                    err = FSWrite(ref, &count, out);
                    OSErr closed = FSClose(ref);
                    if (!err)
                        err = count != n ? ioErr : closed;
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
static int saveCopy(void) {
    OSErr err = saveBitmap();
    if (!err)
        saved = history[cursor];
    syncControls(!err ? "Saved a full-size BMP copy. Your original is unchanged."
                 : err == userCanceledErr ? "Save canceled."
                 : err == dupFNErr        ? "Choose a new name. Existing files are protected."
                                          : "Save failed. Check free memory and disk space.");
    return !err;
}
static int mayLeave(void) {
    if (!dirty())
        return 1;
    int answer = LabAskSave(filename);
    return answer == LabDontSave || (answer == LabSaveFirst && saveCopy());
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
                             : "Choose a 24-bit uncompressed BMP of up to 1,048,576 pixels.");
            return;
        }
        before = 0;
        if (id == OpenBase) {
            update("Adjust the photo or add a same-size BMP as a layer.");
            return;
        }
        e.layer = 1;
        e.mode = over.channels == 4 ? 1 : 9;
        e.opacity = 100;
    } else if (id == SaveImage) {
        saveCopy();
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
    update("Save Copy writes a full-size BMP. Command-Z undoes the last edit.");
}
static void command(int id) {
    if (busy)
        return;
    busy = 1;
    change(id);
    busy = 0;
}
int main(void) {
    if (!LabBegin("NativePhoto", 596, 354, menu))
        return 1;
    SetRect(&bounds, 0, 0, 400, 240);
    if (NewGWorld(&preview, 32, &bounds, NULL, NULL, 0))
        return 1;
    if (!LabButton(OpenBase, "Open BMP...", 12, 10, 110) ||
        !LabButton(AddImage, "Add Layer...", 130, 10, 108) ||
        !LabButton(SaveImage, "Save Copy...", 246, 10, 110) ||
        !LabButton(UndoEdit, "Undo", 364, 10, 66) || !LabButton(RedoEdit, "Redo", 438, 10, 66) ||
        !LabButton(ShowBase, "Original", 512, 10, 72) || !LabButton(Dimmer, "-", 428, 68, 74) ||
        !LabButton(Brighter, "+", 510, 68, 74) ||
        !LabButton(ToggleGray, "Grayscale", 428, 102, 156) ||
        !LabButton(PrevMode, "Previous", 428, 185, 74) ||
        !LabButton(NextMode, "Next", 510, 185, 74) || !LabButton(Fade, "-", 428, 246, 74) ||
        !LabButton(Boost, "+", 510, 246, 74) || !LabButton(ResetEdit, "Reset", 428, 284, 156))
        return 1;
    syncControls("Open an uncompressed 24-bit BMP to begin.");
    LabRun((LabActions){.paint = drawEditor, .command = command});
    return 0;
}
