#include "sw_wire.h"

#include <string.h>

void sw_encode_envelope(
    uint8_t  out_pstr[WV_ENVELOPE_PSTR_LEN],
    uint16_t op,
    uint16_t tab_id,
    uint32_t boot_epoch,
    uint32_t arg0,
    uint32_t arg1,
    uint32_t arg2,
    uint32_t arg3)
{
    uint8_t *body = out_pstr + 1u;
    out_pstr[0] = (uint8_t)WV_ENVELOPE_LEN;
    memcpy(body + WV_OFF_PREFIX, WV_PREFIX, WV_PREFIX_LEN);
    sw_put_be32(body + WV_OFF_MAGIC, WV_MAGIC);
    sw_put_be16(body + WV_OFF_PROTO_MAJOR, WV_PROTO_MAJOR);
    sw_put_be16(body + WV_OFF_PROTO_MINOR, WV_PROTO_MINOR);
    sw_put_be16(body + WV_OFF_OP, op);
    sw_put_be16(body + WV_OFF_TAB_ID, tab_id);
    sw_put_be32(body + WV_OFF_BOOT_EPOCH, boot_epoch);
    sw_put_be32(body + WV_OFF_ARG0, arg0);
    sw_put_be32(body + WV_OFF_ARG1, arg1);
    sw_put_be32(body + WV_OFF_ARG2, arg2);
    sw_put_be32(body + WV_OFF_ARG3, arg3);
}

void sw_encode_hello(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN])
{
    sw_encode_envelope(out_pstr, WV_OP_HELLO, 0u, 0u, 0u, 0u, 0u, 0u);
}

void sw_encode_open_tab(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                        uint16_t w, uint16_t h, uint32_t url_ptr, uint32_t url_len)
{
    sw_encode_envelope(out_pstr, WV_OP_OPEN_TAB, 0u, epoch,
                       sw_pack_u16_pair(w, h), url_ptr, url_len, 0u);
}

void sw_encode_close_tab(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                         uint16_t tab_id)
{
    sw_encode_envelope(out_pstr, WV_OP_CLOSE_TAB, tab_id, epoch, 0u, 0u, 0u, 0u);
}

void sw_encode_navigate(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                        uint16_t tab_id, uint32_t url_ptr, uint32_t url_len)
{
    sw_encode_envelope(out_pstr, WV_OP_NAVIGATE, tab_id, epoch,
                       url_ptr, url_len, 0u, 0u);
}

void sw_encode_nav_action(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                          uint16_t tab_id, uint32_t action)
{
    sw_encode_envelope(out_pstr, WV_OP_NAV_ACTION, tab_id, epoch,
                       action, 0u, 0u, 0u);
}

void sw_encode_resize(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                      uint16_t tab_id, uint16_t w, uint16_t h)
{
    sw_encode_envelope(out_pstr, WV_OP_RESIZE, tab_id, epoch,
                       sw_pack_u16_pair(w, h), 0u, 0u, 0u);
}

void sw_encode_set_visible(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                           uint16_t tab_id, uint32_t visible)
{
    sw_encode_envelope(out_pstr, WV_OP_SET_VISIBLE, tab_id, epoch,
                       visible ? 1u : 0u, 0u, 0u, 0u);
}

void sw_encode_mouse(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                     uint16_t tab_id, uint16_t kind, uint16_t modifiers,
                     uint16_t x, uint16_t y)
{
    sw_encode_envelope(out_pstr, WV_OP_MOUSE, tab_id, epoch,
                       sw_pack_u16_pair(kind, modifiers),
                       sw_pack_u16_pair(x, y), 0u, 0u);
}

void sw_encode_scroll(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                      uint16_t tab_id, uint16_t x, uint16_t y, int16_t dx, int16_t dy)
{
    sw_encode_envelope(out_pstr, WV_OP_SCROLL, tab_id, epoch,
                       sw_pack_u16_pair(x, y),
                       sw_pack_i16_pair(dx, dy), 0u, 0u);
}

void sw_encode_key(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                   uint16_t tab_id, uint16_t kind, uint16_t modifiers,
                   uint16_t mac_vkey, uint16_t char_code)
{
    sw_encode_envelope(out_pstr, WV_OP_KEY, tab_id, epoch,
                       sw_pack_u16_pair(kind, modifiers),
                       sw_pack_u16_pair(mac_vkey, char_code), 0u, 0u);
}

