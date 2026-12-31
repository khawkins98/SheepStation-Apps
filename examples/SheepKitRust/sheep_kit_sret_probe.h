/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Isolated sret ABI probe header (4B, 8B, 16B in both C -> Rust and Rust -> C).
 * Deliberately excluded from kit/SheepKit/RustAbi.h so public SheepKit bindings
 * never return or accept aggregates by value.
 */
#ifndef SHEEP_KIT_SRET_PROBE_H
#define SHEEP_KIT_SRET_PROBE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 2)
typedef struct SheepIsolatedS4 {
    int16_t v;
    int16_t h;
} SheepIsolatedS4;

typedef struct SheepIsolatedS8 {
    int16_t top;
    int16_t left;
    int16_t bottom;
    int16_t right;
} SheepIsolatedS8;
#pragma pack(pop)

typedef struct SheepIsolatedS16 {
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
} SheepIsolatedS16;

_Static_assert(sizeof(SheepIsolatedS4) == 4 && _Alignof(SheepIsolatedS4) == 2,
               "SheepIsolatedS4 layout");
_Static_assert(sizeof(SheepIsolatedS8) == 8 && _Alignof(SheepIsolatedS8) == 2,
               "SheepIsolatedS8 layout");
_Static_assert(sizeof(SheepIsolatedS16) == 16 && _Alignof(SheepIsolatedS16) == 4,
               "SheepIsolatedS16 layout");

/* C -> Rust isolated by-value aggregate returns */
SheepIsolatedS4 sheep_isolated_sret4(int16_t v, int16_t h);
SheepIsolatedS8 sheep_isolated_sret8(int16_t top, int16_t left, int16_t bottom, int16_t right);
SheepIsolatedS16 sheep_isolated_sret16(uint32_t seed);

/* Explicit out-pointer baselines */
void sheep_isolated_out4(int16_t v, int16_t h, SheepIsolatedS4 *out);
void sheep_isolated_out8(int16_t top, int16_t left, int16_t bottom, int16_t right,
                         SheepIsolatedS8 *out);
void sheep_isolated_out16(uint32_t seed, SheepIsolatedS16 *out);

/* Rust -> C isolated by-value aggregate returns (defined in C, called by Rust) */
SheepIsolatedS4 sheep_c_sret4(int16_t v, int16_t h);
SheepIsolatedS8 sheep_c_sret8(int16_t top, int16_t left, int16_t bottom, int16_t right);
SheepIsolatedS16 sheep_c_sret16(uint32_t seed);

int32_t sheep_isolated_verify_rust_to_c_sret(uint32_t seed, uint32_t *out_match_mask);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_KIT_SRET_PROBE_H */
