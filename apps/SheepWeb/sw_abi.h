#ifndef SHEEPWEB_SW_ABI_H
#define SHEEPWEB_SW_ABI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Exact SHEEP-WEBVIEW v1.0 wire contract over OP_DEBUG_STR (0xfe67). */
#define WV_PREFIX            "[SHEEP-WEBVIEW]"
#define WV_PREFIX_LEN        15u
#define WV_MAGIC             0x53485756u /* 'SHWV' */
#define WV_PROTO_MAJOR       1u
#define WV_PROTO_MINOR       0u
#define WV_ENVELOPE_LEN      47u
#define WV_ENVELOPE_PSTR_LEN (1u + WV_ENVELOPE_LEN)

/* Fixed offsets inside the 47-byte envelope body (after Pascal length byte). */
#define WV_OFF_PREFIX        0u
#define WV_OFF_MAGIC         15u
#define WV_OFF_PROTO_MAJOR   19u
#define WV_OFF_PROTO_MINOR   21u
#define WV_OFF_OP            23u
#define WV_OFF_TAB_ID        25u
#define WV_OFF_BOOT_EPOCH    27u
#define WV_OFF_ARG0          31u
#define WV_OFF_ARG1          35u
#define WV_OFF_ARG2          39u
#define WV_OFF_ARG3          43u

/* Error codes returned in d0. */
enum {
    WV_OK                 = 0u,
    WV_ERR_DISABLED       = 1u,
    WV_ERR_BAD_HEADER     = 2u,
    WV_ERR_BAD_EPOCH      = 3u,
    WV_ERR_BAD_TAB        = 4u,
    WV_ERR_LIMIT          = 5u,
    WV_ERR_BAD_ARG        = 6u,
    WV_ERR_FORBIDDEN_MEM  = 7u,
    WV_ERR_BLOCKED_SCHEME = 8u,
    WV_ERR_HELPER_DOWN    = 9u,
    WV_ERR_INTERNAL       = 10u
};

/* Protocol limits. */
#define WV_MAX_TABS        8u
#define WV_MAX_URL_LEN     2048u
#define WV_MAX_STATE_BYTES 4096u
#define WV_MIN_W           160u
#define WV_MAX_W           1600u
#define WV_MIN_H           120u
#define WV_MAX_H           1200u

/* Capability flags returned in d3 of WV_OP_HELLO. */
#define WV_CAP_VIDEO_SHM    (1u << 0)
#define WV_CAP_DIRECT_AUDIO (1u << 1)
#define WV_CAP_HOVER_JS     (1u << 2)

/* State flags returned in d3 of WV_OP_GET_STATE. */
#define WV_ST_LOADING       (1u << 0)
#define WV_ST_CAN_BACK      (1u << 1)
#define WV_ST_CAN_FWD       (1u << 2)
#define WV_ST_MUTED         (1u << 3)
#define WV_ST_FRAME_READY   (1u << 4)
#define WV_ST_CURSOR_SHIFT  8u
#define WV_ST_CURSOR_MASK   0x0Fu

/* Cursor IDs encoded in bits 8..11 of WV_OP_GET_STATE d3 and JSON "cursor". */
enum {
    WV_CURSOR_ARROW = 0u,
    WV_CURSOR_HAND  = 1u,
    WV_CURSOR_IBEAM = 2u
};

/* Navigation actions (arg0 of WV_OP_NAV_ACTION). */
enum {
    WV_NAV_BACK        = 1u,
    WV_NAV_FORWARD     = 2u,
    WV_NAV_RELOAD      = 3u,
    WV_NAV_STOP        = 4u,
    WV_NAV_MUTE_TOGGLE = 5u,
    WV_NAV_ZOOM_IN     = 6u,
    WV_NAV_ZOOM_OUT    = 7u,
    WV_NAV_ZOOM_RESET  = 8u
};

/* Mouse event kinds (high 16 bits of arg0 in WV_OP_MOUSE). */
enum {
    WV_MOUSE_DOWN        = 1u,
    WV_MOUSE_UP          = 2u,
    WV_MOUSE_MOVE        = 3u,
    WV_MOUSE_DRAG        = 4u,
    WV_MOUSE_DBLCLICK    = 5u,
    WV_MOUSE_RIGHT_CLICK = 6u
};

/* Keyboard event kinds (high 16 bits of arg0 in WV_OP_KEY). */
enum {
    WV_KEY_DOWN = 1u,
    WV_KEY_UP   = 2u,
    WV_KEY_AUTO = 3u
};

/* Opcodes. */
enum {
    WV_OP_HELLO         = 1u,
    WV_OP_OPEN_TAB      = 2u,
    WV_OP_CLOSE_TAB     = 3u,
    WV_OP_NAVIGATE      = 4u,
    WV_OP_NAV_ACTION    = 5u,
    WV_OP_RESIZE        = 6u,
    WV_OP_SET_VISIBLE   = 7u,
    WV_OP_MOUSE         = 8u,
    WV_OP_SCROLL        = 9u,
    WV_OP_KEY           = 10u,
    WV_OP_GET_STATE     = 11u,
    /* WV_OP_ACQUIRE_FRAME reply registers:
     *   d0 = WV_OK
     *   d1 = updated (0 if unchanged, 1 if a new frame was copied)
     *   d2 = latest_seq (frame_seq)
     *   d3 = bytes_written */
    WV_OP_ACQUIRE_FRAME = 12u
};

static inline void sw_put_be16(uint8_t *dst, uint16_t v)
{
    dst[0] = (uint8_t)((v >> 8) & 0xFFu);
    dst[1] = (uint8_t)(v & 0xFFu);
}

static inline void sw_put_be32(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)((v >> 24) & 0xFFu);
    dst[1] = (uint8_t)((v >> 16) & 0xFFu);
    dst[2] = (uint8_t)((v >> 8) & 0xFFu);
    dst[3] = (uint8_t)(v & 0xFFu);
}

static inline uint16_t sw_get_be16(const uint8_t *src)
{
    return (uint16_t)(((uint16_t)src[0] << 8) | (uint16_t)src[1]);
}

static inline uint32_t sw_get_be32(const uint8_t *src)
{
    return ((uint32_t)src[0] << 24) |
           ((uint32_t)src[1] << 16) |
           ((uint32_t)src[2] << 8)  |
           ((uint32_t)src[3]);
}

static inline uint32_t sw_pack_u16_pair(uint16_t hi, uint16_t lo)
{
    return ((uint32_t)hi << 16) | (uint32_t)lo;
}

static inline uint32_t sw_pack_i16_pair(int16_t hi, int16_t lo)
{
    return ((uint32_t)(uint16_t)hi << 16) | (uint32_t)(uint16_t)lo;
}

static inline uint32_t sw_pack_proto_ver(uint16_t major, uint16_t minor)
{
    return sw_pack_u16_pair(major, minor);
}

static inline uint32_t sw_state_cursor(uint32_t flags)
{
    return (flags >> WV_ST_CURSOR_SHIFT) & WV_ST_CURSOR_MASK;
}

#ifdef __cplusplus
}
#endif

#endif /* SHEEPWEB_SW_ABI_H */
