/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Classic Mac OS application-thread runtime and Toolbox C shims for native Rust
 * crates linked via kit/SheepKit/RustAbi.h.
 */
#include "RustAbi.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    kMaxRustAllocBytes = 1024UL * 1024UL,
    kMaxRustAllocAlign = 16UL,
    kTrackedSlots = 128
};

typedef struct RustAllocSlot {
    void *ptr;
    unsigned long bytes;
} RustAllocSlot;

static unsigned long g_alloc_calls = 0UL;
static unsigned long g_live_allocs = 0UL;
static unsigned long g_live_bytes = 0UL;
static unsigned long g_slot_overflows = 0UL;
static RustAllocSlot g_slots[kTrackedSlots];

/* AIX/XCOFF codegen lowers LLVM memory intrinsics to triple-underscore helpers
   that Retro68's newlib/InterfaceLib does not export. */
void *___memcpy(void *dst, const void *src, size_t n);
void *___memmove(void *dst, const void *src, size_t n);
void *___memset(void *dst, int c, size_t n);
int ___memcmp(const void *a, const void *b, size_t n);
void ___bzero(void *dst, size_t n);

void *___memcpy(void *dst, const void *src, size_t n)
{
    return memcpy(dst, src, n);
}

void *___memmove(void *dst, const void *src, size_t n)
{
    return memmove(dst, src, n);
}

void *___memset(void *dst, int c, size_t n)
{
    return memset(dst, c, n);
}

int ___memcmp(const void *a, const void *b, size_t n)
{
    return memcmp(a, b, n);
}

void ___bzero(void *dst, size_t n)
{
    memset(dst, 0, n);
}

static int track_alloc(void *ptr, unsigned long size)
{
    for (size_t i = 0; i < kTrackedSlots; ++i) {
        if (g_slots[i].ptr == NULL) {
            g_slots[i].ptr = ptr;
            g_slots[i].bytes = size;
            g_live_bytes += size;
            return 1;
        }
    }
    ++g_slot_overflows;
    return 0;
}

static void untrack_alloc(void *ptr)
{
    for (size_t i = 0; i < kTrackedSlots; ++i) {
        if (g_slots[i].ptr == ptr) {
            if (g_live_bytes >= g_slots[i].bytes) {
                g_live_bytes -= g_slots[i].bytes;
            }
            g_slots[i].ptr = NULL;
            g_slots[i].bytes = 0UL;
            return;
        }
    }
}

void *sheep_rt_alloc(unsigned long size, unsigned long align)
{
    Ptr p;

    if (size == 0UL || align == 0UL || align > kMaxRustAllocAlign ||
        (align & (align - 1UL)) != 0UL || size > kMaxRustAllocBytes) {
        return NULL;
    }

    /* Classic Mac OS Memory Manager calls belong solely on the application thread. */
    p = NewPtr((Size)size);
    if (p == NULL) {
        return NULL;
    }
    if ((((uintptr_t)p) & (uintptr_t)(align - 1UL)) != 0u) {
        DisposePtr(p);
        return NULL;
    }
    if (!track_alloc((void *)p, size)) {
        DisposePtr(p);
        return NULL;
    }

    ++g_alloc_calls;
    ++g_live_allocs;
    return (void *)p;
}

void sheep_rt_free(void *ptr)
{
    if (ptr != NULL) {
        untrack_alloc(ptr);
        DisposePtr((Ptr)ptr);
        if (g_live_allocs > 0UL) {
            --g_live_allocs;
        }
    }
}

void sheep_rt_abort(void)
{
    ExitToShell();
    for (;;) {
    }
}

unsigned long sheep_rt_alloc_calls(void)
{
    return g_alloc_calls;
}

unsigned long sheep_rt_live_allocs(void)
{
    return g_live_allocs;
}

unsigned long sheep_rt_live_bytes(void)
{
    return g_live_bytes;
}

unsigned long sheep_rt_slot_overflows(void)
{
    return g_slot_overflows;
}

