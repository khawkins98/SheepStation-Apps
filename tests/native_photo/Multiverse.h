/* Host stand-ins for the calls NativePhoto makes. Drawing does nothing. The
   test supplies the file and dialog calls it checks. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* The real LabSave.h checks PowerPC record layouts. Its two helpers are below. */
#define SHEEP_LAB_SAVE_H
typedef int16_t OSErr;
typedef int32_t LONGINT;
typedef uint32_t OSType;
typedef unsigned char Str255[256];
typedef char *Ptr;
typedef struct { short v, h; } Point;
typedef struct { short top, left, bottom, right; } Rect;
typedef struct RGBColor { unsigned short red, green, blue; } RGBColor;
typedef struct { short rowBytes; Ptr base; } PixMap, BitMap, *PixMapPtr, **PixMapHandle;
typedef struct { BitMap portBits; } GrafPort, *GrafPtr, *WindowPtr;
typedef struct { PixMapPtr map; } GWorld, *GWorldPtr;
typedef struct { short vRefNum; unsigned char name[64]; } FSSpec;
typedef struct { uint32_t dialogOptionFlags; Str255 windowTitle, savedFileName; } NavDialogOptions;
typedef struct { int validRecord, replacing; } NavReplyRecord;
typedef struct { NavReplyRecord api; } LabReply;
enum {
    noErr, ioErr = -36, dupFNErr = -48, paramErr = -50, memFullErr = -108, userCanceledErr = -128,
    fsRdPerm = 1, fsWrPerm, smSystemScript = -1, bold = 1, srcCopy = 0, whiteColor = 30, blackColor = 33
};
#define RGBForeColor(c) ((void)(c))
#define PaintRect(r) ((void)(r))
#define MoveTo(x, y) ((void)(x), (void)(y))
#define DrawText(s, at, n) ((void)(s), (void)(n))
#define TextWidth(s, at, n) ((void)(s), 6 * (n))
#define TextFont(n) ((void)(n))
#define TextSize(n) ((void)(n))
#define TextFace(n) ((void)(n))
#define PlotIconID(r, a, t, id) ((void)(r), 1)
#define ForeColor(c) ((void)(c))
#define BackColor(c) ((void)(c))
#define CopyBits(from, to, a, b, mode, mask) ((void)(from), (void)(to), (void)(a), (void)(b))
#define GetPort(p) ((void)(*(p) = NULL))
#define SetPort(p) ((void)(p))
#define LockPixels(map) ((void)(map), 1)
#define UnlockPixels(map) ((void)(map))
#define GetPixBaseAddr(m) ((*(m))->base)
#define GetGWorldPixMap(world) (&(world)->map)
#define DisposeGWorld(world) ((void)(world))
#define NavGetDefaultDialogOptions(o) ((void)(o), noErr)
#define NavDisposeReply(r) ((void)(r))
#define NavCompleteSave(r, how) ((void)(r), noErr)
static inline void SetRect(Rect *r, int left, int top, int right, int bottom) {
    *r = (Rect){top, left, bottom, right};
}
static inline void LabPString(Str255 out, const char *s) {
    out[0] = strlen(s);
    memcpy(out + 1, s, out[0]);
}
