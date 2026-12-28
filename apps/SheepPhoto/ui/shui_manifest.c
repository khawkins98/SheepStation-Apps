#include "shui_types.h"

#include <float.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * SheepHybridUI 1.0 RFC 8259 JSON parser, deterministic menu auto-splitter,
 * OP_CAPS.ui_ops parser, bitmask reader, OP_THUMBNAIL LE header decoder, and
 * UTF-8 to MacRoman converter.
 *
 * Retro68 formatting invariant: zero %f/%g/%e/%lld/%llu/%zu in snprintf.
 */

const char *shui_err_name(ShuiErr err)
{
    switch (err) {
    case SHUI_OK:                      return "OK";
    case SHUI_ERR_NULL:                return "NULL_ARGUMENT";
    case SHUI_ERR_JSON_SYNTAX:         return "JSON_SYNTAX";
    case SHUI_ERR_JSON_NON_FINITE:     return "JSON_NON_FINITE";
    case SHUI_ERR_MISSING_VERSION:     return "MISSING_UI_VERSION";
    case SHUI_ERR_UNSUPPORTED_VERSION: return "UNSUPPORTED_UI_VERSION";
    case SHUI_ERR_MANIFEST_INVALID:    return "MANIFEST_INVALID";
    case SHUI_ERR_MENU_OVERFLOW:       return "MENU_ITEM_OVERFLOW";
    case SHUI_ERR_MENU_COUNT_OVERFLOW: return "MENU_COUNT_OVERFLOW";
    case SHUI_ERR_MENU_ID_INVALID:     return "MENU_ID_INVALID";
    case SHUI_ERR_MENU_ID_RESERVED:    return "MENU_ID_RESERVED";
    case SHUI_ERR_MENU_ID_COLLISION:   return "MENU_ID_COLLISION";
    case SHUI_ERR_MENU_ID_DUPLICATE:   return "MENU_ID_DUPLICATE";
    case SHUI_ERR_MENU_ID_EXHAUSTED:   return "MENU_ID_EXHAUSTED";
    case SHUI_ERR_UNKNOWN_WIDGET:      return "UNKNOWN_WIDGET_TYPE";
    case SHUI_ERR_WIDGET_INVALID:      return "WIDGET_INVALID";
    case SHUI_ERR_POPUP_ID_INVALID:    return "POPUP_ID_INVALID";
    case SHUI_ERR_POPUP_ID_COLLISION:  return "POPUP_ID_COLLISION";
    case SHUI_ERR_TOOLBAR_INVALID:     return "TOOLBAR_INVALID";
    case SHUI_ERR_PANEL_INVALID:       return "PANEL_INVALID";
    case SHUI_ERR_DIALOG_INVALID:      return "DIALOG_INVALID";
    case SHUI_ERR_TASKBAR_INVALID:     return "TASKBAR_INVALID";
    case SHUI_ERR_DOCTABS_INVALID:     return "DOCTABS_INVALID";
    case SHUI_ERR_DUPLICATE_ID:        return "DUPLICATE_ID";
    case SHUI_ERR_CAPACITY:            return "CAPACITY_EXCEEDED";
    case SHUI_ERR_CAPS_INVALID:        return "CAPS_INVALID";
    case SHUI_ERR_UNKNOWN_UI_OP:       return "CAPS_UNKNOWN_UI_OP";
    case SHUI_ERR_INVALID_UI_OP:       return "CAPS_INVALID_UI_OP";
    case SHUI_ERR_THUMB_MALFORMED:     return "THUMBNAIL_MALFORMED";
    case SHUI_ERR_THUMB_BAD_DIM:       return "THUMBNAIL_BAD_DIM";
    case SHUI_ERR_THUMB_BAD_FLAGS:     return "THUMBNAIL_BAD_FLAGS";
    case SHUI_ERR_THUMB_BAD_RESERVED:  return "THUMBNAIL_BAD_HEADER";
    case SHUI_ERR_THUMB_SIZE_MISMATCH: return "THUMBNAIL_SIZE_MISMATCH";
    case SHUI_ERR_BITMASK_INVALID:     return "STATE_BAD_BITMASK";
    case SHUI_ERR_NOT_FOUND:           return "NOT_FOUND";
    }
    return "UNKNOWN";
}

/* ========================================================================= */
/* UTF-8 -> MacRoman conversion                                              */
/* ========================================================================= */

size_t shui_utf8_to_macroman(const char *in, char *out, size_t cap)
{
    size_t pos = 0;
    const unsigned char *p = (const unsigned char *)in;
    if (!out || cap == 0) return 0;
    if (!in) {
        out[0] = '\0';
        return 0;
    }
    while (*p && pos + 1u < cap) {
        unsigned char b = *p;
        if (b < 0x80u) {
            out[pos++] = (char)b;
            p++;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0xA6u) {
            /* U+2026 HORIZONTAL ELLIPSIS -> MacRoman 0xC9 */
            out[pos++] = (char)0xC9u;
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x98u) {
            out[pos++] = (char)0xD4u; /* left single quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x99u) {
            out[pos++] = (char)0xD5u; /* right single quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x9Cu) {
            out[pos++] = (char)0xD2u; /* left double quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x9Du) {
            out[pos++] = (char)0xD3u; /* right double quote */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x93u) {
            out[pos++] = (char)0xD0u; /* en dash */
            p += 3;
        } else if (b == 0xE2u && p[1] == 0x80u && p[2] == 0x94u) {
            out[pos++] = (char)0xD1u; /* em dash */
            p += 3;
        } else if (b == 0xC2u && p[1] == 0xB0u) {
            out[pos++] = (char)0xA1u; /* degree symbol */
            p += 2;
        } else if (b == 0xC2u && p[1] == 0xA0u) {
            out[pos++] = ' ';         /* non-breaking space */
            p += 2;
        } else if (b == 0xC2u && p[1] == 0xA9u) {
            out[pos++] = (char)0xA9u; /* copyright sign */
            p += 2;
        } else if (b == 0xC2u && p[1] == 0xAEu) {
            out[pos++] = (char)0xA8u; /* registered sign */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0x97u) {
            out[pos++] = 'x';         /* multiplication sign */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0xA9u) {
            out[pos++] = (char)0x8Eu; /* e acute */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0xA8u) {
            out[pos++] = (char)0x8Fu; /* e grave */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0xBCu) {
            out[pos++] = (char)0x9Fu; /* u umlaut */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0xB6u) {
            out[pos++] = (char)0x9Au; /* o umlaut */
            p += 2;
        } else if (b == 0xC3u && p[1] == 0xA4u) {
            out[pos++] = (char)0x8Au; /* a umlaut */
            p += 2;
        } else {
            /* Advance only across valid UTF-8 continuation bytes. */
            if ((b & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
                p += 2;
            } else if ((b & 0xF0u) == 0xE0u &&
                       (p[1] & 0xC0u) == 0x80u &&
                       (p[2] & 0xC0u) == 0x80u) {
                p += 3;
            } else if ((b & 0xF8u) == 0xF0u &&
                       (p[1] & 0xC0u) == 0x80u &&
                       (p[2] & 0xC0u) == 0x80u &&
                       (p[3] & 0xC0u) == 0x80u) {
                p += 4;
            } else {
                p += 1;
            }
            out[pos++] = '?';
        }
    }
    out[pos] = '\0';
    return pos;
}

/* ========================================================================= */
/* OP_THUMBNAIL 8-byte little-endian header decoder                          */
/* ========================================================================= */

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

ShuiErr shui_thumb_decode_hdr(
    const uint8_t *buf,
    size_t len,
    ShuiThumbHdr *out)
{
    uint16_t w, h, flags, reserved;
    size_t payload, total;

    if (!buf || !out) return SHUI_ERR_NULL;
    memset(out, 0, sizeof(*out));
    if (len < SHUI_THUMB_HDR_BYTES) return SHUI_ERR_THUMB_MALFORMED;

    w = read_le16(buf + 0);
    h = read_le16(buf + 2);
    flags = read_le16(buf + 4);
    reserved = read_le16(buf + 6);

    if (w == 0u || w > SHUI_THUMB_MAX_DIM || h == 0u || h > SHUI_THUMB_MAX_DIM) {
        return SHUI_ERR_THUMB_BAD_DIM;
    }
    if ((flags & SHUI_THUMB_FLAGS_RESERVED_MASK) != 0u) {
        return SHUI_ERR_THUMB_BAD_FLAGS;
    }
    if (reserved != 0u) {
        return SHUI_ERR_THUMB_BAD_RESERVED;
    }

    payload = (size_t)w * (size_t)h * 4u;
    total = SHUI_THUMB_HDR_BYTES + payload;
    if (total > SHUI_THUMB_MAX_TOTAL_BYTES || len != total) {
        return SHUI_ERR_THUMB_SIZE_MISMATCH;
    }

    out->w = w;
    out->h = h;
    out->flags = flags;
    out->reserved = reserved;
    out->has_alpha = (uint8_t)((flags & SHUI_THUMB_FLAG_HAS_ALPHA) != 0u);
    out->checkerboard_applied = (uint8_t)((flags & SHUI_THUMB_FLAG_CHECKERBOARD) != 0u);
    out->payload_bytes = (uint32_t)payload;
    out->total_bytes = (uint32_t)total;
    return SHUI_OK;
}

/* ========================================================================= */
/* Bitmask helpers (hex string or u64 word array, up to 4096 bits)           */
/* ========================================================================= */

static int hex_nibble_lower(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    return -1;
}

ShuiErr shui_bitmask_parse_hex(
    const char *hex,
    size_t len,
    ShuiBitmask *out)
{
    size_t digits, i, widx, shift;
    if (!hex || !out) return SHUI_ERR_NULL;
    memset(out, 0, sizeof(*out));
    if (len < 3u || hex[0] != '0' || hex[1] != 'x') {
        return SHUI_ERR_BITMASK_INVALID;
    }
    digits = len - 2u;
    if (digits > SHUI_BITMASK_MAX_HEX_DIGITS) {
        return SHUI_ERR_BITMASK_INVALID;
    }
    for (i = 0; i < digits; ++i) {
        int nib = hex_nibble_lower(hex[len - 1u - i]);
        if (nib < 0) return SHUI_ERR_BITMASK_INVALID;
        widx = i / 16u;
        shift = (i % 16u) * 4u;
        out->words[widx] |= ((uint64_t)(unsigned)nib) << shift;
    }
    out->word_count = (uint16_t)((digits + 15u) / 16u);
    return SHUI_OK;
}

ShuiErr shui_bitmask_from_words(
    const uint64_t *words,
    size_t count,
    ShuiBitmask *out)
{
    size_t i;
    if (!out || (!words && count > 0u)) return SHUI_ERR_NULL;
    if (count > SHUI_BITMASK_MAX_WORDS) return SHUI_ERR_BITMASK_INVALID;
    memset(out, 0, sizeof(*out));
    for (i = 0; i < count; ++i) {
        out->words[i] = words[i];
    }
    out->word_count = (uint16_t)count;
    return SHUI_OK;
}

int shui_bitmask_get(const ShuiBitmask *mask, uint16_t bit_index)
{
    uint16_t widx;
    if (!mask || bit_index >= SHUI_BITMASK_MAX_BITS) return 0;
    widx = (uint16_t)(bit_index / 64u);
    if (widx >= mask->word_count) return 0;
    return (int)((mask->words[widx] >> (bit_index % 64u)) & 1u);
}

void shui_bitmask_set(ShuiBitmask *mask, uint16_t bit_index, int value)
{
    uint16_t widx;
    uint64_t bit;
    if (!mask || bit_index >= SHUI_BITMASK_MAX_BITS) return;
    widx = (uint16_t)(bit_index / 64u);
    bit = ((uint64_t)1u) << (bit_index % 64u);
    if (value) {
        mask->words[widx] |= bit;
        if (widx + 1u > mask->word_count) {
            mask->word_count = (uint16_t)(widx + 1u);
        }
    } else {
        mask->words[widx] &= ~bit;
    }
}

/* ========================================================================= */
/* Strict RFC 8259 JSON cursor                                               */
/* ========================================================================= */

typedef struct {
    const char *src;
    size_t len;
    size_t pos;
    int depth;
    char *err_buf;
    size_t err_cap;
} JsonCur;

static void set_err(JsonCur *c, ShuiErr err, const char *msg)
{
    if (!c || !c->err_buf || c->err_cap == 0) return;
    if (msg && msg[0]) {
        snprintf(c->err_buf, c->err_cap, "%s: %s", shui_err_name(err), msg);
    } else {
        snprintf(c->err_buf, c->err_cap, "%s", shui_err_name(err));
    }
}

static void skip_ws(JsonCur *c)
{
    while (c->pos < c->len) {
        char ch = c->src[c->pos];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            c->pos++;
        } else {
            break;
        }
    }
}

static int peek_ch(JsonCur *c)
{
    skip_ws(c);
    if (c->pos >= c->len) return -1;
    return (unsigned char)c->src[c->pos];
}

static int match_ch(JsonCur *c, char expected)
{
    skip_ws(c);
    if (c->pos < c->len && c->src[c->pos] == expected) {
        c->pos++;
        return 1;
    }
    return 0;
}

static int hex_val_any(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return 10 + (ch - 'a');
    if (ch >= 'A' && ch <= 'F') return 10 + (ch - 'A');
    return -1;
}

