/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Isolated sret ABI probe header. Deliberately excluded from kit/SheepKit/RustAbi.h
 * so public SheepKit bindings never return or accept aggregates by value.
 */
#ifndef SHEEP_KIT_SRET_PROBE_H
#define SHEEP_KIT_SRET_PROBE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SheepIsolatedS16 {
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;
} SheepIsolatedS16;

_Static_assert(sizeof(SheepIsolatedS16) == 16 && _Alignof(SheepIsolatedS16) == 4,
               "SheepIsolatedS16 layout");

SheepIsolatedS16 sheep_isolated_sret16(uint32_t seed);
void sheep_isolated_out16(uint32_t seed, SheepIsolatedS16 *out);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_KIT_SRET_PROBE_H */