void sw_encode_get_state(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                         uint16_t tab_id, uint32_t out_ptr, uint32_t out_cap)
{
    sw_encode_envelope(out_pstr, WV_OP_GET_STATE, tab_id, epoch,
                       out_ptr, out_cap, 0u, 0u);
}

void sw_encode_acquire_frame(uint8_t out_pstr[WV_ENVELOPE_PSTR_LEN], uint32_t epoch,
                             uint16_t tab_id, uint32_t dst_ptr, uint32_t dst_rowbytes,
                             uint16_t dst_w, uint16_t dst_h, uint32_t last_seen_seq)
{
    sw_encode_envelope(out_pstr, WV_OP_ACQUIRE_FRAME, tab_id, epoch,
                       dst_ptr, dst_rowbytes,
                       sw_pack_u16_pair(dst_w, dst_h), last_seen_seq);
}

/* ---- Zero-heap JSON parser for WV_OP_GET_STATE ---- */

typedef struct JsonCur {
    const char *s;
    size_t      len;
    size_t      pos;
} JsonCur;

static void json_skip_ws(JsonCur *c)
{
    while (c->pos < c->len) {
        char ch = c->s[c->pos];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            c->pos++;
        } else {
            break;
        }
    }
}

static int hex_val(char ch)
{
    if (ch >= '0' && ch <= '9') return (int)(ch - '0');
    if (ch >= 'a' && ch <= 'f') return (int)(ch - 'a') + 10;
    if (ch >= 'A' && ch <= 'F') return (int)(ch - 'A') + 10;
    return -1;
}

static int json_parse_hex4(JsonCur *c, uint32_t *out)
{
    uint32_t v = 0u;
    size_t i;
    if (c->pos + 4u > c->len) return 0;
    for (i = 0; i < 4u; ++i) {
        int d = hex_val(c->s[c->pos + i]);
        if (d < 0) return 0;
        v = (v << 4) | (uint32_t)d;
    }
    c->pos += 4u;
    *out = v;
    return 1;
}

static void json_emit_char(char *out, size_t out_cap, size_t *out_len, char ch)
{
    /* Never emit embedded NUL into C strings. */
    if (ch == '\0') return;
    if (out && out_cap > 1u && *out_len < out_cap - 1u) {
        out[*out_len] = ch;
        (*out_len)++;
    }
}

/* Parses a JSON string starting at '"'. Writes decoded ASCII-safe text to out
 * (or discards when out == NULL). When sanitize_non_ascii is nonzero, raw
 * UTF-8 high bytes (0x80..0xFF) collapse to '?'. Returns 1 on success. */
