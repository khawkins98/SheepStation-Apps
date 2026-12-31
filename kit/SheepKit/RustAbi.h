/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Native Rust PowerPC ABI contract for SheepKit and Classic Mac OS Toolbox calls.
 *
 * Boundary rules:
 *   1. Public SheepKit/Toolbox FFI crosses extern "C" exclusively through scalars
 *      and explicit pointers (no by-value aggregate parameters or returns).
 *   2. Classic Toolbox records use mac68k 2-byte packing (#pragma pack(push, 2)
 *      in C / #[repr(C, packed(2))] in Rust) verified at compile time with
 *      _Static_assert / const assert! and checked at boundary entry via
 *      SheepLayoutDesc before dereferencing.
 *   3. Classic Memory Manager GlobalAlloc hooks (NewPtr/DisposePtr) run only on
 *      the application thread; never allocate from MP tasks, and never hold raw
 *      pointers into movable Classic Handles across calls that move memory.
 *   4. Rust builds use panic = "abort", routing panics to ExitToShell(). That is
 *      only allowed on the application thread. A crate that MP tasks run must
 *      end its panic another way; see sheep_batch_abort in SheepBatchImage.c.
 */
#ifndef SHEEP_KIT_RUST_ABI_H
#define SHEEP_KIT_RUST_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifndef SHEEP_ABI_HOST_TEST
#include <Multiverse.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifdef SHEEP_ABI_HOST_TEST
#pragma pack(push, 2)
typedef struct Point {
    int16_t v;
    int16_t h;
} Point;

typedef struct Rect {
    int16_t top;
    int16_t left;
    int16_t bottom;
    int16_t right;
} Rect;

typedef struct RGBColor {
    uint16_t red;
    uint16_t green;
    uint16_t blue;
} RGBColor;

typedef struct EventRecord {
    uint16_t what;
    uint32_t message;
    uint32_t when;
    Point where;
    uint16_t modifiers;
} EventRecord;

typedef struct FSSpec {
    int16_t vRefNum;
    int32_t parID;
    uint8_t name[64];
} FSSpec;

typedef struct CInfoPBRec {
    uint16_t raw_words[54];
} CInfoPBRec;

typedef struct HParamBlockRec {
    uint16_t raw_words[61];
} HParamBlockRec;
#pragma pack(pop)
#endif

#ifdef __cplusplus
#define SHEEP_ABI_STATIC_ASSERT static_assert
#else
#define SHEEP_ABI_STATIC_ASSERT _Static_assert
#endif

/* Exact mac68k ABI layout invariants verified against Retro68 Multiverse.h. */
SHEEP_ABI_STATIC_ASSERT(sizeof(Point) == 4 && _Alignof(Point) == 2, "Point size/align");
SHEEP_ABI_STATIC_ASSERT(offsetof(Point, v) == 0 && offsetof(Point, h) == 2, "Point offsets");

SHEEP_ABI_STATIC_ASSERT(sizeof(Rect) == 8 && _Alignof(Rect) == 2, "Rect size/align");
SHEEP_ABI_STATIC_ASSERT(offsetof(Rect, top) == 0 && offsetof(Rect, left) == 2 &&
                        offsetof(Rect, bottom) == 4 && offsetof(Rect, right) == 6,
                        "Rect offsets");

SHEEP_ABI_STATIC_ASSERT(sizeof(RGBColor) == 6 && _Alignof(RGBColor) == 2, "RGBColor size/align");
SHEEP_ABI_STATIC_ASSERT(offsetof(RGBColor, red) == 0 && offsetof(RGBColor, green) == 2 &&
                        offsetof(RGBColor, blue) == 4,
                        "RGBColor offsets");

SHEEP_ABI_STATIC_ASSERT(sizeof(EventRecord) == 16 && _Alignof(EventRecord) == 2,
                        "EventRecord size/align");
SHEEP_ABI_STATIC_ASSERT(offsetof(EventRecord, what) == 0 &&
                        offsetof(EventRecord, message) == 2 &&
                        offsetof(EventRecord, when) == 6 &&
                        offsetof(EventRecord, where) == 10 &&
                        offsetof(EventRecord, modifiers) == 14,
                        "EventRecord offsets");

SHEEP_ABI_STATIC_ASSERT(sizeof(FSSpec) == 70 && _Alignof(FSSpec) == 2, "FSSpec size/align");
SHEEP_ABI_STATIC_ASSERT(offsetof(FSSpec, vRefNum) == 0 &&
                        offsetof(FSSpec, parID) == 2 &&
                        offsetof(FSSpec, name) == 6,
                        "FSSpec offsets");

SHEEP_ABI_STATIC_ASSERT(sizeof(CInfoPBRec) == 108 && _Alignof(CInfoPBRec) == 2,
                        "CInfoPBRec size/align");
SHEEP_ABI_STATIC_ASSERT(sizeof(HParamBlockRec) == 122 && _Alignof(HParamBlockRec) == 2,
                        "HParamBlockRec size/align");

#ifndef SHEEP_ABI_HOST_TEST
SHEEP_ABI_STATIC_ASSERT(offsetof(CInfoPBRec, hFileInfo.ioNamePtr) == 18 &&
                        offsetof(CInfoPBRec, hFileInfo.ioFDirIndex) == 28 &&
                        offsetof(CInfoPBRec, hFileInfo.ioDirID) == 48,
                        "CInfoPBRec offsets");
SHEEP_ABI_STATIC_ASSERT(offsetof(HParamBlockRec, volumeParam.ioNamePtr) == 18 &&
                        offsetof(HParamBlockRec, volumeParam.ioVRefNum) == 22 &&
                        offsetof(HParamBlockRec, volumeParam.ioVolIndex) == 28,
                        "HParamBlockRec offsets");
#endif

enum {
    SHEEP_ABI_OK = 0,
    SHEEP_ABI_ERR_ARG = -1,
    SHEEP_ABI_ERR_OOM = -2,
    SHEEP_ABI_ERR_LAYOUT_MISMATCH = -3,
    SHEEP_ABI_ERR_VERIFY = -4
};

enum {
    SHEEP_LAYOUT_MAGIC = 0x534C4159u, /* 'SLAY' */
    SHEEP_BUNDLE_MAGIC = 0x53424E44u  /* 'SBND' */
};

typedef enum SheepLayoutKind {
    kSheepLayoutPoint = 1,
    kSheepLayoutRect = 2,
    kSheepLayoutRGBColor = 3,
    kSheepLayoutEventRecord = 4,
    kSheepLayoutFSSpec = 5,
    kSheepLayoutCInfoPBRec = 6,
    kSheepLayoutHParamBlockRec = 7
} SheepLayoutKind;

typedef struct SheepLayoutDesc {
    uint32_t magic;
    uint32_t kind;
    uint32_t size;
    uint32_t align;
    uint32_t field_count;
    uint32_t offsets[8];
} SheepLayoutDesc;

SHEEP_ABI_STATIC_ASSERT(sizeof(SheepLayoutDesc) == 52 && _Alignof(SheepLayoutDesc) == 4,
                        "SheepLayoutDesc layout");

/* Explicit >=32B cross-ABI record using only fixed-width <=32-bit fields so C
   (32-bit aligned 64-bit) and Rust (64-bit aligned u64) never diverge. */
typedef struct SheepAbiBundle {
    uint32_t magic;
    uint32_t seq;
    uint32_t checksum;
    uint32_t flags;
    int32_t x;
    int32_t y;
    uint32_t stamp_hi;
    uint32_t stamp_lo;
    uint8_t label[16];
} SheepAbiBundle;

SHEEP_ABI_STATIC_ASSERT(sizeof(SheepAbiBundle) == 48 && _Alignof(SheepAbiBundle) == 4,
                        "SheepAbiBundle layout");
SHEEP_ABI_STATIC_ASSERT(offsetof(SheepAbiBundle, stamp_hi) == 24 &&
                        offsetof(SheepAbiBundle, stamp_lo) == 28 &&
                        offsetof(SheepAbiBundle, label) == 32,
                        "SheepAbiBundle offsets");

#undef SHEEP_ABI_STATIC_ASSERT

/* Populate a SheepLayoutDesc from C's authoritative compile-time layout. */
int32_t sheep_abi_fill_layout_desc(uint32_t kind, SheepLayoutDesc *out_desc);

/* Scalar and explicit-pointer C shims over Classic Toolbox operations. */
uint8_t sheep_tb_pt_in_rect(const Point *pt, const Rect *r);
void sheep_tb_set_rect(Rect *r, int16_t left, int16_t top, int16_t right, int16_t bottom);
void sheep_tb_offset_rect(Rect *r, int16_t dh, int16_t dv);
uint32_t sheep_tb_tick_count(void);
int32_t sheep_tb_event_inspect(const EventRecord *ev, uint16_t *out_what,
                               uint32_t *out_when, Point *out_where);
int32_t sheep_tb_fsspec_inspect(const FSSpec *spec, int16_t *out_vref,
                                int32_t *out_par_id, uint8_t *out_name_len);

/* Classic Memory Manager / host runtime hooks (application thread only). */
void *sheep_rt_alloc(unsigned long size, unsigned long align);
void sheep_rt_free(void *ptr);
void sheep_rt_abort(void);

unsigned long sheep_rt_alloc_calls(void);
unsigned long sheep_rt_live_allocs(void);
unsigned long sheep_rt_live_bytes(void);
unsigned long sheep_rt_slot_overflows(void);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_KIT_RUST_ABI_H */
