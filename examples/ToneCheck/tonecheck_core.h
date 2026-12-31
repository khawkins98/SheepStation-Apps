#ifndef TONECHECK_CORE_H
#define TONECHECK_CORE_H

#include "SheepHybrid.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ToneCheck application constants (transport lives in kit/SheepHybrid). */
#define TC_APP_OP_SET_TONE    1u
#define TC_TILE_WIDTH         SH_TILE_SIZE
#define TC_TILE_HEIGHT        SH_TILE_SIZE
#define TC_TILE_BYTES         SH_TILE_RGBA8_BYTES
#define TC_IDLE_POLL_BUDGET   SH_IDLE_BYTE_BUDGET
#define TC_MAX_INFLIGHT_TILES SH_TILE_MAX_INFLIGHT
#define TC_DEFAULT_TONE       2u
#define TC_MAX_TONE           4u
#define TC_DISPATCH_REPLY_LEN 8u

typedef struct {
    uint8_t  variant;
    uint8_t  tone_level;
    uint32_t tile_fnv1a32;
} tc_dispatch_reply;

typedef enum {
    TC_ST_IDLE = 0,
    TC_ST_OPENING,
    TC_ST_VIEWPORT_OPEN,
    TC_ST_SUBMIT,
    TC_ST_WAIT_REPLY,
    TC_ST_RENDER_TILE,
    TC_ST_WAIT_TILE,
    TC_ST_DONE
} tc_state;

int tc_decode_dispatch_reply(const uint8_t *buf, size_t len, tc_dispatch_reply *out);
const char *tc_variant_label(uint8_t variant);

/* Convert straight-alpha sRGB RGBA8 tile into big-endian 32-bit ARGB (0xFF, R, G, B). */
void tc_rgba8_to_qd_argb(
    const uint8_t *src_rgba,
    uint8_t *dst_argb,
    uint32_t width,
    uint32_t height,
    size_t dst_stride);

/* Cooperative tone-level cycle (0..4 wrap). */
uint8_t tc_next_tone_level(uint8_t current);

#ifdef __cplusplus
}
#endif

#endif /* TONECHECK_CORE_H */
