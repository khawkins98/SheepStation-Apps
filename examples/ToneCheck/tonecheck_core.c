#include "tonecheck_core.h"

int tc_decode_dispatch_reply(const uint8_t *buf, size_t len, tc_dispatch_reply *out)
{
    if (!buf || !out || len != TC_DISPATCH_REPLY_LEN) {
        return 0;
    }
    if ((buf[0] != 1u && buf[0] != 2u) || buf[1] > TC_MAX_TONE || buf[2] != 0u || buf[3] != 0u) {
        return 0;
    }
    out->variant = buf[0];
    out->tone_level = buf[1];
    out->tile_fnv1a32 = SheepHybridReadBE32(buf + 4);
    return 1;
}

const char *tc_variant_label(uint8_t variant)
{
    if (variant == 1u) return "v1 WARM";
    if (variant == 2u) return "v2 COOL";
    return "UNKNOWN";
}

void tc_rgba8_to_qd_argb(
    const uint8_t *src_rgba,
    uint8_t *dst_argb,
    uint32_t width,
    uint32_t height,
    size_t dst_stride)
{
    uint32_t y;
    for (y = 0; y < height; y++) {
        const uint8_t *s = src_rgba + (size_t)y * (size_t)width * 4u;
        uint8_t *d = dst_argb + (size_t)y * dst_stride;
        uint32_t x;
        for (x = 0; x < width; x++) {
            d[0] = 0xFFu;
            d[1] = s[0];
            d[2] = s[1];
            d[3] = s[2];
            s += 4;
            d += 4;
        }
    }
}

uint8_t tc_next_tone_level(uint8_t current)
{
    return (current >= TC_MAX_TONE) ? 0u : (uint8_t)(current + 1u);
}
