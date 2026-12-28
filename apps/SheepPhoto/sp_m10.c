#include "sp_m10.h"

#include <limits.h>
#include <string.h>

/*
 * Pure-C11 M10 vector path/shape models, adjustment layer encoders, and
 * bounded action macro model/parser/encoders.
 *
 * Zero malloc; zero %f/%g/%e/%lld/%llu/%zu in snprintf (all numbers route
 * through sp_fmt_u64 / sp_fmt_fixed).
 */

/* --- Bounded JSON writer (fails closed on any truncation) --- */
typedef struct {
    char  *buf;
    size_t cap;
    size_t pos;
    int    err;
} M10Buf;

static void mb_init(M10Buf *b, char *out, size_t cap)
{
    b->buf = out;
    b->cap = cap;
    b->pos = 0u;
    b->err = (!out || cap == 0u) ? 1 : 0;
    if (!b->err) {
        b->buf[0] = '\0';
    }
}

static void mb_putc(M10Buf *b, char c)
{
    if (b->err) return;
    if (b->pos + 1u >= b->cap) {
        b->err = 1;
        return;
    }
    b->buf[b->pos++] = c;
}

static void mb_putn(M10Buf *b, const char *s, size_t n)
{
    if (b->err) return;
    if (!s && n > 0u) {
        b->err = 1;
        return;
    }
    if (n >= b->cap || b->pos >= b->cap - n) {
        b->err = 1;
        return;
    }
    if (n > 0u) {
        memcpy(b->buf + b->pos, s, n);
        b->pos += n;
    }
}

static void mb_puts(M10Buf *b, const char *s)
{
    if (!s) {
        b->err = 1;
        return;
    }
    mb_putn(b, s, strlen(s));
}

static void mb_put_jstr(M10Buf *b, const char *s)
{
    static const char kHex[] = "0123456789abcdef";
    const unsigned char *p;
    mb_putc(b, '"');
    if (b->err) return;
    if (!s) s = "";
    for (p = (const unsigned char *)s; *p != '\0' && !b->err; ++p) {
        unsigned char c = *p;
        if (c == '"') {
            mb_puts(b, "\\\"");
        } else if (c == '\\') {
            mb_puts(b, "\\\\");
        } else if (c == '\n') {
            mb_puts(b, "\\n");
        } else if (c == '\r') {
            mb_puts(b, "\\r");
        } else if (c == '\t') {
            mb_puts(b, "\\t");
        } else if (c < 0x20u) {
            mb_puts(b, "\\u00");
            mb_putc(b, kHex[(c >> 4) & 0x0fu]);
            mb_putc(b, kHex[c & 0x0fu]);
        } else {
            mb_putc(b, (char)c);
        }
    }
    mb_putc(b, '"');
}

static void mb_put_u64(M10Buf *b, uint64_t v)
{
    char tmp[24];
    sp_fmt_u64(tmp, v);
    mb_puts(b, tmp);
}

static void mb_put_i32(M10Buf *b, int32_t v)
{
    if (v < 0) {
        mb_putc(b, '-');
        mb_put_u64(b, (uint64_t)(-(int64_t)v));
    } else {
        mb_put_u64(b, (uint64_t)v);
    }
}

static void mb_put_fixed(M10Buf *b, double v, int decimals)
{
    char tmp[24];
    sp_fmt_fixed(tmp, v, decimals);
    mb_puts(b, tmp);
}

static void mb_put_bool(M10Buf *b, int v)
{
    mb_puts(b, v ? "true" : "false");
}

static void mb_put_rgba(M10Buf *b, const uint8_t rgba[4])
{
    int k;
    mb_putc(b, '[');
    for (k = 0; k < 4; ++k) {
        if (k > 0) mb_putc(b, ',');
        mb_put_fixed(b, (double)rgba[k] / 255.0, 3);
    }
    mb_putc(b, ']');
}

static int mb_finish(M10Buf *b)
{
    if (b->err || b->pos >= b->cap || b->pos > (size_t)INT_MAX) {
        if (b->buf && b->cap > 0u) {
            b->buf[0] = '\0';
        }
        return -1;
    }
    b->buf[b->pos] = '\0';
    return (int)b->pos;
}

static int coord_valid(double v)
{
    if (!(v == v)) return 0; /* NaN */
    if (v < -SP_M10_MAX_COORD || v > SP_M10_MAX_COORD) return 0; /* Inf or |v| > 65536 */
    return 1;
}

static int finite_nonneg_max(double v, double max_val)
{
    if (!(v == v)) return 0;
    if (v < 0.0 || v > max_val) return 0;
    return 1;
}

