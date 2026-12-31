#ifndef SHEEP_HYBRID_CANVAS_H
#define SHEEP_HYBRID_CANVAS_H

#include "SheepHybrid.h"

#include <Multiverse.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Standalone Classic Mac OS 9 32-bit GWorld helper for Hybrid 1.1 surfaces.
 *
 * Acquires updated frames straight into locked GWorld pixel memory and blits
 * to any QuickDraw GrafPtr via CopyBits(srcCopy). Deliberately free of any
 * UI toolkit or application dependencies.
 */
typedef struct {
    GWorldPtr gworld;
    uint32_t width;
    uint32_t height;
    uint32_t last_seq;
    uint32_t surface_gen;
} SheepHybridCanvas;

/* Allocate a 32-bit GWorld of width x height pixels (returns 1 on success, 0 on failure). */
int SheepHybridCanvasInit(SheepHybridCanvas *c, uint32_t width, uint32_t height);

/* Resize the backing GWorld while preserving the previous GWorld on allocation failure. */
int SheepHybridCanvasResize(SheepHybridCanvas *c, uint32_t width, uint32_t height);

/*
 * Lock pixels, call SheepHybridSurfaceAcquire directly into GetPixBaseAddr,
 * unlock pixels, and blit onto dst_port at dst_rect with srcCopy.
 * Returns 1 on success, 0 on invalid arguments, lock/acquire failure, or size mismatch.
 */
int SheepHybridCanvasAcquireAndBlit(
    SheepHybridCanvas *c,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    GrafPtr dst_port,
    const Rect *dst_rect,
    int *out_updated);

/* Blit the current GWorld contents onto dst_port at dst_rect with srcCopy. */
int SheepHybridCanvasBlit(
    const SheepHybridCanvas *c,
    GrafPtr dst_port,
    const Rect *dst_rect);

/* Dispose the GWorld and reset canvas state. Safe to call repeatedly. */
void SheepHybridCanvasDispose(SheepHybridCanvas *c);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_HYBRID_CANVAS_H */
