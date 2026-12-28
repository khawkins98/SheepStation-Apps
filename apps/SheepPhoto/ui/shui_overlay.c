#include "shui_overlay.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * SheepHybridUI 1.0 OP_OVERLAY (0x0007) strict RFC 8259 parser, generic
 * gesture and shortcut engine, and Classic Mac OS 9 QuickDraw renderer.
 *
 * Zero heap allocations, pure C11, Retro68-safe.
 * Zero %f/%g/%e/%lld/%llu/%zu in snprintf (none used in this module).
 */

#define SHUI_OVL_PI 3.14159265358979323846

const char *shui_overlay_err_name(ShuiOverlayErr err)
{
    switch (err) {
    case SHUI_OVL_OK:              return "OK";
    case SHUI_OVL_ERR_NULL:        return "NULL_ARGUMENT";
    case SHUI_OVL_ERR_SIZE_CAP:    return "OVERLAY_SIZE_CAP";
    case SHUI_OVL_ERR_JSON_SYNTAX: return "JSON_SYNTAX";
    case SHUI_OVL_ERR_NON_FINITE:  return "OVERLAY_NON_FINITE";
    case SHUI_OVL_ERR_BAD_VERSION: return "UNSUPPORTED_UI_VERSION";
    case SHUI_OVL_ERR_MALFORMED:   return "OVERLAY_MALFORMED";
    case SHUI_OVL_ERR_ELEMENT_CAP: return "OVERLAY_ELEMENT_CAP";
    }
    return "UNKNOWN";
}

/* ========================================================================= */
/* Minimal strict RFC 8259 JSON cursor (zero heap allocations)               */
/* ========================================================================= */

typedef struct {
    const char *buf;
    size_t      len;
    size_t      pos;
    unsigned    depth;
} OvlJson;

static void j_skip_ws(OvlJson *j)
{
    while (j->pos < j->len) {
        char c = j->buf[j->pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            j->pos++;
        } else {
            break;
        }
    }
}

static int j_peek(OvlJson *j)
{
    j_skip_ws(j);
    if (j->pos >= j->len) return -1;
    return (unsigned char)j->buf[j->pos];
}

static int j_match_lit(OvlJson *j, const char *lit)
{
    size_t n = strlen(lit);
    if (j->pos + n > j->len) return 0;
    if (memcmp(j->buf + j->pos, lit, n) == 0) {
        j->pos += n;
        return 1;
    }
    return 0;
}

static int j_is_delim(char c)
{
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
            c == ',' || c == '}' || c == ']');
}

static int j_hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static ShuiOverlayErr j_parse_u16_hex(OvlJson *j, uint16_t *out)
{
    uint16_t v = 0u;
    int i;
    if (j->pos + 4u > j->len) return SHUI_OVL_ERR_JSON_SYNTAX;
    for (i = 0; i < 4; ++i) {
        int d = j_hex_digit(j->buf[j->pos + (size_t)i]);
        if (d < 0) return SHUI_OVL_ERR_JSON_SYNTAX;
        v = (uint16_t)((v << 4) | (uint16_t)d);
    }
    j->pos += 4u;
    *out = v;
    return SHUI_OVL_OK;
}