static int json_parse_string(JsonCur *c, char *out, size_t out_cap, size_t *out_len,
                             int sanitize_non_ascii)
{
    size_t n = 0u;
    if (c->pos >= c->len || c->s[c->pos] != '"') return 0;
    c->pos++;

    while (c->pos < c->len) {
        unsigned char ch = (unsigned char)c->s[c->pos++];
        if (ch == '"') {
            if (out && out_cap > 0u) out[n] = '\0';
            if (out_len) *out_len = n;
            return 1;
        }
        if (ch < 0x20u) {
            /* Unescaped control character violates RFC 8259. */
            return 0;
        }
        if (ch == 0x7Fu) {
            /* Drop DEL control byte from decoded text. */
            continue;
        }
        if (ch == '\\') {
            unsigned char esc;
            if (c->pos >= c->len) return 0;
            esc = (unsigned char)c->s[c->pos++];
            switch (esc) {
            case '"':  json_emit_char(out, out_cap, &n, '"');  break;
            case '\\': json_emit_char(out, out_cap, &n, '\\'); break;
            case '/':  json_emit_char(out, out_cap, &n, '/');  break;
            case 'b':  json_emit_char(out, out_cap, &n, ' ');  break;
            case 'f':  json_emit_char(out, out_cap, &n, ' ');  break;
            case 'n':  json_emit_char(out, out_cap, &n, ' ');  break;
            case 'r':  json_emit_char(out, out_cap, &n, ' ');  break;
            case 't':  json_emit_char(out, out_cap, &n, ' ');  break;
            case 'u': {
                uint32_t cp = 0u;
                if (!json_parse_hex4(c, &cp)) return 0;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    /* Consume trailing low surrogate if present; emit placeholder. */
                    if (c->pos + 2u <= c->len && c->s[c->pos] == '\\' && c->s[c->pos + 1u] == 'u') {
                        uint32_t low = 0u;
                        c->pos += 2u;
                        if (!json_parse_hex4(c, &low)) return 0;
                        if (low < 0xDC00u || low > 0xDFFFu) return 0;
                    }
                    json_emit_char(out, out_cap, &n, '?');
                } else if (cp == 0u) {
                    /* Explicitly drop \u0000 so downstream C strings stay intact. */
                } else if (cp >= 0x20u && cp < 0x7Fu) {
                    json_emit_char(out, out_cap, &n, (char)cp);
                } else if (cp == 0x2014u || cp == 0x2013u) {
                    json_emit_char(out, out_cap, &n, '-');
                } else if (cp == 0x2026u) {
                    json_emit_char(out, out_cap, &n, '.');
                    json_emit_char(out, out_cap, &n, '.');
                    json_emit_char(out, out_cap, &n, '.');
                } else {
                    json_emit_char(out, out_cap, &n, '?');
                }
                break;
            }
            default:
                return 0;
            }
        } else if (sanitize_non_ascii && ch >= 0x80u) {
            /* Collapse raw UTF-8 high-byte sequences to '?' for MacRoman QuickDraw. */
            json_emit_char(out, out_cap, &n, '?');
            while (c->pos < c->len && ((unsigned char)c->s[c->pos] & 0xC0u) == 0x80u) {
                c->pos++;
            }
        } else {
            json_emit_char(out, out_cap, &n, (char)ch);
        }
    }
    return 0;
}

/* Strict non-negative integer parser for known protocol fields. */
static int json_parse_strict_uint(JsonCur *c, uint32_t *out)
{
    uint32_t val = 0u;
    size_t start = c->pos;
    if (c->pos >= c->len || c->s[c->pos] < '0' || c->s[c->pos] > '9') return 0;
    if (c->s[c->pos] == '0') {
        c->pos++;
        /* Reject leading zeros like 01. */
        if (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') return 0;
    } else {
        while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') {
            uint32_t d = (uint32_t)(c->s[c->pos] - '0');
            if (val > (0xFFFFFFFFu - d) / 10u) {
                val = 0xFFFFFFFFu;
            } else {
                val = val * 10u + d;
            }
            c->pos++;
        }
    }
    if (c->pos == start) return 0;
    if (c->pos < c->len && (c->s[c->pos] == '.' || c->s[c->pos] == 'e' || c->s[c->pos] == 'E')) {
        return 0;
    }
    *out = val;
    return 1;
}

static int json_parse_uint(JsonCur *c, uint32_t *out)
{
    int neg = 0;
    uint32_t val = 0u;
    size_t digits = 0u;
    if (c->pos < c->len && c->s[c->pos] == '-') {
        neg = 1;
        c->pos++;
    }
    while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') {
        uint32_t d = (uint32_t)(c->s[c->pos] - '0');
        if (val > (0xFFFFFFFFu - d) / 10u) {
            val = 0xFFFFFFFFu;
        } else {
            val = val * 10u + d;
        }
        c->pos++;
        digits++;
    }
    if (digits == 0u) return 0;
    /* Ignore optional fractional or exponent part safely without floats. */
    if (c->pos < c->len && c->s[c->pos] == '.') {
        c->pos++;
        if (c->pos >= c->len || c->s[c->pos] < '0' || c->s[c->pos] > '9') return 0;
        while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') c->pos++;
    }
    if (c->pos < c->len && (c->s[c->pos] == 'e' || c->s[c->pos] == 'E')) {
        c->pos++;
        if (c->pos < c->len && (c->s[c->pos] == '+' || c->s[c->pos] == '-')) c->pos++;
        if (c->pos >= c->len || c->s[c->pos] < '0' || c->s[c->pos] > '9') return 0;
        while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') c->pos++;
    }
    *out = neg ? 0u : val;
    return 1;
}