static int clamp_i(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double clamp_d(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void copy_str_capped(char *dst, size_t dst_cap, const char *src)
{
    size_t n;
    if (!dst || dst_cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= dst_cap) n = dst_cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* --- Strict zero-malloc JSON cursor (bounded recursion depth <= 16) --- */
#define M10_JSON_MAX_DEPTH 16

typedef struct {
    const char *s;
    size_t      len;
    size_t      pos;
} JCur;

static void jskip_ws(JCur *c)
{
    while (c->pos < c->len) {
        char ch = c->s[c->pos];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            c->pos++;
        } else {
            break;
        }
    }
}

static int jexpect(JCur *c, char ch)
{
    jskip_ws(c);
    if (c->pos < c->len && c->s[c->pos] == ch) {
        c->pos++;
        return 1;
    }
    return 0;
}

static int jparse_hex4(const char *p, uint32_t *out)
{
    uint32_t v = 0u;
    int i;
    for (i = 0; i < 4; ++i) {
        char ch = p[i];
        v <<= 4;
        if (ch >= '0' && ch <= '9') v |= (uint32_t)(ch - '0');
        else if (ch >= 'a' && ch <= 'f') v |= (uint32_t)(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') v |= (uint32_t)(ch - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

static int jskip_string(JCur *c)
{
    if (c->pos >= c->len || c->s[c->pos] != '"') return 0;
    c->pos++;
    while (c->pos < c->len) {
        unsigned char ch = (unsigned char)c->s[c->pos++];
        if (ch == '"') return 1;
        if (ch < 0x20u) return 0;
        if (ch == '\\') {
            if (c->pos >= c->len) return 0;
            char esc = c->s[c->pos++];
            if (esc == '"' || esc == '\\' || esc == '/' || esc == 'b' ||
                esc == 'f' || esc == 'n' || esc == 'r' || esc == 't') {
                continue;
            }
            if (esc == 'u') {
                uint32_t cp = 0u;
                if (c->len - c->pos < 4u || !jparse_hex4(c->s + c->pos, &cp) || cp == 0u) {
                    return 0;
                }
                c->pos += 4u;
                continue;
            }
            return 0;
        }
    }
    return 0;
}

static int jparse_string(JCur *c, char *out, size_t cap, int *out_truncated)
{
    size_t pos = 0u;
    int trunc = 0;
    jskip_ws(c);
    if (c->pos >= c->len || c->s[c->pos] != '"') return 0;
    c->pos++;
    while (c->pos < c->len) {
        unsigned char ch = (unsigned char)c->s[c->pos++];
        if (ch == '"') {
            if (out && cap > 0u) out[pos] = '\0';
            if (out_truncated) *out_truncated = trunc;
            return 1;
        }
        if (ch < 0x20u) return 0;
        if (ch == '\\') {
            char esc;
            if (c->pos >= c->len) return 0;
            esc = c->s[c->pos++];
            switch (esc) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                case 'u': {
                    uint32_t cp = 0u;
                    if (c->len - c->pos < 4u || !jparse_hex4(c->s + c->pos, &cp) || cp == 0u) {
                        return 0;
                    }
                    c->pos += 4u;
                    ch = (cp >= 0x20u && cp < 0x7fu) ? (unsigned char)cp : '?';
                    break;
                }
                default: return 0;
            }
        }
        if (out && cap > 0u) {
            if (pos + 1u < cap) {
                out[pos++] = (char)ch;
            } else {
                trunc = 1;
            }
        }
    }
    return 0;
}

static int jparse_bool(JCur *c, int *out)
{
    jskip_ws(c);
    if (c->len - c->pos >= 4u && memcmp(c->s + c->pos, "true", 4u) == 0) {
        c->pos += 4u;
        if (out) *out = 1;
        return 1;
    }
    if (c->len - c->pos >= 5u && memcmp(c->s + c->pos, "false", 5u) == 0) {
        c->pos += 5u;
        if (out) *out = 0;
        return 1;
    }
    return 0;
}

static int jparse_nonneg_int(JCur *c, int *out)
{
    uint64_t v = 0u;
    size_t digits = 0u;
    jskip_ws(c);
    while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') {
        uint64_t d = (uint64_t)(c->s[c->pos++] - '0');
        if (v < (uint64_t)INT_MAX / 10u ||
            (v == (uint64_t)INT_MAX / 10u && d <= (uint64_t)INT_MAX % 10u)) {
            v = v * 10u + d;
        } else {
            v = (uint64_t)INT_MAX;
        }
        digits++;
    }
    if (digits == 0u) return 0;
    if (out) *out = (int)v;
    return 1;
}

static int jskip_number(JCur *c)
{
    size_t start = c->pos;
    if (c->pos < c->len && c->s[c->pos] == '-') c->pos++;
    if (c->pos >= c->len) return 0;
    if (c->s[c->pos] == '0') {
        c->pos++;
    } else if (c->s[c->pos] >= '1' && c->s[c->pos] <= '9') {
        while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') c->pos++;
    } else {
        return 0;
    }
    if (c->pos < c->len && c->s[c->pos] == '.') {
        size_t frac_start;
        c->pos++;
        frac_start = c->pos;
        while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') c->pos++;
        if (c->pos == frac_start) return 0;
    }
    if (c->pos < c->len && (c->s[c->pos] == 'e' || c->s[c->pos] == 'E')) {
        size_t exp_start;
        c->pos++;
        if (c->pos < c->len && (c->s[c->pos] == '+' || c->s[c->pos] == '-')) c->pos++;
        exp_start = c->pos;
        while (c->pos < c->len && c->s[c->pos] >= '0' && c->s[c->pos] <= '9') c->pos++;
        if (c->pos == exp_start) return 0;
    }
    return c->pos > start;
}

static int jskip_value(JCur *c, int depth)
{
    char ch;
    if (depth > M10_JSON_MAX_DEPTH) return 0;
    jskip_ws(c);
    if (c->pos >= c->len) return 0;
    ch = c->s[c->pos];
    if (ch == '"') {
        return jskip_string(c);
    }
    if (ch == '{') {
        int first = 1;
        c->pos++;
        jskip_ws(c);
        if (c->pos < c->len && c->s[c->pos] == '}') {
            c->pos++;
            return 1;
        }
        for (;;) {
            if (!first && !jexpect(c, ',')) return 0;
            first = 0;
            jskip_ws(c);
            if (!jskip_string(c)) return 0;
            if (!jexpect(c, ':')) return 0;
            if (!jskip_value(c, depth + 1)) return 0;
            jskip_ws(c);
            if (c->pos < c->len && c->s[c->pos] == '}') {
                c->pos++;
                return 1;
            }
        }
    }
    if (ch == '[') {
        int first = 1;
        c->pos++;
        jskip_ws(c);
        if (c->pos < c->len && c->s[c->pos] == ']') {
            c->pos++;
            return 1;
        }
        for (;;) {
            if (!first && !jexpect(c, ',')) return 0;
            first = 0;
            if (!jskip_value(c, depth + 1)) return 0;
            jskip_ws(c);
            if (c->pos < c->len && c->s[c->pos] == ']') {
                c->pos++;
                return 1;
            }
        }
    }
    if (ch == 't' && c->len - c->pos >= 4u && memcmp(c->s + c->pos, "true", 4u) == 0) {
        c->pos += 4u;
        return 1;
    }
    if (ch == 'f' && c->len - c->pos >= 5u && memcmp(c->s + c->pos, "false", 5u) == 0) {
        c->pos += 5u;
        return 1;
    }
    if (ch == 'n' && c->len - c->pos >= 4u && memcmp(c->s + c->pos, "null", 4u) == 0) {
        c->pos += 4u;
        return 1;
    }
    if (ch == '-' || (ch >= '0' && ch <= '9')) {
        return jskip_number(c);
    }
    return 0;
}

static int jvalidate_value(const char *s, size_t len, int require_object)
{
    JCur c;
    if (!s || len == 0u) return 0;
    c.s = s;
    c.len = len;
    c.pos = 0u;
    jskip_ws(&c);
    if (require_object && (c.pos >= c.len || c.s[c.pos] != '{')) return 0;
    if (!jskip_value(&c, 0)) return 0;
    jskip_ws(&c);
    return c.pos == c.len;
}

/* ======================================================================
 * 1. Vector Path & Shape Models and Wire Encoders
 * ====================================================================== */

void sp_m10_path_init(SpPathModel *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->fill_rule = SP_M10_FILL_NONZERO;
}

int sp_m10_path_add_knot(SpPathModel *m, double ax, double ay)
{
    SpPathKnot *k;
    int idx;
    if (!m || m->knot_count < 0 || m->knot_count >= SP_M10_MAX_KNOTS) {
        return -1;
    }
    if (!coord_valid(ax) || !coord_valid(ay)) {
        return -1;
    }
    idx = m->knot_count++;
    k = &m->knots[idx];
    k->ax = ax;
    k->ay = ay;
    k->ix = ax;
    k->iy = ay;
    k->ox = ax;
    k->oy = ay;
    k->smooth = 0;
    return idx;
}

int sp_m10_path_set_handles(SpPathModel *m, int idx,
                            double ix, double iy,
                            double ox, double oy, int smooth)
{
    SpPathKnot *k;
    if (!m || idx < 0 || idx >= m->knot_count || m->knot_count > SP_M10_MAX_KNOTS) {
        return -1;
    }
    if (!coord_valid(ix) || !coord_valid(iy) || !coord_valid(ox) || !coord_valid(oy)) {
        return -1;
    }
    k = &m->knots[idx];
    k->ix = ix;
    k->iy = iy;
    k->ox = ox;
    k->oy = oy;
    k->smooth = smooth ? 1 : 0;
    return 0;
}

int sp_m10_path_hit_knot(const SpPathModel *m, double x, double y, double radius)
{
    int i, best = -1;
    double r2, best_d2;
    if (!m || m->knot_count < 0 || m->knot_count > SP_M10_MAX_KNOTS) {
        return -1;
    }
    if (!coord_valid(x) || !coord_valid(y) || !finite_nonneg_max(radius, SP_M10_MAX_COORD)) {
        return -1;
    }
    r2 = radius * radius;
    best_d2 = r2;
    for (i = 0; i < m->knot_count; ++i) {
        double dx = m->knots[i].ax - x;
        double dy = m->knots[i].ay - y;
        double d2 = dx * dx + dy * dy;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best = i;
        }
    }
    return best;
}

int sp_m10_path_hit_handle(const SpPathModel *m, double x, double y, double radius,
                           int *out_knot_idx, int *out_which)
{
    int i, hit = 0;
    int best_idx = -1, best_which = -1;
    double r2, best_d2;
    if (!m || m->knot_count < 0 || m->knot_count > SP_M10_MAX_KNOTS) {
        return 0;
    }
    if (!coord_valid(x) || !coord_valid(y) || !finite_nonneg_max(radius, SP_M10_MAX_COORD)) {
        return 0;
    }
    r2 = radius * radius;
    best_d2 = r2;
    for (i = 0; i < m->knot_count; ++i) {
        const SpPathKnot *k = &m->knots[i];
        /* Skip collapsed handles so a corner anchor is never shadowed by its own handle. */
        if (k->ix != k->ax || k->iy != k->ay) {
            double dx = k->ix - x;
            double dy = k->iy - y;
            double d2 = dx * dx + dy * dy;
            if (d2 <= best_d2) {
                best_d2 = d2;
                best_idx = i;
                best_which = SP_M10_HANDLE_IN;
                hit = 1;
            }
        }
        if (k->ox != k->ax || k->oy != k->ay) {
            double dx = k->ox - x;
            double dy = k->oy - y;
            double d2 = dx * dx + dy * dy;
            if (d2 <= best_d2) {
                best_d2 = d2;
                best_idx = i;
                best_which = SP_M10_HANDLE_OUT;
                hit = 1;
            }
        }
    }
    if (hit) {
        if (out_knot_idx) *out_knot_idx = best_idx;
        if (out_which) *out_which = best_which;
    }
    return hit;
}

int sp_m10_path_move_knot(SpPathModel *m, int idx, double ax, double ay)
{
    SpPathKnot *k;
    double dx, dy, nix, niy, nox, noy;
    if (!m || idx < 0 || idx >= m->knot_count || m->knot_count > SP_M10_MAX_KNOTS) {
        return -1;
    }
    if (!coord_valid(ax) || !coord_valid(ay)) {
        return -1;
    }
    k = &m->knots[idx];
    dx = ax - k->ax;
    dy = ay - k->ay;
    nix = k->ix + dx;
    niy = k->iy + dy;
    nox = k->ox + dx;
    noy = k->oy + dy;
    if (!coord_valid(nix) || !coord_valid(niy) || !coord_valid(nox) || !coord_valid(noy)) {
        return -1;
    }
    k->ax = ax;
    k->ay = ay;
    k->ix = nix;
    k->iy = niy;
    k->ox = nox;
    k->oy = noy;
    return 0;
}

int sp_m10_path_move_handle(SpPathModel *m, int idx, int which, double hx, double hy)
{
    SpPathKnot *k;
    double nix, niy, nox, noy;
    if (!m || idx < 0 || idx >= m->knot_count || m->knot_count > SP_M10_MAX_KNOTS) {
        return -1;
    }
    if (which != SP_M10_HANDLE_IN && which != SP_M10_HANDLE_OUT) {
        return -1;
    }
    if (!coord_valid(hx) || !coord_valid(hy)) {
        return -1;
    }
    k = &m->knots[idx];
    nix = k->ix;
    niy = k->iy;
    nox = k->ox;
    noy = k->oy;
    if (which == SP_M10_HANDLE_IN) {
        nix = hx;
        niy = hy;
        if (k->smooth) {
            double dx = k->ax - hx;
            double dy = k->ay - hy;
            double odx = k->ox - k->ax;
            double ody = k->oy - k->ay;
            double d2 = dx * dx + dy * dy;
            double o2 = odx * odx + ody * ody;
            if (d2 > 0.0) {
                if (o2 > 0.0) {
                    /* Preserve opposite handle length using Newton-Raphson sqrt ratio (no -lm). */
                    double ratio = o2 / d2;
                    double r = 1.0;
                    int it;
                    if (ratio > 1.0) r = ratio;
                    for (it = 0; it < 24; ++it) {
                        r = 0.5 * (r + ratio / r);
                    }
                    nox = k->ax + dx * r;
                    noy = k->ay + dy * r;
                } else {
                    nox = k->ax + dx;
                    noy = k->ay + dy;
                }
            }
        }
    } else {
        nox = hx;
        noy = hy;
        if (k->smooth) {
            double dx = k->ax - hx;
            double dy = k->ay - hy;
            double odx = k->ix - k->ax;
            double ody = k->iy - k->ay;
            double d2 = dx * dx + dy * dy;
            double o2 = odx * odx + ody * ody;
            if (d2 > 0.0) {
                if (o2 > 0.0) {
                    double ratio = o2 / d2;
                    double r = 1.0;
                    int it;
                    if (ratio > 1.0) r = ratio;
                    for (it = 0; it < 24; ++it) {
                        r = 0.5 * (r + ratio / r);
                    }
                    nix = k->ax + dx * r;
                    niy = k->ay + dy * r;
                } else {
                    nix = k->ax + dx;
                    niy = k->ay + dy;
                }
            }
        }
    }
    if (!coord_valid(nix) || !coord_valid(niy) || !coord_valid(nox) || !coord_valid(noy)) {
        return -1;
    }
    k->ix = nix;
    k->iy = niy;
    k->ox = nox;
    k->oy = noy;
    return 0;
}

int sp_m10_path_close(SpPathModel *m, int closed)
{
    if (!m) return -1;
    m->closed = closed ? 1 : 0;
    return 0;
}

void sp_m10_path_clear(SpPathModel *m)
{
    if (!m) return;
    m->knot_count = 0;
    m->closed = 0;
    m->inverted = 0;
    m->fill_rule = SP_M10_FILL_NONZERO;
    memset(m->knots, 0, sizeof(m->knots));
}

void sp_m10_shape_init(SpShapeSpec *s)
{
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->w = 100.0;
    s->h = 100.0;
    s->x2 = 100.0;
    s->y2 = 100.0;
    s->sides = 5;
    s->star_ratio_pct = 100;
    s->weight = 2.0;
    s->has_fill = 1;
    s->fill_rgba[0] = 51u;
    s->fill_rgba[1] = 102u;
    s->fill_rgba[2] = 230u;
    s->fill_rgba[3] = 255u;
    s->stroke_width = 2.0;
    s->stroke_rgba[3] = 255u;
    s->stroke_opacity_pct = 100;
    s->stroke_align = SP_M10_STROKE_CENTER;
    s->opacity_pct = 100;
}

static const char *stroke_align_key(int align)
{
    switch (align) {
        case SP_M10_STROKE_INSIDE:  return "inside";
        case SP_M10_STROKE_OUTSIDE: return "outside";
        default:                    return "center";
    }
}

static void mb_put_shape_style(M10Buf *b, const SpShapeSpec *s)
{
    mb_puts(b, ",\"fill\":");
    if (s->has_fill) {
        mb_put_rgba(b, s->fill_rgba);
    } else {
        mb_puts(b, "null");
    }
    if (s->has_stroke) {
        if (!finite_nonneg_max(s->stroke_width, SP_M10_MAX_COORD)) {
            b->err = 1;
            return;
        }
        mb_puts(b, ",\"stroke\":{\"width\":");
        mb_put_fixed(b, clamp_d(s->stroke_width, 0.0, 500.0), 2);
        mb_puts(b, ",\"color\":");
        mb_put_rgba(b, s->stroke_rgba);
        mb_puts(b, ",\"opacity\":");
        mb_put_fixed(b, (double)clamp_i(s->stroke_opacity_pct, 0, 100) / 100.0, 2);
        mb_puts(b, ",\"align\":");
        mb_put_jstr(b, stroke_align_key(s->stroke_align));
        mb_putc(b, '}');
    }
    if (s->opacity_pct < 100) {
        mb_puts(b, ",\"opacity\":");
        mb_put_fixed(b, (double)clamp_i(s->opacity_pct, 0, 100) / 100.0, 2);
    }
    if (s->name[0] != '\0') {
        mb_puts(b, ",\"name\":");
        mb_put_jstr(b, s->name);
    }
}

int sp_m10_fmt_path_set(const SpPathModel *m, char *out, size_t cap)
{
    M10Buf b;
    int i;
    mb_init(&b, out, cap);
    if (!m || m->knot_count < 0 || m->knot_count > SP_M10_MAX_KNOTS) {
        return -1;
    }
    if (m->knot_count == 0) {
        mb_puts(&b, "{\"cmd\":\"path.set\",\"params\":{\"clear\":true}}");
        return mb_finish(&b);
    }
    mb_puts(&b, "{\"cmd\":\"path.set\",\"params\":{\"subpaths\":[{\"closed\":");
    mb_put_bool(&b, m->closed);
    mb_puts(&b, ",\"op\":\"combine\",\"knots\":[");
    for (i = 0; i < m->knot_count && !b.err; ++i) {
        const SpPathKnot *k = &m->knots[i];
        if (!coord_valid(k->ax) || !coord_valid(k->ay) ||
            !coord_valid(k->ix) || !coord_valid(k->iy) ||
            !coord_valid(k->ox) || !coord_valid(k->oy)) {
            if (out && cap > 0u) out[0] = '\0';
            return -1;
        }
        if (i > 0) mb_putc(&b, ',');
        mb_puts(&b, "{\"a\":[");
        mb_put_fixed(&b, k->ax, 2);
        mb_putc(&b, ',');
        mb_put_fixed(&b, k->ay, 2);
        mb_puts(&b, "],\"in\":[");
        mb_put_fixed(&b, k->ix, 2);
        mb_putc(&b, ',');
        mb_put_fixed(&b, k->iy, 2);
        mb_puts(&b, "],\"out\":[");
        mb_put_fixed(&b, k->ox, 2);
        mb_putc(&b, ',');
        mb_put_fixed(&b, k->oy, 2);
        mb_puts(&b, "],\"smooth\":");
        mb_put_bool(&b, k->smooth);
        mb_putc(&b, '}');
    }
    mb_puts(&b, "]}],\"fill_rule\":");
    mb_put_jstr(&b, m->fill_rule == SP_M10_FILL_EVENODD ? "evenOdd" : "nonZero");
    mb_puts(&b, ",\"inverted\":");
    mb_put_bool(&b, m->inverted);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_path_to_selection(const char *mode, char *out, size_t cap)
{
    M10Buf b;
    const char *m = (mode && mode[0]) ? mode : "replace";
    mb_init(&b, out, cap);
    if (strcmp(m, "replace") != 0 && strcmp(m, "add") != 0 &&
        strcmp(m, "subtract") != 0 && strcmp(m, "intersect") != 0) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"path.toSelection\",\"params\":{\"mode\":");
    mb_put_jstr(&b, m);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_path_fill_stroke(int has_fill, const uint8_t fill_rgba[4],
                                int has_stroke, const uint8_t stroke_rgba[4],
                                double stroke_width, int opacity_pct,
                                uint64_t layer_id, char *out, size_t cap)
{
    M10Buf b;
    int first = 1;
    mb_init(&b, out, cap);
    if ((!has_fill && !has_stroke) ||
        (has_fill && !fill_rgba) ||
        (has_stroke && !stroke_rgba)) {
        return -1;
    }
    if (has_stroke && !finite_nonneg_max(stroke_width, SP_M10_MAX_COORD)) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"path.fillStroke\",\"params\":{");
    if (layer_id != 0u) {
        mb_puts(&b, "\"layer_id\":");
        mb_put_u64(&b, layer_id);
        first = 0;
    }
    if (has_fill) {
        if (!first) mb_putc(&b, ',');
        mb_puts(&b, "\"fill_color\":");
        mb_put_rgba(&b, fill_rgba);
        first = 0;
    }
    if (has_stroke) {
        if (!first) mb_putc(&b, ',');
        mb_puts(&b, "\"stroke_color\":");
        mb_put_rgba(&b, stroke_rgba);
        mb_puts(&b, ",\"stroke_width\":");
        mb_put_fixed(&b, clamp_d(stroke_width, 0.5, 250.0), 2);
    }
    mb_puts(&b, ",\"opacity\":");
    mb_put_fixed(&b, (double)clamp_i(opacity_pct, 0, 100) / 100.0, 2);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_shape_rect(const SpShapeSpec *s, char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    if (!s || !coord_valid(s->x) || !coord_valid(s->y) ||
        !coord_valid(s->w) || !coord_valid(s->h) ||
        !finite_nonneg_max(s->radius, SP_M10_MAX_COORD)) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"shape.addRect\",\"params\":{\"x\":");
    mb_put_fixed(&b, s->x, 2);
    mb_puts(&b, ",\"y\":");
    mb_put_fixed(&b, s->y, 2);
    mb_puts(&b, ",\"w\":");
    mb_put_fixed(&b, s->w, 2);
    mb_puts(&b, ",\"h\":");
    mb_put_fixed(&b, s->h, 2);
    mb_puts(&b, ",\"radius\":");
    mb_put_fixed(&b, clamp_d(s->radius, 0.0, 4096.0), 2);
    mb_put_shape_style(&b, s);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_shape_ellipse(const SpShapeSpec *s, char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    if (!s || !coord_valid(s->x) || !coord_valid(s->y) ||
        !coord_valid(s->w) || !coord_valid(s->h)) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"shape.addEllipse\",\"params\":{\"x\":");
    mb_put_fixed(&b, s->x, 2);
    mb_puts(&b, ",\"y\":");
    mb_put_fixed(&b, s->y, 2);
    mb_puts(&b, ",\"w\":");
    mb_put_fixed(&b, s->w, 2);
    mb_puts(&b, ",\"h\":");
    mb_put_fixed(&b, s->h, 2);
    mb_put_shape_style(&b, s);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_shape_polygon(const SpShapeSpec *s, char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    if (!s || !coord_valid(s->x) || !coord_valid(s->y) ||
        !coord_valid(s->w) || !coord_valid(s->h) ||
        !finite_nonneg_max(s->corner_radius, SP_M10_MAX_COORD)) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"shape.addPolygon\",\"params\":{\"x\":");
    mb_put_fixed(&b, s->x, 2);
    mb_puts(&b, ",\"y\":");
    mb_put_fixed(&b, s->y, 2);
    mb_puts(&b, ",\"w\":");
    mb_put_fixed(&b, s->w, 2);
    mb_puts(&b, ",\"h\":");
    mb_put_fixed(&b, s->h, 2);
    mb_puts(&b, ",\"sides\":");
    mb_put_i32(&b, (int32_t)clamp_i(s->sides, 3, 100));
    mb_puts(&b, ",\"star_ratio\":");
    mb_put_fixed(&b, (double)clamp_i(s->star_ratio_pct, 5, 100) / 100.0, 2);
    mb_puts(&b, ",\"corner_radius\":");
    mb_put_fixed(&b, clamp_d(s->corner_radius, 0.0, 4096.0), 2);
    mb_put_shape_style(&b, s);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_shape_line(const SpShapeSpec *s, char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    if (!s || !coord_valid(s->x1) || !coord_valid(s->y1) ||
        !coord_valid(s->x2) || !coord_valid(s->y2) ||
        !finite_nonneg_max(s->weight, SP_M10_MAX_COORD)) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"shape.addLine\",\"params\":{\"x1\":");
    mb_put_fixed(&b, s->x1, 2);
    mb_puts(&b, ",\"y1\":");
    mb_put_fixed(&b, s->y1, 2);
    mb_puts(&b, ",\"x2\":");
    mb_put_fixed(&b, s->x2, 2);
    mb_puts(&b, ",\"y2\":");
    mb_put_fixed(&b, s->y2, 2);
    mb_puts(&b, ",\"weight\":");
    mb_put_fixed(&b, clamp_d(s->weight, 0.1, 500.0), 2);
    mb_put_shape_style(&b, s);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

/* ======================================================================
 * 2. Adjustment Layer Models & Wire Encoders
 * ====================================================================== */

static const char *const kAdjKeys[SP_ADJ_COUNT] = {
    "levels",
    "curves",
    "hueSaturation",
    "colorBalance",
    "brightnessContrast",
    "invert",
    "posterize",
    "threshold",
    "exposure",
    "vibrance",
    "blackWhite",
    "photoFilter",
    "channelMixer",
    "gradientMap",
    "selectiveColor"
};

static const char *const kAdjLabels[SP_ADJ_COUNT] = {
    "Levels",
    "Curves",
    "Hue/Saturation",
    "Color Balance",
    "Brightness/Contrast",
    "Invert",
    "Posterize",
    "Threshold",
    "Exposure",
    "Vibrance",
    "Black & White",
    "Photo Filter",
    "Channel Mixer",
    "Gradient Map",
    "Selective Color"
};

static const char *const kAdjDefaults[SP_ADJ_COUNT] = {
    "{\"inBlack\":0,\"inWhite\":255,\"gamma\":1.00,\"outBlack\":0,\"outWhite\":255}",
    "{\"points\":[[0,0],[255,255]]}",
    "{\"hue\":0,\"saturation\":0,\"lightness\":0,\"colorize\":false}",
    "{\"shadows\":[0,0,0],\"midtones\":[0,0,0],\"highlights\":[0,0,0],\"preserveLuminosity\":true}",
    "{\"brightness\":0,\"contrast\":0,\"legacy\":false}",
    "{}",
    "{\"levels\":4}",
    "{\"level\":128}",
    "{\"exposure\":0.00,\"offset\":0.00,\"gamma\":1.00}",
    "{\"vibrance\":0,\"saturation\":0}",
    "{\"reds\":40,\"yellows\":60,\"greens\":40,\"cyans\":60,\"blues\":20,\"magentas\":80,\"tint\":false}",
    "{\"preset\":\"warming85\",\"density\":25,\"preserveLuminosity\":true}",
    "{\"red\":[1.00,0.00,0.00,0.00],\"green\":[0.00,1.00,0.00,0.00],\"blue\":[0.00,0.00,1.00,0.00],\"monochrome\":false}",
    "{\"stops\":[{\"pos\":0.00,\"color\":[0.00,0.00,0.00]},{\"pos\":1.00,\"color\":[1.00,1.00,1.00]}],\"reverse\":false,\"dither\":false}",
    "{\"relative\":true}"
};

const char *sp_m10_adj_kind_key(SpAdjLayerKind kind)
{
    if (kind < 0 || kind >= SP_ADJ_COUNT) return "";
    return kAdjKeys[kind];
}

const char *sp_m10_adj_kind_label(SpAdjLayerKind kind)
{
    if (kind < 0 || kind >= SP_ADJ_COUNT) return "";
    return kAdjLabels[kind];
}

const char *sp_m10_adj_default_params(SpAdjLayerKind kind)
{
    if (kind < 0 || kind >= SP_ADJ_COUNT) return "{}";
    return kAdjDefaults[kind];
}

int sp_m10_fmt_add_adjustment(SpAdjLayerKind kind, const char *params_json,
                              char *out, size_t cap)
{
    M10Buf b;
    const char *pj;
    size_t plen;
    mb_init(&b, out, cap);
    if (kind < 0 || kind >= SP_ADJ_COUNT) return -1;
    pj = (params_json && params_json[0]) ? params_json : kAdjDefaults[kind];
    plen = strlen(pj);
    if (!jvalidate_value(pj, plen, 1)) return -1;
    mb_puts(&b, "{\"cmd\":\"layer.addAdjustment\",\"params\":{\"kind\":");
    mb_put_jstr(&b, kAdjKeys[kind]);
    mb_puts(&b, ",\"params\":");
    mb_putn(&b, pj, plen);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_edit_adjustment(uint64_t layer_id, SpAdjLayerKind kind,
                               const char *params_json, char *out, size_t cap)
{
    M10Buf b;
    const char *pj;
    size_t plen;
    mb_init(&b, out, cap);
    if (kind < 0 || kind >= SP_ADJ_COUNT) return -1;
    pj = (params_json && params_json[0]) ? params_json : kAdjDefaults[kind];
    plen = strlen(pj);
    if (!jvalidate_value(pj, plen, 1)) return -1;
    mb_puts(&b, "{\"cmd\":\"layer.editAdjustment\",\"params\":{");
    if (layer_id != 0u) {
        mb_puts(&b, "\"layer_id\":");
        mb_put_u64(&b, layer_id);
        mb_putc(&b, ',');
    }
    mb_puts(&b, "\"kind\":");
    mb_put_jstr(&b, kAdjKeys[kind]);
    mb_puts(&b, ",\"params\":");
    mb_putn(&b, pj, plen);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

/* ======================================================================
 * 3. Actions Macro Model, Parser & Wire Encoders
 * ====================================================================== */

void sp_m10_actions_init(SpActionsModel *m)
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->selected = -1;
}

static int action_cmd_forbidden(const char *cmd)
{
    if (!cmd || cmd[0] == '\0') return 1;
    if (strncmp(cmd, "action.", 7u) == 0) return 1;
    if (strcmp(cmd, "document.new") == 0) return 1;
    return 0;
}

static void format_action_label(const char *cmd, char *out, size_t cap)
{
    const char *dot;
    if (!out || cap == 0u) return;
    if (!cmd || cmd[0] == '\0') {
        out[0] = '\0';
        return;
    }
    dot = strrchr(cmd, '.');
    if (dot && dot[1] != '\0') {
        copy_str_capped(out, cap, dot + 1);
    } else {
        copy_str_capped(out, cap, cmd);
    }
}

static int parse_action_step(JCur *c, SpActionStep *st, int *io_trunc)
{
    char key[32];
    int first = 1;
    int got_cmd = 0;
    int got_params = 0;
    memset(st, 0, sizeof(*st));
    if (!jexpect(c, '{')) return 0;
    jskip_ws(c);
    if (c->pos < c->len && c->s[c->pos] == '}') {
        return 0; /* missing required cmd */
    }
    for (;;) {
        if (!first && !jexpect(c, ',')) return 0;
        first = 0;
        if (!jparse_string(c, key, sizeof(key), NULL)) return 0;
        if (!jexpect(c, ':')) return 0;
        if (strcmp(key, "cmd") == 0) {
            int trunc = 0;
            if (!jparse_string(c, st->cmd, sizeof(st->cmd), &trunc)) return 0;
            if (trunc || st->cmd[0] == '\0') return 0;
            got_cmd = 1;
        } else if (strcmp(key, "params") == 0) {
            size_t pstart, pend, plen;
            jskip_ws(c);
            pstart = c->pos;
            if (!jskip_value(c, 0)) return 0;
            pend = c->pos;
            plen = pend - pstart;
            if (plen == 4u && memcmp(c->s + pstart, "null", 4u) == 0) {
                copy_str_capped(st->params_json, sizeof(st->params_json), "{}");
            } else if (plen < sizeof(st->params_json)) {
                memcpy(st->params_json, c->s + pstart, plen);
                st->params_json[plen] = '\0';
            } else {
                copy_str_capped(st->params_json, sizeof(st->params_json), "{}");
                if (io_trunc) *io_trunc = 1;
            }
            got_params = 1;
        } else {
            if (!jskip_value(c, 0)) return 0;
        }
        jskip_ws(c);
        if (c->pos < c->len && c->s[c->pos] == '}') {
            c->pos++;
            break;
        }
    }
    if (!got_cmd) return 0;
    if (!got_params) {
        copy_str_capped(st->params_json, sizeof(st->params_json), "{}");
    }
    format_action_label(st->cmd, st->label, sizeof(st->label));
    return 1;
}

static SpActionsModel g_m10_parse_tmp;

int sp_m10_actions_parse_reply(SpActionsModel *m, const char *json, size_t len)
{
    JCur c;
    char key[32];
    int first = 1;
    int new_rec;
    int new_count;
    int new_trunc;
    int saw_count = 0;
    int saw_steps_array = 0;
    int arr_total = 0;

    if (!m || !json || len == 0u) return -1;
    /* Validate the full payload before parsing into the static staging buffer. */
    if (!jvalidate_value(json, len, 1)) return -1;

    g_m10_parse_tmp = *m;
    new_rec = g_m10_parse_tmp.recording;
    new_count = g_m10_parse_tmp.reported_count;
    new_trunc = 0;

    c.s = json;
    c.len = len;
    c.pos = 0u;
    if (!jexpect(&c, '{')) return -1;
    jskip_ws(&c);
    if (c.pos < c.len && c.s[c.pos] == '}') {
        return 0;
    }
    for (;;) {
        if (!first && !jexpect(&c, ',')) return -1;
        first = 0;
        if (!jparse_string(&c, key, sizeof(key), NULL)) return -1;
        if (!jexpect(&c, ':')) return -1;
        if (strcmp(key, "recording") == 0) {
            if (!jparse_bool(&c, &new_rec)) return -1;
        } else if (strcmp(key, "count") == 0) {
            if (!jparse_nonneg_int(&c, &new_count)) return -1;
            saw_count = 1;
        } else if (strcmp(key, "truncated") == 0) {
            int tr = 0;
            if (!jparse_bool(&c, &tr)) return -1;
            if (tr) new_trunc = 1;
        } else if (strcmp(key, "steps") == 0) {
            jskip_ws(&c);
            if (c.pos < c.len && c.s[c.pos] == '[') {
                int arr_first = 1;
                int parsed = 0;
                saw_steps_array = 1;
                arr_total = 0;
                c.pos++;
                jskip_ws(&c);
                g_m10_parse_tmp.step_count = 0;
                memset(g_m10_parse_tmp.steps, 0, sizeof(g_m10_parse_tmp.steps));
                if (!(c.pos < c.len && c.s[c.pos] == ']')) {
                    for (;;) {
                        if (!arr_first && !jexpect(&c, ',')) return -1;
                        arr_first = 0;
                        if (parsed < SP_M10_MAX_ACTION_STEPS) {
                            if (!parse_action_step(&c, &g_m10_parse_tmp.steps[parsed], &new_trunc)) {
                                return -1;
                            }
                            parsed++;
                        } else {
                            if (!jskip_value(&c, 0)) return -1;
                            new_trunc = 1;
                        }
                        if (arr_total < INT_MAX) arr_total++;
                        jskip_ws(&c);
                        if (c.pos < c.len && c.s[c.pos] == ']') {
                            c.pos++;
                            break;
                        }
                    }
                } else {
                    c.pos++;
                }
                g_m10_parse_tmp.step_count = parsed;
            } else {
                /* action.recordStart / action.recordStop return integer "steps": N */
                int n = 0;
                if (!jparse_nonneg_int(&c, &n)) return -1;
                new_count = n;
                saw_count = 1;
            }
        } else {
            if (!jskip_value(&c, 0)) return -1;
        }
        jskip_ws(&c);
        if (c.pos < c.len && c.s[c.pos] == '}') {
            c.pos++;
            break;
        }
    }

    g_m10_parse_tmp.recording = new_rec ? 1 : 0;
    if (saw_steps_array) {
        if (!saw_count || new_count < arr_total) {
            new_count = arr_total;
        }
        g_m10_parse_tmp.reported_count = new_count;
        g_m10_parse_tmp.truncated = new_trunc;
    } else {
        g_m10_parse_tmp.reported_count = new_count;
        if (new_trunc) g_m10_parse_tmp.truncated = 1;
    }
    if (g_m10_parse_tmp.step_count <= 0) {
        g_m10_parse_tmp.selected = -1;
    } else if (g_m10_parse_tmp.selected >= g_m10_parse_tmp.step_count) {
        g_m10_parse_tmp.selected = g_m10_parse_tmp.step_count - 1;
    }
    *m = g_m10_parse_tmp;
    return 0;
}

int sp_m10_actions_delete_step(SpActionsModel *m, int idx)
{
    int i;
    if (!m || idx < 0 || idx >= m->step_count || m->step_count > SP_M10_MAX_ACTION_STEPS) {
        return -1;
    }
    for (i = idx; i + 1 < m->step_count; ++i) {
        m->steps[i] = m->steps[i + 1];
    }
    m->step_count--;
    memset(&m->steps[m->step_count], 0, sizeof(m->steps[0]));
    if (m->reported_count > 0) m->reported_count--;
    if (m->step_count == 0) {
        m->selected = -1;
    } else if (m->selected >= m->step_count) {
        m->selected = m->step_count - 1;
    }
    return 0;
}

void sp_m10_actions_clear(SpActionsModel *m)
{
    if (!m) return;
    m->step_count = 0;
    m->reported_count = 0;
    m->truncated = 0;
    m->selected = -1;
    memset(m->steps, 0, sizeof(m->steps));
}

int sp_m10_fmt_action_record_start(int append, char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    mb_puts(&b, "{\"cmd\":\"action.recordStart\",\"params\":{\"append\":");
    mb_put_bool(&b, append);
    mb_puts(&b, "}}");
    return mb_finish(&b);
}

int sp_m10_fmt_action_record_stop(char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    mb_puts(&b, "{\"cmd\":\"action.recordStop\",\"params\":{}}");
    return mb_finish(&b);
}

int sp_m10_fmt_action_list(char *out, size_t cap)
{
    M10Buf b;
    mb_init(&b, out, cap);
    mb_puts(&b, "{\"cmd\":\"action.list\",\"params\":{}}");
    return mb_finish(&b);
}

int sp_m10_fmt_action_play(const SpActionsModel *m, char *out, size_t cap)
{
    M10Buf b;
    int i;
    mb_init(&b, out, cap);
    if (!m || m->step_count < 0 || m->step_count > SP_M10_MAX_ACTION_STEPS) {
        return -1;
    }
    mb_puts(&b, "{\"cmd\":\"action.play\",\"params\":{\"steps\":[");
    for (i = 0; i < m->step_count && !b.err; ++i) {
        const SpActionStep *st = &m->steps[i];
        const char *pj = st->params_json[0] ? st->params_json : "{}";
        size_t plen;
        if (strcmp(pj, "null") == 0) {
            pj = "{}";
        }
        plen = strlen(pj);
        if (action_cmd_forbidden(st->cmd) || !jvalidate_value(pj, plen, 1)) {
            if (out && cap > 0u) out[0] = '\0';
            return -1;
        }
        if (i > 0) mb_putc(&b, ',');
        mb_puts(&b, "{\"cmd\":");
        mb_put_jstr(&b, st->cmd);
        mb_puts(&b, ",\"params\":");
        mb_putn(&b, pj, plen);
        mb_putc(&b, '}');
    }
    mb_puts(&b, "]}}");
    return mb_finish(&b);
}
