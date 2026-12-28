#include "SheepHybridCanvas.h"

#include <string.h>

static int valid_dims(uint32_t width, uint32_t height)
{
    /* QuickDraw Rect coordinates are signed 16-bit integers and PixMap.rowBytes is 14-bit. */
    if (width == 0u || height == 0u || width > 4095u || height > 0x7FFFu) {
        return 0;
    }
    if (width > (0x7FFFFFFFu / 4u)) {
        return 0;
    }
    return 1;
}

static GWorldPtr alloc_gworld_32(uint32_t width, uint32_t height)
{
    Rect bounds;
    GWorldPtr gw = NULL;
    QDErr err;

    bounds.top = 0;
    bounds.left = 0;
    bounds.bottom = (short)height;
    bounds.right = (short)width;

    err = NewGWorld(&gw, 32, &bounds, NULL, NULL, 0);
    if (err != noErr || !gw) {
        if (gw) {
            DisposeGWorld(gw);
        }
        return NULL;
    }
    return gw;
}

int SheepHybridCanvasInit(SheepHybridCanvas *c, uint32_t width, uint32_t height)
{
    GWorldPtr gw;

    if (!c || !valid_dims(width, height)) {
        return 0;
    }
    memset(c, 0, sizeof(*c));
    gw = alloc_gworld_32(width, height);
    if (!gw) {
        return 0;
    }
    c->gworld = gw;
    c->width = width;
    c->height = height;
    c->last_seq = 0u;
    c->surface_gen = 0u;
    return 1;
}

int SheepHybridCanvasResize(SheepHybridCanvas *c, uint32_t width, uint32_t height)
{
    GWorldPtr new_gw;

    if (!c || !valid_dims(width, height)) {
        return 0;
    }
    if (c->gworld && c->width == width && c->height == height) {
        return 1;
    }
    new_gw = alloc_gworld_32(width, height);
    if (!new_gw) {
        return 0;
    }
    if (c->gworld) {
        DisposeGWorld(c->gworld);
    }
    c->gworld = new_gw;
    c->width = width;
    c->height = height;
    c->last_seq = 0u;
    return 1;
}

int SheepHybridCanvasBlit(
    const SheepHybridCanvas *c,
    GrafPtr dst_port,
    const Rect *dst_rect)
{
    PixMapHandle pm;
    GrafPtr saved_port;
    RGBColor saved_fg, saved_bg;
    Rect src_rect;

    if (!c || !c->gworld || !dst_port || !dst_rect) {
        return 0;
    }
    pm = GetGWorldPixMap(c->gworld);
    if (!pm || !LockPixels(pm)) {
        return 0;
    }

    src_rect.top = 0;
    src_rect.left = 0;
    src_rect.bottom = (short)c->height;
    src_rect.right = (short)c->width;

    GetPort(&saved_port);
    SetPort(dst_port);
    GetForeColor(&saved_fg);
    GetBackColor(&saved_bg);
    /* Reset fore/back colors so CopyBits does not colorize a 32-bit image. */
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits(&((GrafPtr)c->gworld)->portBits,
             &dst_port->portBits,
             &src_rect, dst_rect, srcCopy, NULL);
    RGBForeColor(&saved_fg);
    RGBBackColor(&saved_bg);
    SetPort(saved_port);

    UnlockPixels(pm);
    return 1;
}

int SheepHybridCanvasAcquireAndBlit(
    SheepHybridCanvas *c,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    GrafPtr dst_port,
    const Rect *dst_rect,
    int *out_updated)
{
    PixMapHandle pm;
    Ptr base;
    uint32_t rowbytes;
    uint32_t new_seq = 0u;
    uint32_t out_w = 0u;
    uint32_t out_h = 0u;
    int updated = 0;
    int ok;

    if (out_updated) {
        *out_updated = 0;
    }
    if (!c || !c->gworld || !s || !tr || !dst_port || !dst_rect) {
        return 0;
    }
    if (!valid_dims(c->width, c->height)) {
        return 0;
    }

    pm = GetGWorldPixMap(c->gworld);
    if (!pm || !LockPixels(pm)) {
        return 0;
    }
    base = GetPixBaseAddr(pm);
    rowbytes = (uint32_t)((unsigned short)(*pm)->rowBytes & 0x3FFFu);
    if (!base || rowbytes < c->width * 4u) {
        UnlockPixels(pm);
        return 0;
    }

    ok = SheepHybridSurfaceAcquire(
        s, tr, c->surface_gen,
        (uint8_t *)base, rowbytes,
        c->width, c->height, c->last_seq,
        &new_seq, &out_w, &out_h, &updated);
    UnlockPixels(pm);

    if (!ok) {
        return 0;
    }
    if (updated && (out_w != c->width || out_h != c->height)) {
        return 0;
    }
    if (updated) {
        c->last_seq = new_seq;
    }
    if (out_updated) {
        *out_updated = updated;
    }
    return SheepHybridCanvasBlit(c, dst_port, dst_rect);
}

void SheepHybridCanvasDispose(SheepHybridCanvas *c)
{
    if (!c) {
        return;
    }
    if (c->gworld) {
        DisposeGWorld(c->gworld);
        c->gworld = NULL;
    }
    c->width = 0u;
    c->height = 0u;
    c->last_seq = 0u;
    c->surface_gen = 0u;
}