static int json_match_literal(JsonCur *c, const char *lit)
{
    size_t n = strlen(lit);
    if (c->pos + n > c->len) return 0;
    if (memcmp(c->s + c->pos, lit, n) != 0) return 0;
    c->pos += n;
    return 1;
}

static int json_skip_value(JsonCur *c, int depth)
{
    char ch;
    if (depth > 16) return 0;
    json_skip_ws(c);
    if (c->pos >= c->len) return 0;
    ch = c->s[c->pos];
    if (ch == '"') {
        return json_parse_string(c, NULL, 0u, NULL, 0);
    }
    if (ch == '-' || (ch >= '0' && ch <= '9')) {
        uint32_t dummy = 0u;
        return json_parse_uint(c, &dummy);
    }
    if (ch == 't') return json_match_literal(c, "true");
    if (ch == 'f') return json_match_literal(c, "false");
    if (ch == 'n') return json_match_literal(c, "null");
    if (ch == '[') {
        c->pos++;
        json_skip_ws(c);
        if (c->pos < c->len && c->s[c->pos] == ']') {
            c->pos++;
            return 1;
        }
        for (;;) {
            if (!json_skip_value(c, depth + 1)) return 0;
            json_skip_ws(c);
            if (c->pos >= c->len) return 0;
            if (c->s[c->pos] == ']') {
                c->pos++;
                return 1;
            }
            if (c->s[c->pos] != ',') return 0;
            c->pos++;
        }
    }
    if (ch == '{') {
        c->pos++;
        json_skip_ws(c);
        if (c->pos < c->len && c->s[c->pos] == '}') {
            c->pos++;
            return 1;
        }
        for (;;) {
            json_skip_ws(c);
            if (!json_parse_string(c, NULL, 0u, NULL, 0)) return 0;
            json_skip_ws(c);
            if (c->pos >= c->len || c->s[c->pos] != ':') return 0;
            c->pos++;
            if (!json_skip_value(c, depth + 1)) return 0;
            json_skip_ws(c);
            if (c->pos >= c->len) return 0;
            if (c->s[c->pos] == '}') {
                c->pos++;
                return 1;
            }
            if (c->s[c->pos] != ',') return 0;
            c->pos++;
        }
    }
    return 0;
}

static int json_parse_bool_or_uint(JsonCur *c, uint32_t *out)
{
    json_skip_ws(c);
    if (c->pos >= c->len) return 0;
    if (c->s[c->pos] == 't') {
        if (!json_match_literal(c, "true")) return 0;
        *out = 1u;
        return 1;
    }
    if (c->s[c->pos] == 'f') {
        if (!json_match_literal(c, "false")) return 0;
        *out = 0u;
        return 1;
    }
    return json_parse_strict_uint(c, out);
}