int32_t sheep_abi_fill_layout_desc(uint32_t kind, SheepLayoutDesc *out_desc)
{
    if (out_desc == NULL) {
        return SHEEP_ABI_ERR_ARG;
    }
    memset(out_desc, 0, sizeof(*out_desc));
    out_desc->magic = SHEEP_LAYOUT_MAGIC;
    out_desc->kind = kind;

    switch ((SheepLayoutKind)kind) {
    case kSheepLayoutPoint:
        out_desc->size = (uint32_t)sizeof(Point);
        out_desc->align = (uint32_t)_Alignof(Point);
        out_desc->field_count = 2u;
        out_desc->offsets[0] = (uint32_t)offsetof(Point, v);
        out_desc->offsets[1] = (uint32_t)offsetof(Point, h);
        return SHEEP_ABI_OK;
    case kSheepLayoutRect:
        out_desc->size = (uint32_t)sizeof(Rect);
        out_desc->align = (uint32_t)_Alignof(Rect);
        out_desc->field_count = 4u;
        out_desc->offsets[0] = (uint32_t)offsetof(Rect, top);
        out_desc->offsets[1] = (uint32_t)offsetof(Rect, left);
        out_desc->offsets[2] = (uint32_t)offsetof(Rect, bottom);
        out_desc->offsets[3] = (uint32_t)offsetof(Rect, right);
        return SHEEP_ABI_OK;
    case kSheepLayoutRGBColor:
        out_desc->size = (uint32_t)sizeof(RGBColor);
        out_desc->align = (uint32_t)_Alignof(RGBColor);
        out_desc->field_count = 3u;
        out_desc->offsets[0] = (uint32_t)offsetof(RGBColor, red);
        out_desc->offsets[1] = (uint32_t)offsetof(RGBColor, green);
        out_desc->offsets[2] = (uint32_t)offsetof(RGBColor, blue);
        return SHEEP_ABI_OK;
    case kSheepLayoutEventRecord:
        out_desc->size = (uint32_t)sizeof(EventRecord);
        out_desc->align = (uint32_t)_Alignof(EventRecord);
        out_desc->field_count = 5u;
        out_desc->offsets[0] = (uint32_t)offsetof(EventRecord, what);
        out_desc->offsets[1] = (uint32_t)offsetof(EventRecord, message);
        out_desc->offsets[2] = (uint32_t)offsetof(EventRecord, when);
        out_desc->offsets[3] = (uint32_t)offsetof(EventRecord, where);
        out_desc->offsets[4] = (uint32_t)offsetof(EventRecord, modifiers);
        return SHEEP_ABI_OK;
    case kSheepLayoutFSSpec:
        out_desc->size = (uint32_t)sizeof(FSSpec);
        out_desc->align = (uint32_t)_Alignof(FSSpec);
        out_desc->field_count = 3u;
        out_desc->offsets[0] = (uint32_t)offsetof(FSSpec, vRefNum);
        out_desc->offsets[1] = (uint32_t)offsetof(FSSpec, parID);
        out_desc->offsets[2] = (uint32_t)offsetof(FSSpec, name);
        return SHEEP_ABI_OK;
    case kSheepLayoutCInfoPBRec:
        out_desc->size = (uint32_t)sizeof(CInfoPBRec);
        out_desc->align = (uint32_t)_Alignof(CInfoPBRec);
        out_desc->field_count = 3u;
        out_desc->offsets[0] = (uint32_t)offsetof(CInfoPBRec, hFileInfo.ioNamePtr);
        out_desc->offsets[1] = (uint32_t)offsetof(CInfoPBRec, hFileInfo.ioFDirIndex);
        out_desc->offsets[2] = (uint32_t)offsetof(CInfoPBRec, hFileInfo.ioDirID);
        return SHEEP_ABI_OK;
    case kSheepLayoutHParamBlockRec:
        out_desc->size = (uint32_t)sizeof(HParamBlockRec);
        out_desc->align = (uint32_t)_Alignof(HParamBlockRec);
        out_desc->field_count = 3u;
        out_desc->offsets[0] = (uint32_t)offsetof(HParamBlockRec, volumeParam.ioNamePtr);
        out_desc->offsets[1] = (uint32_t)offsetof(HParamBlockRec, volumeParam.ioVRefNum);
        out_desc->offsets[2] = (uint32_t)offsetof(HParamBlockRec, volumeParam.ioVolIndex);
        return SHEEP_ABI_OK;
    default:
        return SHEEP_ABI_ERR_ARG;
    }
}

uint8_t sheep_tb_pt_in_rect(const Point *pt, const Rect *r)
{
    if (pt == NULL || r == NULL) {
        return 0u;
    }
    return PtInRect(*pt, r) ? 1u : 0u;
}

void sheep_tb_set_rect(Rect *r, int16_t left, int16_t top, int16_t right, int16_t bottom)
{
    if (r != NULL) {
        SetRect(r, left, top, right, bottom);
    }
}

void sheep_tb_offset_rect(Rect *r, int16_t dh, int16_t dv)
{
    if (r != NULL) {
        OffsetRect(r, dh, dv);
    }
}

uint32_t sheep_tb_tick_count(void)
{
    return (uint32_t)TickCount();
}

int32_t sheep_tb_event_inspect(const EventRecord *ev, uint16_t *out_what,
                               uint32_t *out_when, Point *out_where)
{
    if (ev == NULL) {
        return SHEEP_ABI_ERR_ARG;
    }
    if (out_what != NULL) {
        *out_what = (uint16_t)ev->what;
    }
    if (out_when != NULL) {
        *out_when = (uint32_t)ev->when;
    }
    if (out_where != NULL) {
        *out_where = ev->where;
    }
    return SHEEP_ABI_OK;
}

int32_t sheep_tb_fsspec_inspect(const FSSpec *spec, int16_t *out_vref,
                                int32_t *out_par_id, uint8_t *out_name_len)
{
    if (spec == NULL) {
        return SHEEP_ABI_ERR_ARG;
    }
    if (out_vref != NULL) {
        *out_vref = (int16_t)spec->vRefNum;
    }
    if (out_par_id != NULL) {
        *out_par_id = (int32_t)spec->parID;
    }
    if (out_name_len != NULL) {
        *out_name_len = (uint8_t)spec->name[0];
    }
    return SHEEP_ABI_OK;
}
