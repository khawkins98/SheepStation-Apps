/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Host unit & differential ABI test driver for kit/SheepKit/RustAbi.h and
 * examples/SheepKitRust (plus pure-C oracle-only mode for Rust-free make test).
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif
#define SHEEP_ABI_HOST_TEST 1

#include "RustAbi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef RUST_ABI_HOST_ORACLE_ONLY
#include "sheep_abi_suite.h"
#endif

enum {
    kMaxHostAllocBytes = 1024UL * 1024UL,
    kMaxHostAllocAlign = 16UL,
    kHostTrackedSlots = 128
};

typedef struct HostAllocSlot {
    void *ptr;
    unsigned long bytes;
} HostAllocSlot;

static unsigned long g_host_alloc_calls = 0UL;
static unsigned long g_host_live_allocs = 0UL;
static unsigned long g_host_live_bytes = 0UL;
static unsigned long g_host_slot_overflows = 0UL;
static HostAllocSlot g_host_slots[kHostTrackedSlots];

void rust_eh_personality(void)
{
    abort();
}

void *sheep_rt_alloc(unsigned long size, unsigned long align)
{
    void *p = NULL;
    size_t req_align;

    if (size == 0UL || align == 0UL || align > kMaxHostAllocAlign ||
        (align & (align - 1UL)) != 0UL || size > kMaxHostAllocBytes) {
        return NULL;
    }
    req_align = (align < sizeof(void *)) ? sizeof(void *) : (size_t)align;
    if (posix_memalign(&p, req_align, (size_t)size) != 0 || p == NULL) {
        return NULL;
    }
    size_t slot = kHostTrackedSlots;
    for (size_t i = 0; i < kHostTrackedSlots; ++i) {
        if (g_host_slots[i].ptr == NULL) {
            slot = i;
            break;
        }
    }
    if (slot == kHostTrackedSlots) {
        ++g_host_slot_overflows;
        free(p);
        return NULL;
    }
    g_host_slots[slot].ptr = p;
    g_host_slots[slot].bytes = size;
    g_host_live_bytes += size;
    ++g_host_alloc_calls;
    ++g_host_live_allocs;
    return p;
}

void sheep_rt_free(void *ptr)
{
    if (ptr != NULL) {
        for (size_t i = 0; i < kHostTrackedSlots; ++i) {
            if (g_host_slots[i].ptr == ptr) {
                if (g_host_live_bytes >= g_host_slots[i].bytes) {
                    g_host_live_bytes -= g_host_slots[i].bytes;
                }
                g_host_slots[i].ptr = NULL;
                g_host_slots[i].bytes = 0UL;
                break;
            }
        }
        free(ptr);
        if (g_host_live_allocs > 0UL) {
            --g_host_live_allocs;
        }
    }
}

void sheep_rt_abort(void)
{
    abort();
}

unsigned long sheep_rt_alloc_calls(void)
{
    return g_host_alloc_calls;
}

unsigned long sheep_rt_live_allocs(void)
{
    return g_host_live_allocs;
}

unsigned long sheep_rt_live_bytes(void)
{
    return g_host_live_bytes;
}

unsigned long sheep_rt_slot_overflows(void)
{
    return g_host_slot_overflows;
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
        out_desc->offsets[0] = 18u;
        out_desc->offsets[1] = 28u;
        out_desc->offsets[2] = 48u;
        return SHEEP_ABI_OK;
    case kSheepLayoutHParamBlockRec:
        out_desc->size = (uint32_t)sizeof(HParamBlockRec);
        out_desc->align = (uint32_t)_Alignof(HParamBlockRec);
        out_desc->field_count = 3u;
        out_desc->offsets[0] = 18u;
        out_desc->offsets[1] = 22u;
        out_desc->offsets[2] = 28u;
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
    return (pt->h >= r->left && pt->h < r->right &&
            pt->v >= r->top && pt->v < r->bottom) ? 1u : 0u;
}

void sheep_tb_set_rect(Rect *r, int16_t left, int16_t top, int16_t right, int16_t bottom)
{
    if (r != NULL) {
        r->left = left;
        r->top = top;
        r->right = right;
        r->bottom = bottom;
    }
}

void sheep_tb_offset_rect(Rect *r, int16_t dh, int16_t dv)
{
    if (r != NULL) {
        r->left = (int16_t)(r->left + dh);
        r->right = (int16_t)(r->right + dh);
        r->top = (int16_t)(r->top + dv);
        r->bottom = (int16_t)(r->bottom + dv);
    }
}

int main(void)
{
    SheepLayoutDesc desc;
    if (sheep_abi_fill_layout_desc(kSheepLayoutFSSpec, &desc) != SHEEP_ABI_OK ||
        desc.size != 70u || desc.align != 2u || desc.offsets[1] != 2u || desc.offsets[2] != 6u) {
        fprintf(stderr, "Layout descriptor self-check failed\n");
        return 1;
    }

#ifdef RUST_ABI_HOST_ORACLE_ONLY
    Point inside = {25, 35};
    Point edge = {50, 50};
    Rect r;
    sheep_tb_set_rect(&r, 10, 10, 50, 50);
    if (sheep_tb_pt_in_rect(&inside, &r) != 1u || sheep_tb_pt_in_rect(&edge, &r) != 0u) {
        fprintf(stderr, "PtInRect host oracle self-check failed\n");
        return 1;
    }
    printf("Host RustAbi.h C oracle check passed\n");
    return 0;
#else
    SheepAbiSuiteResult res;
    for (uint32_t cycle = 1u; cycle <= 2u; ++cycle) {
        abi_run_full_suite(cycle, &res);
        for (unsigned i = 0u; i < 10u; ++i) {
            const SheepAbiProbeEntry *e = &res.entries[i];
            printf("[%s] cycle=%lu %s (%s)\n",
                   e->passed ? "PASS" : "FAIL", (unsigned long)cycle, e->tag, e->detail);
        }
        if (res.fail_count != 0u || res.pass_count != 10u) {
            fprintf(stderr, "Host ABI suite failed (%u failures)\n", res.fail_count);
            return 1;
        }
    }
    if (sheep_rt_live_allocs() != 0UL || sheep_rt_live_bytes() != 0UL ||
        sheep_rt_slot_overflows() != 0UL) {
        fprintf(stderr, "Leaked or overflowed host allocations: live_allocs=%lu live_bytes=%lu overflows=%lu\n",
                sheep_rt_live_allocs(), sheep_rt_live_bytes(), sheep_rt_slot_overflows());
        return 1;
    }
    printf("Host C <-> Rust ABI differential checks passed (calls=%lu)\n",
           sheep_rt_alloc_calls());
    return 0;
#endif
}