int sw_parse_state_json(const char *buf, size_t len, SwTabStateJson *out)
{
    JsonCur c;
    SwTabStateJson tmp;
    if (!buf || !out || len == 0u || len > WV_MAX_STATE_BYTES) return 0;

    memset(&tmp, 0, sizeof(tmp));
    c.s = buf;
    c.len = len;
    c.pos = 0u;

    json_skip_ws(&c);
    if (c.pos >= c.len || c.s[c.pos] != '{') return 0;
    c.pos++;
    json_skip_ws(&c);
    if (c.pos < c.len && c.s[c.pos] == '}') {
        c.pos++;
        json_skip_ws(&c);
        if (c.pos != c.len) return 0;
        *out = tmp;
        return 1;
    }

    for (;;) {
        char key[32];
        size_t key_len = 0u;
        uint32_t num = 0u;

        json_skip_ws(&c);
        if (!json_parse_string(&c, key, sizeof(key), &key_len, 0)) return 0;
        json_skip_ws(&c);
        if (c.pos >= c.len || c.s[c.pos] != ':') return 0;
        c.pos++;
        json_skip_ws(&c);

        if (strcmp(key, "url") == 0) {
            if (!json_parse_string(&c, tmp.url, sizeof(tmp.url), NULL, 0)) return 0;
        } else if (strcmp(key, "title") == 0) {
            if (!json_parse_string(&c, tmp.title, sizeof(tmp.title), NULL, 1)) return 0;
        } else if (strcmp(key, "hover") == 0) {
            if (!json_parse_string(&c, tmp.hover, sizeof(tmp.hover), NULL, 1)) return 0;
        } else if (strcmp(key, "loading") == 0) {
            if (!json_parse_bool_or_uint(&c, &num)) return 0;
            tmp.loading = (uint8_t)(num ? 1u : 0u);
        } else if (strcmp(key, "progress") == 0) {
            if (!json_parse_strict_uint(&c, &num)) return 0;
            tmp.progress = (uint8_t)(num > 100u ? 100u : num);
        } else if (strcmp(key, "can_back") == 0) {
            if (!json_parse_bool_or_uint(&c, &num)) return 0;
            tmp.can_back = (uint8_t)(num ? 1u : 0u);
        } else if (strcmp(key, "can_fwd") == 0) {
            if (!json_parse_bool_or_uint(&c, &num)) return 0;
            tmp.can_fwd = (uint8_t)(num ? 1u : 0u);
        } else if (strcmp(key, "muted") == 0) {
            if (!json_parse_bool_or_uint(&c, &num)) return 0;
            tmp.muted = (uint8_t)(num ? 1u : 0u);
        } else if (strcmp(key, "cursor") == 0) {
            if (!json_parse_strict_uint(&c, &num)) return 0;
            tmp.cursor = (uint8_t)(num > WV_ST_CURSOR_MASK ? WV_ST_CURSOR_MASK : num);
        } else if (strcmp(key, "frame_seq") == 0) {
            if (!json_parse_strict_uint(&c, &num)) return 0;
            tmp.frame_seq = num;
        } else if (strcmp(key, "w") == 0) {
            if (!json_parse_strict_uint(&c, &num)) return 0;
            tmp.w = (num > 65535u) ? 65535u : num;
        } else if (strcmp(key, "h") == 0) {
            if (!json_parse_strict_uint(&c, &num)) return 0;
            tmp.h = (num > 65535u) ? 65535u : num;
        } else {
            if (!json_skip_value(&c, 0)) return 0;
        }

        json_skip_ws(&c);
        if (c.pos >= c.len) return 0;
        if (c.s[c.pos] == '}') {
            c.pos++;
            json_skip_ws(&c);
            if (c.pos != c.len) return 0;
            *out = tmp;
            return 1;
        }
        if (c.s[c.pos] != ',') return 0;
        c.pos++;
    }
}

/* ---- URL normalizer ---- */

static char ascii_lower(char ch)
{
    if (ch >= 'A' && ch <= 'Z') return (char)(ch - 'A' + 'a');
    return ch;
}

static int ci_starts_with(const char *s, size_t len, const char *prefix)
{
    size_t plen = strlen(prefix);
    size_t i;
    if (len < plen) return 0;
    for (i = 0; i < plen; ++i) {
        if (ascii_lower(s[i]) != ascii_lower(prefix[i])) return 0;
    }
    return 1;
}

