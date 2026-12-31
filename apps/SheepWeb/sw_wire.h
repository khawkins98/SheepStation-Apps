#ifndef SHEEPWEB_SW_WIRE_H
#define SHEEPWEB_SW_WIRE_H

#include "sw_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SwTabStateJson {
    char     url[WV_MAX_URL_LEN + 1u];
    char     title[256];
    char     hover[512];
    uint8_t  loading;
    uint8_t  progress;
    uint8_t  can_back;
    uint8_t  can_fwd;
    uint8_t  muted;
    uint8_t  cursor;
    uint32_t frame_seq;
    uint32_t w;
    uint32_t h;
} SwTabStateJson;

typedef enum SwUrlStatus {
    SW_URL_OK             = 0,
    SW_URL_EMPTY          = 1,
    SW_URL_BLOCKED_SCHEME = 2,
    SW_URL_TOO_LONG       = 3,
    SW_URL_BAD_CHARS      = 4
} SwUrlStatus;

void sw_encode_envelope(
    uint8_t  out_pstr[WV_ENVELOPE_PSTR_LEN],
    uint16_t op,
    uint16_t tab_id,
    uint32_t boot_epoch,
    uint32_t arg0,
    uint32_t arg1,
    uint32_t arg2,
    uint32_t arg3);

void sw_encode_hello(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN]);
void sw_encode_open_tab(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                        uint16_t w, uint16_t h, uint32_t url_ptr, uint32_t url_len);
void sw_encode_close_tab(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                         uint16_t tab_id);
void sw_encode_navigate(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                        uint16_t tab_id, uint32_t url_ptr, uint32_t url_len);
void sw_encode_nav_action(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                          uint16_t tab_id, uint32_t action);
void sw_encode_resize(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                      uint16_t tab_id, uint16_t w, uint16_t h);
void sw_encode_set_visible(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                           uint16_t tab_id, uint32_t visible);
void sw_encode_mouse(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                     uint16_t tab_id, uint16_t kind, uint16_t modifiers,
                     uint16_t x, uint16_t y);
void sw_encode_scroll(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                      uint16_t tab_id, uint16_t x, uint16_t y, int16_t dx, int16_t dy);
void sw_encode_key(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                   uint16_t tab_id, uint16_t kind, uint16_t modifiers,
                   uint16_t mac_vkey, uint16_t char_code);
void sw_encode_get_state(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                         uint16_t tab_id, uint32_t out_ptr, uint32_t out_cap);
void sw_encode_acquire_frame(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                             uint16_t tab_id, uint32_t dst_ptr, uint32_t dst_rowbytes,
                             uint16_t dst_w, uint16_t dst_h, uint32_t last_seen_seq);

/* Parses WV_OP_GET_STATE UTF-8 JSON with zero heap allocation.
 * Safely handles escaped quotes, truncated input, unknown fields, and embedded \u0000
 * (NUL bytes are dropped instead of terminating strings early).
 * Returns 1 on well-formed JSON object, 0 on malformed/truncated input. */
int sw_parse_state_json(const char *buf, size_t len, SwTabStateJson *out);

/* Trims ASCII whitespace, validates scheme, and normalizes bare hostnames to https://.
 * Rejects empty input, control characters, and non-http(s) schemes (e.g. file:, javascript:). */
SwUrlStatus sw_normalize_url(const char *in, size_t in_len,
                             char *out, size_t out_cap, size_t *out_len);

const char *sw_error_text(uint32_t err);
const char *sw_url_status_text(SwUrlStatus st);

#ifdef __cplusplus
}
#endif

#endif /* SHEEPWEB_SW_WIRE_H */