static ShuiOverlayErr j_emit_utf8(
    char *dst,
    size_t cap,
    size_t *out_len,
    uint32_t cp,
    int discard)
{
    size_t need = 0u;
    char tmp[4];
    if (cp == 0u) return SHUI_OVL_ERR_JSON_SYNTAX;
    if (cp <= 0x7Fu) {
        tmp[0] = (char)cp;
        need = 1u;
    } else if (cp <= 0x7FFu) {
        tmp[0] = (char)(0xC0u | (cp >> 6));
        tmp[1] = (char)(0x80u | (cp & 0x3Fu));
        need = 2u;
    } else if (cp <= 0xFFFFu) {
        tmp[0] = (char)(0xE0u | (cp >> 12));
        tmp[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        tmp[2] = (char)(0x80u | (cp & 0x3Fu));
        need = 3u;
    } else if (cp <= 0x10FFFFu) {
        tmp[0] = (char)(0xF0u | (cp >> 18));
        tmp[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        tmp[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        tmp[3] = (char)(0x80u | (cp & 0x3Fu));
        need = 4u;
    } else {
        return SHUI_OVL_ERR_JSON_SYNTAX;
    }
    if (!discard) {
        if (*out_len + need >= cap) return SHUI_OVL_ERR_MALFORMED;
        memcpy(dst + *out_len, tmp, need);
        *out_len += need;
    }
    return SHUI_OVL_OK;
}

/* Parses an RFC 8259 string. Rejects embedded \u0000 and raw control bytes.
   If out == NULL, validates and discards contents. */
static ShuiOverlayErr j_parse_string(OvlJson *j, char *out, size_t cap)
{
    size_t n = 0u;
    ShuiOverlayErr err;
    int discard = (out == NULL);

    j_skip_ws(j);
    if (j->pos >= j->len || j->buf[j->pos] != '"') {
        return SHUI_OVL_ERR_JSON_SYNTAX;
    }
    j->pos++;

    while (j->pos < j->len) {
        unsigned char c = (unsigned char)j->buf[j->pos++];
        if (c == '"') {
            if (!discard) {
                if (cap == 0u) return SHUI_OVL_ERR_MALFORMED;
                out[n] = '\0';
            }
            return SHUI_OVL_OK;
        }
        if (c < 0x20u) {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
        if (c == '\\') {
            unsigned char e;
            if (j->pos >= j->len) return SHUI_OVL_ERR_JSON_SYNTAX;
            e = (unsigned char)j->buf[j->pos++];
            switch (e) {
            case '"':  err = j_emit_utf8(out, cap, &n, '"', discard); break;
            case '\\': err = j_emit_utf8(out, cap, &n, '\\', discard); break;
            case '/':  err = j_emit_utf8(out, cap, &n, '/', discard); break;
            case 'b':  err = j_emit_utf8(out, cap, &n, '\b', discard); break;
            case 'f':  err = j_emit_utf8(out, cap, &n, '\f', discard); break;
            case 'n':  err = j_emit_utf8(out, cap, &n, '\n', discard); break;
            case 'r':  err = j_emit_utf8(out, cap, &n, '\r', discard); break;
            case 't':  err = j_emit_utf8(out, cap, &n, '\t', discard); break;
            case 'u': {
                uint16_t hi = 0u, lo = 0u;
                uint32_t cp;
                err = j_parse_u16_hex(j, &hi);
                if (err != SHUI_OVL_OK) return err;
                if (hi == 0u) return SHUI_OVL_ERR_JSON_SYNTAX;
                if (hi >= 0xD800u && hi <= 0xDBFFu) {
                    if (j->pos + 2u > j->len ||
                        j->buf[j->pos] != '\\' ||
                        j->buf[j->pos + 1u] != 'u') {
                        return SHUI_OVL_ERR_JSON_SYNTAX;
                    }
                    j->pos += 2u;
                    err = j_parse_u16_hex(j, &lo);
                    if (err != SHUI_OVL_OK) return err;
                    if (lo < 0xDC00u || lo > 0xDFFFu) {
                        return SHUI_OVL_ERR_JSON_SYNTAX;
                    }
                    cp = 0x10000u +
                         (((uint32_t)(hi - 0xD800u) << 10) |
                          (uint32_t)(lo - 0xDC00u));
                } else if (hi >= 0xDC00u && hi <= 0xDFFFu) {
                    return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    cp = (uint32_t)hi;
                }
                err = j_emit_utf8(out, cap, &n, cp, discard);
                break;
            }
            default:
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
            if (err != SHUI_OVL_OK) return err;
        } else {
            if (!discard) {
                if (n + 1u >= cap) return SHUI_OVL_ERR_MALFORMED;
                out[n++] = (char)c;
            }
        }
    }
    return SHUI_OVL_ERR_JSON_SYNTAX;
}

static ShuiOverlayErr j_parse_bool(OvlJson *j, uint8_t *out)
{
    j_skip_ws(j);
    if (j_match_lit(j, "true")) {
        if (out) *out = 1u;
        return SHUI_OVL_OK;
    }
    if (j_match_lit(j, "false")) {
        if (out) *out = 0u;
        return SHUI_OVL_OK;
    }
    return SHUI_OVL_ERR_MALFORMED;
}

static int j_check_non_finite_token(OvlJson *j)
{
    size_t saved = j->pos;
    if (j_match_lit(j, "NaN") ||
        j_match_lit(j, "Infinity") ||
        j_match_lit(j, "-Infinity") ||
        j_match_lit(j, "+Infinity")) {
        if (j->pos >= j->len || j_is_delim(j->buf[j->pos])) {
            return 1;
        }
    }
    j->pos = saved;
    return 0;
}

/* Parses an RFC 8259 finite number into *out (may be NULL to validate only). */
static ShuiOverlayErr j_parse_number(OvlJson *j, double *out, int *out_is_int)
{
    size_t start, nlen;
    int is_int = 1;
    char numbuf[256];
    char *endptr = NULL;
    double val;

    j_skip_ws(j);
    if (j->pos >= j->len) return SHUI_OVL_ERR_JSON_SYNTAX;
    if (j_check_non_finite_token(j)) return SHUI_OVL_ERR_NON_FINITE;

    start = j->pos;
    if (j->buf[j->pos] == '-') j->pos++;
    if (j->pos >= j->len) return SHUI_OVL_ERR_JSON_SYNTAX;

    if (j->buf[j->pos] == '0') {
        j->pos++;
        if (j->pos < j->len && j->buf[j->pos] >= '0' && j->buf[j->pos] <= '9') {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
    } else if (j->buf[j->pos] >= '1' && j->buf[j->pos] <= '9') {
        while (j->pos < j->len && j->buf[j->pos] >= '0' && j->buf[j->pos] <= '9') {
            j->pos++;
        }
    } else {
        return SHUI_OVL_ERR_JSON_SYNTAX;
    }

    if (j->pos < j->len && j->buf[j->pos] == '.') {
        is_int = 0;
        j->pos++;
        if (j->pos >= j->len || j->buf[j->pos] < '0' || j->buf[j->pos] > '9') {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
        while (j->pos < j->len && j->buf[j->pos] >= '0' && j->buf[j->pos] <= '9') {
            j->pos++;
        }
    }

    if (j->pos < j->len && (j->buf[j->pos] == 'e' || j->buf[j->pos] == 'E')) {
        is_int = 0;
        j->pos++;
        if (j->pos < j->len && (j->buf[j->pos] == '+' || j->buf[j->pos] == '-')) {
            j->pos++;
        }
        if (j->pos >= j->len || j->buf[j->pos] < '0' || j->buf[j->pos] > '9') {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
        while (j->pos < j->len && j->buf[j->pos] >= '0' && j->buf[j->pos] <= '9') {
            j->pos++;
        }
    }

    if (j->pos < j->len && !j_is_delim(j->buf[j->pos])) {
        return SHUI_OVL_ERR_JSON_SYNTAX;
    }

    nlen = j->pos - start;
    if (nlen == 0u || nlen >= sizeof(numbuf)) {
        return SHUI_OVL_ERR_JSON_SYNTAX;
    }
    memcpy(numbuf, j->buf + start, nlen);
    numbuf[nlen] = '\0';

    errno = 0;
    val = strtod(numbuf, &endptr);
    if (endptr != numbuf + nlen || !isfinite(val)) {
        return SHUI_OVL_ERR_NON_FINITE;
    }
    /* Guard overflow on platforms that set HUGE_VAL/ERANGE without inf. */
    if (errno == ERANGE && (val == HUGE_VAL || val == -HUGE_VAL)) {
        return SHUI_OVL_ERR_NON_FINITE;
    }
    if (out) *out = val;
    if (out_is_int) *out_is_int = is_int;
    return SHUI_OVL_OK;
}

static ShuiOverlayErr j_parse_u32_int(OvlJson *j, uint32_t *out)
{
    size_t start, i;
    uint32_t acc = 0u;

    j_skip_ws(j);
    if (j->pos >= j->len) return SHUI_OVL_ERR_JSON_SYNTAX;
    if (j_check_non_finite_token(j)) return SHUI_OVL_ERR_NON_FINITE;
    if (j->buf[j->pos] == '-') return SHUI_OVL_ERR_MALFORMED;

    start = j->pos;
    if (j->buf[j->pos] == '0') {
        j->pos++;
        if (j->pos < j->len && j->buf[j->pos] >= '0' && j->buf[j->pos] <= '9') {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
    } else if (j->buf[j->pos] >= '1' && j->buf[j->pos] <= '9') {
        while (j->pos < j->len && j->buf[j->pos] >= '0' && j->buf[j->pos] <= '9') {
            j->pos++;
        }
    } else {
        return SHUI_OVL_ERR_MALFORMED;
    }

    if (j->pos < j->len && !j_is_delim(j->buf[j->pos])) {
        return SHUI_OVL_ERR_MALFORMED;
    }
    for (i = start; i < j->pos; ++i) {
        uint32_t d = (uint32_t)(j->buf[i] - '0');
        if (acc > (UINT32_MAX - d) / 10u) {
            return SHUI_OVL_ERR_MALFORMED;
        }
        acc = acc * 10u + d;
    }
    *out = acc;
    return SHUI_OVL_OK;
}

/* Skips any JSON value while enforcing syntax, finite numbers, and no \u0000. */
static ShuiOverlayErr j_skip_value(OvlJson *j)
{
    int c;
    ShuiOverlayErr err;

    if (j->depth >= SHUI_OVERLAY_MAX_JSON_DEPTH) {
        return SHUI_OVL_ERR_JSON_SYNTAX;
    }
    c = j_peek(j);
    if (c < 0) return SHUI_OVL_ERR_JSON_SYNTAX;

    if (c == '"') {
        return j_parse_string(j, NULL, 0u);
    }
    if (c == 't') {
        return j_match_lit(j, "true") ? SHUI_OVL_OK : SHUI_OVL_ERR_JSON_SYNTAX;
    }
    if (c == 'f') {
        return j_match_lit(j, "false") ? SHUI_OVL_OK : SHUI_OVL_ERR_JSON_SYNTAX;
    }
    if (c == 'n') {
        return j_match_lit(j, "null") ? SHUI_OVL_OK : SHUI_OVL_ERR_JSON_SYNTAX;
    }
    if (c == '{') {
        j->pos++;
        j->depth++;
        if (j_peek(j) == '}') {
            j->pos++;
            j->depth--;
            return SHUI_OVL_OK;
        }
        for (;;) {
            err = j_parse_string(j, NULL, 0u);
            if (err != SHUI_OVL_OK) return err;
            if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
            j->pos++;
            err = j_skip_value(j);
            if (err != SHUI_OVL_OK) return err;
            c = j_peek(j);
            if (c == ',') {
                j->pos++;
            } else if (c == '}') {
                j->pos++;
                j->depth--;
                return SHUI_OVL_OK;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    if (c == '[') {
        j->pos++;
        j->depth++;
        if (j_peek(j) == ']') {
            j->pos++;
            j->depth--;
            return SHUI_OVL_OK;
        }
        for (;;) {
            err = j_skip_value(j);
            if (err != SHUI_OVL_OK) return err;
            c = j_peek(j);
            if (c == ',') {
                j->pos++;
            } else if (c == ']') {
                j->pos++;
                j->depth--;
                return SHUI_OVL_OK;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    return j_parse_number(j, NULL, NULL);
}

static ShuiOverlayErr j_parse_hex_color(OvlJson *j, uint32_t *out_rgb)
{
    char s[16];
    uint32_t rgb = 0u;
    int i;
    ShuiOverlayErr err = j_parse_string(j, s, sizeof(s));
    if (err != SHUI_OVL_OK) return err;
    if (strlen(s) != 7u || s[0] != '#') return SHUI_OVL_ERR_MALFORMED;
    for (i = 1; i < 7; ++i) {
        int d = j_hex_digit(s[i]);
        if (d < 0) return SHUI_OVL_ERR_MALFORMED;
        rgb = (rgb << 4) | (uint32_t)d;
    }
    *out_rgb = rgb;
    return SHUI_OVL_OK;
}

static ShuiOverlayErr j_parse_point2(OvlJson *j, double out[2])
{
    ShuiOverlayErr err;
    int c;
    if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    err = j_parse_number(j, &out[0], NULL);
    if (err != SHUI_OVL_OK) return err;
    if (j_peek(j) != ',') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    err = j_parse_number(j, &out[1], NULL);
    if (err != SHUI_OVL_OK) return err;
    c = j_peek(j);
    if (c != ']') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    return SHUI_OVL_OK;
}

/* ========================================================================= */
/* Section parsers for OP_OVERLAY (0x0007)                                   */
/* ========================================================================= */

static ShuiOverlayErr parse_guides(OvlJson *j, ShuiOverlay *ovl)
{
    ShuiOverlayErr err;
    int c;
    if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) == ']') {
        j->pos++;
        return SHUI_OVL_OK;
    }
    for (;;) {
        ShuiGuide g;
        unsigned seen = 0u;
        memset(&g, 0, sizeof(g));
        if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
        if (ovl->guide_count >= SHUI_OVERLAY_MAX_GUIDES) {
            return SHUI_OVL_ERR_ELEMENT_CAP;
        }
        j->pos++;
        if (j_peek(j) != '}') {
            for (;;) {
                char key[32];
                err = j_parse_string(j, key, sizeof(key));
                if (err != SHUI_OVL_OK) return err;
                if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
                j->pos++;

                if (strcmp(key, "axis") == 0) {
                    char axis_s[8];
                    if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x01u;
                    err = j_parse_string(j, axis_s, sizeof(axis_s));
                    if (err != SHUI_OVL_OK) return err;
                    if (strcmp(axis_s, "h") == 0) {
                        g.axis = 'h';
                    } else if (strcmp(axis_s, "v") == 0) {
                        g.axis = 'v';
                    } else {
                        return SHUI_OVL_ERR_MALFORMED;
                    }
                } else if (strcmp(key, "pos") == 0) {
                    if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x02u;
                    err = j_parse_number(j, &g.pos, NULL);
                    if (err != SHUI_OVL_OK) return err;
                } else if (strcmp(key, "color") == 0) {
                    if (seen & 0x04u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x04u;
                    err = j_parse_hex_color(j, &g.color_rgb);
                    if (err != SHUI_OVL_OK) return err;
                    g.has_color = 1u;
                } else if (strcmp(key, "locked") == 0) {
                    if (seen & 0x08u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x08u;
                    err = j_parse_bool(j, &g.locked);
                    if (err != SHUI_OVL_OK) return err;
                } else {
                    err = j_skip_value(j);
                    if (err != SHUI_OVL_OK) return err;
                }

                c = j_peek(j);
                if (c == ',') {
                    j->pos++;
                } else if (c == '}') {
                    break;
                } else {
                    return SHUI_OVL_ERR_JSON_SYNTAX;
                }
            }
        }
        if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
        j->pos++;
        if ((seen & 0x03u) != 0x03u) return SHUI_OVL_ERR_MALFORMED;
        ovl->guides[ovl->guide_count++] = g;

        c = j_peek(j);
        if (c == ',') {
            j->pos++;
        } else if (c == ']') {
            j->pos++;
            return SHUI_OVL_OK;
        } else {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
    }
}

static ShuiOverlayErr parse_grid(OvlJson *j, ShuiGrid *grid)
{
    ShuiOverlayErr err;
    unsigned seen = 0u;
    int c;
    memset(grid, 0, sizeof(*grid));
    grid->subdivisions = 1u;

    if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) != '}') {
        for (;;) {
            char key[32];
            err = j_parse_string(j, key, sizeof(key));
            if (err != SHUI_OVL_OK) return err;
            if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
            j->pos++;

            if (strcmp(key, "enabled") == 0) {
                if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x01u;
                err = j_parse_bool(j, &grid->enabled);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "step_x") == 0) {
                if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x02u;
                err = j_parse_number(j, &grid->step_x, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "step_y") == 0) {
                if (seen & 0x04u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x04u;
                err = j_parse_number(j, &grid->step_y, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "subdivisions") == 0) {
                uint32_t sub = 0u;
                if (seen & 0x08u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x08u;
                err = j_parse_u32_int(j, &sub);
                if (err != SHUI_OVL_OK) return err;
                if (sub < 1u || sub > SHUI_OVERLAY_MAX_SUBDIV) {
                    return SHUI_OVL_ERR_MALFORMED;
                }
                grid->subdivisions = (uint16_t)sub;
            } else if (strcmp(key, "offset_x") == 0) {
                if (seen & 0x10u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x10u;
                err = j_parse_number(j, &grid->offset_x, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "offset_y") == 0) {
                if (seen & 0x20u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x20u;
                err = j_parse_number(j, &grid->offset_y, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "color") == 0) {
                if (seen & 0x40u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x40u;
                err = j_parse_hex_color(j, &grid->color_rgb);
                if (err != SHUI_OVL_OK) return err;
                grid->has_color = 1u;
            } else {
                err = j_skip_value(j);
                if (err != SHUI_OVL_OK) return err;
            }

            c = j_peek(j);
            if (c == ',') {
                j->pos++;
            } else if (c == '}') {
                break;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
    j->pos++;
    if ((seen & 0x07u) != 0x07u) return SHUI_OVL_ERR_MALFORMED;
    if (!(grid->step_x > 0.0) || !(grid->step_y > 0.0)) {
        return SHUI_OVL_ERR_MALFORMED;
    }
    grid->present = 1u;
    return SHUI_OVL_OK;
}

static ShuiOverlayErr parse_transform_box(OvlJson *j, ShuiTransformBox *tb)
{
    ShuiOverlayErr err;
    unsigned seen = 0u;
    int c;
    memset(tb, 0, sizeof(*tb));
    tb->show_handles = 1u;

    if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) != '}') {
        for (;;) {
            char key[32];
            err = j_parse_string(j, key, sizeof(key));
            if (err != SHUI_OVL_OK) return err;
            if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
            j->pos++;

            if (strcmp(key, "corners") == 0) {
                int i;
                if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x01u;
                if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
                j->pos++;
                for (i = 0; i < 4; ++i) {
                    err = j_parse_point2(j, tb->corners[i]);
                    if (err != SHUI_OVL_OK) return err;
                    if (i < 3) {
                        if (j_peek(j) != ',') return SHUI_OVL_ERR_MALFORMED;
                        j->pos++;
                    }
                }
                if (j_peek(j) != ']') return SHUI_OVL_ERR_MALFORMED;
                j->pos++;
            } else if (strcmp(key, "pivot") == 0) {
                if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x02u;
                err = j_parse_point2(j, tb->pivot);
                if (err != SHUI_OVL_OK) return err;
                tb->has_pivot = 1u;
            } else if (strcmp(key, "rotation_deg") == 0) {
                if (seen & 0x04u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x04u;
                err = j_parse_number(j, &tb->rotation_deg, NULL);
                if (err != SHUI_OVL_OK) return err;
                tb->has_rotation = 1u;
            } else if (strcmp(key, "show_handles") == 0) {
                if (seen & 0x08u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x08u;
                err = j_parse_bool(j, &tb->show_handles);
                if (err != SHUI_OVL_OK) return err;
            } else {
                err = j_skip_value(j);
                if (err != SHUI_OVL_OK) return err;
            }

            c = j_peek(j);
            if (c == ',') {
                j->pos++;
            } else if (c == '}') {
                break;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
    j->pos++;
    if ((seen & 0x01u) == 0u) return SHUI_OVL_ERR_MALFORMED;
    tb->present = 1u;
    return SHUI_OVL_OK;
}

static ShuiOverlayErr parse_path_segments(
    OvlJson *j,
    ShuiOverlay *ovl,
    ShuiPath *path)
{
    ShuiOverlayErr err;
    int c;
    path->seg_start = ovl->total_seg_count;
    path->seg_count = 0u;

    if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) == ']') {
        j->pos++;
        return SHUI_OVL_OK;
    }
    for (;;) {
        ShuiPathSeg seg;
        unsigned seen = 0u;
        int expected_pts = 0;
        int pts_count = 0;
        double pts_tmp[6];

        memset(&seg, 0, sizeof(seg));
        memset(pts_tmp, 0, sizeof(pts_tmp));

        if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
        if (path->seg_count >= SHUI_OVERLAY_MAX_PATH_SEGS ||
            ovl->total_seg_count >= SHUI_OVERLAY_MAX_TOTAL_SEGS) {
            return SHUI_OVL_ERR_ELEMENT_CAP;
        }
        j->pos++;
        if (j_peek(j) != '}') {
            for (;;) {
                char key[24];
                err = j_parse_string(j, key, sizeof(key));
                if (err != SHUI_OVL_OK) return err;
                if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
                j->pos++;

                if (strcmp(key, "kind") == 0) {
                    char kind_s[16];
                    if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x01u;
                    err = j_parse_string(j, kind_s, sizeof(kind_s));
                    if (err != SHUI_OVL_OK) return err;
                    if (strcmp(kind_s, "move") == 0) {
                        seg.kind = SHUI_SEG_MOVE;
                        expected_pts = 2;
                    } else if (strcmp(kind_s, "line") == 0) {
                        seg.kind = SHUI_SEG_LINE;
                        expected_pts = 2;
                    } else if (strcmp(kind_s, "quad") == 0) {
                        seg.kind = SHUI_SEG_QUAD;
                        expected_pts = 4;
                    } else if (strcmp(kind_s, "cubic") == 0) {
                        seg.kind = SHUI_SEG_CUBIC;
                        expected_pts = 6;
                    } else {
                        return SHUI_OVL_ERR_MALFORMED;
                    }
                } else if (strcmp(key, "pts") == 0) {
                    if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x02u;
                    if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
                    j->pos++;
                    if (j_peek(j) != ']') {
                        for (;;) {
                            if (pts_count >= 6) {
                                return SHUI_OVL_ERR_MALFORMED;
                            }
                            err = j_parse_number(j, &pts_tmp[pts_count++], NULL);
                            if (err != SHUI_OVL_OK) return err;
                            c = j_peek(j);
                            if (c == ',') {
                                j->pos++;
                            } else if (c == ']') {
                                break;
                            } else {
                                return SHUI_OVL_ERR_JSON_SYNTAX;
                            }
                        }
                    }
                    if (j_peek(j) != ']') return SHUI_OVL_ERR_JSON_SYNTAX;
                    j->pos++;
                } else {
                    err = j_skip_value(j);
                    if (err != SHUI_OVL_OK) return err;
                }

                c = j_peek(j);
                if (c == ',') {
                    j->pos++;
                } else if (c == '}') {
                    break;
                } else {
                    return SHUI_OVL_ERR_JSON_SYNTAX;
                }
            }
        }
        if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
        j->pos++;

        if ((seen & 0x03u) != 0x03u || pts_count != expected_pts) {
            return SHUI_OVL_ERR_MALFORMED;
        }
        memcpy(seg.pts, pts_tmp, sizeof(seg.pts));
        ovl->segs[ovl->total_seg_count++] = seg;
        path->seg_count++;

        c = j_peek(j);
        if (c == ',') {
            j->pos++;
        } else if (c == ']') {
            j->pos++;
            return SHUI_OVL_OK;
        } else {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
    }
}

static ShuiOverlayErr parse_paths(OvlJson *j, ShuiOverlay *ovl)
{
    ShuiOverlayErr err;
    int c;
    if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) == ']') {
        j->pos++;
        return SHUI_OVL_OK;
    }
    for (;;) {
        ShuiPath p;
        unsigned seen = 0u;
        memset(&p, 0, sizeof(p));

        if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
        if (ovl->path_count >= SHUI_OVERLAY_MAX_PATHS) {
            return SHUI_OVL_ERR_ELEMENT_CAP;
        }
        j->pos++;
        if (j_peek(j) != '}') {
            for (;;) {
                char key[24];
                err = j_parse_string(j, key, sizeof(key));
                if (err != SHUI_OVL_OK) return err;
                if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
                j->pos++;

                if (strcmp(key, "id") == 0) {
                    if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x01u;
                    err = j_parse_string(j, p.id, sizeof(p.id));
                    if (err != SHUI_OVL_OK) return err;
                } else if (strcmp(key, "closed") == 0) {
                    if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x02u;
                    err = j_parse_bool(j, &p.closed);
                    if (err != SHUI_OVL_OK) return err;
                } else if (strcmp(key, "style") == 0) {
                    char style_s[16];
                    if (seen & 0x04u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x04u;
                    err = j_parse_string(j, style_s, sizeof(style_s));
                    if (err != SHUI_OVL_OK) return err;
                    if (strcmp(style_s, "solid") == 0) {
                        p.style = SHUI_PATH_STYLE_SOLID;
                    } else if (strcmp(style_s, "dashed") == 0) {
                        p.style = SHUI_PATH_STYLE_DASHED;
                    } else if (strcmp(style_s, "marching") == 0) {
                        p.style = SHUI_PATH_STYLE_MARCHING;
                    } else {
                        return SHUI_OVL_ERR_MALFORMED;
                    }
                } else if (strcmp(key, "color") == 0) {
                    if (seen & 0x08u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x08u;
                    err = j_parse_hex_color(j, &p.color_rgb);
                    if (err != SHUI_OVL_OK) return err;
                    p.has_color = 1u;
                } else if (strcmp(key, "segments") == 0) {
                    if (seen & 0x10u) return SHUI_OVL_ERR_MALFORMED;
                    seen |= 0x10u;
                    err = parse_path_segments(j, ovl, &p);
                    if (err != SHUI_OVL_OK) return err;
                } else {
                    err = j_skip_value(j);
                    if (err != SHUI_OVL_OK) return err;
                }

                c = j_peek(j);
                if (c == ',') {
                    j->pos++;
                } else if (c == '}') {
                    break;
                } else {
                    return SHUI_OVL_ERR_JSON_SYNTAX;
                }
            }
        }
        if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
        j->pos++;
        if ((seen & 0x13u) != 0x13u) return SHUI_OVL_ERR_MALFORMED;
        ovl->paths[ovl->path_count++] = p;

        c = j_peek(j);
        if (c == ',') {
            j->pos++;
        } else if (c == ']') {
            j->pos++;
            return SHUI_OVL_OK;
        } else {
            return SHUI_OVL_ERR_JSON_SYNTAX;
        }
    }
}

static ShuiOverlayErr parse_clone_source(OvlJson *j, ShuiCloneSource *cs)
{
    ShuiOverlayErr err;
    unsigned seen = 0u;
    int c;
    memset(cs, 0, sizeof(*cs));

    if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) != '}') {
        for (;;) {
            char key[24];
            err = j_parse_string(j, key, sizeof(key));
            if (err != SHUI_OVL_OK) return err;
            if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
            j->pos++;

            if (strcmp(key, "active") == 0) {
                if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x01u;
                err = j_parse_bool(j, &cs->active);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "x") == 0) {
                if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x02u;
                err = j_parse_number(j, &cs->x, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "y") == 0) {
                if (seen & 0x04u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x04u;
                err = j_parse_number(j, &cs->y, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "radius") == 0) {
                if (seen & 0x08u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x08u;
                err = j_parse_number(j, &cs->radius, NULL);
                if (err != SHUI_OVL_OK) return err;
                if (cs->radius < 0.0) return SHUI_OVL_ERR_MALFORMED;
                cs->has_radius = 1u;
            } else if (strcmp(key, "aligned") == 0) {
                if (seen & 0x10u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x10u;
                err = j_parse_bool(j, &cs->aligned);
                if (err != SHUI_OVL_OK) return err;
            } else {
                err = j_skip_value(j);
                if (err != SHUI_OVL_OK) return err;
            }

            c = j_peek(j);
            if (c == ',') {
                j->pos++;
            } else if (c == '}') {
                break;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
    j->pos++;
    if ((seen & 0x07u) != 0x07u) return SHUI_OVL_ERR_MALFORMED;
    cs->present = 1u;
    return SHUI_OVL_OK;
}

static ShuiOverlayErr parse_selection_bounds(OvlJson *j, ShuiSelectionBounds *sb)
{
    ShuiOverlayErr err;
    unsigned seen = 0u;
    int c;
    memset(sb, 0, sizeof(*sb));

    if (j_peek(j) != '{') return SHUI_OVL_ERR_MALFORMED;
    j->pos++;
    if (j_peek(j) != '}') {
        for (;;) {
            char key[24];
            err = j_parse_string(j, key, sizeof(key));
            if (err != SHUI_OVL_OK) return err;
            if (j_peek(j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
            j->pos++;

            if (strcmp(key, "empty") == 0) {
                if (seen & 0x01u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x01u;
                err = j_parse_bool(j, &sb->empty);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "x") == 0) {
                if (seen & 0x02u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x02u;
                err = j_parse_number(j, &sb->x, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "y") == 0) {
                if (seen & 0x04u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x04u;
                err = j_parse_number(j, &sb->y, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "w") == 0) {
                if (seen & 0x08u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x08u;
                err = j_parse_number(j, &sb->w, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "h") == 0) {
                if (seen & 0x10u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x10u;
                err = j_parse_number(j, &sb->h, NULL);
                if (err != SHUI_OVL_OK) return err;
            } else if (strcmp(key, "segments") == 0) {
                if (seen & 0x20u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x20u;
                if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
                j->pos++;
                if (j_peek(j) != ']') {
                    for (;;) {
                        int k;
                        if (j_peek(j) != '[') return SHUI_OVL_ERR_MALFORMED;
                        if (sb->seg_count >= SHUI_OVERLAY_MAX_SEL_SEGS) {
                            return SHUI_OVL_ERR_ELEMENT_CAP;
                        }
                        j->pos++;
                        for (k = 0; k < 4; ++k) {
                            err = j_parse_number(j, &sb->segments[sb->seg_count][k], NULL);
                            if (err != SHUI_OVL_OK) return err;
                            if (k < 3) {
                                if (j_peek(j) != ',') return SHUI_OVL_ERR_MALFORMED;
                                j->pos++;
                            }
                        }
                        if (j_peek(j) != ']') return SHUI_OVL_ERR_MALFORMED;
                        j->pos++;
                        sb->seg_count++;
                        c = j_peek(j);
                        if (c == ',') {
                            j->pos++;
                        } else if (c == ']') {
                            break;
                        } else {
                            return SHUI_OVL_ERR_JSON_SYNTAX;
                        }
                    }
                }
                if (j_peek(j) != ']') return SHUI_OVL_ERR_JSON_SYNTAX;
                j->pos++;
            } else {
                err = j_skip_value(j);
                if (err != SHUI_OVL_OK) return err;
            }

            c = j_peek(j);
            if (c == ',') {
                j->pos++;
            } else if (c == '}') {
                break;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    if (j_peek(j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
    j->pos++;
    if ((seen & 0x1Fu) != 0x1Fu) return SHUI_OVL_ERR_MALFORMED;
    if (sb->w < 0.0 || sb->h < 0.0) return SHUI_OVL_ERR_MALFORMED;
    sb->present = 1u;
    return SHUI_OVL_OK;
}

ShuiOverlayErr shui_overlay_parse(
    ShuiOverlay *out,
    const char *json,
    size_t len)
{
    OvlJson j;
    ShuiOverlayErr err;
    unsigned seen = 0u;
    int c;

    if (!out || !json) return SHUI_OVL_ERR_NULL;
    memset(out, 0, sizeof(*out));
    if (len > SHUI_OVERLAY_MAX_BYTES) return SHUI_OVL_ERR_SIZE_CAP;

    j.buf = json;
    j.len = len;
    j.pos = 0u;
    j.depth = 0u;

    if (j_peek(&j) != '{') return SHUI_OVL_ERR_JSON_SYNTAX;
    j.pos++;
    if (j_peek(&j) != '}') {
        for (;;) {
            char key[32];
            err = j_parse_string(&j, key, sizeof(key));
            if (err != SHUI_OVL_OK) return err;
            if (j_peek(&j) != ':') return SHUI_OVL_ERR_JSON_SYNTAX;
            j.pos++;

            if (strcmp(key, "version") == 0) {
                if (seen & 0x001u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x001u;
                err = j_parse_string(&j, out->version, sizeof(out->version));
                if (err != SHUI_OVL_OK) return err;
                if (strcmp(out->version, SHUI_VERSION_STR) != 0) {
                    return SHUI_OVL_ERR_BAD_VERSION;
                }
                out->has_version = 1u;
            } else if (strcmp(key, "doc_handle") == 0) {
                if (seen & 0x002u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x002u;
                err = j_parse_u32_int(&j, &out->doc_handle);
                if (err != SHUI_OVL_OK) return err;
                out->has_doc_handle = 1u;
            } else if (strcmp(key, "doc_rev") == 0) {
                if (seen & 0x004u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x004u;
                err = j_parse_u32_int(&j, &out->doc_rev);
                if (err != SHUI_OVL_OK) return err;
                out->has_doc_rev = 1u;
            } else if (strcmp(key, "guides") == 0) {
                if (seen & 0x008u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x008u;
                if (j_peek(&j) == 'n') {
                    if (!j_match_lit(&j, "null")) return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    err = parse_guides(&j, out);
                    if (err != SHUI_OVL_OK) return err;
                }
            } else if (strcmp(key, "grid") == 0) {
                if (seen & 0x010u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x010u;
                if (j_peek(&j) == 'n') {
                    if (!j_match_lit(&j, "null")) return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    err = parse_grid(&j, &out->grid);
                    if (err != SHUI_OVL_OK) return err;
                }
            } else if (strcmp(key, "transform_box") == 0) {
                if (seen & 0x020u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x020u;
                if (j_peek(&j) == 'n') {
                    if (!j_match_lit(&j, "null")) return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    err = parse_transform_box(&j, &out->transform_box);
                    if (err != SHUI_OVL_OK) return err;
                }
            } else if (strcmp(key, "paths") == 0) {
                if (seen & 0x040u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x040u;
                if (j_peek(&j) == 'n') {
                    if (!j_match_lit(&j, "null")) return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    err = parse_paths(&j, out);
                    if (err != SHUI_OVL_OK) return err;
                }
            } else if (strcmp(key, "clone_source") == 0) {
                if (seen & 0x080u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x080u;
                if (j_peek(&j) == 'n') {
                    if (!j_match_lit(&j, "null")) return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    err = parse_clone_source(&j, &out->clone_source);
                    if (err != SHUI_OVL_OK) return err;
                }
            } else if (strcmp(key, "selection_bounds") == 0) {
                if (seen & 0x100u) return SHUI_OVL_ERR_MALFORMED;
                seen |= 0x100u;
                if (j_peek(&j) == 'n') {
                    if (!j_match_lit(&j, "null")) return SHUI_OVL_ERR_JSON_SYNTAX;
                } else {
                    err = parse_selection_bounds(&j, &out->selection_bounds);
                    if (err != SHUI_OVL_OK) return err;
                }
            } else {
                err = j_skip_value(&j);
                if (err != SHUI_OVL_OK) return err;
            }

            c = j_peek(&j);
            if (c == ',') {
                j.pos++;
            } else if (c == '}') {
                break;
            } else {
                return SHUI_OVL_ERR_JSON_SYNTAX;
            }
        }
    }
    if (j_peek(&j) != '}') return SHUI_OVL_ERR_JSON_SYNTAX;
    j.pos++;
    j_skip_ws(&j);
    if (j.pos != j.len) return SHUI_OVL_ERR_JSON_SYNTAX;
    return SHUI_OVL_OK;
}

/* ========================================================================= */
/* Gesture state, spring-loaded keys, shortcuts, and polyline accumulator    */
/* ========================================================================= */

static int gesture_mode_valid(ShuiGestureMode m)
{
    return (m >= SHUI_GESTURE_POINT && m <= SHUI_GESTURE_NONE);
}

static void gesture_recompute_mode(ShuiGestureState *gs)
{
    if (gs->spring_flags & SHUI_SPRING_SPACE) {
        gs->active_mode = SHUI_GESTURE_PAN;
    } else if (gs->spring_flags & SHUI_SPRING_OPT) {
        gs->active_mode = SHUI_GESTURE_POINT;
    } else {
        gs->active_mode = gs->base_mode;
    }
}

void shui_gesture_init(ShuiGestureState *gs, ShuiGestureMode mode)
{
    if (!gs) return;
    memset(gs, 0, sizeof(*gs));
    gs->base_mode = gesture_mode_valid(mode) ? mode : SHUI_GESTURE_NONE;
    gs->active_mode = gs->base_mode;
    gs->active_handle = SHUI_TBOX_HIT_NONE;
    gs->snap_enabled = 1u;
    gs->snap_tol = 6.0;
    gs->brush_size = 16.0;
    gs->opacity_pct = 100u;
}

void shui_gesture_set_mode(ShuiGestureState *gs, ShuiGestureMode mode)
{
    if (!gs) return;
    gs->base_mode = gesture_mode_valid(mode) ? mode : SHUI_GESTURE_NONE;
    gesture_recompute_mode(gs);
}

ShuiGestureMode shui_gesture_spring_down(
    ShuiGestureState *gs,
    uint8_t spring_key)
{
    if (!gs) return SHUI_GESTURE_NONE;
    gs->spring_flags |= (uint8_t)(spring_key & (SHUI_SPRING_SPACE | SHUI_SPRING_OPT));
    gesture_recompute_mode(gs);
    return gs->active_mode;
}

ShuiGestureMode shui_gesture_spring_up(
    ShuiGestureState *gs,
    uint8_t spring_key)
{
    if (!gs) return SHUI_GESTURE_NONE;
    gs->spring_flags &= (uint8_t)(~(spring_key & (SHUI_SPRING_SPACE | SHUI_SPRING_OPT)));
    gesture_recompute_mode(gs);
    return gs->active_mode;
}

double shui_step_brush_size(
    double current_size,
    int dir,
    double min_size,
    double max_size)
{
    double step, next;
    if (!isfinite(min_size) || min_size < 1.0) min_size = 1.0;
    if (!isfinite(max_size) || max_size < min_size) max_size = min_size;
    if (!isfinite(current_size)) return min_size;

    next = current_size;
    if (dir > 0) {
        if (current_size < 10.0) step = 1.0;
        else if (current_size < 25.0) step = 2.0;
        else if (current_size < 50.0) step = 5.0;
        else if (current_size < 100.0) step = 10.0;
        else if (current_size < 200.0) step = 25.0;
        else step = 50.0;
        next = current_size + step;
    } else if (dir < 0) {
        if (current_size <= 10.0) step = 1.0;
        else if (current_size <= 25.0) step = 2.0;
        else if (current_size <= 50.0) step = 5.0;
        else if (current_size <= 100.0) step = 10.0;
        else if (current_size <= 200.0) step = 25.0;
        else step = 50.0;
        next = current_size - step;
    }

    if (next < min_size) next = min_size;
    if (next > max_size) next = max_size;
    return next;
}

int shui_key_to_opacity(char ch)
{
    if (ch >= '1' && ch <= '9') {
        return (ch - '0') * 10;
    }
    if (ch == '0') {
        return 100;
    }
    return -1;
}

void shui_poly_reset(ShuiGestureState *gs)
{
    if (!gs) return;
    gs->poly_count = 0u;
    gs->poly_closed = 0u;
}

int shui_poly_add(ShuiGestureState *gs, double x, double y)
{
    if (!gs || gs->poly_closed || gs->poly_count >= SHUI_POLY_MAX_VERTS) {
        return 0;
    }
    if (!isfinite(x) || !isfinite(y)) return 0;
    gs->poly_x[gs->poly_count] = x;
    gs->poly_y[gs->poly_count] = y;
    gs->poly_count++;
    return 1;
}

int shui_poly_close(ShuiGestureState *gs)
{
    if (!gs || gs->poly_closed || gs->poly_count < 3u) return 0;
    gs->poly_closed = 1u;
    return 1;
}

int shui_poly_hit_close(
    const ShuiGestureState *gs,
    double x,
    double y,
    double tol)
{
    double dx, dy;
    if (!gs || gs->poly_closed || gs->poly_count < 3u) return 0;
    if (!isfinite(x) || !isfinite(y) || !isfinite(tol) || tol < 0.0) return 0;
    dx = x - gs->poly_x[0];
    dy = y - gs->poly_y[0];
    return (dx * dx + dy * dy <= tol * tol) ? 1 : 0;
}

/* ========================================================================= */
/* Transform box geometry, hit-testing, and interactive drag math            */
/* ========================================================================= */

static void tbox_pivot(const ShuiTransformBox *tb, double *px, double *py)
{
    if (tb->has_pivot) {
        *px = tb->pivot[0];
        *py = tb->pivot[1];
    } else {
        *px = 0.25 * (tb->corners[0][0] + tb->corners[1][0] +
                      tb->corners[2][0] + tb->corners[3][0]);
        *py = 0.25 * (tb->corners[0][1] + tb->corners[1][1] +
                      tb->corners[2][1] + tb->corners[3][1]);
    }
}

int shui_tbox_handle_point(
    const ShuiTransformBox *tb,
    int handle_idx,
    double *out_x,
    double *out_y)
{
    double x = 0.0, y = 0.0;
    if (!tb || !tb->present || !out_x || !out_y) return 0;
    switch (handle_idx) {
    case SHUI_TBOX_HIT_TL:
        x = tb->corners[0][0];
        y = tb->corners[0][1];
        break;
    case SHUI_TBOX_HIT_TC:
        x = 0.5 * (tb->corners[0][0] + tb->corners[1][0]);
        y = 0.5 * (tb->corners[0][1] + tb->corners[1][1]);
        break;
    case SHUI_TBOX_HIT_TR:
        x = tb->corners[1][0];
        y = tb->corners[1][1];
        break;
    case SHUI_TBOX_HIT_RC:
        x = 0.5 * (tb->corners[1][0] + tb->corners[2][0]);
        y = 0.5 * (tb->corners[1][1] + tb->corners[2][1]);
        break;
    case SHUI_TBOX_HIT_BR:
        x = tb->corners[2][0];
        y = tb->corners[2][1];
        break;
    case SHUI_TBOX_HIT_BC:
        x = 0.5 * (tb->corners[2][0] + tb->corners[3][0]);
        y = 0.5 * (tb->corners[2][1] + tb->corners[3][1]);
        break;
    case SHUI_TBOX_HIT_BL:
        x = tb->corners[3][0];
        y = tb->corners[3][1];
        break;
    case SHUI_TBOX_HIT_LC:
        x = 0.5 * (tb->corners[3][0] + tb->corners[0][0]);
        y = 0.5 * (tb->corners[3][1] + tb->corners[0][1]);
        break;
    default:
        return 0;
    }
    *out_x = x;
    *out_y = y;
    return 1;
}

static int point_in_quad(const ShuiTransformBox *tb, double px, double py)
{
    int i;
    int pos = 0, neg = 0;
    double area2 = 0.0;

    for (i = 0; i < 4; ++i) {
        int j = (i + 1) & 3;
        double ax = tb->corners[i][0];
        double ay = tb->corners[i][1];
        double bx = tb->corners[j][0];
        double by = tb->corners[j][1];
        double cross = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
        if (!isfinite(cross)) return 0;
        area2 += ax * by - bx * ay;
        if (!isfinite(area2)) return 0;
        if (cross > 0.0) pos++;
        else if (cross < 0.0) neg++;
    }
    if (!isfinite(area2) || fabs(area2) <= 1e-9) return 0;
    return (pos == 0 || neg == 0) ? 1 : 0;
}

int shui_tbox_hit_test(
    const ShuiTransformBox *tb,
    double doc_x,
    double doc_y,
    double handle_tol,
    double rotate_ring_tol)
{
    int i, best = SHUI_TBOX_HIT_NONE;
    double best_d2 = 0.0;

    if (!tb || !tb->present) return SHUI_TBOX_HIT_NONE;
    if (!isfinite(doc_x) || !isfinite(doc_y)) return SHUI_TBOX_HIT_NONE;
    for (i = 0; i < 4; ++i) {
        if (!isfinite(tb->corners[i][0]) || !isfinite(tb->corners[i][1])) {
            return SHUI_TBOX_HIT_NONE;
        }
    }
    if (!isfinite(handle_tol) || handle_tol < 0.0) handle_tol = 0.0;
    if (!isfinite(rotate_ring_tol) || rotate_ring_tol < 0.0) rotate_ring_tol = 0.0;

    /* 1. Eight corner/edge handle squares. */
    for (i = 0; i < 8; ++i) {
        double hx = 0.0, hy = 0.0, dx, dy, d2;
        if (!shui_tbox_handle_point(tb, i, &hx, &hy)) continue;
        dx = fabs(doc_x - hx);
        dy = fabs(doc_y - hy);
        if (dx <= handle_tol && dy <= handle_tol) {
            d2 = dx * dx + dy * dy;
            if (best == SHUI_TBOX_HIT_NONE || d2 < best_d2) {
                best = i;
                best_d2 = d2;
            }
        }
    }
    if (best != SHUI_TBOX_HIT_NONE) return best;

    /* 2. Interior move region. */
    if (point_in_quad(tb, doc_x, doc_y)) {
        return SHUI_TBOX_HIT_MOVE;
    }

    /* 3. Rotation ring outside corners. */
    if (rotate_ring_tol > 0.0) {
        double r2 = rotate_ring_tol * rotate_ring_tol;
        for (i = 0; i < 4; ++i) {
            double dx = doc_x - tb->corners[i][0];
            double dy = doc_y - tb->corners[i][1];
            double d2 = dx * dx + dy * dy;
            if (d2 <= r2) {
                return SHUI_TBOX_HIT_ROTATE;
            }
        }
    }

    return SHUI_TBOX_HIT_NONE;
}

static double clamp_scale(double s)
{
    if (!isfinite(s) || s < SHUI_TBOX_MIN_SCALE) return SHUI_TBOX_MIN_SCALE;
    if (s > SHUI_TBOX_MAX_SCALE) return SHUI_TBOX_MAX_SCALE;
    return s;
}

int shui_tbox_drag_update(
    const ShuiTransformBox *start_tb,
    int handle,
    double start_x,
    double start_y,
    double cur_x,
    double cur_y,
    ShuiTransformDelta *out)
{
    double px = 0.0, py = 0.0;
    double dmx, dmy;

    if (!out) return 0;
    out->dx = 0.0;
    out->dy = 0.0;
    out->sx = 1.0;
    out->sy = 1.0;
    out->angle_deg = 0.0;

    if (!start_tb || !start_tb->present) return 0;
    if (!isfinite(start_x) || !isfinite(start_y) ||
        !isfinite(cur_x) || !isfinite(cur_y)) {
        return 0;
    }

    dmx = cur_x - start_x;
    dmy = cur_y - start_y;
    if (!isfinite(dmx) || !isfinite(dmy)) {
        return 0;
    }

    if (handle == SHUI_TBOX_HIT_MOVE) {
        out->dx = dmx;
        out->dy = dmy;
        return 1;
    }

    tbox_pivot(start_tb, &px, &py);

    if (handle == SHUI_TBOX_HIT_ROTATE) {
        double v0x = start_x - px;
        double v0y = start_y - py;
        double v1x = cur_x - px;
        double v1y = cur_y - py;
        double r0 = v0x * v0x + v0y * v0y;
        double r1 = v1x * v1x + v1y * v1y;
        double ang;
        if (r0 <= 1e-12 || r1 <= 1e-12) {
            return 1;
        }
        ang = (atan2(v1y, v1x) - atan2(v0y, v0x)) * (180.0 / SHUI_OVL_PI);
        while (ang > 180.0) ang -= 360.0;
        while (ang < -180.0) ang += 360.0;
        if (isfinite(ang)) {
            out->angle_deg = ang;
        }
        return 1;
    }

    if (handle >= SHUI_TBOX_HIT_TL && handle <= SHUI_TBOX_HIT_LC) {
        double ux = start_tb->corners[1][0] - start_tb->corners[0][0];
        double uy = start_tb->corners[1][1] - start_tb->corners[0][1];
        double vx = start_tb->corners[3][0] - start_tb->corners[0][0];
        double vy = start_tb->corners[3][1] - start_tb->corners[0][1];
        double w0 = sqrt(ux * ux + uy * uy);
        double h0 = sqrt(vx * vx + vy * vy);
        double exx = (w0 > 1e-6) ? (ux / w0) : 1.0;
        double exy = (w0 > 1e-6) ? (uy / w0) : 0.0;
        double eyx = (h0 > 1e-6) ? (vx / h0) : 0.0;
        double eyy = (h0 > 1e-6) ? (vy / h0) : 1.0;
        double du = dmx * exx + dmy * exy;
        double dv = dmx * eyx + dmy * eyy;
        double sign_x = 0.0, sign_y = 0.0;

        if (handle == SHUI_TBOX_HIT_TR ||
            handle == SHUI_TBOX_HIT_RC ||
            handle == SHUI_TBOX_HIT_BR) {
            sign_x = 1.0;
        } else if (handle == SHUI_TBOX_HIT_TL ||
                   handle == SHUI_TBOX_HIT_LC ||
                   handle == SHUI_TBOX_HIT_BL) {
            sign_x = -1.0;
        }

        if (handle == SHUI_TBOX_HIT_BR ||
            handle == SHUI_TBOX_HIT_BC ||
            handle == SHUI_TBOX_HIT_BL) {
            sign_y = 1.0;
        } else if (handle == SHUI_TBOX_HIT_TL ||
                   handle == SHUI_TBOX_HIT_TC ||
                   handle == SHUI_TBOX_HIT_TR) {
            sign_y = -1.0;
        }

        if (sign_x != 0.0 && w0 > 1e-6) {
            out->sx = clamp_scale((w0 + sign_x * du) / w0);
        }
        if (sign_y != 0.0 && h0 > 1e-6) {
            out->sy = clamp_scale((h0 + sign_y * dv) / h0);
        }
        return 1;
    }

    return 0;
}

/* ========================================================================= */
/* Guide and grid snapping                                                   */
/* ========================================================================= */

uint8_t shui_snap_point(
    const ShuiOverlay *ovl,
    double x,
    double y,
    double snap_tol,
    double *out_x,
    double *out_y)
{
    uint8_t flags = SHUI_SNAP_NONE;
    double best_dx, best_dy;
    uint16_t i;

    if (out_x) *out_x = x;
    if (out_y) *out_y = y;
    if (!ovl || !isfinite(x) || !isfinite(y) ||
        !isfinite(snap_tol) || snap_tol <= 0.0) {
        return SHUI_SNAP_NONE;
    }

    best_dx = snap_tol;
    best_dy = snap_tol;

    /* Check guides first so guides win ties against grid lines. */
    for (i = 0u; i < ovl->guide_count; ++i) {
        const ShuiGuide *g = &ovl->guides[i];
        if (!isfinite(g->pos)) continue;
        if (g->axis == 'v') {
            double d = fabs(x - g->pos);
            if (d <= snap_tol && ((flags & SHUI_SNAP_X) == 0u || d < best_dx)) {
                best_dx = d;
                if (out_x) *out_x = g->pos;
                flags |= SHUI_SNAP_X;
            }
        } else if (g->axis == 'h') {
            double d = fabs(y - g->pos);
            if (d <= snap_tol && ((flags & SHUI_SNAP_Y) == 0u || d < best_dy)) {
                best_dy = d;
                if (out_y) *out_y = g->pos;
                flags |= SHUI_SNAP_Y;
            }
        }
    }

    if (ovl->grid.present && ovl->grid.enabled &&
        ovl->grid.step_x > 0.0 && ovl->grid.step_y > 0.0) {
        double sub = (ovl->grid.subdivisions >= 1u) ? (double)ovl->grid.subdivisions : 1.0;
        double gx = ovl->grid.step_x / sub;
        double gy = ovl->grid.step_y / sub;
        if (gx > 0.0 && isfinite(gx)) {
            double snap_x = ovl->grid.offset_x +
                            floor((x - ovl->grid.offset_x) / gx + 0.5) * gx;
            double d = fabs(x - snap_x);
            if (isfinite(snap_x) && d <= snap_tol &&
                ((flags & SHUI_SNAP_X) == 0u || d < best_dx)) {
                best_dx = d;
                if (out_x) *out_x = snap_x;
                flags |= SHUI_SNAP_X;
            }
        }
        if (gy > 0.0 && isfinite(gy)) {
            double snap_y = ovl->grid.offset_y +
                            floor((y - ovl->grid.offset_y) / gy + 0.5) * gy;
            double d = fabs(y - snap_y);
            if (isfinite(snap_y) && d <= snap_tol &&
                ((flags & SHUI_SNAP_Y) == 0u || d < best_dy)) {
                best_dy = d;
                if (out_y) *out_y = snap_y;
                flags |= SHUI_SNAP_Y;
            }
        }
    }

    return flags;
}

/* ========================================================================= */
/* Pure-C de Casteljau Bezier evaluation                                     */
/* ========================================================================= */

void shui_bezier_quad_eval(
    double x0, double y0,
    double cx, double cy,
    double x1, double y1,
    double t,
    double *out_x, double *out_y)
{
    double u = 1.0 - t;
    double ax = u * x0 + t * cx;
    double ay = u * y0 + t * cy;
    double bx = u * cx + t * x1;
    double by = u * cy + t * y1;
    if (out_x) *out_x = u * ax + t * bx;
    if (out_y) *out_y = u * ay + t * by;
}

void shui_bezier_cubic_eval(
    double x0, double y0,
    double c1x, double c1y,
    double c2x, double c2y,
    double x1, double y1,
    double t,
    double *out_x, double *out_y)
{
    double u = 1.0 - t;
    double ax = u * x0 + t * c1x;
    double ay = u * y0 + t * c1y;
    double bx = u * c1x + t * c2x;
    double by = u * c1y + t * c2y;
    double cx = u * c2x + t * x1;
    double cy = u * c2y + t * y1;
    double dx = u * ax + t * bx;
    double dy = u * ay + t * by;
    double ex = u * bx + t * cx;
    double ey = u * by + t * cy;
    if (out_x) *out_x = u * dx + t * ex;
    if (out_y) *out_y = u * dy + t * ey;
}

/* ========================================================================= */
/* Interactive Bezier path editor                                            */
/* ========================================================================= */

void shui_bezier_init(ShuiBezierPath *bp)
{
    if (!bp) return;
    memset(bp, 0, sizeof(*bp));
    bp->active_knot = -1;
}

void shui_bezier_clear(ShuiBezierPath *bp)
{
    shui_bezier_init(bp);
}

int shui_bezier_add_knot(
    ShuiBezierPath *bp,
    float ax,
    float ay,
    uint8_t smooth)
{
    ShuiBezierKnot *k;
    int idx;

    if (!bp || bp->closed) return -1;
    if (bp->count < 0 || bp->count >= (int)SHUI_BEZIER_MAX_KNOTS) return -1;
    if (!isfinite(ax) || !isfinite(ay)) return -1;

    idx = bp->count;
    k = &bp->knots[idx];
    k->ax = ax;
    k->ay = ay;
    k->ix = ax;
    k->iy = ay;
    k->ox = ax;
    k->oy = ay;
    k->smooth = (uint8_t)(smooth ? 1u : 0u);
    bp->count = idx + 1;
    bp->active_knot = idx;
    return idx;
}

int shui_bezier_set_handles(
    ShuiBezierPath *bp,
    int idx,
    float ix,
    float iy,
    float ox,
    float oy)
{
    ShuiBezierKnot *k;
    float nix = ix, niy = iy, nox = ox, noy = oy;

    if (!bp || bp->count < 0 || bp->count > (int)SHUI_BEZIER_MAX_KNOTS) return 0;
    if (idx < 0 || idx >= bp->count) return 0;
    if (!isfinite(ix) || !isfinite(iy) || !isfinite(ox) || !isfinite(oy)) return 0;

    k = &bp->knots[idx];
    if (!isfinite(k->ax) || !isfinite(k->ay)) return 0;

    if (k->smooth) {
        if (ix == k->ax && iy == k->ay && !(ox == k->ax && oy == k->ay)) {
            nix = (float)(2.0 * (double)k->ax - (double)ox);
            niy = (float)(2.0 * (double)k->ay - (double)oy);
            nox = ox;
            noy = oy;
        } else {
            nix = ix;
            niy = iy;
            nox = (float)(2.0 * (double)k->ax - (double)ix);
            noy = (float)(2.0 * (double)k->ay - (double)iy);
        }
        if (!isfinite(nix) || !isfinite(niy) || !isfinite(nox) || !isfinite(noy)) {
            return 0;
        }
    }

    k->ix = nix;
    k->iy = niy;
    k->ox = nox;
    k->oy = noy;
    return 1;
}

int shui_bezier_hit_knot(
    const ShuiBezierPath *bp,
    float doc_x,
    float doc_y,
    float tol)
{
    int i, count, best = -1;
    double tol2, best_d2;

    if (!bp || bp->count <= 0) return -1;
    if (!isfinite(doc_x) || !isfinite(doc_y) || !isfinite(tol) || tol < 0.0f) {
        return -1;
    }

    count = bp->count;
    if (count > (int)SHUI_BEZIER_MAX_KNOTS) count = (int)SHUI_BEZIER_MAX_KNOTS;
    tol2 = (double)tol * (double)tol;
    best_d2 = tol2;

    for (i = 0; i < count; ++i) {
        const ShuiBezierKnot *k = &bp->knots[i];
        double dx, dy, d2;
        if (!isfinite(k->ax) || !isfinite(k->ay)) continue;
        dx = (double)doc_x - (double)k->ax;
        dy = (double)doc_y - (double)k->ay;
        d2 = dx * dx + dy * dy;
        if (isfinite(d2) && d2 <= best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

int shui_bezier_hit_handle(
    const ShuiBezierPath *bp,
    float doc_x,
    float doc_y,
    float tol,
    int *out_which)
{
    const ShuiBezierKnot *k;
    int best_which = -1;
    double tol2, best_d2;

    if (out_which) *out_which = -1;
    if (!bp || bp->count <= 0 || bp->count > (int)SHUI_BEZIER_MAX_KNOTS) return -1;
    if (bp->active_knot < 0 || bp->active_knot >= bp->count) return -1;
    if (!isfinite(doc_x) || !isfinite(doc_y) || !isfinite(tol) || tol < 0.0f) {
        return -1;
    }

    k = &bp->knots[bp->active_knot];
    if (!isfinite(k->ax) || !isfinite(k->ay)) return -1;
    tol2 = (double)tol * (double)tol;
    best_d2 = tol2;

    if (isfinite(k->ix) && isfinite(k->iy)) {
        double odx = (double)k->ix - (double)k->ax;
        double ody = (double)k->iy - (double)k->ay;
        if (odx * odx + ody * ody > 1e-6) {
            double dx = (double)doc_x - (double)k->ix;
            double dy = (double)doc_y - (double)k->iy;
            double d2 = dx * dx + dy * dy;
            if (isfinite(d2) && d2 <= best_d2) {
                best_d2 = d2;
                best_which = 0;
            }
        }
    }
    if (isfinite(k->ox) && isfinite(k->oy)) {
        double odx = (double)k->ox - (double)k->ax;
        double ody = (double)k->oy - (double)k->ay;
        if (odx * odx + ody * ody > 1e-6) {
            double dx = (double)doc_x - (double)k->ox;
            double dy = (double)doc_y - (double)k->oy;
            double d2 = dx * dx + dy * dy;
            if (isfinite(d2) && (best_which < 0 ? d2 <= best_d2 : d2 < best_d2)) {
                best_d2 = d2;
                best_which = 1;
            }
        }
    }

    if (best_which < 0) return -1;
    if (out_which) *out_which = best_which;
    return bp->active_knot;
}

int shui_bezier_move_knot(
    ShuiBezierPath *bp,
    int idx,
    float new_ax,
    float new_ay)
{
    ShuiBezierKnot *k;
    double dx, dy;
    float nix, niy, nox, noy;

    if (!bp || bp->count < 0 || bp->count > (int)SHUI_BEZIER_MAX_KNOTS) return 0;
    if (idx < 0 || idx >= bp->count) return 0;
    if (!isfinite(new_ax) || !isfinite(new_ay)) return 0;

    k = &bp->knots[idx];
    if (!isfinite(k->ax) || !isfinite(k->ay) ||
        !isfinite(k->ix) || !isfinite(k->iy) ||
        !isfinite(k->ox) || !isfinite(k->oy)) {
        return 0;
    }

    dx = (double)new_ax - (double)k->ax;
    dy = (double)new_ay - (double)k->ay;
    nix = (float)((double)k->ix + dx);
    niy = (float)((double)k->iy + dy);
    nox = (float)((double)k->ox + dx);
    noy = (float)((double)k->oy + dy);
    if (!isfinite(nix) || !isfinite(niy) || !isfinite(nox) || !isfinite(noy)) {
        return 0;
    }

    k->ax = new_ax;
    k->ay = new_ay;
    k->ix = nix;
    k->iy = niy;
    k->ox = nox;
    k->oy = noy;
    return 1;
}

int shui_bezier_move_handle(
    ShuiBezierPath *bp,
    int idx,
    int which,
    float hx,
    float hy)
{
    ShuiBezierKnot *k;
    float nix, niy, nox, noy;

    if (!bp || bp->count < 0 || bp->count > (int)SHUI_BEZIER_MAX_KNOTS) return 0;
    if (idx < 0 || idx >= bp->count) return 0;
    if (which != 0 && which != 1) return 0;
    if (!isfinite(hx) || !isfinite(hy)) return 0;

    k = &bp->knots[idx];
    if (!isfinite(k->ax) || !isfinite(k->ay)) return 0;

    if (which == 0) {
        nix = hx;
        niy = hy;
        if (k->smooth) {
            nox = (float)(2.0 * (double)k->ax - (double)hx);
            noy = (float)(2.0 * (double)k->ay - (double)hy);
        } else {
            nox = k->ox;
            noy = k->oy;
        }
    } else {
        nox = hx;
        noy = hy;
        if (k->smooth) {
            nix = (float)(2.0 * (double)k->ax - (double)hx);
            niy = (float)(2.0 * (double)k->ay - (double)hy);
        } else {
            nix = k->ix;
            niy = k->iy;
        }
    }
    if (!isfinite(nix) || !isfinite(niy) || !isfinite(nox) || !isfinite(noy)) {
        return 0;
    }

    k->ix = nix;
    k->iy = niy;
    k->ox = nox;
    k->oy = noy;
    return 1;
}

int shui_bezier_close(ShuiBezierPath *bp)
{
    if (!bp || bp->closed) return 0;
    if (bp->count < 2 || bp->count > (int)SHUI_BEZIER_MAX_KNOTS) return 0;
    bp->closed = 1u;
    return 1;
}

/* ========================================================================= */
/* Classic Mac OS 9 QuickDraw overlay renderer                               */
/* ========================================================================= */

#if !defined(SHUI_HOST_TEST)

#define SHUI_OVL_COL_GUIDE  0x0088FFu
#define SHUI_OVL_COL_GRID   0xCCCCCCu
#define SHUI_OVL_COL_PATH   0x222222u
#define SHUI_OVL_COL_FRAME  0x172139u
#define SHUI_OVL_COL_WHITE  0xFFFFFFu
#define SHUI_OVL_COL_CLONE  0x2255AAu
#define SHUI_OVL_COL_BEZIER 0x0055DDu
#define SHUI_OVL_BEZIER_N   16
#define SHUI_OVL_MAX_LINES  256

static short ovl_clamp_short(double v)
{
    if (!isfinite(v)) return 0;
    if (v > 16000.0) return 16000;
    if (v < -16000.0) return -16000;
    return (short)(v >= 0.0 ? (v + 0.5) : (v - 0.5));
}

static void ovl_rgb(uint32_t rgb)
{
    RGBColor c;
    c.red   = (unsigned short)(((rgb >> 16) & 0xFFu) * 257u);
    c.green = (unsigned short)(((rgb >> 8) & 0xFFu) * 257u);
    c.blue  = (unsigned short)((rgb & 0xFFu) * 257u);
    RGBForeColor(&c);
}

static short ovl_sx(const ShuiOverlayView *v, double dx)
{
    return ovl_clamp_short(v->origin_x + dx * v->scale);
}

static short ovl_sy(const ShuiOverlayView *v, double dy)
{
    return ovl_clamp_short(v->origin_y + dy * v->scale);
}

#define SHUI_OVL_MAX_DASHES 256

static unsigned ovl_outcode(double x, double y, double xmin, double ymin, double xmax, double ymax)
{
    unsigned code = 0u;
    if (x < xmin) code |= 1u;
    else if (x > xmax) code |= 2u;
    if (y < ymin) code |= 4u;
    else if (y > ymax) code |= 8u;
    return code;
}

static int ovl_clip_segment(
    double *x0, double *y0,
    double *x1, double *y1,
    const ShuiRect *clip)
{
    double xmin = (double)clip->x;
    double ymin = (double)clip->y;
    double xmax = xmin + (double)clip->w;
    double ymax = ymin + (double)clip->h;
    double ax = *x0, ay = *y0, bx = *x1, by = *y1;
    unsigned ca = ovl_outcode(ax, ay, xmin, ymin, xmax, ymax);
    unsigned cb = ovl_outcode(bx, by, xmin, ymin, xmax, ymax);
    int iter;

    for (iter = 0; iter < 16; ++iter) {
        if ((ca | cb) == 0u) {
            *x0 = ax; *y0 = ay;
            *x1 = bx; *y1 = by;
            return 1;
        }
        if ((ca & cb) != 0u) {
            return 0;
        }
        {
            unsigned out = ca ? ca : cb;
            double x = 0.0, y = 0.0;
            double dx = bx - ax;
            double dy = by - ay;
            if (out & 8u) {
                if (fabs(dy) <= 1e-12) return 0;
                x = ax + dx * (ymax - ay) / dy;
                y = ymax;
            } else if (out & 4u) {
                if (fabs(dy) <= 1e-12) return 0;
                x = ax + dx * (ymin - ay) / dy;
                y = ymin;
            } else if (out & 2u) {
                if (fabs(dx) <= 1e-12) return 0;
                y = ay + dy * (xmax - ax) / dx;
                x = xmax;
            } else {
                if (fabs(dx) <= 1e-12) return 0;
                y = ay + dy * (xmin - ax) / dx;
                x = xmin;
            }
            if (!isfinite(x) || !isfinite(y)) return 0;
            if (out == ca) {
                ax = x; ay = y;
                ca = ovl_outcode(ax, ay, xmin, ymin, xmax, ymax);
            } else {
                bx = x; by = y;
                cb = ovl_outcode(bx, by, xmin, ymin, xmax, ymax);
            }
        }
    }
    return 0;
}

static void ovl_line_dashed(
    const ShuiRect *clip,
    double x0, double y0,
    double x1, double y1,
    short dash, short gap)
{
    double cx0 = x0, cy0 = y0, cx1 = x1, cy1 = y1;
    double dx, dy, len, step, d;
    int iter = 0;

    if (!isfinite(x0) || !isfinite(y0) || !isfinite(x1) || !isfinite(y1)) return;
    if (!ovl_clip_segment(&cx0, &cy0, &cx1, &cy1, clip)) return;

    dx = cx1 - cx0;
    dy = cy1 - cy0;
    len = sqrt(dx * dx + dy * dy);
    step = (double)(dash + gap);
    if (len < 1.0 || step < 2.0) {
        MoveTo(ovl_clamp_short(cx0), ovl_clamp_short(cy0));
        LineTo(ovl_clamp_short(cx1), ovl_clamp_short(cy1));
        return;
    }
    for (d = 0.0; d < len && iter < SHUI_OVL_MAX_DASHES; d += step, ++iter) {
        double d2 = d + (double)dash;
        short ax, ay, bx, by;
        if (d2 > len) d2 = len;
        ax = ovl_clamp_short(cx0 + dx * (d / len));
        ay = ovl_clamp_short(cy0 + dy * (d / len));
        bx = ovl_clamp_short(cx0 + dx * (d2 / len));
        by = ovl_clamp_short(cy0 + dy * (d2 / len));
        MoveTo(ax, ay);
        LineTo(bx, by);
    }
}

static void ovl_draw_square_handle(short cx, short cy, short half)
{
    Rect r;
    SetRect(&r,
            (short)(cx - half),
            (short)(cy - half),
            (short)(cx + half + 1),
            (short)(cy + half + 1));
    ovl_rgb(SHUI_OVL_COL_WHITE);
    PaintRect(&r);
    ovl_rgb(SHUI_OVL_COL_FRAME);
    FrameRect(&r);
}

static void ovl_draw_grid(const ShuiGrid *grid, const ShuiOverlayView *v)
{
    double step_x, step_y, min_x, max_x, min_y, max_y, pos;
    short top_y, bot_y, left_x, right_x;
    int count = 0;

    if (!grid->present || !grid->enabled) return;
    if (!(grid->step_x > 0.0) || !(grid->step_y > 0.0)) return;

    step_x = grid->step_x;
    step_y = grid->step_y;
    if (grid->subdivisions > 1u &&
        (step_x / (double)grid->subdivisions) * v->scale >= 4.0 &&
        (step_y / (double)grid->subdivisions) * v->scale >= 4.0) {
        step_x /= (double)grid->subdivisions;
        step_y /= (double)grid->subdivisions;
    }
    if (step_x * v->scale < 4.0 || step_y * v->scale < 4.0) return;

    min_x = ((double)v->clip.x - v->origin_x) / v->scale;
    max_x = ((double)v->clip.x + (double)v->clip.w - v->origin_x) / v->scale;
    min_y = ((double)v->clip.y - v->origin_y) / v->scale;
    max_y = ((double)v->clip.y + (double)v->clip.h - v->origin_y) / v->scale;

    if (v->doc_w > 0.0) {
        if (min_x < 0.0) min_x = 0.0;
        if (max_x > v->doc_w) max_x = v->doc_w;
    }
    if (v->doc_h > 0.0) {
        if (min_y < 0.0) min_y = 0.0;
        if (max_y > v->doc_h) max_y = v->doc_h;
    }

    top_y = ovl_sy(v, min_y);
    bot_y = ovl_sy(v, max_y);
    left_x = ovl_sx(v, min_x);
    right_x = ovl_sx(v, max_x);

    ovl_rgb(grid->has_color ? grid->color_rgb : SHUI_OVL_COL_GRID);

    pos = grid->offset_x + ceil((min_x - grid->offset_x) / step_x) * step_x;
    for (; pos <= max_x && count < SHUI_OVL_MAX_LINES; pos += step_x, ++count) {
        short sx = ovl_sx(v, pos);
        MoveTo(sx, top_y);
        LineTo(sx, bot_y);
    }

    count = 0;
    pos = grid->offset_y + ceil((min_y - grid->offset_y) / step_y) * step_y;
    for (; pos <= max_y && count < SHUI_OVL_MAX_LINES; pos += step_y, ++count) {
        short sy = ovl_sy(v, pos);
        MoveTo(left_x, sy);
        LineTo(right_x, sy);
    }
}

static void ovl_draw_guides(const ShuiOverlay *ovl, const ShuiOverlayView *v)
{
    uint16_t i;
    uint16_t count = ovl->guide_count;
    short clip_l = v->clip.x;
    short clip_t = v->clip.y;
    short clip_r = ovl_clamp_short((double)v->clip.x + (double)v->clip.w);
    short clip_b = ovl_clamp_short((double)v->clip.y + (double)v->clip.h);

    if (count > SHUI_OVERLAY_MAX_GUIDES) count = SHUI_OVERLAY_MAX_GUIDES;
    for (i = 0u; i < count; ++i) {
        const ShuiGuide *g = &ovl->guides[i];
        ovl_rgb(g->has_color ? g->color_rgb : SHUI_OVL_COL_GUIDE);
        if (g->axis == 'h') {
            short sy = ovl_sy(v, g->pos);
            if (sy < clip_t || sy > clip_b) continue;
            if (g->locked) {
                MoveTo(clip_l, sy);
                LineTo(clip_r, sy);
            } else {
                ovl_line_dashed(&v->clip, (double)clip_l, (double)sy,
                                (double)clip_r, (double)sy, 4, 3);
            }
        } else if (g->axis == 'v') {
            short sx = ovl_sx(v, g->pos);
            if (sx < clip_l || sx > clip_r) continue;
            if (g->locked) {
                MoveTo(sx, clip_t);
                LineTo(sx, clip_b);
            } else {
                ovl_line_dashed(&v->clip, (double)sx, (double)clip_t,
                                (double)sx, (double)clip_b, 4, 3);
            }
        }
    }
}

static void ovl_draw_selection(
    const ShuiSelectionBounds *sb,
    const ShuiOverlayView *v)
{
    uint16_t i;
    uint16_t count;
    if (!sb->present || sb->empty) return;
    ovl_rgb(SHUI_OVL_COL_FRAME);
    if (sb->seg_count > 0u) {
        count = sb->seg_count;
        if (count > SHUI_OVERLAY_MAX_SEL_SEGS) count = SHUI_OVERLAY_MAX_SEL_SEGS;
        for (i = 0u; i < count; ++i) {
            ovl_line_dashed(
                &v->clip,
                v->origin_x + sb->segments[i][0] * v->scale,
                v->origin_y + sb->segments[i][1] * v->scale,
                v->origin_x + sb->segments[i][2] * v->scale,
                v->origin_y + sb->segments[i][3] * v->scale,
                3, 3);
        }
    } else {
        double x0 = v->origin_x + sb->x * v->scale;
        double y0 = v->origin_y + sb->y * v->scale;
        double x1 = v->origin_x + (sb->x + sb->w) * v->scale;
        double y1 = v->origin_y + (sb->y + sb->h) * v->scale;
        ovl_line_dashed(&v->clip, x0, y0, x1, y0, 3, 3);
        ovl_line_dashed(&v->clip, x1, y0, x1, y1, 3, 3);
        ovl_line_dashed(&v->clip, x1, y1, x0, y1, 3, 3);
        ovl_line_dashed(&v->clip, x0, y1, x0, y0, 3, 3);
    }
}

static void ovl_draw_paths(const ShuiOverlay *ovl, const ShuiOverlayView *v)
{
    uint16_t pi, si;
    uint16_t pcount = ovl->path_count;
    int step;
    if (pcount > SHUI_OVERLAY_MAX_PATHS) pcount = SHUI_OVERLAY_MAX_PATHS;
    for (pi = 0u; pi < pcount; ++pi) {
        const ShuiPath *p = &ovl->paths[pi];
        uint32_t col = p->has_color ? p->color_rgb : SHUI_OVL_COL_PATH;
        double cur_x = 0.0, cur_y = 0.0;
        double start_x = 0.0, start_y = 0.0;
        int has_cur = 0;

        if ((size_t)p->seg_start + (size_t)p->seg_count > (size_t)ovl->total_seg_count ||
            (size_t)p->seg_start + (size_t)p->seg_count > SHUI_OVERLAY_MAX_TOTAL_SEGS) {
            continue;
        }

        for (si = 0u; si < p->seg_count; ++si) {
            const ShuiPathSeg *seg = &ovl->segs[p->seg_start + si];
            ovl_rgb(col);
            if (seg->kind == SHUI_SEG_MOVE) {
                cur_x = seg->pts[0];
                cur_y = seg->pts[1];
                start_x = cur_x;
                start_y = cur_y;
                has_cur = 1;
                MoveTo(ovl_sx(v, cur_x), ovl_sy(v, cur_y));
            } else if (seg->kind == SHUI_SEG_LINE && has_cur) {
                if (p->style == SHUI_PATH_STYLE_SOLID) {
                    MoveTo(ovl_sx(v, cur_x), ovl_sy(v, cur_y));
                    LineTo(ovl_sx(v, seg->pts[0]), ovl_sy(v, seg->pts[1]));
                } else {
                    ovl_line_dashed(
                        &v->clip,
                        v->origin_x + cur_x * v->scale,
                        v->origin_y + cur_y * v->scale,
                        v->origin_x + seg->pts[0] * v->scale,
                        v->origin_y + seg->pts[1] * v->scale,
                        4, 3);
                }
                cur_x = seg->pts[0];
                cur_y = seg->pts[1];
            } else if (seg->kind == SHUI_SEG_QUAD && has_cur) {
                double px = cur_x, py = cur_y;
                for (step = 1; step <= SHUI_OVL_BEZIER_N; ++step) {
                    double t = (double)step / (double)SHUI_OVL_BEZIER_N;
                    double qx = 0.0, qy = 0.0;
                    shui_bezier_quad_eval(
                        cur_x, cur_y,
                        seg->pts[0], seg->pts[1],
                        seg->pts[2], seg->pts[3],
                        t, &qx, &qy);
                    MoveTo(ovl_sx(v, px), ovl_sy(v, py));
                    LineTo(ovl_sx(v, qx), ovl_sy(v, qy));
                    px = qx;
                    py = qy;
                }
                cur_x = seg->pts[2];
                cur_y = seg->pts[3];
            } else if (seg->kind == SHUI_SEG_CUBIC && has_cur) {
                double px = cur_x, py = cur_y;
                for (step = 1; step <= SHUI_OVL_BEZIER_N; ++step) {
                    double t = (double)step / (double)SHUI_OVL_BEZIER_N;
                    double bx = 0.0, by = 0.0;
                    shui_bezier_cubic_eval(
                        cur_x, cur_y,
                        seg->pts[0], seg->pts[1],
                        seg->pts[2], seg->pts[3],
                        seg->pts[4], seg->pts[5],
                        t, &bx, &by);
                    MoveTo(ovl_sx(v, px), ovl_sy(v, py));
                    LineTo(ovl_sx(v, bx), ovl_sy(v, by));
                    px = bx;
                    py = by;
                }
                cur_x = seg->pts[4];
                cur_y = seg->pts[5];
            }
        }

        if (p->closed && has_cur) {
            ovl_rgb(col);
            if (p->style == SHUI_PATH_STYLE_SOLID) {
                MoveTo(ovl_sx(v, cur_x), ovl_sy(v, cur_y));
                LineTo(ovl_sx(v, start_x), ovl_sy(v, start_y));
            } else {
                ovl_line_dashed(
                    &v->clip,
                    v->origin_x + cur_x * v->scale,
                    v->origin_y + cur_y * v->scale,
                    v->origin_x + start_x * v->scale,
                    v->origin_y + start_y * v->scale,
                    4, 3);
            }
        }

        /* Draw knot squares at segment endpoints. */
        for (si = 0u; si < p->seg_count; ++si) {
            const ShuiPathSeg *seg = &ovl->segs[p->seg_start + si];
            double kx = 0.0, ky = 0.0;
            if (seg->kind == SHUI_SEG_MOVE || seg->kind == SHUI_SEG_LINE) {
                kx = seg->pts[0];
                ky = seg->pts[1];
            } else if (seg->kind == SHUI_SEG_QUAD) {
                kx = seg->pts[2];
                ky = seg->pts[3];
            } else {
                kx = seg->pts[4];
                ky = seg->pts[5];
            }
            ovl_draw_square_handle(ovl_sx(v, kx), ovl_sy(v, ky), 2);
        }
    }
}

static void ovl_draw_transform_box(
    const ShuiTransformBox *tb,
    const ShuiOverlayView *v)
{
    int i;
    double px = 0.0, py = 0.0;
    short sx, sy;
    Rect pr;

    if (!tb->present) return;

    ovl_rgb(SHUI_OVL_COL_FRAME);
    for (i = 0; i < 4; ++i) {
        int j = (i + 1) & 3;
        MoveTo(ovl_sx(v, tb->corners[i][0]), ovl_sy(v, tb->corners[i][1]));
        LineTo(ovl_sx(v, tb->corners[j][0]), ovl_sy(v, tb->corners[j][1]));
    }

    if (tb->show_handles) {
        for (i = 0; i < 8; ++i) {
            double hx = 0.0, hy = 0.0;
            if (shui_tbox_handle_point(tb, i, &hx, &hy)) {
                ovl_draw_square_handle(ovl_sx(v, hx), ovl_sy(v, hy), 3);
            }
        }
    }

    /* Pivot crosshair. */
    tbox_pivot(tb, &px, &py);
    sx = ovl_sx(v, px);
    sy = ovl_sy(v, py);
    SetRect(&pr, (short)(sx - 4), (short)(sy - 4), (short)(sx + 5), (short)(sy + 5));
    ovl_rgb(SHUI_OVL_COL_FRAME);
    FrameOval(&pr);
    MoveTo((short)(sx - 6), sy);
    LineTo((short)(sx + 6), sy);
    MoveTo(sx, (short)(sy - 6));
    LineTo(sx, (short)(sy + 6));
}

static void ovl_draw_clone_source(
    const ShuiCloneSource *cs,
    const ShuiOverlayView *v)
{
    short sx, sy, rad;
    Rect r;
    if (!cs->present || !cs->active) return;

    sx = ovl_sx(v, cs->x);
    sy = ovl_sy(v, cs->y);
    rad = ovl_clamp_short((cs->has_radius && cs->radius > 0.0 ? cs->radius : 6.0) * v->scale);
    if (rad < 6) rad = 6;
    if (rad > 64) rad = 64;

    SetRect(&r, (short)(sx - rad), (short)(sy - rad),
            (short)(sx + rad + 1), (short)(sy + rad + 1));
    ovl_rgb(SHUI_OVL_COL_CLONE);
    FrameOval(&r);
    MoveTo((short)(sx - rad - 3), sy);
    LineTo((short)(sx + rad + 3), sy);
    MoveTo(sx, (short)(sy - rad - 3));
    LineTo(sx, (short)(sy + rad + 3));
}

static void ovl_draw_gesture_preview(
    const ShuiGestureState *gs,
    const ShuiOverlayView *v)
{
    uint16_t i;
    if (!gs) return;

    /* Live brush diameter circle for point mode. */
    if (gs->active_mode == SHUI_GESTURE_POINT && gs->brush_size > 0.0) {
        short sx = ovl_sx(v, gs->cur_x);
        short sy = ovl_sy(v, gs->cur_y);
        short rad = ovl_clamp_short(0.5 * gs->brush_size * v->scale);
        Rect r;
        if (rad < 2) rad = 2;
        SetRect(&r, (short)(sx - rad), (short)(sy - rad),
                (short)(sx + rad + 1), (short)(sy + rad + 1));
        ovl_rgb(SHUI_OVL_COL_FRAME);
        FrameOval(&r);
    }

    /* Active polyline preview. */
    if (gs->poly_count > 0u) {
        uint16_t pcnt = gs->poly_count;
        if (pcnt > SHUI_POLY_MAX_VERTS) pcnt = SHUI_POLY_MAX_VERTS;
        ovl_rgb(SHUI_OVL_COL_FRAME);
        for (i = 1u; i < pcnt; ++i) {
            MoveTo(ovl_sx(v, gs->poly_x[i - 1u]), ovl_sy(v, gs->poly_y[i - 1u]));
            LineTo(ovl_sx(v, gs->poly_x[i]), ovl_sy(v, gs->poly_y[i]));
        }
        if (gs->poly_closed && pcnt >= 3u) {
            MoveTo(ovl_sx(v, gs->poly_x[pcnt - 1u]),
                   ovl_sy(v, gs->poly_y[pcnt - 1u]));
            LineTo(ovl_sx(v, gs->poly_x[0]), ovl_sy(v, gs->poly_y[0]));
        }
        for (i = 0u; i < pcnt; ++i) {
            ovl_draw_square_handle(
                ovl_sx(v, gs->poly_x[i]), ovl_sy(v, gs->poly_y[i]), 2);
        }
    }
}

void shui_overlay_draw_mac(
    const ShuiOverlay *ovl,
    const ShuiOverlayView *view,
    const ShuiGestureState *gs)
{
    RGBColor saved_fg, saved_bg;
    PenState saved_pen;
    RgnHandle saved_rgn, clip_rgn;
    Rect clip_rect;
    short clip_r, clip_b;

    if (!view || !(view->scale > 0.0) || !isfinite(view->scale)) return;
    if (view->clip.w <= 0 || view->clip.h <= 0) return;

    clip_r = ovl_clamp_short((double)view->clip.x + (double)view->clip.w);
    clip_b = ovl_clamp_short((double)view->clip.y + (double)view->clip.h);
    if (clip_r <= view->clip.x || clip_b <= view->clip.y) return;

    GetForeColor(&saved_fg);
    GetBackColor(&saved_bg);
    GetPenState(&saved_pen);

    SetRect(&clip_rect, view->clip.x, view->clip.y, clip_r, clip_b);
    saved_rgn = NewRgn();
    clip_rgn = NewRgn();
    if (saved_rgn && clip_rgn) {
        GetClip(saved_rgn);
        RectRgn(clip_rgn, &clip_rect);
        SectRgn(clip_rgn, saved_rgn, clip_rgn);
        SetClip(clip_rgn);
    }

    PenNormal();
    ForeColor(blackColor);
    BackColor(whiteColor);

    if (ovl) {
        ovl_draw_grid(&ovl->grid, view);
        ovl_draw_guides(ovl, view);
        ovl_draw_selection(&ovl->selection_bounds, view);
        ovl_draw_paths(ovl, view);
        ovl_draw_transform_box(&ovl->transform_box, view);
        ovl_draw_clone_source(&ovl->clone_source, view);
    }
    ovl_draw_gesture_preview(gs, view);

    if (saved_rgn && clip_rgn) {
        SetClip(saved_rgn);
    }
    if (saved_rgn) DisposeRgn(saved_rgn);
    if (clip_rgn) DisposeRgn(clip_rgn);

    SetPenState(&saved_pen);
    RGBForeColor(&saved_fg);
    RGBBackColor(&saved_bg);
}

static void ovl_draw_handle_circle(short cx, short cy, short rad)
{
    Rect r;
    SetRect(&r,
            (short)(cx - rad),
            (short)(cy - rad),
            (short)(cx + rad + 1),
            (short)(cy + rad + 1));
    ovl_rgb(SHUI_OVL_COL_WHITE);
    PaintOval(&r);
    ovl_rgb(SHUI_OVL_COL_FRAME);
    FrameOval(&r);
}

void shui_bezier_draw_mac(
    const ShuiBezierPath *bp,
    const ShuiOverlayView *view)
{
    RGBColor saved_fg, saved_bg;
    PenState saved_pen;
    RgnHandle saved_rgn, clip_rgn;
    Rect clip_rect;
    short clip_r, clip_b;
    int kcnt, span_count, i, step;

    if (!bp || !view || !(view->scale > 0.0) || !isfinite(view->scale)) return;
    if (view->clip.w <= 0 || view->clip.h <= 0) return;

    kcnt = bp->count;
    if (kcnt <= 0) return;
    if (kcnt > (int)SHUI_BEZIER_MAX_KNOTS) kcnt = (int)SHUI_BEZIER_MAX_KNOTS;

    clip_r = ovl_clamp_short((double)view->clip.x + (double)view->clip.w);
    clip_b = ovl_clamp_short((double)view->clip.y + (double)view->clip.h);
    if (clip_r <= view->clip.x || clip_b <= view->clip.y) return;

    GetForeColor(&saved_fg);
    GetBackColor(&saved_bg);
    GetPenState(&saved_pen);

    SetRect(&clip_rect, view->clip.x, view->clip.y, clip_r, clip_b);
    saved_rgn = NewRgn();
    clip_rgn = NewRgn();
    if (saved_rgn && clip_rgn) {
        GetClip(saved_rgn);
        RectRgn(clip_rgn, &clip_rect);
        SectRgn(clip_rgn, saved_rgn, clip_rgn);
        SetClip(clip_rgn);
    }

    PenNormal();
    ForeColor(blackColor);
    BackColor(whiteColor);

    /* Blue de Casteljau cubic curve spans (strictly bounded). */
    span_count = (bp->closed && kcnt >= 2) ? kcnt : (kcnt - 1);
    ovl_rgb(SHUI_OVL_COL_BEZIER);
    for (i = 0; i < span_count; ++i) {
        const ShuiBezierKnot *a = &bp->knots[i];
        const ShuiBezierKnot *b = &bp->knots[(i + 1) % kcnt];
        double px, py;
        if (!isfinite(a->ax) || !isfinite(a->ay) ||
            !isfinite(a->ox) || !isfinite(a->oy) ||
            !isfinite(b->ix) || !isfinite(b->iy) ||
            !isfinite(b->ax) || !isfinite(b->ay)) {
            continue;
        }
        px = (double)a->ax;
        py = (double)a->ay;
        for (step = 1; step <= SHUI_OVL_BEZIER_N; ++step) {
            double t = (double)step / (double)SHUI_OVL_BEZIER_N;
            double bx = 0.0, by = 0.0;
            shui_bezier_cubic_eval(
                (double)a->ax, (double)a->ay,
                (double)a->ox, (double)a->oy,
                (double)b->ix, (double)b->iy,
                (double)b->ax, (double)b->ay,
                t, &bx, &by);
            if (!isfinite(bx) || !isfinite(by)) break;
            MoveTo(ovl_sx(view, px), ovl_sy(view, py));
            LineTo(ovl_sx(view, bx), ovl_sy(view, by));
            px = bx;
            py = by;
        }
    }

    /* Tangent handle stems and circular knobs for the active knot. */
    if (bp->active_knot >= 0 && bp->active_knot < kcnt) {
        const ShuiBezierKnot *ak = &bp->knots[bp->active_knot];
        if (isfinite(ak->ax) && isfinite(ak->ay)) {
            short ax_s = ovl_sx(view, (double)ak->ax);
            short ay_s = ovl_sy(view, (double)ak->ay);
            if (isfinite(ak->ix) && isfinite(ak->iy)) {
                double dx = (double)ak->ix - (double)ak->ax;
                double dy = (double)ak->iy - (double)ak->ay;
                if (dx * dx + dy * dy > 1e-6) {
                    short hx_s = ovl_sx(view, (double)ak->ix);
                    short hy_s = ovl_sy(view, (double)ak->iy);
                    ovl_rgb(SHUI_OVL_COL_BEZIER);
                    MoveTo(ax_s, ay_s);
                    LineTo(hx_s, hy_s);
                    ovl_draw_handle_circle(hx_s, hy_s, 3);
                }
            }
            if (isfinite(ak->ox) && isfinite(ak->oy)) {
                double dx = (double)ak->ox - (double)ak->ax;
                double dy = (double)ak->oy - (double)ak->ay;
                if (dx * dx + dy * dy > 1e-6) {
                    short hx_s = ovl_sx(view, (double)ak->ox);
                    short hy_s = ovl_sy(view, (double)ak->oy);
                    ovl_rgb(SHUI_OVL_COL_BEZIER);
                    MoveTo(ax_s, ay_s);
                    LineTo(hx_s, hy_s);
                    ovl_draw_handle_circle(hx_s, hy_s, 3);
                }
            }
        }
    }

    /* Crisp white/black anchor squares (active knot slightly larger). */
    for (i = 0; i < kcnt; ++i) {
        const ShuiBezierKnot *k = &bp->knots[i];
        short half = (i == bp->active_knot) ? 3 : 2;
        if (!isfinite(k->ax) || !isfinite(k->ay)) continue;
        ovl_draw_square_handle(
            ovl_sx(view, (double)k->ax),
            ovl_sy(view, (double)k->ay),
            half);
    }

    if (saved_rgn && clip_rgn) {
        SetClip(saved_rgn);
    }
    if (saved_rgn) DisposeRgn(saved_rgn);
    if (clip_rgn) DisposeRgn(clip_rgn);

    SetPenState(&saved_pen);
    RGBForeColor(&saved_fg);
    RGBBackColor(&saved_bg);
}

#endif /* !SHUI_HOST_TEST */