static int is_ascii_ws(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

static int is_scheme_char(char ch, int first)
{
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) return 1;
    if (first) return 0;
    return (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' || ch == '.';
}

static int is_host_port_prefix(const char *s, size_t len, size_t colon_pos)
{
    size_t i = colon_pos + 1u;
    size_t digits = 0u;
    if (colon_pos == 0u || i >= len) return 0;
    while (i < len && s[i] >= '0' && s[i] <= '9') {
        digits++;
        i++;
    }
    if (digits == 0u || digits > 5u) return 0;
    return (i == len || s[i] == '/' || s[i] == '?' || s[i] == '#');
}

SwUrlStatus sw_normalize_url(const char *in, size_t in_len,
                             char *out, size_t out_cap, size_t *out_len)
{
    size_t start = 0u;
    size_t end = in_len;
    size_t len;
    size_t i;
    const char *prefix = "";
    size_t prefix_len = 0u;

    if (out && out_cap > 0u) out[0] = '\0';
    if (out_len) *out_len = 0u;
    if (!in || !out || out_cap < 2u) return SW_URL_EMPTY;

    while (start < end && is_ascii_ws(in[start])) start++;
    while (end > start && is_ascii_ws(in[end - 1u])) end--;
    len = end - start;
    if (len == 0u) return SW_URL_EMPTY;

    for (i = 0; i < len; ++i) {
        unsigned char ch = (unsigned char)in[start + i];
        if (ch < 0x20u || ch == 0x7Fu) {
            return SW_URL_BAD_CHARS;
        }
    }

    if (ci_starts_with(in + start, len, "http://")) {
        char first;
        if (len <= 7u) return SW_URL_BAD_CHARS;
        first = in[start + 7u];
        if (first == '/' || first == '\\' || first == '?' || first == '#' || first == ':') {
            return SW_URL_BAD_CHARS;
        }
        for (i = 7u; i < len; ++i) {
            char ch = in[start + i];
            if (ch == '/' || ch == '?' || ch == '#') break;
            if (ch == '\\') return SW_URL_BAD_CHARS;
        }
    } else if (ci_starts_with(in + start, len, "https://")) {
        char first;
        if (len <= 8u) return SW_URL_BAD_CHARS;
        first = in[start + 8u];
        if (first == '/' || first == '\\' || first == '?' || first == '#' || first == ':') {
            return SW_URL_BAD_CHARS;
        }
        for (i = 8u; i < len; ++i) {
            char ch = in[start + i];
            if (ch == '/' || ch == '?' || ch == '#') break;
            if (ch == '\\') return SW_URL_BAD_CHARS;
        }
    } else {
        /* Reject protocol-relative URLs, bare leading slash, or leading backslash. */
        if (in[start] == '/' || in[start] == '\\') return SW_URL_BAD_CHARS;
        /* Detect any explicit scheme or backslash in authority before '/', '?', or '#'. */
        for (i = 0; i < len; ++i) {
            char ch = in[start + i];
            if (ch == '/' || ch == '?' || ch == '#') break;
            if (ch == '\\') return SW_URL_BAD_CHARS;
            if (ch == ':') {
                if (!is_host_port_prefix(in + start, len, i)) {
                    return SW_URL_BLOCKED_SCHEME;
                }
                break;
            }
            if (!is_scheme_char(ch, i == 0u)) break;
        }
        prefix = "https://";
        prefix_len = 8u;
    }

    if (len > WV_MAX_URL_LEN - prefix_len || prefix_len + len + 1u > out_cap) {
        return SW_URL_TOO_LONG;
    }

    if (prefix_len > 0u) memcpy(out, prefix, prefix_len);
    memcpy(out + prefix_len, in + start, len);
    out[prefix_len + len] = '\0';
    if (out_len) *out_len = prefix_len + len;
    return SW_URL_OK;
}

const char *sw_error_text(uint32_t err)
{
    switch (err) {
    case WV_OK:                 return "OK";
    case WV_ERR_DISABLED:       return "Host Web Service disabled";
    case WV_ERR_BAD_HEADER:     return "Protocol header mismatch";
    case WV_ERR_BAD_EPOCH:      return "Session epoch changed";
    case WV_ERR_BAD_TAB:        return "Invalid browser tab";
    case WV_ERR_LIMIT:          return "Tab or buffer limit reached";
    case WV_ERR_BAD_ARG:        return "Invalid request argument";
    case WV_ERR_FORBIDDEN_MEM:  return "Guest memory rejected by host";
    case WV_ERR_BLOCKED_SCHEME: return "Blocked URL scheme";
    case WV_ERR_HELPER_DOWN:    return "Host Web helper unavailable";
    case WV_ERR_INTERNAL:       return "Host Web internal error";
    default:                    return "Unknown WebView error";
    }
}

const char *sw_url_status_text(SwUrlStatus st)
{
    switch (st) {
    case SW_URL_OK:             return "OK";
    case SW_URL_EMPTY:          return "Enter a web address";
    case SW_URL_BLOCKED_SCHEME: return "Only http:// and https:// URLs are allowed";
    case SW_URL_TOO_LONG:       return "URL exceeds 2048 characters";
    case SW_URL_BAD_CHARS:      return "Invalid web address";
    default:                    return "Invalid web address";
    }
}