static int append_utf8_cp(uint32_t cp, char *out, size_t cap, size_t *out_pos)
{
    size_t p = *out_pos;
    if (cp <= 0x7Fu) {
        if (p + 1u >= cap) return 0;
        out[p++] = (char)cp;
    } else if (cp <= 0x7FFu) {
        if (p + 2u >= cap) return 0;
        out[p++] = (char)(0xC0u | (cp >> 6));
        out[p++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0xFFFFu) {
        if (p + 3u >= cap) return 0;
        out[p++] = (char)(0xE0u | (cp >> 12));
        out[p++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[p++] = (char)(0x80u | (cp & 0x3Fu));
    } else if (cp <= 0x10FFFFu) {
        if (p + 4u >= cap) return 0;
        out[p++] = (char)(0xF0u | (cp >> 18));
        out[p++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        out[p++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[p++] = (char)(0x80u | (cp & 0x3Fu));
    } else {
        return 0;
    }
    *out_pos = p;
    return 1;
}

static ShuiErr parse_hex4(JsonCur *c, uint32_t *out_cp)
{
    uint32_t v = 0;
    int i;
    if (c->pos + 4u > c->len) return SHUI_ERR_JSON_SYNTAX;
    for (i = 0; i < 4; ++i) {
        int d = hex_val_any(c->src[c->pos++]);
        if (d < 0) return SHUI_ERR_JSON_SYNTAX;
        v = (v << 4) | (uint32_t)d;
    }
    *out_cp = v;
    return SHUI_OK;
}

/* Parses a JSON string as UTF-8 into out[0..cap-1].
   If out == NULL, validates and skips without storing. */
static ShuiErr parse_json_string(JsonCur *c, char *out, size_t cap, size_t *out_len)
{
    size_t wp = 0;
    skip_ws(c);
    if (c->pos >= c->len || c->src[c->pos] != '"') {
        return SHUI_ERR_JSON_SYNTAX;
    }
    c->pos++;

    while (c->pos < c->len) {
        unsigned char ch = (unsigned char)c->src[c->pos++];
        if (ch == '"') {
            if (out && cap > 0u) out[wp] = '\0';
            if (out_len) *out_len = wp;
            return SHUI_OK;
        }
        if (ch < 0x20u) return SHUI_ERR_JSON_SYNTAX;
        if (ch == '\\') {
            unsigned char esc;
            if (c->pos >= c->len) return SHUI_ERR_JSON_SYNTAX;
            esc = (unsigned char)c->src[c->pos++];
            switch (esc) {
            case '"':  ch = '"'; break;
            case '\\': ch = '\\'; break;
            case '/':  ch = '/'; break;
            case 'b':  ch = '\b'; break;
            case 'f':  ch = '\f'; break;
            case 'n':  ch = '\n'; break;
            case 'r':  ch = '\r'; break;
            case 't':  ch = '\t'; break;
            case 'u': {
                uint32_t cp = 0;
                ShuiErr er = parse_hex4(c, &cp);
                if (er != SHUI_OK) return er;
                if (cp >= 0xD800u && cp <= 0xDBFFu) {
                    uint32_t low = 0;
                    if (c->pos + 2u > c->len ||
                        c->src[c->pos] != '\\' || c->src[c->pos + 1u] != 'u') {
                        return SHUI_ERR_JSON_SYNTAX;
                    }
                    c->pos += 2u;
                    er = parse_hex4(c, &low);
                    if (er != SHUI_OK || low < 0xDC00u || low > 0xDFFFu) {
                        return SHUI_ERR_JSON_SYNTAX;
                    }
                    cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                    return SHUI_ERR_JSON_SYNTAX;
                }
                if (cp == 0u) {
                    return SHUI_ERR_JSON_SYNTAX;
                }
                if (out) {
                    if (!append_utf8_cp(cp, out, cap, &wp)) {
                        return SHUI_ERR_MANIFEST_INVALID;
                    }
                } else {
                    wp += (cp <= 0x7Fu) ? 1u : (cp <= 0x7FFu) ? 2u :
                          (cp <= 0xFFFFu) ? 3u : 4u;
                }
                continue;
            }
            default:
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (out) {
            if (wp + 1u >= cap) return SHUI_ERR_MANIFEST_INVALID;
            out[wp++] = (char)ch;
        } else {
            wp++;
        }
    }
    return SHUI_ERR_JSON_SYNTAX;
}

static ShuiErr parse_json_bool(JsonCur *c, int *out)
{
    skip_ws(c);
    if (c->pos + 4u <= c->len && memcmp(c->src + c->pos, "true", 4) == 0) {
        c->pos += 4u;
        *out = 1;
        return SHUI_OK;
    }
    if (c->pos + 5u <= c->len && memcmp(c->src + c->pos, "false", 5) == 0) {
        c->pos += 5u;
        *out = 0;
        return SHUI_OK;
    }
    return SHUI_ERR_JSON_SYNTAX;
}

static int parse_json_null(JsonCur *c)
{
    skip_ws(c);
    if (c->pos + 4u <= c->len && memcmp(c->src + c->pos, "null", 4) == 0) {
        c->pos += 4u;
        return 1;
    }
    return 0;
}

/* Validates RFC 8259 number syntax and rejects NaN/Infinity/overflow. */
static ShuiErr scan_json_number(JsonCur *c, size_t *out_start, size_t *out_end, int *out_is_int)
{
    size_t s;
    int is_int = 1;
    skip_ws(c);
    if (c->pos >= c->len) return SHUI_ERR_JSON_SYNTAX;

    if ((c->pos + 3u <= c->len && memcmp(c->src + c->pos, "NaN", 3) == 0) ||
        (c->pos + 8u <= c->len && memcmp(c->src + c->pos, "Infinity", 8) == 0) ||
        (c->pos + 9u <= c->len && memcmp(c->src + c->pos, "-Infinity", 9) == 0)) {
        return SHUI_ERR_JSON_NON_FINITE;
    }

    s = c->pos;
    if (c->src[c->pos] == '-') c->pos++;
    if (c->pos >= c->len) return SHUI_ERR_JSON_SYNTAX;

    if (c->src[c->pos] == '0') {
        c->pos++;
    } else if (c->src[c->pos] >= '1' && c->src[c->pos] <= '9') {
        while (c->pos < c->len && c->src[c->pos] >= '0' && c->src[c->pos] <= '9') {
            c->pos++;
        }
    } else {
        return SHUI_ERR_JSON_SYNTAX;
    }

    if (c->pos < c->len && c->src[c->pos] == '.') {
        is_int = 0;
        c->pos++;
        if (c->pos >= c->len || c->src[c->pos] < '0' || c->src[c->pos] > '9') {
            return SHUI_ERR_JSON_SYNTAX;
        }
        while (c->pos < c->len && c->src[c->pos] >= '0' && c->src[c->pos] <= '9') {
            c->pos++;
        }
    }

    if (c->pos < c->len && (c->src[c->pos] == 'e' || c->src[c->pos] == 'E')) {
        is_int = 0;
        c->pos++;
        if (c->pos < c->len && (c->src[c->pos] == '+' || c->src[c->pos] == '-')) {
            c->pos++;
        }
        if (c->pos >= c->len || c->src[c->pos] < '0' || c->src[c->pos] > '9') {
            return SHUI_ERR_JSON_SYNTAX;
        }
        while (c->pos < c->len && c->src[c->pos] >= '0' && c->src[c->pos] <= '9') {
            c->pos++;
        }
    }

    *out_start = s;
    *out_end = c->pos;
    if (out_is_int) *out_is_int = is_int;
    return SHUI_OK;
}

static ShuiErr parse_json_u64(JsonCur *c, uint64_t *out)
{
    size_t s = 0, e = 0, i;
    int is_int = 0;
    uint64_t acc = 0;
    ShuiErr er = scan_json_number(c, &s, &e, &is_int);
    if (er != SHUI_OK) return er;
    if (!is_int || c->src[s] == '-') return SHUI_ERR_JSON_SYNTAX;
    for (i = s; i < e; ++i) {
        uint64_t d = (uint64_t)(c->src[i] - '0');
        if (acc > (UINT64_MAX - d) / 10u) return SHUI_ERR_JSON_SYNTAX;
        acc = acc * 10u + d;
    }
    *out = acc;
    return SHUI_OK;
}

static ShuiErr parse_json_i64(JsonCur *c, int64_t *out)
{
    size_t s = 0, e = 0, i;
    int is_int = 0, neg = 0;
    uint64_t acc = 0;
    uint64_t limit;
    ShuiErr er = scan_json_number(c, &s, &e, &is_int);
    if (er != SHUI_OK) return er;
    if (!is_int) return SHUI_ERR_JSON_SYNTAX;
    i = s;
    if (c->src[i] == '-') {
        neg = 1;
        i++;
    }
    limit = neg ? ((uint64_t)INT64_MAX + 1u) : (uint64_t)INT64_MAX;
    for (; i < e; ++i) {
        uint64_t d = (uint64_t)(c->src[i] - '0');
        if (acc > (limit - d) / 10u) return SHUI_ERR_JSON_SYNTAX;
        acc = acc * 10u + d;
    }
    if (neg) {
        *out = (acc == (uint64_t)INT64_MAX + 1u) ? INT64_MIN : -(int64_t)acc;
    } else {
        *out = (int64_t)acc;
    }
    return SHUI_OK;
}

static ShuiErr parse_json_double(JsonCur *c, double *out)
{
    char tmp[64];
    char *endp = NULL;
    size_t s = 0, e = 0, n;
    double val;
    ShuiErr er = scan_json_number(c, &s, &e, NULL);
    if (er != SHUI_OK) return er;
    n = e - s;
    if (n == 0u || n >= sizeof(tmp)) return SHUI_ERR_JSON_NON_FINITE;
    memcpy(tmp, c->src + s, n);
    tmp[n] = '\0';
    val = strtod(tmp, &endp);
    if (!endp || (size_t)(endp - tmp) != n) return SHUI_ERR_JSON_SYNTAX;
    if (val != val || val > DBL_MAX || val < -DBL_MAX) {
        return SHUI_ERR_JSON_NON_FINITE;
    }
    *out = val;
    return SHUI_OK;
}

static ShuiErr skip_json_value(JsonCur *c)
{
    int ch;
    ShuiErr er;
    if (c->depth > 32) return SHUI_ERR_JSON_SYNTAX;
    ch = peek_ch(c);
    if (ch < 0) return SHUI_ERR_JSON_SYNTAX;

    if (ch == '"') {
        return parse_json_string(c, NULL, 0, NULL);
    }
    if (ch == 't' || ch == 'f') {
        int b = 0;
        return parse_json_bool(c, &b);
    }
    if (ch == 'n') {
        return parse_json_null(c) ? SHUI_OK : SHUI_ERR_JSON_SYNTAX;
    }
    if (ch == '{') {
        c->pos++;
        c->depth++;
        if (match_ch(c, '}')) {
            c->depth--;
            return SHUI_OK;
        }
        for (;;) {
            er = parse_json_string(c, NULL, 0, NULL);
            if (er != SHUI_OK) return er;
            if (!match_ch(c, ':')) return SHUI_ERR_JSON_SYNTAX;
            er = skip_json_value(c);
            if (er != SHUI_OK) return er;
            if (match_ch(c, ',')) continue;
            if (match_ch(c, '}')) break;
            return SHUI_ERR_JSON_SYNTAX;
        }
        c->depth--;
        return SHUI_OK;
    }
    if (ch == '[') {
        c->pos++;
        c->depth++;
        if (match_ch(c, ']')) {
            c->depth--;
            return SHUI_OK;
        }
        for (;;) {
            er = skip_json_value(c);
            if (er != SHUI_OK) return er;
            if (match_ch(c, ',')) continue;
            if (match_ch(c, ']')) break;
            return SHUI_ERR_JSON_SYNTAX;
        }
        c->depth--;
        return SHUI_OK;
    }
    {
        size_t s = 0, e = 0;
        return scan_json_number(c, &s, &e, NULL);
    }
}

/* ========================================================================= */
/* Bitmask JSON parser                                                       */
/* ========================================================================= */

ShuiErr shui_bitmask_parse_json(
    const char *json,
    size_t len,
    ShuiBitmask *out)
{
    JsonCur c;
    int ch;
    ShuiErr er;
    if (!json || !out) return SHUI_ERR_NULL;
    memset(out, 0, sizeof(*out));
    memset(&c, 0, sizeof(c));
    c.src = json;
    c.len = len;

    ch = peek_ch(&c);
    if (ch == '"') {
        char buf[SHUI_BITMASK_MAX_HEX_DIGITS + 4u];
        size_t slen = 0;
        er = parse_json_string(&c, buf, sizeof(buf), &slen);
        if (er != SHUI_OK) return SHUI_ERR_BITMASK_INVALID;
        er = shui_bitmask_parse_hex(buf, slen, out);
        if (er != SHUI_OK) return er;
    } else if (ch == '[') {
        size_t count = 0;
        c.pos++;
        if (!match_ch(&c, ']')) {
            for (;;) {
                uint64_t word = 0;
                if (count >= SHUI_BITMASK_MAX_WORDS) return SHUI_ERR_BITMASK_INVALID;
                if (peek_ch(&c) == '"') {
                    char wbuf[24];
                    size_t wlen = 0, i;
                    er = parse_json_string(&c, wbuf, sizeof(wbuf), &wlen);
                    if (er != SHUI_OK || wlen < 3u || wbuf[0] != '0' || wbuf[1] != 'x' || wlen > 18u) {
                        return SHUI_ERR_BITMASK_INVALID;
                    }
                    for (i = 2u; i < wlen; ++i) {
                        int d = hex_nibble_lower(wbuf[i]);
                        if (d < 0) return SHUI_ERR_BITMASK_INVALID;
                        word = (word << 4) | (uint64_t)(unsigned)d;
                    }
                } else {
                    er = parse_json_u64(&c, &word);
                    if (er != SHUI_OK) return SHUI_ERR_BITMASK_INVALID;
                }
                out->words[count++] = word;
                if (match_ch(&c, ',')) continue;
                if (match_ch(&c, ']')) break;
                return SHUI_ERR_BITMASK_INVALID;
            }
        }
        out->word_count = (uint16_t)count;
    } else {
        return SHUI_ERR_BITMASK_INVALID;
    }

    skip_ws(&c);
    if (c.pos != c.len) return SHUI_ERR_BITMASK_INVALID;
    return SHUI_OK;
}

/* ========================================================================= */
/* OP_CAPS.ui_ops parser                                                     */
/* ========================================================================= */

static void ui_ops_set_defaults(ShuiUiOps *out)
{
    out->ui_manifest = SHUI_DEFAULT_OP_UI_MANIFEST;
    out->exec = SHUI_DEFAULT_OP_EXEC;
    out->inspect = SHUI_DEFAULT_OP_INSPECT;
    out->doc_close = SHUI_DEFAULT_OP_DOC_CLOSE;
    out->thumbnail = SHUI_DEFAULT_OP_THUMBNAIL;
    out->overlay = SHUI_DEFAULT_OP_OVERLAY;
}

ShuiErr shui_parse_ui_ops(
    const char *caps_json,
    size_t len,
    ShuiUiOps *out)
{
    JsonCur c;
    ShuiErr er;
    if (!out) return SHUI_ERR_NULL;
    ui_ops_set_defaults(out);
    if (!caps_json || len == 0u) return SHUI_OK;

    memset(&c, 0, sizeof(c));
    c.src = caps_json;
    c.len = len;

    if (!match_ch(&c, '{')) return SHUI_ERR_CAPS_INVALID;
    if (match_ch(&c, '}')) {
        skip_ws(&c);
        return (c.pos == c.len) ? SHUI_OK : SHUI_ERR_CAPS_INVALID;
    }

    for (;;) {
        char key[48];
        er = parse_json_string(&c, key, sizeof(key), NULL);
        if (er != SHUI_OK) return SHUI_ERR_CAPS_INVALID;
        if (!match_ch(&c, ':')) return SHUI_ERR_CAPS_INVALID;

        if (strcmp(key, "ui_ops") == 0) {
            if (parse_json_null(&c)) {
                /* null means defaults */
            } else if (match_ch(&c, '{')) {
                uint8_t seen_mask = 0u;
                if (!match_ch(&c, '}')) {
                    for (;;) {
                        char opk[32];
                        int64_t val = 0;
                        uint8_t bit = 0u;
                        er = parse_json_string(&c, opk, sizeof(opk), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_CAPS_INVALID;
                        if (!match_ch(&c, ':')) return SHUI_ERR_CAPS_INVALID;
                        er = parse_json_i64(&c, &val);
                        if (er != SHUI_OK || val < 1 || val > 65535) {
                            return SHUI_ERR_INVALID_UI_OP;
                        }
                        if (strcmp(opk, "ui_manifest") == 0) {
                            bit = 0x01u;
                            if (seen_mask & bit) return SHUI_ERR_CAPS_INVALID;
                            out->ui_manifest = (uint16_t)val;
                        } else if (strcmp(opk, "exec") == 0) {
                            bit = 0x02u;
                            if (seen_mask & bit) return SHUI_ERR_CAPS_INVALID;
                            out->exec = (uint16_t)val;
                        } else if (strcmp(opk, "inspect") == 0) {
                            bit = 0x04u;
                            if (seen_mask & bit) return SHUI_ERR_CAPS_INVALID;
                            out->inspect = (uint16_t)val;
                        } else if (strcmp(opk, "doc_close") == 0) {
                            bit = 0x08u;
                            if (seen_mask & bit) return SHUI_ERR_CAPS_INVALID;
                            out->doc_close = (uint16_t)val;
                        } else if (strcmp(opk, "thumbnail") == 0) {
                            bit = 0x10u;
                            if (seen_mask & bit) return SHUI_ERR_CAPS_INVALID;
                            out->thumbnail = (uint16_t)val;
                        } else if (strcmp(opk, "overlay") == 0) {
                            bit = 0x20u;
                            if (seen_mask & bit) return SHUI_ERR_CAPS_INVALID;
                            out->overlay = (uint16_t)val;
                        } else {
                            return SHUI_ERR_UNKNOWN_UI_OP;
                        }
                        seen_mask |= bit;
                        if (match_ch(&c, ',')) continue;
                        if (match_ch(&c, '}')) break;
                        return SHUI_ERR_CAPS_INVALID;
                    }
                }
                {
                    uint16_t slots[6];
                    int a, b;
                    slots[0] = out->ui_manifest;
                    slots[1] = out->exec;
                    slots[2] = out->inspect;
                    slots[3] = out->doc_close;
                    slots[4] = out->thumbnail;
                    slots[5] = out->overlay;
                    for (a = 0; a < 6; ++a) {
                        for (b = a + 1; b < 6; ++b) {
                            if (slots[a] == slots[b]) return SHUI_ERR_INVALID_UI_OP;
                        }
                    }
                }
            } else {
                return SHUI_ERR_CAPS_INVALID;
            }
        } else {
            er = skip_json_value(&c);
            if (er != SHUI_OK) return er;
        }

        if (match_ch(&c, ',')) continue;
        if (match_ch(&c, '}')) break;
        return SHUI_ERR_CAPS_INVALID;
    }

    skip_ws(&c);
    if (c.pos != c.len) return SHUI_ERR_CAPS_INVALID;
    return SHUI_OK;
}

/* ========================================================================= */
/* Manifest validation and deterministic menu auto-split                     */
/* ========================================================================= */

typedef struct {
    JsonCur cur;
    ShuiManifest *m;
    uint8_t used_menu_ids[113];   /* bitset for 0..903 */
    uint8_t used_popup_ids[13];   /* bitset for 900..999 (offset 900) */
} ManifestCtx;

static int bitset_test(const uint8_t *bs, int idx)
{
    return (bs[idx / 8] >> (idx % 8)) & 1;
}

static void bitset_set(uint8_t *bs, int idx)
{
    bs[idx / 8] |= (uint8_t)(1u << (idx % 8));
}

static int valid_app_id(const char *s, size_t n)
{
    size_t i;
    if (n == 0u || n > 64u) return 0;
    for (i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)s[i];
        int ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                 (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-';
        if (!ok) return 0;
    }
    return 1;
}

static uint32_t fnv1a_32(const char *s, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; ++i) {
        h ^= (uint32_t)(unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

static ShuiErr claim_explicit_menu_id(ManifestCtx *mc, int64_t mid)
{
    if (mid == SHUI_MENU_ID_APPLE) {
        set_err(&mc->cur, SHUI_ERR_MENU_ID_RESERVED, "menu_id 128 reserved");
        return SHUI_ERR_MENU_ID_RESERVED;
    }
    if (mid < SHUI_MENU_ID_MIN || mid > SHUI_MENU_ID_MAX) {
        set_err(&mc->cur, SHUI_ERR_MENU_ID_INVALID, "menu_id out of 129..899");
        return SHUI_ERR_MENU_ID_INVALID;
    }
    if (bitset_test(mc->used_menu_ids, (int)mid)) {
        set_err(&mc->cur, SHUI_ERR_MENU_ID_COLLISION, "duplicate menu_id");
        return SHUI_ERR_MENU_ID_COLLISION;
    }
    bitset_set(mc->used_menu_ids, (int)mid);
    return SHUI_OK;
}

static ShuiErr alloc_menu_id(ManifestCtx *mc, int16_t *out_id)
{
    int id;
    for (id = SHUI_MENU_ID_MIN; id <= SHUI_MENU_ID_MAX; ++id) {
        if (!bitset_test(mc->used_menu_ids, id)) {
            bitset_set(mc->used_menu_ids, id);
            *out_id = (int16_t)id;
            return SHUI_OK;
        }
    }
    set_err(&mc->cur, SHUI_ERR_MENU_ID_EXHAUSTED, "no menu_id left in 129..899");
    return SHUI_ERR_MENU_ID_EXHAUSTED;
}

static int menu_item_id_exists(const ShuiManifest *m, const char *id)
{
    uint16_t i;
    for (i = 0; i < m->menu_item_count; ++i) {
        if (strcmp(m->menu_items[i].id, id) == 0) return 1;
    }
    for (i = 0; i < m->menu_count; ++i) {
        if (strcmp(m->menus[i].id, id) == 0) return 1;
    }
    return 0;
}

static int utf8_truncate_len(const char *s, size_t max_bytes)
{
    size_t n = strlen(s);
    if (n <= max_bytes) return (int)n;
    n = max_bytes;
    while (n > 0u && (((unsigned char)s[n]) & 0xC0u) == 0x80u) {
        n--;
    }
    return (n > 0u) ? (int)n : 1;
}

static void make_more_id(
    const ShuiManifest *m,
    const char *parent_id,
    unsigned chunk_idx,
    char out[65])
{
    char cand[65];
    char suffix[24];
    char hash_in[96];
    int slen = snprintf(suffix, sizeof(suffix), "__more_%u", chunk_idx);
    size_t plen = strlen(parent_id);
    int salt = 0;

    if (slen < 0) slen = 0;
    if (plen + (size_t)slen <= 64u) {
        memcpy(cand, parent_id, plen);
        memcpy(cand + plen, suffix, (size_t)slen);
        cand[plen + (size_t)slen] = '\0';
    } else {
        int keep = 64 - slen - 9;
        int n;
        uint32_t h;
        if (keep < 1) keep = 1;
        n = utf8_truncate_len(parent_id, (size_t)keep);
        snprintf(hash_in, sizeof(hash_in), "%s:%u", parent_id, chunk_idx);
        h = fnv1a_32(hash_in, strlen(hash_in));
        snprintf(cand, sizeof(cand), "%.*s_%08lx%s", n, parent_id, (unsigned long)h, suffix);
    }

    while (menu_item_id_exists(m, cand) && salt < 1000) {
        int keep = 64 - slen - 9;
        int n;
        uint32_t h;
        salt++;
        if (keep < 1) keep = 1;
        n = utf8_truncate_len(parent_id, (size_t)keep);
        snprintf(hash_in, sizeof(hash_in), "%s:%u:%d", parent_id, chunk_idx, salt);
        h = fnv1a_32(hash_in, strlen(hash_in));
        snprintf(cand, sizeof(cand), "%.*s_%08lx%s", n, parent_id, (unsigned long)h, suffix);
    }
    memcpy(out, cand, sizeof(cand));
}

/* Pre-scan explicit menu_id values inside a menu items array. */
static ShuiErr prescan_menu_ids_in_items(ManifestCtx *mc, JsonCur *c)
{
    ShuiErr er;
    if (!match_ch(c, '[')) return SHUI_ERR_MANIFEST_INVALID;
    if (match_ch(c, ']')) return SHUI_OK;
    for (;;) {
        if (!match_ch(c, '{')) return SHUI_ERR_MANIFEST_INVALID;
        if (!match_ch(c, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(c, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(c, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "menu_id") == 0) {
                    if (!parse_json_null(c)) {
                        int64_t mid = 0;
                        er = parse_json_i64(c, &mid);
                        if (er != SHUI_OK) return SHUI_ERR_MENU_ID_INVALID;
                        er = claim_explicit_menu_id(mc, mid);
                        if (er != SHUI_OK) return er;
                    }
                } else if (strcmp(key, "items") == 0 && peek_ch(c) == '[') {
                    c->depth++;
                    if (c->depth > 24) return SHUI_ERR_MANIFEST_INVALID;
                    er = prescan_menu_ids_in_items(mc, c);
                    c->depth--;
                    if (er != SHUI_OK) return er;
                } else {
                    er = skip_json_value(c);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(c, ',')) continue;
                if (match_ch(c, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (match_ch(c, ',')) continue;
        if (match_ch(c, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    return SHUI_OK;
}

static ShuiErr prescan_all_menu_ids(ManifestCtx *mc, size_t menus_pos)
{
    JsonCur c = mc->cur;
    ShuiErr er;
    c.pos = menus_pos;
    c.depth = 0;
    if (!match_ch(&c, '[')) return SHUI_ERR_MANIFEST_INVALID;
    if (match_ch(&c, ']')) return SHUI_ERR_MANIFEST_INVALID;
    for (;;) {
        if (!match_ch(&c, '{')) return SHUI_ERR_MANIFEST_INVALID;
        if (!match_ch(&c, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(&c, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&c, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "menu_id") == 0) {
                    if (!parse_json_null(&c)) {
                        int64_t mid = 0;
                        er = parse_json_i64(&c, &mid);
                        if (er != SHUI_OK) return SHUI_ERR_MENU_ID_INVALID;
                        er = claim_explicit_menu_id(mc, mid);
                        if (er != SHUI_OK) return er;
                    }
                } else if (strcmp(key, "items") == 0 && peek_ch(&c) == '[') {
                    er = prescan_menu_ids_in_items(mc, &c);
                    if (er != SHUI_OK) return er;
                } else {
                    er = skip_json_value(&c);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&c, ',')) continue;
                if (match_ch(&c, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (match_ch(&c, ',')) continue;
        if (match_ch(&c, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    return SHUI_OK;
}

/* Scans up to 31 item start offsets and separator flags in a JSON items array
   starting right after '[' (or at a continuation item offset). */
typedef struct {
    size_t item_starts[31];
    uint8_t is_sep[31];
    int count;
    int has_more;
    size_t end_pos; /* position immediately after closing ']' */
} ItemScan;

static ShuiErr scan_item_window(JsonCur *src, size_t start_pos, ItemScan *sc)
{
    JsonCur c = *src;
    ShuiErr er;
    memset(sc, 0, sizeof(*sc));
    c.pos = start_pos;
    if (match_ch(&c, ']')) {
        sc->end_pos = c.pos;
        return SHUI_OK;
    }
    for (;;) {
        size_t obj_pos;
        int is_sep = 0;
        skip_ws(&c);
        obj_pos = c.pos;
        if (!match_ch(&c, '{')) return SHUI_ERR_MANIFEST_INVALID;
        if (!match_ch(&c, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(&c, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&c, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "kind") == 0) {
                    char kind_str[24];
                    er = parse_json_string(&c, kind_str, sizeof(kind_str), NULL);
                    if (er != SHUI_OK) return er;
                    if (strcmp(kind_str, "separator") == 0) is_sep = 1;
                } else {
                    er = skip_json_value(&c);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&c, ',')) continue;
                if (match_ch(&c, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (sc->count < 31) {
            sc->item_starts[sc->count] = obj_pos;
            sc->is_sep[sc->count] = (uint8_t)is_sep;
            sc->count++;
        } else {
            sc->has_more = 1;
            /* Advance to closing ']' so end_pos is always valid. */
            while (match_ch(&c, ',')) {
                er = skip_json_value(&c);
                if (er != SHUI_OK) return er;
            }
            if (!match_ch(&c, ']')) return SHUI_ERR_JSON_SYNTAX;
            sc->end_pos = c.pos;
            return SHUI_OK;
        }
        if (match_ch(&c, ',')) continue;
        if (match_ch(&c, ']')) {
            sc->end_pos = c.pos;
            return SHUI_OK;
        }
        return SHUI_ERR_JSON_SYNTAX;
    }
}

static ShuiErr parse_menu_items_into(
    ManifestCtx *mc,
    uint16_t menu_idx,
    const char *parent_id,
    size_t array_body_start,
    size_t *out_after_array);

static ShuiErr parse_one_menu_item(
    ManifestCtx *mc,
    uint16_t item_slot,
    size_t obj_pos)
{
    JsonCur c = mc->cur;
    ShuiMenuItem *it = &mc->m->menu_items[item_slot];
    int has_id = 0, has_label = 0, has_kind = 0, has_cmd = 0;
    int has_items = 0;
    size_t sub_items_pos = 0;
    int64_t explicit_sub_mid = 0;
    int has_explicit_sub_mid = 0;
    char label_utf8[96];
    ShuiErr er;

    memset(it, 0, sizeof(*it));
    it->enable_bit = -1;
    it->check_bit = -1;
    label_utf8[0] = '\0';

    c.pos = obj_pos;
    if (!match_ch(&c, '{')) return SHUI_ERR_MANIFEST_INVALID;
    if (!match_ch(&c, '}')) {
        for (;;) {
            char key[32];
            er = parse_json_string(&c, key, sizeof(key), NULL);
            if (er != SHUI_OK) return er;
            if (!match_ch(&c, ':')) return SHUI_ERR_JSON_SYNTAX;

            if (strcmp(key, "id") == 0) {
                size_t slen = 0;
                er = parse_json_string(&c, it->id, sizeof(it->id), &slen);
                if (er != SHUI_OK || slen == 0u || slen > 64u) {
                    return SHUI_ERR_MANIFEST_INVALID;
                }
                has_id = 1;
            } else if (strcmp(key, "label") == 0) {
                size_t slen = 0;
                er = parse_json_string(&c, label_utf8, sizeof(label_utf8), &slen);
                if (er != SHUI_OK || slen > 43u) {
                    return SHUI_ERR_MANIFEST_INVALID;
                }
                has_label = 1;
            } else if (strcmp(key, "kind") == 0) {
                char ks[24];
                er = parse_json_string(&c, ks, sizeof(ks), NULL);
                if (er != SHUI_OK) return er;
                if (strcmp(ks, "item") == 0) {
                    it->kind = SHUI_MENU_KIND_ITEM;
                } else if (strcmp(ks, "separator") == 0) {
                    it->kind = SHUI_MENU_KIND_SEPARATOR;
                } else if (strcmp(ks, "submenu") == 0) {
                    it->kind = SHUI_MENU_KIND_SUBMENU;
                } else if (strcmp(ks, "header") == 0) {
                    it->kind = SHUI_MENU_KIND_HEADER;
                } else {
                    return SHUI_ERR_MANIFEST_INVALID;
                }
                has_kind = 1;
            } else if (strcmp(key, "shortcut") == 0) {
                er = parse_json_string(&c, it->shortcut, sizeof(it->shortcut), NULL);
                if (er != SHUI_OK) return er;
            } else if (strcmp(key, "dialog_id") == 0) {
                er = parse_json_string(&c, it->dialog_id, sizeof(it->dialog_id), NULL);
                if (er != SHUI_OK) return er;
            } else if (strcmp(key, "cmd") == 0) {
                if (!parse_json_null(&c)) {
                    int64_t v = 0;
                    er = parse_json_i64(&c, &v);
                    if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) {
                        return SHUI_ERR_MANIFEST_INVALID;
                    }
                    it->cmd = (uint32_t)v;
                    has_cmd = 1;
                }
            } else if (strcmp(key, "enable_bit") == 0) {
                if (!parse_json_null(&c)) {
                    int64_t v = 0;
                    er = parse_json_i64(&c, &v);
                    if (er != SHUI_OK || v < 0 || v > 4095) {
                        return SHUI_ERR_MANIFEST_INVALID;
                    }
                    it->enable_bit = (int16_t)v;
                }
            } else if (strcmp(key, "check_bit") == 0) {
                if (!parse_json_null(&c)) {
                    int64_t v = 0;
                    er = parse_json_i64(&c, &v);
                    if (er != SHUI_OK || v < 0 || v > 4095) {
                        return SHUI_ERR_MANIFEST_INVALID;
                    }
                    it->check_bit = (int16_t)v;
                }
            } else if (strcmp(key, "menu_id") == 0) {
                if (!parse_json_null(&c)) {
                    er = parse_json_i64(&c, &explicit_sub_mid);
                    if (er != SHUI_OK) return SHUI_ERR_MENU_ID_INVALID;
                    has_explicit_sub_mid = 1;
                }
            } else if (strcmp(key, "items") == 0) {
                skip_ws(&c);
                if (peek_ch(&c) != '[') return SHUI_ERR_MANIFEST_INVALID;
                sub_items_pos = c.pos + 1u;
                has_items = 1;
                er = skip_json_value(&c);
                if (er != SHUI_OK) return er;
            } else {
                er = skip_json_value(&c);
                if (er != SHUI_OK) return er;
            }
            if (match_ch(&c, ',')) continue;
            if (match_ch(&c, '}')) break;
            return SHUI_ERR_JSON_SYNTAX;
        }
    }

    if (!has_id || !has_kind) return SHUI_ERR_MANIFEST_INVALID;
    /* Check uniqueness among previously populated menu item IDs. */
    {
        uint16_t i;
        for (i = 0; i < mc->m->menu_item_count; ++i) {
            if (i == item_slot) continue;
            if (mc->m->menu_items[i].id[0] &&
                strcmp(mc->m->menu_items[i].id, it->id) == 0) {
                set_err(&mc->cur, SHUI_ERR_DUPLICATE_ID, "duplicate menu item id");
                return SHUI_ERR_DUPLICATE_ID;
            }
        }
    }

    if (it->kind == SHUI_MENU_KIND_SEPARATOR) {
        if (!has_label || label_utf8[0] == '\0') {
            snprintf(it->label, sizeof(it->label), "-");
        } else {
            shui_utf8_to_macroman(label_utf8, it->label, sizeof(it->label));
        }
    } else {
        if (!has_label || label_utf8[0] == '\0') return SHUI_ERR_MANIFEST_INVALID;
        shui_utf8_to_macroman(label_utf8, it->label, sizeof(it->label));
    }

    if (it->kind == SHUI_MENU_KIND_ITEM) {
        if (!has_cmd || it->cmd == 0u) return SHUI_ERR_MANIFEST_INVALID;
    } else if (it->kind == SHUI_MENU_KIND_SUBMENU) {
        uint16_t sub_idx;
        int16_t sub_mid = 0;
        if (!has_items) return SHUI_ERR_MANIFEST_INVALID;
        if (mc->m->menu_count >= SHUI_MENU_MAX_TOTAL) {
            return SHUI_ERR_MENU_COUNT_OVERFLOW;
        }
        if (has_explicit_sub_mid) {
            sub_mid = (int16_t)explicit_sub_mid;
        } else {
            er = alloc_menu_id(mc, &sub_mid);
            if (er != SHUI_OK) return er;
        }
        sub_idx = mc->m->menu_count++;
        memset(&mc->m->menus[sub_idx], 0, sizeof(mc->m->menus[sub_idx]));
        snprintf(mc->m->menus[sub_idx].id, sizeof(mc->m->menus[sub_idx].id), "%s", it->id);
        snprintf(mc->m->menus[sub_idx].label, sizeof(mc->m->menus[sub_idx].label), "%s", it->label);
        mc->m->menus[sub_idx].menu_id = sub_mid;
        mc->m->menus[sub_idx].is_submenu = 1;
        it->submenu_id = sub_mid;

        er = parse_menu_items_into(mc, sub_idx, it->id, sub_items_pos, NULL);
        if (er != SHUI_OK) return er;
    }
    return SHUI_OK;
}

static ShuiErr parse_menu_items_into(
    ManifestCtx *mc,
    uint16_t menu_idx,
    const char *parent_id,
    size_t array_body_start,
    size_t *out_after_array)
{
    size_t cur_start = array_body_start;
    uint16_t cur_menu_idx = menu_idx;
    unsigned chunk_idx = 1u;
    ShuiErr er;

    for (;;) {
        ItemScan sc;
        int head_count;
        int has_more_chunk = 0;
        size_t next_start = 0;
        uint16_t base_slot;
        int i;

        er = scan_item_window(&mc->cur, cur_start, &sc);
        if (er != SHUI_OK) return er;
        if (out_after_array && chunk_idx == 1u) {
            *out_after_array = sc.end_pos;
        }

        if (sc.has_more) {
            int split_sep = -1;
            if (!mc->m->menu_auto_split) {
                set_err(&mc->cur, SHUI_ERR_MENU_OVERFLOW, "menu exceeds 31 items");
                return SHUI_ERR_MENU_OVERFLOW;
            }
            for (i = 29; i >= 20; --i) {
                if (sc.is_sep[i]) {
                    split_sep = i;
                    break;
                }
            }
            if (split_sep >= 0) {
                head_count = split_sep;
                next_start = sc.item_starts[split_sep + 1];
            } else {
                head_count = 30;
                next_start = sc.item_starts[30];
            }
            has_more_chunk = 1;
        } else {
            head_count = sc.count;
        }

        if ((size_t)mc->m->menu_item_count + (size_t)head_count + (size_t)(has_more_chunk ? 1 : 0) >
            SHUI_MAX_MENU_ITEMS_TOTAL) {
            return SHUI_ERR_CAPACITY;
        }

        /* Reserve contiguous slots BEFORE recursing into nested submenus. */
        base_slot = mc->m->menu_item_count;
        mc->m->menu_item_count = (uint16_t)(base_slot + (uint16_t)head_count +
                                            (uint16_t)(has_more_chunk ? 1 : 0));
        mc->m->menus[cur_menu_idx].item_start = base_slot;
        mc->m->menus[cur_menu_idx].item_count = (uint16_t)(head_count + (has_more_chunk ? 1 : 0));

        for (i = 0; i < head_count; ++i) {
            er = parse_one_menu_item(mc, (uint16_t)(base_slot + (uint16_t)i), sc.item_starts[i]);
            if (er != SHUI_OK) return er;
        }

        if (!has_more_chunk) break;

        {
            uint16_t more_slot = (uint16_t)(base_slot + (uint16_t)head_count);
            ShuiMenuItem *more_it = &mc->m->menu_items[more_slot];
            uint16_t sub_idx;
            int16_t sub_mid = 0;

            if (mc->m->menu_count >= SHUI_MENU_MAX_TOTAL) {
                return SHUI_ERR_MENU_COUNT_OVERFLOW;
            }
            er = alloc_menu_id(mc, &sub_mid);
            if (er != SHUI_OK) return er;

            memset(more_it, 0, sizeof(*more_it));
            make_more_id(mc->m, parent_id, chunk_idx, more_it->id);
            /* MacRoman ellipsis 0xC9 ("More\xC9"). */
            snprintf(more_it->label, sizeof(more_it->label), "More\xC9");
            more_it->kind = SHUI_MENU_KIND_SUBMENU;
            more_it->enable_bit = -1;
            more_it->check_bit = -1;
            more_it->submenu_id = sub_mid;

            sub_idx = mc->m->menu_count++;
            memset(&mc->m->menus[sub_idx], 0, sizeof(mc->m->menus[sub_idx]));
            snprintf(mc->m->menus[sub_idx].id, sizeof(mc->m->menus[sub_idx].id), "%s", more_it->id);
            snprintf(mc->m->menus[sub_idx].label, sizeof(mc->m->menus[sub_idx].label), "%s", more_it->label);
            mc->m->menus[sub_idx].menu_id = sub_mid;
            mc->m->menus[sub_idx].is_submenu = 1;

            cur_menu_idx = sub_idx;
            cur_start = next_start;
            chunk_idx++;
        }
    }
    return SHUI_OK;
}

static ShuiErr parse_menus(ManifestCtx *mc, size_t menus_pos)
{
    ShuiErr er;
    uint16_t top_i = 0;

    er = prescan_all_menu_ids(mc, menus_pos);
    if (er != SHUI_OK) return er;

    mc->cur.pos = menus_pos;
    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_MANIFEST_INVALID;
    if (match_ch(&mc->cur, ']')) return SHUI_ERR_MANIFEST_INVALID;

    for (;;) {
        char id[65];
        char label_utf8[64];
        int has_id = 0, has_label = 0, has_items = 0, has_mid = 0;
        int64_t explicit_mid = 0;
        size_t items_body_pos = 0;
        uint16_t m_idx, k;
        int16_t mid = 0;

        if (top_i >= SHUI_MENU_MAX_TOPLEVEL || mc->m->menu_count >= SHUI_MENU_MAX_TOTAL) {
            return SHUI_ERR_MENU_COUNT_OVERFLOW;
        }
        id[0] = '\0';
        label_utf8[0] = '\0';

        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_MANIFEST_INVALID;
        if (!match_ch(&mc->cur, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "id") == 0) {
                    size_t slen = 0;
                    er = parse_json_string(&mc->cur, id, sizeof(id), &slen);
                    if (er != SHUI_OK || slen == 0u || slen > 48u) {
                        return SHUI_ERR_MANIFEST_INVALID;
                    }
                    has_id = 1;
                } else if (strcmp(key, "label") == 0) {
                    size_t slen = 0;
                    er = parse_json_string(&mc->cur, label_utf8, sizeof(label_utf8), &slen);
                    if (er != SHUI_OK || slen == 0u || slen > 31u) {
                        return SHUI_ERR_MANIFEST_INVALID;
                    }
                    has_label = 1;
                } else if (strcmp(key, "menu_id") == 0) {
                    if (!parse_json_null(&mc->cur)) {
                        er = parse_json_i64(&mc->cur, &explicit_mid);
                        if (er != SHUI_OK) return SHUI_ERR_MENU_ID_INVALID;
                        has_mid = 1;
                    }
                } else if (strcmp(key, "items") == 0) {
                    skip_ws(&mc->cur);
                    if (peek_ch(&mc->cur) != '[') return SHUI_ERR_MANIFEST_INVALID;
                    items_body_pos = mc->cur.pos + 1u;
                    has_items = 1;
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                } else {
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }

        if (!has_id || !has_label || !has_items) return SHUI_ERR_MANIFEST_INVALID;
        for (k = 0; k < mc->m->menu_count; ++k) {
            if (strcmp(mc->m->menus[k].id, id) == 0) {
                set_err(&mc->cur, SHUI_ERR_MENU_ID_DUPLICATE, "duplicate menu id");
                return SHUI_ERR_MENU_ID_DUPLICATE;
            }
        }
        if (has_mid) {
            mid = (int16_t)explicit_mid;
        } else {
            er = alloc_menu_id(mc, &mid);
            if (er != SHUI_OK) return er;
        }

        m_idx = mc->m->menu_count++;
        memset(&mc->m->menus[m_idx], 0, sizeof(mc->m->menus[m_idx]));
        snprintf(mc->m->menus[m_idx].id, sizeof(mc->m->menus[m_idx].id), "%s", id);
        shui_utf8_to_macroman(label_utf8, mc->m->menus[m_idx].label, sizeof(mc->m->menus[m_idx].label));
        mc->m->menus[m_idx].menu_id = mid;
        mc->m->menus[m_idx].is_submenu = 0;

        er = parse_menu_items_into(mc, m_idx, id, items_body_pos, NULL);
        if (er != SHUI_OK) return er;

        top_i++;
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }

    mc->m->top_menu_count = top_i;
    return SHUI_OK;
}

/* ========================================================================= */
/* Widget parser (all 18 universal primitives)                               */
/* ========================================================================= */

static int parse_widget_type(const char *s, uint8_t *out)
{
    if (strcmp(s, "slider") == 0)          { *out = SHUI_WIDGET_SLIDER; return 1; }
    if (strcmp(s, "number") == 0)          { *out = SHUI_WIDGET_NUMBER; return 1; }
    if (strcmp(s, "checkbox") == 0)        { *out = SHUI_WIDGET_CHECKBOX; return 1; }
    if (strcmp(s, "popup") == 0)           { *out = SHUI_WIDGET_POPUP; return 1; }
    if (strcmp(s, "button") == 0)          { *out = SHUI_WIDGET_BUTTON; return 1; }
    if (strcmp(s, "button_row") == 0)      { *out = SHUI_WIDGET_BUTTON_ROW; return 1; }
    if (strcmp(s, "label") == 0)           { *out = SHUI_WIDGET_LABEL; return 1; }
    if (strcmp(s, "divider") == 0)         { *out = SHUI_WIDGET_DIVIDER; return 1; }
    if (strcmp(s, "swatch_grid") == 0)     { *out = SHUI_WIDGET_SWATCH_GRID; return 1; }
    if (strcmp(s, "color_picker_2d") == 0) { *out = SHUI_WIDGET_COLOR_PICKER_2D; return 1; }
    if (strcmp(s, "tree_list") == 0)       { *out = SHUI_WIDGET_TREE_LIST; return 1; }
    if (strcmp(s, "history_list") == 0)    { *out = SHUI_WIDGET_HISTORY_LIST; return 1; }
    if (strcmp(s, "action_list") == 0)     { *out = SHUI_WIDGET_ACTION_LIST; return 1; }
    if (strcmp(s, "minimap") == 0)         { *out = SHUI_WIDGET_MINIMAP; return 1; }
    if (strcmp(s, "histogram") == 0)       { *out = SHUI_WIDGET_HISTOGRAM; return 1; }
    if (strcmp(s, "curve_spline") == 0)    { *out = SHUI_WIDGET_CURVE_SPLINE; return 1; }
    if (strcmp(s, "anchor_grid") == 0)     { *out = SHUI_WIDGET_ANCHOR_GRID; return 1; }
    if (strcmp(s, "live_canvas") == 0)     { *out = SHUI_WIDGET_LIVE_CANVAS; return 1; }
    return 0;
}

static ShuiErr parse_popup_options(ManifestCtx *mc, ShuiWidget *w)
{
    ShuiErr er;
    uint16_t start = mc->m->popup_option_count;
    uint16_t count = 0;

    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_WIDGET_INVALID;
    if (match_ch(&mc->cur, ']')) return SHUI_ERR_WIDGET_INVALID;
    for (;;) {
        ShuiPopupOption *opt;
        if (count >= SHUI_MENU_MAX_ITEMS) return SHUI_ERR_WIDGET_INVALID;
        if (mc->m->popup_option_count >= SHUI_MAX_POPUP_OPTIONS) return SHUI_ERR_CAPACITY;
        opt = &mc->m->popup_options[mc->m->popup_option_count++];
        memset(opt, 0, sizeof(*opt));

        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_WIDGET_INVALID;
        if (!match_ch(&mc->cur, '}')) {
            for (;;) {
                char k[24];
                er = parse_json_string(&mc->cur, k, sizeof(k), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(k, "value") == 0) {
                    if (peek_ch(&mc->cur) == '"') {
                        er = parse_json_string(&mc->cur, opt->value, sizeof(opt->value), NULL);
                    } else {
                        int64_t iv = 0;
                        er = parse_json_i64(&mc->cur, &iv);
                        if (er == SHUI_OK) {
                            snprintf(opt->value, sizeof(opt->value), "%ld", (long)iv);
                        }
                    }
                    if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                } else if (strcmp(k, "label") == 0) {
                    char lbuf[96];
                    er = parse_json_string(&mc->cur, lbuf, sizeof(lbuf), NULL);
                    if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                    shui_utf8_to_macroman(lbuf, opt->label, sizeof(opt->label));
                } else {
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        count++;
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    w->opt_start = start;
    w->opt_count = count;
    return SHUI_OK;
}

static ShuiErr parse_row_buttons(ManifestCtx *mc, ShuiWidget *w)
{
    ShuiErr er;
    uint16_t start = mc->m->row_button_count;
    uint16_t count = 0;

    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_WIDGET_INVALID;
    if (match_ch(&mc->cur, ']')) return SHUI_ERR_WIDGET_INVALID;
    for (;;) {
        ShuiRowButton *btn;
        uint16_t k;
        if (count >= 8u) return SHUI_ERR_WIDGET_INVALID;
        if (mc->m->row_button_count >= SHUI_MAX_ROW_BUTTONS) return SHUI_ERR_CAPACITY;
        btn = &mc->m->row_buttons[mc->m->row_button_count++];
        memset(btn, 0, sizeof(*btn));
        btn->enable_bit = -1;

        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_WIDGET_INVALID;
        if (!match_ch(&mc->cur, '}')) {
            for (;;) {
                char key[24];
                er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "id") == 0) {
                    size_t sl = 0;
                    er = parse_json_string(&mc->cur, btn->id, sizeof(btn->id), &sl);
                    if (er != SHUI_OK || sl == 0u || sl > 48u) return SHUI_ERR_WIDGET_INVALID;
                } else if (strcmp(key, "label") == 0) {
                    char lbuf[64];
                    er = parse_json_string(&mc->cur, lbuf, sizeof(lbuf), NULL);
                    if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                    shui_utf8_to_macroman(lbuf, btn->label, sizeof(btn->label));
                } else if (strcmp(key, "cmd") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_WIDGET_INVALID;
                    btn->cmd = (uint32_t)v;
                } else if (strcmp(key, "enable_bit") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 0 || v > 4095) return SHUI_ERR_WIDGET_INVALID;
                    btn->enable_bit = (int16_t)v;
                } else {
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (btn->id[0] == '\0') return SHUI_ERR_WIDGET_INVALID;
        for (k = 0; k < count; ++k) {
            if (strcmp(mc->m->row_buttons[start + k].id, btn->id) == 0) {
                set_err(&mc->cur, SHUI_ERR_DUPLICATE_ID, "duplicate button_row id");
                return SHUI_ERR_DUPLICATE_ID;
            }
        }
        count++;
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    w->opt_start = start;
    w->opt_count = count;
    return SHUI_OK;
}

static ShuiErr parse_widget_array(
    ManifestCtx *mc,
    uint16_t min_count,
    uint16_t max_count,
    uint16_t *out_start,
    uint16_t *out_count)
{
    uint16_t start = mc->m->widget_count;
    uint16_t count = 0;
    ShuiErr er;

    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_WIDGET_INVALID;
    if (!match_ch(&mc->cur, ']')) {
        for (;;) {
            ShuiWidget *w;
            int has_id = 0, has_type = 0, has_min = 0, has_max = 0;
            int has_label = 0, has_cmd = 0, has_opts = 0, has_btns = 0;
            int has_cols = 0, has_height = 0, has_source = 0;
            char source[32];
            uint16_t k;

            if (count >= max_count) return SHUI_ERR_WIDGET_INVALID;
            if (mc->m->widget_count >= SHUI_MAX_WIDGETS_TOTAL) return SHUI_ERR_CAPACITY;
            w = &mc->m->widgets[mc->m->widget_count++];
            memset(w, 0, sizeof(*w));
            w->enable_bit = -1;
            w->bins = 256u;
            w->max_swatches = 32u;
            w->max_points = 16u;
            w->rows = 3u;
            w->columns = 3u;
            w->row_height = 24u;
            source[0] = '\0';

            if (!match_ch(&mc->cur, '{')) return SHUI_ERR_WIDGET_INVALID;
            if (!match_ch(&mc->cur, '}')) {
                for (;;) {
                    char key[32];
                    er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
                    if (er != SHUI_OK) return er;
                    if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;

                    if (strcmp(key, "id") == 0) {
                        size_t sl = 0;
                        er = parse_json_string(&mc->cur, w->id, sizeof(w->id), &sl);
                        if (er != SHUI_OK || sl == 0u || sl > 48u) return SHUI_ERR_WIDGET_INVALID;
                        has_id = 1;
                    } else if (strcmp(key, "type") == 0) {
                        char ts[32];
                        er = parse_json_string(&mc->cur, ts, sizeof(ts), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                        if (!parse_widget_type(ts, &w->type)) {
                            set_err(&mc->cur, SHUI_ERR_UNKNOWN_WIDGET, ts);
                            return SHUI_ERR_UNKNOWN_WIDGET;
                        }
                        has_type = 1;
                    } else if (strcmp(key, "label") == 0) {
                        char lbuf[96];
                        er = parse_json_string(&mc->cur, lbuf, sizeof(lbuf), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                        shui_utf8_to_macroman(lbuf, w->label, sizeof(w->label));
                        has_label = 1;
                    } else if (strcmp(key, "bind") == 0) {
                        er = parse_json_string(&mc->cur, w->bind, sizeof(w->bind), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                    } else if (strcmp(key, "unit") == 0) {
                        er = parse_json_string(&mc->cur, w->unit, sizeof(w->unit), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                    } else if (strcmp(key, "text") == 0) {
                        char tbuf[192];
                        er = parse_json_string(&mc->cur, tbuf, sizeof(tbuf), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                        shui_utf8_to_macroman(tbuf, w->str_val, sizeof(w->str_val));
                    } else if (strcmp(key, "source") == 0) {
                        er = parse_json_string(&mc->cur, source, sizeof(source), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                        has_source = 1;
                    } else if (strcmp(key, "variant") == 0) {
                        char vs[24];
                        er = parse_json_string(&mc->cur, vs, sizeof(vs), NULL);
                        if (er != SHUI_OK) return SHUI_ERR_WIDGET_INVALID;
                        if (strcmp(vs, "primary") == 0) w->variant = SHUI_BTN_PRIMARY;
                        else if (strcmp(vs, "danger") == 0) w->variant = SHUI_BTN_DANGER;
                        else if (strcmp(vs, "toggle") == 0) w->variant = SHUI_BTN_TOGGLE;
                        else w->variant = SHUI_BTN_DEFAULT;
                    } else if (strcmp(key, "min") == 0) {
                        er = parse_json_double(&mc->cur, &w->min_val);
                        if (er != SHUI_OK) return er;
                        has_min = 1;
                    } else if (strcmp(key, "max") == 0) {
                        er = parse_json_double(&mc->cur, &w->max_val);
                        if (er != SHUI_OK) return er;
                        has_max = 1;
                    } else if (strcmp(key, "step") == 0) {
                        er = parse_json_double(&mc->cur, &w->step_val);
                        if (er != SHUI_OK) return er;
                    } else if (strcmp(key, "default") == 0) {
                        int ch = peek_ch(&mc->cur);
                        if (ch == 't' || ch == 'f') {
                            int b = 0;
                            er = parse_json_bool(&mc->cur, &b);
                            if (er != SHUI_OK) return er;
                            if (b) w->flags |= SHUI_WF_DEFAULT_BOOL;
                        } else if (ch == '"') {
                            er = parse_json_string(&mc->cur, w->str_val, sizeof(w->str_val), NULL);
                            if (er != SHUI_OK) return er;
                        } else {
                            er = parse_json_double(&mc->cur, &w->default_val);
                            if (er != SHUI_OK) return er;
                        }
                    } else if (strcmp(key, "precision") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 4) return SHUI_ERR_WIDGET_INVALID;
                        w->precision = (uint8_t)v;
                    } else if (strcmp(key, "cmd") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_WIDGET_INVALID;
                        w->cmd = (uint32_t)v;
                        has_cmd = 1;
                    } else if (strcmp(key, "toggle_cmd") == 0 || strcmp(key, "play_cmd") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_WIDGET_INVALID;
                        w->cmd2 = (uint32_t)v;
                    } else if (strcmp(key, "reorder_cmd") == 0 || strcmp(key, "record_cmd") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_WIDGET_INVALID;
                        w->cmd3 = (uint32_t)v;
                    } else if (strcmp(key, "pan_cmd") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_WIDGET_INVALID;
                        w->cmd = (uint32_t)v;
                    } else if (strcmp(key, "enable_bit") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 4095) return SHUI_ERR_WIDGET_INVALID;
                        w->enable_bit = (int16_t)v;
                    } else if (strcmp(key, "popup_menu_id") == 0) {
                        if (!parse_json_null(&mc->cur)) {
                            int64_t pmid = 0;
                            er = parse_json_i64(&mc->cur, &pmid);
                            if (er != SHUI_OK || pmid < SHUI_POPUP_ID_MIN || pmid > SHUI_POPUP_ID_MAX) {
                                return SHUI_ERR_POPUP_ID_INVALID;
                            }
                            if (bitset_test(mc->used_popup_ids, (int)(pmid - SHUI_POPUP_ID_MIN))) {
                                return SHUI_ERR_POPUP_ID_COLLISION;
                            }
                            bitset_set(mc->used_popup_ids, (int)(pmid - SHUI_POPUP_ID_MIN));
                            w->popup_menu_id = (uint16_t)pmid;
                        }
                    } else if (strcmp(key, "options") == 0) {
                        er = parse_popup_options(mc, w);
                        if (er != SHUI_OK) return er;
                        has_opts = 1;
                    } else if (strcmp(key, "buttons") == 0) {
                        er = parse_row_buttons(mc, w);
                        if (er != SHUI_OK) return er;
                        has_btns = 1;
                    } else if (strcmp(key, "columns") == 0 || strcmp(key, "cols") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 1 || v > 16) return SHUI_ERR_WIDGET_INVALID;
                        w->columns = (uint8_t)v;
                        has_cols = 1;
                    } else if (strcmp(key, "rows") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 1 || v > 5) return SHUI_ERR_WIDGET_INVALID;
                        w->rows = (uint8_t)v;
                    } else if (strcmp(key, "max_swatches") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 1 || v > 256) return SHUI_ERR_WIDGET_INVALID;
                        w->max_swatches = (uint16_t)v;
                    } else if (strcmp(key, "bins") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || (v != 64 && v != 128 && v != 256)) {
                            return SHUI_ERR_WIDGET_INVALID;
                        }
                        w->bins = (uint16_t)v;
                    } else if (strcmp(key, "max_points") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 2 || v > 16) return SHUI_ERR_WIDGET_INVALID;
                        w->max_points = (uint8_t)v;
                    } else if (strcmp(key, "row_height") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 16 || v > 48) return SHUI_ERR_WIDGET_INVALID;
                        w->row_height = (uint8_t)v;
                    } else if (strcmp(key, "spacing") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 0 || v > 32) return SHUI_ERR_WIDGET_INVALID;
                        w->spacing = (uint8_t)v;
                    } else if (strcmp(key, "width") == 0 || strcmp(key, "max_width") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 1 || v > 512) return SHUI_ERR_WIDGET_INVALID;
                        w->width = (uint16_t)v;
                    } else if (strcmp(key, "height") == 0 || strcmp(key, "max_height") == 0) {
                        int64_t v = 0;
                        er = parse_json_i64(&mc->cur, &v);
                        if (er != SHUI_OK || v < 1 || v > 512) return SHUI_ERR_WIDGET_INVALID;
                        w->height = (uint16_t)v;
                        has_height = 1;
                    } else if (strcmp(key, "allow_custom") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_ALLOW_CUSTOM;
                    } else if (strcmp(key, "show_alpha") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_ALPHA;
                    } else if (strcmp(key, "show_thumbnails") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_THUMBS;
                    } else if (strcmp(key, "show_visibility") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_VISIBILITY;
                    } else if (strcmp(key, "show_opacity") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_OPACITY;
                    } else if (strcmp(key, "allow_reorder") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_ALLOW_REORDER;
                    } else if (strcmp(key, "show_play_button") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_PLAY;
                    } else if (strcmp(key, "show_record_button") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_RECORD;
                    } else if (strcmp(key, "show_viewport_rect") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_SHOW_VP_RECT;
                    } else if (strcmp(key, "interactive") == 0) {
                        int b = 0;
                        er = parse_json_bool(&mc->cur, &b);
                        if (er != SHUI_OK) return er;
                        if (b) w->flags |= SHUI_WF_INTERACTIVE;
                    } else {
                        er = skip_json_value(&mc->cur);
                        if (er != SHUI_OK) return er;
                    }
                    if (match_ch(&mc->cur, ',')) continue;
                    if (match_ch(&mc->cur, '}')) break;
                    return SHUI_ERR_JSON_SYNTAX;
                }
            }

            if (!has_id || !has_type) return SHUI_ERR_WIDGET_INVALID;
            for (k = 0; k < count; ++k) {
                if (strcmp(mc->m->widgets[start + k].id, w->id) == 0) {
                    return SHUI_ERR_DUPLICATE_ID;
                }
            }

            switch (w->type) {
            case SHUI_WIDGET_SLIDER:
            case SHUI_WIDGET_NUMBER:
                if (!has_min || !has_max || !(w->min_val < w->max_val)) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            case SHUI_WIDGET_POPUP:
                if (!has_opts || w->opt_count == 0u) return SHUI_ERR_WIDGET_INVALID;
                break;
            case SHUI_WIDGET_BUTTON:
                if (!has_label || !has_cmd) return SHUI_ERR_WIDGET_INVALID;
                break;
            case SHUI_WIDGET_BUTTON_ROW:
                if (!has_btns || w->opt_count == 0u) return SHUI_ERR_WIDGET_INVALID;
                break;
            case SHUI_WIDGET_SWATCH_GRID:
                if (!has_cols || w->columns < 1u || w->columns > 16u) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            case SHUI_WIDGET_TREE_LIST:
                if (!has_source || strcmp(source, "tree_items") != 0) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            case SHUI_WIDGET_HISTORY_LIST:
                if (!has_source || strcmp(source, "history_items") != 0) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            case SHUI_WIDGET_ACTION_LIST:
                if (!has_source || strcmp(source, "action_items") != 0) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            case SHUI_WIDGET_ANCHOR_GRID:
                if (w->columns < 1u || w->columns > 5u || w->rows < 1u || w->rows > 5u) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            case SHUI_WIDGET_LIVE_CANVAS:
                if (!has_height || w->height < 32u || w->height > 512u) {
                    return SHUI_ERR_WIDGET_INVALID;
                }
                break;
            default:
                break;
            }

            count++;
            if (match_ch(&mc->cur, ',')) continue;
            if (match_ch(&mc->cur, ']')) break;
            return SHUI_ERR_JSON_SYNTAX;
        }
    }

    if (count < min_count) return SHUI_ERR_WIDGET_INVALID;
    *out_start = start;
    *out_count = count;
    return SHUI_OK;
}

/* ========================================================================= */
/* Toolbar, dock_panels, dialogs, task_bar, doc_tabs parsers                 */
/* ========================================================================= */

static int parse_gesture_mode(const char *s, uint8_t *out)
{
    if (strcmp(s, "point") == 0)         { *out = SHUI_GESTURE_POINT; return 1; }
    if (strcmp(s, "drag_rect") == 0)     { *out = SHUI_GESTURE_DRAG_RECT; return 1; }
    if (strcmp(s, "drag_line") == 0)     { *out = SHUI_GESTURE_DRAG_LINE; return 1; }
    if (strcmp(s, "polyline") == 0)      { *out = SHUI_GESTURE_POLYLINE; return 1; }
    if (strcmp(s, "bezier") == 0)        { *out = SHUI_GESTURE_BEZIER; return 1; }
    if (strcmp(s, "transform_box") == 0) { *out = SHUI_GESTURE_TRANSFORM_BOX; return 1; }
    if (strcmp(s, "pan") == 0)           { *out = SHUI_GESTURE_PAN; return 1; }
    if (strcmp(s, "zoom") == 0)          { *out = SHUI_GESTURE_ZOOM; return 1; }
    if (strcmp(s, "none") == 0)          { *out = SHUI_GESTURE_NONE; return 1; }
    return 0;
}

static int parse_cursor_kind(const char *s, uint8_t *out)
{
    if (strcmp(s, "arrow") == 0)       { *out = SHUI_CURSOR_ARROW; return 1; }
    if (strcmp(s, "crosshair") == 0)   { *out = SHUI_CURSOR_CROSSHAIR; return 1; }
    if (strcmp(s, "hand") == 0)        { *out = SHUI_CURSOR_HAND; return 1; }
    if (strcmp(s, "grab") == 0)        { *out = SHUI_CURSOR_GRAB; return 1; }
    if (strcmp(s, "zoom_in") == 0)     { *out = SHUI_CURSOR_ZOOM_IN; return 1; }
    if (strcmp(s, "zoom_out") == 0)    { *out = SHUI_CURSOR_ZOOM_OUT; return 1; }
    if (strcmp(s, "ibeam") == 0)       { *out = SHUI_CURSOR_IBEAM; return 1; }
    if (strcmp(s, "move") == 0)        { *out = SHUI_CURSOR_MOVE; return 1; }
    if (strcmp(s, "dropper") == 0)     { *out = SHUI_CURSOR_DROPPER; return 1; }
    if (strcmp(s, "resize_ns") == 0)   { *out = SHUI_CURSOR_RESIZE_NS; return 1; }
    if (strcmp(s, "resize_ew") == 0)   { *out = SHUI_CURSOR_RESIZE_EW; return 1; }
    if (strcmp(s, "resize_nwse") == 0) { *out = SHUI_CURSOR_RESIZE_NWSE; return 1; }
    if (strcmp(s, "resize_nesw") == 0) { *out = SHUI_CURSOR_RESIZE_NESW; return 1; }
    return 0;
}

static ShuiErr parse_toolbar(ManifestCtx *mc)
{
    ShuiErr er;
    int has_groups = 0;

    mc->m->has_toolbar = 1;
    mc->m->toolbar_max_columns = 2u;

    if (!match_ch(&mc->cur, '{')) return SHUI_ERR_TOOLBAR_INVALID;
    if (match_ch(&mc->cur, '}')) return SHUI_ERR_TOOLBAR_INVALID;

    for (;;) {
        char key[32];
        er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
        if (er != SHUI_OK) return er;
        if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;

        if (strcmp(key, "max_columns") == 0) {
            int64_t v = 0;
            er = parse_json_i64(&mc->cur, &v);
            if (er != SHUI_OK || v < 1 || v > 4) return SHUI_ERR_TOOLBAR_INVALID;
            mc->m->toolbar_max_columns = (uint8_t)v;
        } else if (strcmp(key, "groups") == 0) {
            has_groups = 1;
            if (!match_ch(&mc->cur, '[')) return SHUI_ERR_TOOLBAR_INVALID;
            if (match_ch(&mc->cur, ']')) return SHUI_ERR_TOOLBAR_INVALID;
            for (;;) {
                ShuiToolGroup *grp;
                uint16_t gk;
                int has_gid = 0, has_tools = 0;
                if (mc->m->tool_group_count >= SHUI_MAX_TOOL_GROUPS) {
                    return SHUI_ERR_TOOLBAR_INVALID;
                }
                grp = &mc->m->tool_groups[mc->m->tool_group_count++];
                memset(grp, 0, sizeof(*grp));
                grp->tool_start = mc->m->tool_count;

                if (!match_ch(&mc->cur, '{')) return SHUI_ERR_TOOLBAR_INVALID;
                if (!match_ch(&mc->cur, '}')) {
                    for (;;) {
                        char gkey[32];
                        er = parse_json_string(&mc->cur, gkey, sizeof(gkey), NULL);
                        if (er != SHUI_OK) return er;
                        if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                        if (strcmp(gkey, "group_id") == 0) {
                            size_t sl = 0;
                            er = parse_json_string(&mc->cur, grp->group_id, sizeof(grp->group_id), &sl);
                            if (er != SHUI_OK || sl == 0u || sl > 48u) return SHUI_ERR_TOOLBAR_INVALID;
                            has_gid = 1;
                        } else if (strcmp(gkey, "tools") == 0) {
                            uint16_t tcount = 0;
                            has_tools = 1;
                            if (!match_ch(&mc->cur, '[')) return SHUI_ERR_TOOLBAR_INVALID;
                            if (match_ch(&mc->cur, ']')) return SHUI_ERR_TOOLBAR_INVALID;
                            for (;;) {
                                ShuiTool *t;
                                uint16_t tk;
                                int has_tid = 0, has_gm = 0;
                                if (tcount >= SHUI_MAX_TOOLS_PER_GROUP) return SHUI_ERR_TOOLBAR_INVALID;
                                if (mc->m->tool_count >= SHUI_MAX_TOOLS_TOTAL) return SHUI_ERR_CAPACITY;
                                t = &mc->m->tools[mc->m->tool_count++];
                                memset(t, 0, sizeof(*t));
                                t->cursor_kind = SHUI_CURSOR_ARROW;

                                if (!match_ch(&mc->cur, '{')) return SHUI_ERR_TOOLBAR_INVALID;
                                if (!match_ch(&mc->cur, '}')) {
                                    for (;;) {
                                        char tkey[32];
                                        er = parse_json_string(&mc->cur, tkey, sizeof(tkey), NULL);
                                        if (er != SHUI_OK) return er;
                                        if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                                        if (strcmp(tkey, "id") == 0) {
                                            size_t sl = 0;
                                            er = parse_json_string(&mc->cur, t->id, sizeof(t->id), &sl);
                                            if (er != SHUI_OK || sl == 0u || sl > 48u) {
                                                return SHUI_ERR_TOOLBAR_INVALID;
                                            }
                                            has_tid = 1;
                                        } else if (strcmp(tkey, "label") == 0) {
                                            char lbuf[80];
                                            er = parse_json_string(&mc->cur, lbuf, sizeof(lbuf), NULL);
                                            if (er != SHUI_OK) return SHUI_ERR_TOOLBAR_INVALID;
                                            shui_utf8_to_macroman(lbuf, t->label, sizeof(t->label));
                                        } else if (strcmp(tkey, "glyph") == 0) {
                                            er = parse_json_string(&mc->cur, t->glyph, sizeof(t->glyph), NULL);
                                            if (er != SHUI_OK) return SHUI_ERR_TOOLBAR_INVALID;
                                        } else if (strcmp(tkey, "shortcut") == 0) {
                                            er = parse_json_string(&mc->cur, t->shortcut, sizeof(t->shortcut), NULL);
                                            if (er != SHUI_OK) return SHUI_ERR_TOOLBAR_INVALID;
                                        } else if (strcmp(tkey, "spring_key") == 0) {
                                            er = parse_json_string(&mc->cur, t->spring_key, sizeof(t->spring_key), NULL);
                                            if (er != SHUI_OK) return SHUI_ERR_TOOLBAR_INVALID;
                                        } else if (strcmp(tkey, "gesture_mode") == 0) {
                                            char gs[24];
                                            er = parse_json_string(&mc->cur, gs, sizeof(gs), NULL);
                                            if (er != SHUI_OK || !parse_gesture_mode(gs, &t->gesture_mode)) {
                                                return SHUI_ERR_TOOLBAR_INVALID;
                                            }
                                            has_gm = 1;
                                        } else if (strcmp(tkey, "cursor_kind") == 0) {
                                            char cs[24];
                                            er = parse_json_string(&mc->cur, cs, sizeof(cs), NULL);
                                            if (er != SHUI_OK || !parse_cursor_kind(cs, &t->cursor_kind)) {
                                                return SHUI_ERR_TOOLBAR_INVALID;
                                            }
                                        } else if (strcmp(tkey, "options_schema") == 0) {
                                            er = parse_widget_array(mc, 0u, SHUI_MAX_TOOL_OPTIONS,
                                                                    &t->opt_start, &t->opt_count);
                                            if (er != SHUI_OK) return er;
                                        } else {
                                            er = skip_json_value(&mc->cur);
                                            if (er != SHUI_OK) return er;
                                        }
                                        if (match_ch(&mc->cur, ',')) continue;
                                        if (match_ch(&mc->cur, '}')) break;
                                        return SHUI_ERR_JSON_SYNTAX;
                                    }
                                }
                                if (!has_tid || !has_gm) return SHUI_ERR_TOOLBAR_INVALID;
                                for (tk = 0; tk + 1u < mc->m->tool_count; ++tk) {
                                    if (strcmp(mc->m->tools[tk].id, t->id) == 0) {
                                        return SHUI_ERR_DUPLICATE_ID;
                                    }
                                }
                                tcount++;
                                if (match_ch(&mc->cur, ',')) continue;
                                if (match_ch(&mc->cur, ']')) break;
                                return SHUI_ERR_JSON_SYNTAX;
                            }
                            grp->tool_count = tcount;
                        } else {
                            er = skip_json_value(&mc->cur);
                            if (er != SHUI_OK) return er;
                        }
                        if (match_ch(&mc->cur, ',')) continue;
                        if (match_ch(&mc->cur, '}')) break;
                        return SHUI_ERR_JSON_SYNTAX;
                    }
                }
                if (!has_gid || !has_tools || grp->tool_count == 0u) {
                    return SHUI_ERR_TOOLBAR_INVALID;
                }
                for (gk = 0; gk + 1u < mc->m->tool_group_count; ++gk) {
                    if (strcmp(mc->m->tool_groups[gk].group_id, grp->group_id) == 0) {
                        return SHUI_ERR_DUPLICATE_ID;
                    }
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, ']')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        } else {
            er = skip_json_value(&mc->cur);
            if (er != SHUI_OK) return er;
        }
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, '}')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }

    return has_groups ? SHUI_OK : SHUI_ERR_TOOLBAR_INVALID;
}

static ShuiErr parse_dock_panels(ManifestCtx *mc)
{
    ShuiErr er;
    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_PANEL_INVALID;
    if (match_ch(&mc->cur, ']')) return SHUI_OK;

    for (;;) {
        ShuiDockPanel *p;
        uint16_t k;
        int has_id = 0, has_widgets = 0;

        if (mc->m->dock_panel_count >= SHUI_MAX_DOCK_PANELS) {
            return SHUI_ERR_PANEL_INVALID;
        }
        p = &mc->m->dock_panels[mc->m->dock_panel_count++];
        memset(p, 0, sizeof(*p));
        p->default_visible = 1u;
        p->min_width = 220u;
        p->min_height = 160u;

        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_PANEL_INVALID;
        if (!match_ch(&mc->cur, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "id") == 0) {
                    size_t sl = 0;
                    er = parse_json_string(&mc->cur, p->id, sizeof(p->id), &sl);
                    if (er != SHUI_OK || sl == 0u || sl > 48u) return SHUI_ERR_PANEL_INVALID;
                    has_id = 1;
                } else if (strcmp(key, "title") == 0) {
                    char tbuf[64];
                    er = parse_json_string(&mc->cur, tbuf, sizeof(tbuf), NULL);
                    if (er != SHUI_OK) return SHUI_ERR_PANEL_INVALID;
                    shui_utf8_to_macroman(tbuf, p->title, sizeof(p->title));
                } else if (strcmp(key, "tab_group") == 0) {
                    er = parse_json_string(&mc->cur, p->tab_group, sizeof(p->tab_group), NULL);
                    if (er != SHUI_OK) return SHUI_ERR_PANEL_INVALID;
                } else if (strcmp(key, "default_visible") == 0) {
                    int b = 1;
                    er = parse_json_bool(&mc->cur, &b);
                    if (er != SHUI_OK) return er;
                    p->default_visible = (uint8_t)(b ? 1 : 0);
                } else if (strcmp(key, "min_width") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 120 || v > 400) return SHUI_ERR_PANEL_INVALID;
                    p->min_width = (uint16_t)v;
                } else if (strcmp(key, "min_height") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 80 || v > 800) return SHUI_ERR_PANEL_INVALID;
                    p->min_height = (uint16_t)v;
                } else if (strcmp(key, "widgets") == 0) {
                    er = parse_widget_array(mc, 1u, SHUI_MAX_PANEL_WIDGETS,
                                            &p->widget_start, &p->widget_count);
                    if (er != SHUI_OK) return er;
                    has_widgets = 1;
                } else {
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (!has_id || !has_widgets || p->widget_count == 0u) {
            return SHUI_ERR_PANEL_INVALID;
        }
        for (k = 0; k + 1u < mc->m->dock_panel_count; ++k) {
            if (strcmp(mc->m->dock_panels[k].id, p->id) == 0) {
                return SHUI_ERR_DUPLICATE_ID;
            }
        }
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    return SHUI_OK;
}

static ShuiErr parse_dialogs(ManifestCtx *mc)
{
    ShuiErr er;
    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_DIALOG_INVALID;
    if (match_ch(&mc->cur, ']')) return SHUI_OK;

    for (;;) {
        ShuiDialog *d;
        uint16_t k;
        int has_id = 0, has_layout = 0, has_commit = 0, has_params = 0;

        if (mc->m->dialog_count >= SHUI_MAX_DIALOGS) {
            return SHUI_ERR_DIALOG_INVALID;
        }
        d = &mc->m->dialogs[mc->m->dialog_count++];
        memset(d, 0, sizeof(*d));
        d->width = 440u;
        d->height = 320u;
        d->preview_debounce_ms = 80u;

        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_DIALOG_INVALID;
        if (!match_ch(&mc->cur, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "id") == 0) {
                    size_t sl = 0;
                    er = parse_json_string(&mc->cur, d->id, sizeof(d->id), &sl);
                    if (er != SHUI_OK || sl == 0u || sl > 48u) return SHUI_ERR_DIALOG_INVALID;
                    has_id = 1;
                } else if (strcmp(key, "title") == 0) {
                    char tbuf[96];
                    er = parse_json_string(&mc->cur, tbuf, sizeof(tbuf), NULL);
                    if (er != SHUI_OK) return SHUI_ERR_DIALOG_INVALID;
                    shui_utf8_to_macroman(tbuf, d->title, sizeof(d->title));
                } else if (strcmp(key, "layout") == 0) {
                    char ls[24];
                    er = parse_json_string(&mc->cur, ls, sizeof(ls), NULL);
                    if (er != SHUI_OK) return SHUI_ERR_DIALOG_INVALID;
                    if (strcmp(ls, "stack") == 0) d->layout = SHUI_DLG_STACK;
                    else if (strcmp(ls, "sidebar") == 0) d->layout = SHUI_DLG_SIDEBAR;
                    else if (strcmp(ls, "tabs") == 0) d->layout = SHUI_DLG_TABS;
                    else if (strcmp(ls, "studio") == 0) d->layout = SHUI_DLG_STUDIO;
                    else return SHUI_ERR_DIALOG_INVALID;
                    has_layout = 1;
                } else if (strcmp(key, "width") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 200 || v > 760) return SHUI_ERR_DIALOG_INVALID;
                    d->width = (uint16_t)v;
                } else if (strcmp(key, "height") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 140 || v > 540) return SHUI_ERR_DIALOG_INVALID;
                    d->height = (uint16_t)v;
                } else if (strcmp(key, "preview_debounce_ms") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 0 || v > 500) return SHUI_ERR_DIALOG_INVALID;
                    d->preview_debounce_ms = (uint16_t)v;
                } else if (strcmp(key, "preview_cmd") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DIALOG_INVALID;
                    d->preview_cmd = (uint32_t)v;
                } else if (strcmp(key, "clear_preview_cmd") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DIALOG_INVALID;
                    d->clear_preview_cmd = (uint32_t)v;
                } else if (strcmp(key, "commit_cmd") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v <= 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DIALOG_INVALID;
                    d->commit_cmd = (uint32_t)v;
                    has_commit = 1;
                } else if (strcmp(key, "cancel_cmd") == 0) {
                    int64_t v = 0;
                    er = parse_json_i64(&mc->cur, &v);
                    if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DIALOG_INVALID;
                    d->cancel_cmd = (uint32_t)v;
                } else if (strcmp(key, "params") == 0) {
                    er = parse_widget_array(mc, 1u, SHUI_MAX_DIALOG_PARAMS,
                                            &d->param_start, &d->param_count);
                    if (er != SHUI_OK) return er;
                    has_params = 1;
                } else if (strcmp(key, "sections") == 0) {
                    uint16_t sstart = mc->m->dialog_section_count;
                    uint16_t scount = 0;
                    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_DIALOG_INVALID;
                    if (!match_ch(&mc->cur, ']')) {
                        for (;;) {
                            ShuiDialogSection *sec;
                            if (mc->m->dialog_section_count >= SHUI_MAX_DIALOG_SECTIONS) {
                                return SHUI_ERR_CAPACITY;
                            }
                            sec = &mc->m->dialog_sections[mc->m->dialog_section_count++];
                            memset(sec, 0, sizeof(*sec));
                            sec->ref_start = mc->m->section_ref_count;
                            if (!match_ch(&mc->cur, '{')) return SHUI_ERR_DIALOG_INVALID;
                            if (!match_ch(&mc->cur, '}')) {
                                for (;;) {
                                    char skey[24];
                                    er = parse_json_string(&mc->cur, skey, sizeof(skey), NULL);
                                    if (er != SHUI_OK) return er;
                                    if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                                    if (strcmp(skey, "id") == 0) {
                                        er = parse_json_string(&mc->cur, sec->id, sizeof(sec->id), NULL);
                                        if (er != SHUI_OK) return SHUI_ERR_DIALOG_INVALID;
                                    } else if (strcmp(skey, "label") == 0) {
                                        char lbuf[96];
                                        er = parse_json_string(&mc->cur, lbuf, sizeof(lbuf), NULL);
                                        if (er != SHUI_OK) return SHUI_ERR_DIALOG_INVALID;
                                        shui_utf8_to_macroman(lbuf, sec->label, sizeof(sec->label));
                                    } else if (strcmp(skey, "widget_ids") == 0) {
                                        if (!match_ch(&mc->cur, '[')) return SHUI_ERR_DIALOG_INVALID;
                                        if (!match_ch(&mc->cur, ']')) {
                                            for (;;) {
                                                char wid[49];
                                                uint16_t wi;
                                                er = parse_json_string(&mc->cur, wid, sizeof(wid), NULL);
                                                if (er != SHUI_OK) return SHUI_ERR_DIALOG_INVALID;
                                                for (wi = 0; wi < d->param_count; ++wi) {
                                                    if (strcmp(mc->m->widgets[d->param_start + wi].id, wid) == 0) {
                                                        if (mc->m->section_ref_count >= SHUI_MAX_SECTION_WIDGET_REFS) {
                                                            return SHUI_ERR_CAPACITY;
                                                        }
                                                        mc->m->section_refs[mc->m->section_ref_count++] =
                                                            (uint16_t)(d->param_start + wi);
                                                        sec->ref_count++;
                                                        break;
                                                    }
                                                }
                                                if (match_ch(&mc->cur, ',')) continue;
                                                if (match_ch(&mc->cur, ']')) break;
                                                return SHUI_ERR_JSON_SYNTAX;
                                            }
                                        }
                                    } else {
                                        er = skip_json_value(&mc->cur);
                                        if (er != SHUI_OK) return er;
                                    }
                                    if (match_ch(&mc->cur, ',')) continue;
                                    if (match_ch(&mc->cur, '}')) break;
                                    return SHUI_ERR_JSON_SYNTAX;
                                }
                            }
                            scount++;
                            if (match_ch(&mc->cur, ',')) continue;
                            if (match_ch(&mc->cur, ']')) break;
                            return SHUI_ERR_JSON_SYNTAX;
                        }
                    }
                    d->section_start = sstart;
                    d->section_count = scount;
                } else {
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (!has_id || !has_layout || !has_commit || !has_params || d->param_count == 0u) {
            return SHUI_ERR_DIALOG_INVALID;
        }
        for (k = 0; k + 1u < mc->m->dialog_count; ++k) {
            if (strcmp(mc->m->dialogs[k].id, d->id) == 0) {
                return SHUI_ERR_DUPLICATE_ID;
            }
        }
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    return SHUI_OK;
}

static ShuiErr parse_task_bar(ManifestCtx *mc)
{
    ShuiErr er;
    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_TASKBAR_INVALID;
    if (match_ch(&mc->cur, ']')) return SHUI_OK;

    for (;;) {
        ShuiTaskBarGroup *g;
        uint16_t k;
        int has_id = 0, has_ctx = 0, has_items = 0;

        if (mc->m->taskbar_group_count >= SHUI_MAX_TASKBAR_GROUPS) {
            return SHUI_ERR_TASKBAR_INVALID;
        }
        g = &mc->m->taskbar_groups[mc->m->taskbar_group_count++];
        memset(g, 0, sizeof(*g));
        g->item_start = mc->m->taskbar_item_count;

        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_TASKBAR_INVALID;
        if (!match_ch(&mc->cur, '}')) {
            for (;;) {
                char key[32];
                er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
                if (er != SHUI_OK) return er;
                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                if (strcmp(key, "id") == 0) {
                    size_t sl = 0;
                    er = parse_json_string(&mc->cur, g->id, sizeof(g->id), &sl);
                    if (er != SHUI_OK || sl == 0u || sl > 48u) return SHUI_ERR_TASKBAR_INVALID;
                    has_id = 1;
                } else if (strcmp(key, "context_when") == 0) {
                    size_t sl = 0;
                    er = parse_json_string(&mc->cur, g->context_when, sizeof(g->context_when), &sl);
                    if (er != SHUI_OK || sl == 0u) return SHUI_ERR_TASKBAR_INVALID;
                    has_ctx = 1;
                } else if (strcmp(key, "items") == 0) {
                    uint16_t icount = 0;
                    has_items = 1;
                    if (!match_ch(&mc->cur, '[')) return SHUI_ERR_TASKBAR_INVALID;
                    if (match_ch(&mc->cur, ']')) return SHUI_ERR_TASKBAR_INVALID;
                    for (;;) {
                        ShuiTaskBarItem *it;
                        if (icount >= SHUI_MAX_TASKBAR_ITEMS_PER_GRP) {
                            return SHUI_ERR_TASKBAR_INVALID;
                        }
                        if (mc->m->taskbar_item_count >= SHUI_MAX_TASKBAR_ITEMS_TOTAL) {
                            return SHUI_ERR_CAPACITY;
                        }
                        it = &mc->m->taskbar_items[mc->m->taskbar_item_count++];
                        memset(it, 0, sizeof(*it));
                        it->enable_bit = -1;
                        if (!match_ch(&mc->cur, '{')) return SHUI_ERR_TASKBAR_INVALID;
                        if (!match_ch(&mc->cur, '}')) {
                            for (;;) {
                                char ikey[24];
                                er = parse_json_string(&mc->cur, ikey, sizeof(ikey), NULL);
                                if (er != SHUI_OK) return er;
                                if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;
                                if (strcmp(ikey, "id") == 0) {
                                    er = parse_json_string(&mc->cur, it->id, sizeof(it->id), NULL);
                                    if (er != SHUI_OK) return SHUI_ERR_TASKBAR_INVALID;
                                } else if (strcmp(ikey, "label") == 0) {
                                    char lbuf[96];
                                    er = parse_json_string(&mc->cur, lbuf, sizeof(lbuf), NULL);
                                    if (er != SHUI_OK) return SHUI_ERR_TASKBAR_INVALID;
                                    shui_utf8_to_macroman(lbuf, it->label, sizeof(it->label));
                                } else if (strcmp(ikey, "icon") == 0) {
                                    er = parse_json_string(&mc->cur, it->icon, sizeof(it->icon), NULL);
                                    if (er != SHUI_OK) return SHUI_ERR_TASKBAR_INVALID;
                                } else if (strcmp(ikey, "cmd") == 0) {
                                    int64_t v = 0;
                                    er = parse_json_i64(&mc->cur, &v);
                                    if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) {
                                        return SHUI_ERR_TASKBAR_INVALID;
                                    }
                                    it->cmd = (uint32_t)v;
                                } else if (strcmp(ikey, "enable_bit") == 0) {
                                    int64_t v = 0;
                                    er = parse_json_i64(&mc->cur, &v);
                                    if (er != SHUI_OK || v < 0 || v > 4095) {
                                        return SHUI_ERR_TASKBAR_INVALID;
                                    }
                                    it->enable_bit = (int16_t)v;
                                } else {
                                    er = skip_json_value(&mc->cur);
                                    if (er != SHUI_OK) return er;
                                }
                                if (match_ch(&mc->cur, ',')) continue;
                                if (match_ch(&mc->cur, '}')) break;
                                return SHUI_ERR_JSON_SYNTAX;
                            }
                        }
                        icount++;
                        if (match_ch(&mc->cur, ',')) continue;
                        if (match_ch(&mc->cur, ']')) break;
                        return SHUI_ERR_JSON_SYNTAX;
                    }
                    g->item_count = icount;
                } else {
                    er = skip_json_value(&mc->cur);
                    if (er != SHUI_OK) return er;
                }
                if (match_ch(&mc->cur, ',')) continue;
                if (match_ch(&mc->cur, '}')) break;
                return SHUI_ERR_JSON_SYNTAX;
            }
        }
        if (!has_id || !has_ctx || !has_items || g->item_count == 0u) {
            return SHUI_ERR_TASKBAR_INVALID;
        }
        for (k = 0; k + 1u < mc->m->taskbar_group_count; ++k) {
            if (strcmp(mc->m->taskbar_groups[k].id, g->id) == 0) {
                return SHUI_ERR_DUPLICATE_ID;
            }
        }
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, ']')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    return SHUI_OK;
}

static ShuiErr parse_doc_tabs(ManifestCtx *mc)
{
    ShuiDocTabsConfig *dt = &mc->m->doc_tabs;
    int has_max = 0;
    ShuiErr er;

    dt->present = 1u;
    dt->show_dirty_dot = 1u;
    dt->show_close_button = 1u;

    if (!match_ch(&mc->cur, '{')) return SHUI_ERR_DOCTABS_INVALID;
    if (match_ch(&mc->cur, '}')) return SHUI_ERR_DOCTABS_INVALID;

    for (;;) {
        char key[32];
        er = parse_json_string(&mc->cur, key, sizeof(key), NULL);
        if (er != SHUI_OK) return er;
        if (!match_ch(&mc->cur, ':')) return SHUI_ERR_JSON_SYNTAX;

        if (strcmp(key, "max_slots") == 0) {
            int64_t v = 0;
            er = parse_json_i64(&mc->cur, &v);
            if (er != SHUI_OK || v < 1 || v > (int64_t)SHUI_DOC_TABS_MAX_SLOTS) {
                return SHUI_ERR_DOCTABS_INVALID;
            }
            dt->max_slots = (uint16_t)v;
            has_max = 1;
        } else if (strcmp(key, "show_dirty_dot") == 0) {
            int b = 1;
            er = parse_json_bool(&mc->cur, &b);
            if (er != SHUI_OK) return er;
            dt->show_dirty_dot = (uint8_t)(b ? 1 : 0);
        } else if (strcmp(key, "show_close_button") == 0) {
            int b = 1;
            er = parse_json_bool(&mc->cur, &b);
            if (er != SHUI_OK) return er;
            dt->show_close_button = (uint8_t)(b ? 1 : 0);
        } else if (strcmp(key, "switch_cmd") == 0) {
            int64_t v = 0;
            er = parse_json_i64(&mc->cur, &v);
            if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DOCTABS_INVALID;
            dt->switch_cmd = (uint32_t)v;
        } else if (strcmp(key, "close_cmd") == 0) {
            int64_t v = 0;
            er = parse_json_i64(&mc->cur, &v);
            if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DOCTABS_INVALID;
            dt->close_cmd = (uint32_t)v;
        } else if (strcmp(key, "new_cmd") == 0) {
            int64_t v = 0;
            er = parse_json_i64(&mc->cur, &v);
            if (er != SHUI_OK || v < 0 || v > 0xFFFFFFFFLL) return SHUI_ERR_DOCTABS_INVALID;
            dt->new_cmd = (uint32_t)v;
        } else {
            er = skip_json_value(&mc->cur);
            if (er != SHUI_OK) return er;
        }
        if (match_ch(&mc->cur, ',')) continue;
        if (match_ch(&mc->cur, '}')) break;
        return SHUI_ERR_JSON_SYNTAX;
    }
    return has_max ? SHUI_OK : SHUI_ERR_DOCTABS_INVALID;
}

ShuiErr shui_parse_manifest(
    const char *json,
    size_t len,
    ShuiManifest *out,
    char *err_buf,
    size_t err_cap)
{
    ManifestCtx mc;
    int has_version = 0, has_app_id = 0, has_app_name = 0, has_menus = 0;
    size_t menus_pos = 0;
    ShuiErr er;

    if (err_buf && err_cap > 0u) err_buf[0] = '\0';
    if (!json || !out) return SHUI_ERR_NULL;

    memset(out, 0, sizeof(*out));
    memset(&mc, 0, sizeof(mc));
    mc.cur.src = json;
    mc.cur.len = len;
    mc.cur.err_buf = err_buf;
    mc.cur.err_cap = err_cap;
    mc.m = out;
    bitset_set(mc.used_menu_ids, SHUI_MENU_ID_APPLE);
    bitset_set(mc.used_popup_ids, SHUI_POPUP_FLYOUT_ID - SHUI_POPUP_ID_MIN);

    if (!match_ch(&mc.cur, '{')) {
        set_err(&mc.cur, SHUI_ERR_JSON_SYNTAX, "expected object");
        return SHUI_ERR_JSON_SYNTAX;
    }
    if (!match_ch(&mc.cur, '}')) {
        for (;;) {
            char key[32];
            er = parse_json_string(&mc.cur, key, sizeof(key), NULL);
            if (er != SHUI_OK) {
                set_err(&mc.cur, er, "invalid top-level key");
                return er;
            }
            if (!match_ch(&mc.cur, ':')) {
                set_err(&mc.cur, SHUI_ERR_JSON_SYNTAX, "expected colon");
                return SHUI_ERR_JSON_SYNTAX;
            }

            if (strcmp(key, "ui_version") == 0) {
                er = parse_json_string(&mc.cur, out->ui_version, sizeof(out->ui_version), NULL);
                if (er != SHUI_OK) {
                    return (er == SHUI_ERR_JSON_SYNTAX) ? er : SHUI_ERR_UNSUPPORTED_VERSION;
                }
                has_version = 1;
            } else if (strcmp(key, "app_id") == 0) {
                size_t sl = 0;
                er = parse_json_string(&mc.cur, out->app_id, sizeof(out->app_id), &sl);
                if (er != SHUI_OK || !valid_app_id(out->app_id, sl)) {
                    set_err(&mc.cur, SHUI_ERR_MANIFEST_INVALID, "invalid app_id");
                    return SHUI_ERR_MANIFEST_INVALID;
                }
                has_app_id = 1;
            } else if (strcmp(key, "app_name") == 0) {
                char nbuf[64];
                size_t sl = 0;
                er = parse_json_string(&mc.cur, nbuf, sizeof(nbuf), &sl);
                if (er != SHUI_OK || sl == 0u || sl > 32u) {
                    set_err(&mc.cur, SHUI_ERR_MANIFEST_INVALID, "invalid app_name");
                    return SHUI_ERR_MANIFEST_INVALID;
                }
                shui_utf8_to_macroman(nbuf, out->app_name, sizeof(out->app_name));
                has_app_name = 1;
            } else if (strcmp(key, "menu_auto_split") == 0) {
                int b = 0;
                er = parse_json_bool(&mc.cur, &b);
                if (er != SHUI_OK) return SHUI_ERR_MANIFEST_INVALID;
                out->menu_auto_split = (uint8_t)(b ? 1 : 0);
            } else if (strcmp(key, "menus") == 0) {
                skip_ws(&mc.cur);
                menus_pos = mc.cur.pos;
                has_menus = 1;
                er = skip_json_value(&mc.cur);
                if (er != SHUI_OK) return er;
            } else if (strcmp(key, "toolbar") == 0) {
                if (!parse_json_null(&mc.cur)) {
                    er = parse_toolbar(&mc);
                    if (er != SHUI_OK) {
                        set_err(&mc.cur, er, "toolbar");
                        return er;
                    }
                }
            } else if (strcmp(key, "dock_panels") == 0) {
                er = parse_dock_panels(&mc);
                if (er != SHUI_OK) {
                    set_err(&mc.cur, er, "dock_panels");
                    return er;
                }
            } else if (strcmp(key, "dialogs") == 0) {
                er = parse_dialogs(&mc);
                if (er != SHUI_OK) {
                    set_err(&mc.cur, er, "dialogs");
                    return er;
                }
            } else if (strcmp(key, "task_bar") == 0) {
                er = parse_task_bar(&mc);
                if (er != SHUI_OK) {
                    set_err(&mc.cur, er, "task_bar");
                    return er;
                }
            } else if (strcmp(key, "doc_tabs") == 0) {
                if (!parse_json_null(&mc.cur)) {
                    er = parse_doc_tabs(&mc);
                    if (er != SHUI_OK) {
                        set_err(&mc.cur, er, "doc_tabs");
                        return er;
                    }
                }
            } else {
                er = skip_json_value(&mc.cur);
                if (er != SHUI_OK) return er;
            }

            if (match_ch(&mc.cur, ',')) continue;
            if (match_ch(&mc.cur, '}')) break;
            set_err(&mc.cur, SHUI_ERR_JSON_SYNTAX, "expected comma or brace");
            return SHUI_ERR_JSON_SYNTAX;
        }
    }

    skip_ws(&mc.cur);
    if (mc.cur.pos != mc.cur.len) {
        set_err(&mc.cur, SHUI_ERR_JSON_SYNTAX, "trailing content");
        return SHUI_ERR_JSON_SYNTAX;
    }

    if (!has_version) {
        set_err(&mc.cur, SHUI_ERR_MISSING_VERSION, "ui_version required");
        return SHUI_ERR_MISSING_VERSION;
    }
    if (strcmp(out->ui_version, SHUI_VERSION_STR) != 0) {
        set_err(&mc.cur, SHUI_ERR_UNSUPPORTED_VERSION, out->ui_version);
        return SHUI_ERR_UNSUPPORTED_VERSION;
    }
    if (!has_app_id || !has_app_name || !has_menus) {
        set_err(&mc.cur, SHUI_ERR_MANIFEST_INVALID, "missing required top-level field");
        return SHUI_ERR_MANIFEST_INVALID;
    }

    /* Parse menus after menu_auto_split is guaranteed to be known. */
    er = parse_menus(&mc, menus_pos);
    if (er != SHUI_OK) {
        if (err_buf && err_buf[0] == '\0') set_err(&mc.cur, er, "menus");
        return er;
    }
    return SHUI_OK;
}
