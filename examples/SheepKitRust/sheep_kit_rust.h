/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHEEP_KIT_RUST_H
#define SHEEP_KIT_RUST_H

#include "RustAbi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t (*SheepRustTransformFn)(uint32_t idx, const Point *pt, RGBColor *out_color);
typedef int32_t (*SheepCAccumCb)(uint32_t step, const SheepAbiBundle *bundle, Rect *io_rect,
                                 void *ctx);

uint32_t sheep_abi_scalar_fold(uint32_t a, int32_t b, uint64_t c, int64_t d,
                               uint64_t *out_u64, int64_t *out_i64);

uint32_t sheep_abi_interleaved_fp(
    uint32_t i0, double f0, uint32_t i1, double f1,
    uint32_t i2, double f2, uint32_t i3, double f3,
    uint32_t i4, double f4, uint32_t i5, double f5,
    uint32_t i6, double f6, uint32_t i7, double f7,
    uint32_t i8, double f8, uint32_t i9, double f9,
    uint32_t i10, double f10, uint32_t i11, double f11,
    uint32_t i12, double f12, uint32_t i13, double f13,
    uint32_t i14, double f14, uint32_t i15, double f15,
    double *out_fp_sum, uint64_t *out_tag);

uint32_t sheep_c_interleaved_fp_sink(
    uint32_t i0, double f0, uint32_t i1, double f1,
    uint32_t i2, double f2, uint32_t i3, double f3,
    uint32_t i4, double f4, uint32_t i5, double f5,
    uint32_t i6, double f6, uint32_t i7, double f7,
    uint32_t i8, double f8, uint32_t i9, double f9,
    uint32_t i10, double f10, uint32_t i11, double f11,
    uint32_t i12, double f12, uint32_t i13, double f13,
    uint32_t i14, double f14, uint32_t i15, double f15,
    double *out_fp_sum, uint64_t *out_tag);

uint32_t sheep_abi_interleaved_fp_rust_to_c(uint32_t cycle, double *out_fp_sum, uint64_t *out_tag);

int32_t sheep_abi_point_shim_probe(const Rect *r, const Point *hit_pt, const Point *miss_pt,
                                   uint8_t *out_hit, uint8_t *out_miss);

int32_t sheep_abi_fill_bundle(uint32_t seq, int32_t x, int32_t y, uint64_t stamp,
                              const uint8_t *label, uint32_t label_len,
                              SheepAbiBundle *out_bundle);

int32_t sheep_abi_roundtrip_event_fsspec(const SheepLayoutDesc *ev_desc, EventRecord *ev,
                                         const SheepLayoutDesc *fs_desc, FSSpec *fs,
                                         uint32_t *out_digest);

SheepRustTransformFn sheep_abi_get_rust_callback(void);

int32_t sheep_abi_invoke_c_callback(SheepCAccumCb cb, void *ctx, uint32_t steps,
                                    Rect *io_rect, uint32_t *out_digest);

int32_t sheep_abi_verify_layout(const SheepLayoutDesc *desc);

int32_t sheep_abi_guard_fsspec_update(const SheepLayoutDesc *desc, FSSpec *spec,
                                      int16_t delta_vref, int32_t new_par_id);

int32_t sheep_abi_oom_live_buffer_probe(uint32_t live_len, uint32_t oom_bytes,
                                        uint32_t *out_live_allocs_during,
                                        uint32_t *out_live_allocs_after,
                                        uint32_t *out_live_crc);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_KIT_RUST_H */
