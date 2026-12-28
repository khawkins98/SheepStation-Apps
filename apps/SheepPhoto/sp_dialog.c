#include "sp_dialog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(SP_HOST_TEST)
#include <Multiverse.h>
#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"

/* Explicit Multiversal prototypes & constants for AppearanceLib / ControlsLib / ColorPickerLib. */
extern pascal LONGINT CreateNewWindow(UInt32 windowClass, UInt32 attributes,
                                      const Rect *contentBounds, WindowPtr *outWindow);
extern pascal LONGINT SetThemeWindowBackground(WindowPtr inWindow, short inBrush,
                                               Boolean inUpdate);
extern pascal LONGINT SetThemeBackground(short inBrush, short inDepth,
                                         Boolean inColorDev);
extern pascal LONGINT GetThemeBrushAsColor(short inBrush, short inDepth,
                                           Boolean inColorDev, RGBColor *outColor);
extern pascal OSErr   SetControlData(ControlHandle inControl, short inPart,
                                     ResType inTagName, LONGINT inSize, const void *inData);
extern pascal MenuHandle GetControlPopupMenuHandle(ControlHandle inControl);
extern pascal void    DrawThemeFocusRect(const Rect *inRect, Boolean inHasFocus);
extern pascal LONGINT GetThemeTextColor(short inColor, short inDepth,
                                        Boolean inColorDev, RGBColor *outColor);

static void theme_bg_apply(void)
{
    RGBColor tc;
    ForeColor(blackColor);
    if (SetThemeBackground(1 /* kThemeBrushDialogBackgroundActive */, 32, true) != 0) {
        if (GetThemeBrushAsColor(1, 32, true, &tc) == 0) {
            RGBBackColor(&tc);
        } else {
            tc.red = tc.green = tc.blue = 0xDDDDu;
            RGBBackColor(&tc);
        }
    }
}

static void theme_bg_push(RGBColor *saved_bg)
{
    GetBackColor(saved_bg);
    theme_bg_apply();
}

static void theme_bg_pop(RGBColor *saved_bg)
{
    RGBBackColor(saved_bg);
    ForeColor(blackColor);
}

enum {
    kMovableModalClass = 4u, /* kMovableModalWindowClass */
    kNoWindowAttrs     = 0u,
    kPopupMenuTag      = 'mhan',
    kDefaultButtonTag  = 'dflt',
    kSliderMaxRes      = 1000
};
#endif

/* --- Pure-C11 JSON scanner (bounded, zero heap) --- */

typedef struct {
    const char *p;
    const char *end;
} DlgJson;

static void djson_ws(DlgJson *c)
{
    while (c->p < c->end) {
        char ch = *c->p;
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') c->p++;
        else break;
    }
}

static int djson_expect(DlgJson *c, char ch)
{
    djson_ws(c);
    if (c->p >= c->end || *c->p != ch) return 0;
    c->p++;
    return 1;
}

static int djson_str(DlgJson *c, char *out, size_t cap)
{
    size_t n = 0;
    djson_ws(c);
    if (c->p >= c->end || *c->p != '"') return 0;
    c->p++;
    while (c->p < c->end) {
        char ch = *c->p++;
        if (ch == '"') {
            if (out && cap > 0) out[(n < cap - 1u) ? n : (cap - 1u)] = '\0';
            return 1;
        }
        if (ch == '\\') {
            if (c->p >= c->end) return 0;
            ch = *c->p++;
            if (ch == 'u') {
                int i;
                for (i = 0; i < 4 && c->p < c->end; ++i) c->p++;
                ch = '?';
            } else if (ch == 'n') ch = '\n';
            else if (ch == 't') ch = '\t';
            else if (ch == 'r') ch = '\r';
        }
        if (out && cap > 1u && n < cap - 1u) out[n] = ch;
        n++;
    }
    return 0;
}

static int djson_bool(DlgJson *c, int *out)
{
    djson_ws(c);
    if ((size_t)(c->end - c->p) >= 4u && memcmp(c->p, "true", 4) == 0) {
        c->p += 4;
        if (out) *out = 1;
        return 1;
    }
    if ((size_t)(c->end - c->p) >= 5u && memcmp(c->p, "false", 5) == 0) {
        c->p += 5;
        if (out) *out = 0;
        return 1;
    }
    return 0;
}

static int djson_null(DlgJson *c)
{
    djson_ws(c);
    if ((size_t)(c->end - c->p) >= 4u && memcmp(c->p, "null", 4) == 0) {
        c->p += 4;
        return 1;
    }
    return 0;
}

static int djson_double(DlgJson *c, double *out)
{
    char buf[48];
    size_t n = 0;
    const char *start;
    char *ep = NULL;
    double val;
    djson_ws(c);
    start = c->p;
    if (c->p < c->end && *c->p == '-') c->p++;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
    if (c->p < c->end && *c->p == '.') {
        c->p++;
        while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
    }
    if (c->p < c->end && (*c->p == 'e' || *c->p == 'E')) {
        c->p++;
        if (c->p < c->end && (*c->p == '+' || *c->p == '-')) c->p++;
        while (c->p < c->end && *c->p >= '0' && *c->p <= '9') c->p++;
    }
    n = (size_t)(c->p - start);
    if (n == 0 || n >= sizeof(buf)) return 0;
    memcpy(buf, start, n);
    buf[n] = '\0';
    val = strtod(buf, &ep);
    if (ep != buf + n) return 0;
    if (out) *out = val;
    return 1;
}

static int djson_u32(DlgJson *c, uint32_t *out)
{
    double v = 0.0;
    if (!djson_double(c, &v) || v < 0.0 || v > 4294967295.0) return 0;
    if (out) *out = (uint32_t)(v + 0.5);
    return 1;
}

static int djson_skip(DlgJson *c, int depth)
{
    char ch;
    if (depth > 16) return 0;
    djson_ws(c);
    if (c->p >= c->end) return 0;
    ch = *c->p;
    if (ch == '"') return djson_str(c, NULL, 0);
    if (ch == '{') {
        c->p++;
        djson_ws(c);
        if (c->p < c->end && *c->p == '}') { c->p++; return 1; }
        for (;;) {
            if (!djson_str(c, NULL, 0) || !djson_expect(c, ':') || !djson_skip(c, depth + 1)) return 0;
            djson_ws(c);
            if (c->p < c->end && *c->p == ',') { c->p++; continue; }
            return djson_expect(c, '}');
        }
    }
    if (ch == '[') {
        c->p++;
        djson_ws(c);
        if (c->p < c->end && *c->p == ']') { c->p++; return 1; }
        for (;;) {
            if (!djson_skip(c, depth + 1)) return 0;
            djson_ws(c);
            if (c->p < c->end && *c->p == ',') { c->p++; continue; }
            return djson_expect(c, ']');
        }
    }
    if (djson_bool(c, NULL) || djson_null(c)) return 1;
    return djson_double(c, NULL);
}

static void json_escape_str(const char *s, char *out, size_t cap, size_t *pos)
{
    if (!s || !out || *pos >= cap) return;
    if (*pos + 1u < cap) out[(*pos)++] = '"';
    while (*s && *pos + 2u < cap) {
        char ch = *s++;
        if (ch == '"' || ch == '\\') {
            out[(*pos)++] = '\\';
            out[(*pos)++] = ch;
        } else if ((unsigned char)ch >= 0x20u && (unsigned char)ch <= 0x7Eu) {
            out[(*pos)++] = ch;
        }
    }
    if (*pos + 1u < cap) out[(*pos)++] = '"';
    out[*pos] = '\0';
}

/* --- Schema catalog --- */

void sp_schema_init(SpSchemaCatalog *cat)
{
    if (!cat) return;
    memset(cat, 0, sizeof(*cat));
}

int sp_schema_fmt_page_req(char *out, size_t cap, uint32_t offset, uint32_t limit)
{
    char obuf[24], lbuf[24];
    int n;
    if (!out || cap == 0) return -1;
    if (limit == 0 || limit > 64u) limit = SP_SCHEMA_PAGE_LIMIT;
    sp_fmt_u64(obuf, (uint64_t)offset);
    sp_fmt_u64(lbuf, (uint64_t)limit);
    n = snprintf(out, cap, "{\"section\":\"commands\",\"offset\":%s,\"limit\":%s}",
                 obuf, lbuf);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

SpSchemaCategory sp_schema_parse_category(const char *s)
{
    if (!s) return SP_CAT_UNKNOWN;
    if (strcmp(s, "document") == 0)   return SP_CAT_DOCUMENT;
    if (strcmp(s, "layer") == 0)      return SP_CAT_LAYER;
    if (strcmp(s, "select") == 0)     return SP_CAT_SELECT;
    if (strcmp(s, "tool") == 0)       return SP_CAT_TOOL;
    if (strcmp(s, "adjustment") == 0) return SP_CAT_ADJUSTMENT;
    if (strcmp(s, "filter") == 0)     return SP_CAT_FILTER;
    if (strcmp(s, "gallery") == 0)    return SP_CAT_GALLERY;
    if (strcmp(s, "view") == 0)       return SP_CAT_VIEW;
    if (strcmp(s, "history") == 0)    return SP_CAT_HISTORY;
    if (strcmp(s, "edit") == 0)       return SP_CAT_EDIT;
    if (strcmp(s, "transform") == 0)  return SP_CAT_TRANSFORM;
    if (strcmp(s, "vector") == 0)     return SP_CAT_VECTOR;
    if (strcmp(s, "liquify") == 0)    return SP_CAT_LIQUIFY;
    if (strcmp(s, "action") == 0)     return SP_CAT_ACTION;
    return SP_CAT_UNKNOWN;
}

static SpParamType parse_param_type(const char *s)
{
    if (!s) return SP_PT_JSON;
    if (strcmp(s, "range") == 0)  return SP_PT_RANGE;
    if (strcmp(s, "int") == 0)    return SP_PT_INT;
    if (strcmp(s, "number") == 0) return SP_PT_NUMBER;
    if (strcmp(s, "bool") == 0)   return SP_PT_BOOL;
    if (strcmp(s, "choice") == 0) return SP_PT_CHOICE;
    if (strcmp(s, "color") == 0)  return SP_PT_COLOR;
    if (strcmp(s, "text") == 0)   return SP_PT_TEXT;
    return SP_PT_JSON;
}

static int schema_add_choice(SpSchemaCatalog *cat, const char *str)
{
    size_t len = strlen(str);
    if (cat->choice_count >= SP_SCHEMA_MAX_CHOICES) return -1;
    if ((size_t)cat->choice_pool_used + len + 1u > SP_SCHEMA_CHOICE_POOL) return -1;
    cat->choice_offsets[cat->choice_count] = cat->choice_pool_used;
    memcpy(cat->choice_pool + cat->choice_pool_used, str, len + 1u);
    cat->choice_pool_used = (uint16_t)(cat->choice_pool_used + len + 1u);
    return (int)cat->choice_count++;
}

static int schema_parse_param(SpSchemaCatalog *cat, DlgJson *c, SpSchemaParam *out)
{
    char key[24];
    char strbuf[48];
    char def_choice[48];
    int has_def_choice = 0;
    double dv = 0.0;
    int has_def_num = 0;

    memset(out, 0, sizeof(*out));
    out->choice_start = cat->choice_count;
    def_choice[0] = '\0';

    if (!djson_expect(c, '{')) return 0;
    djson_ws(c);
    if (c->p < c->end && *c->p == '}') { c->p++; return 1; }

    for (;;) {
        if (!djson_str(c, key, sizeof(key)) || !djson_expect(c, ':')) return 0;
        if (strcmp(key, "key") == 0) {
            if (!djson_str(c, out->key, sizeof(out->key))) return 0;
        } else if (strcmp(key, "unit") == 0) {
            if (!djson_str(c, out->unit, sizeof(out->unit))) return 0;
        } else if (strcmp(key, "type") == 0) {
            if (!djson_str(c, strbuf, sizeof(strbuf))) return 0;
            out->type = (uint8_t)parse_param_type(strbuf);
        } else if (strcmp(key, "optional") == 0) {
            int b = 0;
            if (!djson_bool(c, &b)) return 0;
            out->optional = (uint8_t)(b ? 1 : 0);
        } else if (strcmp(key, "min") == 0) {
            double v = 0.0;
            if (!djson_double(c, &v)) return 0;
            out->min_val = (float)v;
        } else if (strcmp(key, "max") == 0) {
            double v = 0.0;
            if (!djson_double(c, &v)) return 0;
            out->max_val = (float)v;
        } else if (strcmp(key, "default") == 0) {
            djson_ws(c);
            if (c->p < c->end && *c->p == '"') {
                if (!djson_str(c, def_choice, sizeof(def_choice))) return 0;
                has_def_choice = 1;
            } else if (djson_bool(c, &has_def_num)) {
                out->def_bool = (uint8_t)(has_def_num ? 1 : 0);
                has_def_num = 0;
            } else if (djson_null(c)) {
                /* keep zero */
            } else if (djson_double(c, &dv)) {
                out->def_val = (float)dv;
                has_def_num = 1;
            } else {
                if (!djson_skip(c, 3)) return 0;
            }
        } else if (strcmp(key, "choices") == 0) {
            if (!djson_expect(c, '[')) return 0;
            djson_ws(c);
            if (c->p < c->end && *c->p == ']') {
                c->p++;
            } else {
                for (;;) {
                    if (!djson_str(c, strbuf, sizeof(strbuf))) return 0;
                    if (out->choice_count < 255u && schema_add_choice(cat, strbuf) >= 0) {
                        out->choice_count++;
                    }
                    djson_ws(c);
                    if (c->p < c->end && *c->p == ',') { c->p++; continue; }
                    if (!djson_expect(c, ']')) return 0;
                    break;
                }
            }
        } else {
            if (!djson_skip(c, 3)) return 0;
        }
        djson_ws(c);
        if (c->p < c->end && *c->p == ',') { c->p++; continue; }
        if (!djson_expect(c, '}')) return 0;
        break;
    }

    if (out->type == SP_PT_RANGE || out->type == SP_PT_INT || out->type == SP_PT_NUMBER) {
        if (out->max_val <= out->min_val) {
            if (out->type == SP_PT_INT) {
                out->min_val = 0.0f;
                out->max_val = 100.0f;
            } else {
                out->min_val = 0.0f;
                out->max_val = 1.0f;
            }
        }
        if (!has_def_num) {
            out->def_val = out->min_val;
        } else if (out->def_val < out->min_val) {
            out->def_val = out->min_val;
        } else if (out->def_val > out->max_val) {
            out->def_val = out->max_val;
        }
    }
    if (out->type == SP_PT_CHOICE && out->choice_count == 1u) {
        const char *ch = sp_schema_choice_str(cat, out, 0u);
        if (ch && strcmp(ch, "#rrggbb") == 0) {
            /* Engine rgb_arg() rejects literal "#rrggbb"; upgrade to real color swatch. */
            out->type = SP_PT_COLOR;
            out->choice_count = 0u;
        }
    }
    if (out->type == SP_PT_CHOICE && has_def_choice) {
        uint32_t i;
        for (i = 0; i < out->choice_count; ++i) {
            const char *ch = sp_schema_choice_str(cat, out, i);
            if (ch && strcmp(ch, def_choice) == 0) {
                out->def_choice_idx = (uint8_t)i;
                break;
            }
        }
    }
    return 1;
}

static int schema_parse_cmd(SpSchemaCatalog *cat, DlgJson *c)
{
    SpSchemaCmd cmd;
    char key[24];
    char strbuf[48];
    int menu_idx = 0;

    memset(&cmd, 0, sizeof(cmd));
    cmd.param_start = cat->param_count;

    if (!djson_expect(c, '{')) return 0;
    djson_ws(c);
    if (c->p < c->end && *c->p == '}') { c->p++; return 1; }

    for (;;) {
        if (!djson_str(c, key, sizeof(key)) || !djson_expect(c, ':')) return 0;
        if (strcmp(key, "id") == 0) {
            if (!djson_str(c, cmd.id, sizeof(cmd.id))) return 0;
        } else if (strcmp(key, "label") == 0) {
            if (!djson_str(c, cmd.label, sizeof(cmd.label))) return 0;
        } else if (strcmp(key, "category") == 0) {
            if (!djson_str(c, strbuf, sizeof(strbuf))) return 0;
            cmd.category = (uint8_t)sp_schema_parse_category(strbuf);
        } else if (strcmp(key, "menu") == 0) {
            if (!djson_expect(c, '[')) return 0;
            djson_ws(c);
            menu_idx = 0;
            if (c->p < c->end && *c->p == ']') {
                c->p++;
            } else {
                for (;;) {
                    if (!djson_str(c, strbuf, sizeof(strbuf))) return 0;
                    /* Use the deepest specific submenu segment (e.g. "Blur" or "Artistic"). */
                    if (menu_idx >= 1) {
                        size_t gl = strlen(strbuf);
                        if (gl >= sizeof(cmd.menu_group)) gl = sizeof(cmd.menu_group) - 1u;
                        memcpy(cmd.menu_group, strbuf, gl);
                        cmd.menu_group[gl] = '\0';
                    }
                    menu_idx++;
                    djson_ws(c);
                    if (c->p < c->end && *c->p == ',') { c->p++; continue; }
                    if (!djson_expect(c, ']')) return 0;
                    break;
                }
            }
        } else if (strcmp(key, "params") == 0) {
            if (!djson_expect(c, '[')) return 0;
            djson_ws(c);
            if (c->p < c->end && *c->p == ']') {
                c->p++;
            } else {
                for (;;) {
                    SpSchemaParam p;
                    if (!schema_parse_param(cat, c, &p)) return 0;
                    if (cat->param_count < SP_SCHEMA_MAX_PARAMS && cmd.param_count < 255u) {
                        cat->params[cat->param_count++] = p;
                        cmd.param_count++;
                    }
                    djson_ws(c);
                    if (c->p < c->end && *c->p == ',') { c->p++; continue; }
                    if (!djson_expect(c, ']')) return 0;
                    break;
                }
            }
        } else {
            if (!djson_skip(c, 2)) return 0;
        }
        djson_ws(c);
        if (c->p < c->end && *c->p == ',') { c->p++; continue; }
        if (!djson_expect(c, '}')) return 0;
        break;
    }

    if (cmd.id[0] != '\0' && cat->cmd_count < SP_SCHEMA_MAX_CMDS) {
        cat->cmds[cat->cmd_count++] = cmd;
    }
    return 1;
}

int sp_schema_parse_page(SpSchemaCatalog *cat, const char *json, size_t len,
                         uint32_t *out_next_offset, int *out_has_more)
{
    DlgJson c;
    char key[24];
    uint32_t total = 0, next_off = 0;
    int has_more = 0;

    if (!cat || !json || len == 0 || len > SP_SCHEMA_MAX_REPLY_BYTES) return 0;
    c.p = json;
    c.end = json + len;
    if (!djson_expect(&c, '{')) return 0;
    djson_ws(&c);
    if (c.p < c.end && *c.p == '}') return 0;

    for (;;) {
        if (!djson_str(&c, key, sizeof(key)) || !djson_expect(&c, ':')) return 0;
        if (strcmp(key, "total") == 0) {
            if (!djson_u32(&c, &total)) return 0;
            cat->expected_total = total;
        } else if (strcmp(key, "next_offset") == 0) {
            djson_ws(&c);
            if (djson_null(&c)) {
                has_more = 0;
                next_off = 0;
            } else {
                if (!djson_u32(&c, &next_off)) return 0;
                has_more = 1;
            }
        } else if (strcmp(key, "commands") == 0) {
            if (!djson_expect(&c, '[')) return 0;
            djson_ws(&c);
            if (c.p < c.end && *c.p == ']') {
                c.p++;
            } else {
                for (;;) {
                    if (!schema_parse_cmd(cat, &c)) return 0;
                    djson_ws(&c);
                    if (c.p < c.end && *c.p == ',') { c.p++; continue; }
                    if (!djson_expect(&c, ']')) return 0;
                    break;
                }
            }
        } else {
            if (!djson_skip(&c, 1)) return 0;
        }
        djson_ws(&c);
        if (c.p < c.end && *c.p == ',') { c.p++; continue; }
        if (!djson_expect(&c, '}')) return 0;
        break;
    }

    cat->next_offset = next_off;
    cat->complete = has_more ? 0 : 1;
    if (out_next_offset) *out_next_offset = next_off;
    if (out_has_more) *out_has_more = has_more;
    return 1;
}

int sp_schema_find_cmd(const SpSchemaCatalog *cat, const char *id)
{
    uint32_t i;
    if (!cat || !id) return -1;
    for (i = 0; i < cat->cmd_count; ++i) {
        if (strcmp(cat->cmds[i].id, id) == 0) return (int)i;
    }
    return -1;
}

const char *sp_schema_choice_str(const SpSchemaCatalog *cat,
                                 const SpSchemaParam *p, uint32_t idx)
{
    uint32_t abs_idx;
    if (!cat || !p || idx >= p->choice_count) return NULL;
    abs_idx = (uint32_t)p->choice_start + idx;
    if (abs_idx >= cat->choice_count) return NULL;
    return cat->choice_pool + cat->choice_offsets[abs_idx];
}

/* --- Dialog model & layout (clamped <= 380 px for 640x480) --- */

static void set_rect(SpDialogRect *r, int x, int y, int w, int h)
{
    r->x = x; r->y = y; r->w = w; r->h = h;
}

static void init_default_value(const SpSchemaParam *p, SpDialogValue *v)
{
    memset(v, 0, sizeof(*v));
    v->num_val = p->def_val;
    v->bool_val = p->def_bool ? 1 : 0;
    v->choice_idx = (int)p->def_choice_idx;
    v->rgba[0] = 24; v->rgba[1] = 88; v->rgba[2] = 180; v->rgba[3] = 255;
    if (p->type == SP_PT_TEXT) {
        snprintf(v->text_val, sizeof(v->text_val), "Untitled");
    }
}

void sp_dialog_model_reset_defaults(SpDialogModel *m)
{
    uint32_t i;
    if (!m || !m->catalog || !m->cmd) return;
    for (i = 0; i < m->param_count; ++i) {
        uint32_t abs_idx = (uint32_t)m->cmd->param_start + m->param_indices[i];
        init_default_value(&m->catalog->params[abs_idx], &m->values[i]);
    }
}

static void dialog_compute_rects(SpDialogModel *m)
{
    int body_y = SP_DIALOG_HEADER_HEIGHT;
    int max_body = SP_DIALOG_MAX_HEIGHT - SP_DIALOG_HEADER_HEIGHT - SP_DIALOG_FOOTER_HEIGHT;
    int per_page = max_body / SP_DIALOG_ROW_HEIGHT;
    int visible_rows;
    int i, footer_y;

    if (per_page < 1) per_page = 1;
    if (per_page > (int)SP_DIALOG_MAX_PARAMS) per_page = (int)SP_DIALOG_MAX_PARAMS;
    m->per_page = per_page;
    m->page_count = (m->param_count == 0)
        ? 1
        : (int)((m->param_count + (uint32_t)per_page - 1u) / (uint32_t)per_page);
    if (m->page < 0) m->page = 0;
    if (m->page >= m->page_count) m->page = m->page_count - 1;

    visible_rows = (int)m->param_count - m->page * per_page;
    if (visible_rows < 0) visible_rows = 0;
    if (visible_rows > per_page) visible_rows = per_page;
    if (visible_rows == 0) visible_rows = 1;

    m->width = SP_DIALOG_DEFAULT_WIDTH;
    m->height = SP_DIALOG_HEADER_HEIGHT + visible_rows * SP_DIALOG_ROW_HEIGHT + SP_DIALOG_FOOTER_HEIGHT;
    if (m->height > SP_DIALOG_MAX_HEIGHT) m->height = SP_DIALOG_MAX_HEIGHT;

    for (i = 0; i < (int)m->param_count; ++i) {
        int slot = i - m->page * per_page;
        if (slot >= 0 && slot < per_page) {
            set_rect(&m->rows[i], 14, body_y + slot * SP_DIALOG_ROW_HEIGHT, m->width - 28, SP_DIALOG_ROW_HEIGHT);
        } else {
            set_rect(&m->rows[i], 0, 0, 0, 0);
        }
    }

    footer_y = m->height - SP_DIALOG_FOOTER_HEIGHT + 11;
    set_rect(&m->preview_chk, 14, footer_y + 1, 78, 20);
    set_rect(&m->prev_btn, 100, footer_y, 26, 22);
    set_rect(&m->next_btn, 129, footer_y, 26, 22);
    set_rect(&m->reset_btn, 162, footer_y, 52, 22);
    set_rect(&m->cancel_btn, 222, footer_y, 62, 22);
    set_rect(&m->ok_btn, 292, footer_y, 54, 22);
}

int sp_dialog_model_init(SpDialogModel *m, const SpSchemaCatalog *cat,
                         const SpSchemaCmd *cmd, int screen_w, int screen_h)
{
    uint32_t i;
    (void)screen_w;
    (void)screen_h;
    if (!m || !cat || !cmd) return 0;
    memset(m, 0, sizeof(*m));
    m->catalog = cat;
    m->cmd = cmd;
    m->supports_preview = (cmd->category == SP_CAT_FILTER ||
                           cmd->category == SP_CAT_GALLERY ||
                           cmd->category == SP_CAT_ADJUSTMENT);
    m->preview_enabled = m->supports_preview ? 1 : 0;

    for (i = 0; i < cmd->param_count && m->param_count < SP_DIALOG_MAX_PARAMS; ++i) {
        uint32_t abs_idx = (uint32_t)cmd->param_start + i;
        const SpSchemaParam *p;
        if (abs_idx >= cat->param_count) break;
        p = &cat->params[abs_idx];
        /* Skip non-scalar JSON arrays (e.g. curves pins/points) in generic slider UI. */
        if (p->type == SP_PT_JSON) continue;
        m->param_indices[m->param_count] = i;
        init_default_value(p, &m->values[m->param_count]);
        m->param_count++;
    }
    dialog_compute_rects(m);
    return 1;
}

void sp_dialog_model_set_page(SpDialogModel *m, int page)
{
    if (!m) return;
    m->page = page;
    dialog_compute_rects(m);
}

static int clamp_f32_to_i32(float v)
{
    if (!(v >= -2147483000.0f)) return -2147483000;
    if (v > 2147483000.0f) return 2147483000;
    return (int)(v + ((v >= 0.0f) ? 0.5f : -0.5f));
}

void sp_dialog_format_value(const SpSchemaParam *p, const SpDialogValue *v,
                            char *out, size_t cap)
{
    char nbuf[24];
    if (!p || !v || !out || cap == 0) return;
    if (p->type == SP_PT_INT) {
        int iv = clamp_f32_to_i32(v->num_val);
        snprintf(out, cap, "%d%s", iv, p->unit);
    } else if (p->type == SP_PT_RANGE || p->type == SP_PT_NUMBER) {
        int dec = ((p->max_val - p->min_val) <= 5.0f) ? 2 : 1;
        sp_fmt_fixed(nbuf, (double)v->num_val, dec);
        snprintf(out, cap, "%s%s", nbuf, p->unit);
    } else if (p->type == SP_PT_BOOL) {
        snprintf(out, cap, "%s", v->bool_val ? "On" : "Off");
    } else if (p->type == SP_PT_COLOR) {
        snprintf(out, cap, "#%02X%02X%02X",
                 (unsigned)v->rgba[0], (unsigned)v->rgba[1], (unsigned)v->rgba[2]);
    } else if (p->type == SP_PT_TEXT) {
        snprintf(out, cap, "%s", v->text_val);
    } else {
        out[0] = '\0';
    }
}

int sp_dialog_encode_params_json(const SpDialogModel *m, char *out, size_t cap)
{
    size_t pos = 0;
    uint32_t i;
    int first = 1;

    if (!m || !m->catalog || !m->cmd || !out || cap < 4u) return -1;
    out[pos++] = '{';
    out[pos] = '\0';

    for (i = 0; i < m->param_count; ++i) {
        const SpSchemaParam *p = &m->catalog->params[m->cmd->param_start + m->param_indices[i]];
        const SpDialogValue *v = &m->values[i];
        char nbuf[24];
        int n;

        if (!first) {
            if (pos + 2u >= cap) return -1;
            out[pos++] = ',';
        }
        first = 0;
        json_escape_str(p->key, out, cap, &pos);
        if (pos + 2u >= cap) return -1;
        out[pos++] = ':';
        out[pos] = '\0';

        if (p->type == SP_PT_INT) {
            int iv = clamp_f32_to_i32(v->num_val);
            if (iv < 0) {
                if (pos + 2u >= cap) return -1;
                out[pos++] = '-';
                sp_fmt_u64(nbuf, (uint64_t)(-(int64_t)iv));
            } else {
                sp_fmt_u64(nbuf, (uint64_t)iv);
            }
            n = snprintf(out + pos, cap - pos, "%s", nbuf);
            if (n < 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        } else if (p->type == SP_PT_RANGE || p->type == SP_PT_NUMBER) {
            sp_fmt_fixed(nbuf, (double)v->num_val, 3);
            n = snprintf(out + pos, cap - pos, "%s", nbuf);
            if (n < 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        } else if (p->type == SP_PT_BOOL) {
            n = snprintf(out + pos, cap - pos, "%s", v->bool_val ? "true" : "false");
            if (n < 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        } else if (p->type == SP_PT_CHOICE) {
            const char *ch = sp_schema_choice_str(m->catalog, p, (uint32_t)v->choice_idx);
            json_escape_str(ch ? ch : "", out, cap, &pos);
        } else if (p->type == SP_PT_COLOR) {
            char cbuf[4][24];
            int k;
            for (k = 0; k < 4; ++k) sp_fmt_fixed(cbuf[k], (double)v->rgba[k] / 255.0, 3);
            n = snprintf(out + pos, cap - pos, "[%s,%s,%s,%s]",
                         cbuf[0], cbuf[1], cbuf[2], cbuf[3]);
            if (n < 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        } else if (p->type == SP_PT_TEXT) {
            json_escape_str(v->text_val, out, cap, &pos);
        } else {
            n = snprintf(out + pos, cap - pos, "null");
            if (n < 0 || (size_t)n >= cap - pos) return -1;
            pos += (size_t)n;
        }
    }

    if (pos + 2u > cap) return -1;
    out[pos++] = '}';
    out[pos] = '\0';
    return (int)pos;
}

int sp_dialog_encode_exec_json(const SpDialogModel *m, char *out, size_t cap,
                               const char *coalesce_key)
{
    char params_buf[1536];
    int plen;
    size_t pos = 0;
    if (!m || !m->cmd || !out || cap < 32u) return -1;
    plen = sp_dialog_encode_params_json(m, params_buf, sizeof(params_buf));
    if (plen < 0) return -1;
    {
        const char *pfx = "{\"cmd\":";
        size_t l = strlen(pfx);
        if (pos + l >= cap) return -1;
        memcpy(out + pos, pfx, l); pos += l; out[pos] = '\0';
    }
    json_escape_str(m->cmd->id, out, cap, &pos);
    {
        const char *mid = ",\"params\":";
        size_t l = strlen(mid);
        if (pos + l + (size_t)plen + 2u >= cap) return -1;
        memcpy(out + pos, mid, l); pos += l;
        memcpy(out + pos, params_buf, (size_t)plen); pos += (size_t)plen;
        out[pos] = '\0';
    }
    if (coalesce_key && coalesce_key[0]) {
        const char *ck = ",\"coalesce\":";
        size_t l = strlen(ck);
        if (pos + l + 4u >= cap) return -1;
        memcpy(out + pos, ck, l); pos += l; out[pos] = '\0';
        json_escape_str(coalesce_key, out, cap, &pos);
    }
    if (pos + 2u > cap) return -1;
    out[pos++] = '}';
    out[pos] = '\0';
    return (int)pos;
}

int sp_dialog_encode_preview_json(const SpDialogModel *m, char *out, size_t cap)
{
    char params_buf[1536];
    int plen;
    size_t pos = 0;
    if (!m || !m->cmd || !out || cap < 48u) return -1;
    plen = sp_dialog_encode_params_json(m, params_buf, sizeof(params_buf));
    if (plen < 0) return -1;
    {
        const char *pfx = "{\"cmd\":\"preview.set\",\"params\":{\"cmd\":";
        size_t l = strlen(pfx);
        if (pos + l >= cap) return -1;
        memcpy(out + pos, pfx, l); pos += l; out[pos] = '\0';
    }
    json_escape_str(m->cmd->id, out, cap, &pos);
    {
        const char *mid = ",\"params\":";
        size_t l = strlen(mid);
        if (pos + l + (size_t)plen + 3u >= cap) return -1;
        memcpy(out + pos, mid, l); pos += l;
        memcpy(out + pos, params_buf, (size_t)plen); pos += (size_t)plen;
        out[pos++] = '}';
        out[pos++] = '}';
        out[pos] = '\0';
    }
    return (int)pos;
}

/* --- Built-in synthetic commands for New Document / Export / Rename --- */

const SpSchemaCmd *sp_dialog_builtin_export_cmd(uint32_t export_kind,
                                                SpSchemaCatalog *scratch)
{
    SpSchemaCmd *cmd;
    if (!scratch) return NULL;
    sp_schema_init(scratch);
    cmd = &scratch->cmds[0];
    scratch->cmd_count = 1;
    cmd->category = SP_CAT_DOCUMENT;
    cmd->param_start = 0;

    if (export_kind == SP_STREAM_KIND_EXPORT_JPEG) {
        snprintf(cmd->id, sizeof(cmd->id), "export.jpeg");
        snprintf(cmd->label, sizeof(cmd->label), "Export JPEG");
        scratch->params[0].type = SP_PT_INT;
        snprintf(scratch->params[0].key, SP_SCHEMA_KEY_MAX, "quality");
        scratch->params[0].min_val = 1.0f;
        scratch->params[0].max_val = 100.0f;
        scratch->params[0].def_val = 90.0f;
        scratch->param_count = 1;
        cmd->param_count = 1;
    } else if (export_kind == SP_STREAM_KIND_EXPORT_WEBP) {
        snprintf(cmd->id, sizeof(cmd->id), "export.webp");
        snprintf(cmd->label, sizeof(cmd->label), "Export WebP");
        scratch->params[0].type = SP_PT_INT;
        snprintf(scratch->params[0].key, SP_SCHEMA_KEY_MAX, "quality");
        scratch->params[0].min_val = 0.0f;
        scratch->params[0].max_val = 100.0f;
        scratch->params[0].def_val = 85.0f;
        scratch->params[1].type = SP_PT_BOOL;
        snprintf(scratch->params[1].key, SP_SCHEMA_KEY_MAX, "lossless");
        scratch->params[1].def_bool = 0;
        scratch->param_count = 2;
        cmd->param_count = 2;
    } else if (export_kind == SP_STREAM_KIND_EXPORT_PSD) {
        snprintf(cmd->id, sizeof(cmd->id), "export.psd");
        snprintf(cmd->label, sizeof(cmd->label), "Export PSD/PSB");
        scratch->params[0].type = SP_PT_BOOL;
        snprintf(scratch->params[0].key, SP_SCHEMA_KEY_MAX, "force_psb");
        scratch->params[0].def_bool = 0;
        scratch->param_count = 1;
        cmd->param_count = 1;
    } else if (export_kind == SP_STREAM_KIND_EXPORT_TIFF) {
        snprintf(cmd->id, sizeof(cmd->id), "export.tiff");
        snprintf(cmd->label, sizeof(cmd->label), "Export TIFF");
        cmd->param_count = 0;
    } else {
        snprintf(cmd->id, sizeof(cmd->id), "export.png");
        snprintf(cmd->label, sizeof(cmd->label), "Export PNG");
        cmd->param_count = 0;
    }
    return cmd;
}

const SpSchemaCmd *sp_dialog_builtin_new_doc_cmd(SpSchemaCatalog *scratch)
{
    SpSchemaCmd *cmd;
    if (!scratch) return NULL;
    sp_schema_init(scratch);
    cmd = &scratch->cmds[0];
    scratch->cmd_count = 1;
    snprintf(cmd->id, sizeof(cmd->id), "document.new");
    snprintf(cmd->label, sizeof(cmd->label), "New Document");
    cmd->category = SP_CAT_DOCUMENT;
    cmd->param_start = 0;

    snprintf(scratch->params[0].key, SP_SCHEMA_KEY_MAX, "w");
    scratch->params[0].type = SP_PT_INT;
    scratch->params[0].min_val = 16.0f; scratch->params[0].max_val = 4096.0f; scratch->params[0].def_val = 1024.0f;
    snprintf(scratch->params[0].unit, SP_SCHEMA_UNIT_MAX, "px");

    snprintf(scratch->params[1].key, SP_SCHEMA_KEY_MAX, "h");
    scratch->params[1].type = SP_PT_INT;
    scratch->params[1].min_val = 16.0f; scratch->params[1].max_val = 4096.0f; scratch->params[1].def_val = 768.0f;
    snprintf(scratch->params[1].unit, SP_SCHEMA_UNIT_MAX, "px");

    snprintf(scratch->params[2].key, SP_SCHEMA_KEY_MAX, "fill");
    scratch->params[2].type = SP_PT_CHOICE;
    scratch->params[2].choice_start = 0;
    schema_add_choice(scratch, "white");
    schema_add_choice(scratch, "black");
    schema_add_choice(scratch, "transparent");
    scratch->params[2].choice_count = 3;
    scratch->params[2].def_choice_idx = 0;

    scratch->param_count = 3;
    cmd->param_count = 3;
    return cmd;
}

const SpSchemaCmd *sp_dialog_builtin_rename_cmd(SpSchemaCatalog *scratch)
{
    SpSchemaCmd *cmd;
    if (!scratch) return NULL;
    sp_schema_init(scratch);
    cmd = &scratch->cmds[0];
    scratch->cmd_count = 1;
    snprintf(cmd->id, sizeof(cmd->id), "layer.rename");
    snprintf(cmd->label, sizeof(cmd->label), "Rename Layer");
    cmd->category = SP_CAT_LAYER;
    cmd->param_start = 0;

    snprintf(scratch->params[0].key, SP_SCHEMA_KEY_MAX, "name");
    scratch->params[0].type = SP_PT_TEXT;
    scratch->param_count = 1;
    cmd->param_count = 1;
    return cmd;
}

/* --- Classic Mac OS 9 Appearance Manager movable-modal dialog UI --- */

#if !defined(SP_HOST_TEST)

typedef struct {
    WindowPtr win;
    SpDialogModel *model;
    const SpDialogCallbacks *cb;
    ControlHandle row_ctrls[SP_DIALOG_MAX_PARAMS];
    MenuHandle    row_menus[SP_DIALOG_MAX_PARAMS];
    ControlHandle preview_ctrl;
    ControlHandle prev_ctrl;
    ControlHandle next_ctrl;
    ControlHandle reset_ctrl;
    ControlHandle cancel_ctrl;
    ControlHandle ok_ctrl;
    int dirty_preview;
    ULONGINT preview_dirty_ticks;
    int preview_sent;
    int active_text_idx;
} SpDlgUi;

static SpDlgUi *s_live_dlg = NULL;

static int slider_to_val_index(const SpSchemaParam *p, float v)
{
    float span = p->max_val - p->min_val;
    int s;
    if (span <= 0.0f) return 0;
    s = (int)(((v - p->min_val) / span) * (float)kSliderMaxRes + 0.5f);
    if (s < 0) s = 0;
    if (s > kSliderMaxRes) s = kSliderMaxRes;
    return s;
}

static float val_from_slider(const SpSchemaParam *p, int s)
{
    float t = (float)s / (float)kSliderMaxRes;
    float v = p->min_val + t * (p->max_val - p->min_val);
    if (p->type == SP_PT_INT) {
        v = (float)(int)(v + ((v >= 0.0f) ? 0.5f : -0.5f));
    }
    if (v < p->min_val) v = p->min_val;
    if (v > p->max_val) v = p->max_val;
    return v;
}

static void dlg_paint_row_label_and_value(SpDlgUi *ui, int idx)
{
    const SpSchemaParam *p = &ui->model->catalog->params[ui->model->cmd->param_start + ui->model->param_indices[idx]];
    const SpDialogValue *v = &ui->model->values[idx];
    const SpDialogRect *r = &ui->model->rows[idx];
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    char valstr[48];
    char macstr[48];
    Rect erase_r;

    if (r->w <= 0) return;
    sp_utf8_to_macroman(p->key, macstr, sizeof(macstr));
    font(9, normal, fg);
    clipped(r->x, r->y + 15, 108, macstr);

    if (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) {
        SetRect(&erase_r, r->x + r->w - 64, r->y + 2, r->x + r->w, r->y + r->h - 2);
        boxFill(erase_r.left, erase_r.top, erase_r.right - erase_r.left, erase_r.bottom - erase_r.top, bg);
        sp_dialog_format_value(p, v, valstr, sizeof(valstr));
        font(9, normal, fg);
        clipped(r->x + r->w - 62, r->y + 15, 60, valstr);
    } else if (p->type == SP_PT_COLOR) {
        unsigned long col = ((unsigned long)v->rgba[0] << 16) |
                            ((unsigned long)v->rgba[1] << 8) |
                            (unsigned long)v->rgba[2];
        boxFill(r->x + 114, r->y + 4, 40, 18, col);
        bevel(r->x + 113, r->y + 3, 42, 20, col, 1);
        ForeColor(blackColor);
        BackColor(whiteColor);
        sp_dialog_format_value(p, v, valstr, sizeof(valstr));
        font(9, normal, fg);
        clipped(r->x + 162, r->y + 15, 80, valstr);
    } else if (p->type == SP_PT_TEXT) {
        LabFieldFrame(r->x + 114, r->y + 3, r->w - 118, 20, (ui->active_text_idx == idx));
        font(9, normal, ink);
        clipped(r->x + 118, r->y + 16, r->w - 126, (char *)v->text_val);
    }
}

static pascal void dlg_slider_action(ControlHandle ctrl, short part)
{
    SpDlgUi *ui = s_live_dlg;
    int idx;
    const SpSchemaParam *p;
    (void)part;
    if (!ui || !ctrl) return;
    idx = (int)GetControlReference(ctrl) - 1;
    if (idx < 0 || idx >= (int)ui->model->param_count) return;
    p = &ui->model->catalog->params[ui->model->cmd->param_start + ui->model->param_indices[idx]];
    ui->model->values[idx].num_val = val_from_slider(p, GetControlValue(ctrl));
    SetPort(ui->win);
    dlg_paint_row_label_and_value(ui, idx);
    theme_bg_apply();
    ui->dirty_preview = 1;
    ui->preview_dirty_ticks = TickCount();
}

static void dlg_dispose_controls(SpDlgUi *ui)
{
    uint32_t i;
    if (ui->win) KillControls(ui->win);
    for (i = 0; i < SP_DIALOG_MAX_PARAMS; ++i) {
        ui->row_ctrls[i] = NULL;
        if (ui->row_menus[i]) {
            DeleteMenu((short)(900 + i));
            DisposeMenu(ui->row_menus[i]);
            ui->row_menus[i] = NULL;
        }
    }
    ui->preview_ctrl = NULL;
    ui->prev_ctrl = NULL;
    ui->next_ctrl = NULL;
    ui->reset_ctrl = NULL;
    ui->cancel_ctrl = NULL;
    ui->ok_ctrl = NULL;
}

static void dlg_build_controls(SpDlgUi *ui)
{
    SpDialogModel *m = ui->model;
    uint32_t i;
    Rect r;
    Str255 title;
    Boolean is_def = true;
    RGBColor saved_bg;

    dlg_dispose_controls(ui);
    SetPort(ui->win);
    theme_bg_push(&saved_bg);

    for (i = 0; i < m->param_count; ++i) {
        const SpSchemaParam *p = &m->catalog->params[m->cmd->param_start + m->param_indices[i]];
        const SpDialogValue *v = &m->values[i];
        const SpDialogRect *rr = &m->rows[i];
        if (rr->w <= 0) continue;

        if (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) {
            SetRect(&r, rr->x + 114, rr->y + 3, rr->x + rr->w - 70, rr->y + 21);
            ui->row_ctrls[i] = NewControl(ui->win, &r, (ConstStr255Param)"\000", true,
                                          (short)slider_to_val_index(p, v->num_val),
                                          0, kSliderMaxRes, SP_CTRL_SLIDER, (long)(i + 1));
        } else if (p->type == SP_PT_BOOL) {
            SetRect(&r, rr->x + 114, rr->y + 3, rr->x + rr->w - 10, rr->y + 22);
            LabPString(title, p->key);
            ui->row_ctrls[i] = NewControl(ui->win, &r, title, true,
                                          (short)(v->bool_val ? 1 : 0),
                                          0, 1, SP_CTRL_CHECK_BOX, (long)(i + 1));
        } else if (p->type == SP_PT_CHOICE) {
            MenuHandle mh = NewMenu((short)(900 + i), (ConstStr255Param)"\000");
            uint32_t ci;
            if (mh) {
                uint32_t max_c = (p->choice_count > 31u) ? 31u : p->choice_count;
                for (ci = 0; ci < max_c; ++ci) {
                    const char *cs = sp_schema_choice_str(m->catalog, p, ci);
                    char mcs[64];
                    sp_utf8_to_macroman(cs ? cs : "", mcs, sizeof(mcs));
                    LabPString(title, mcs);
                    AppendMenu(mh, (ConstStr255Param)"\001 ");
                    SetMenuItemText(mh, (short)(ci + 1u), title);
                }
                ui->row_menus[i] = mh;
                InsertMenu(mh, -1);
                SetRect(&r, rr->x + 114, rr->y + 2, rr->x + rr->w - 10, rr->y + 24);
                ui->row_ctrls[i] = NewControl(ui->win, &r, (ConstStr255Param)"\000", true,
                                              0, (short)(900 + i), 0, SP_CTRL_POPUP_BUTTON, (long)(i + 1));
                if (ui->row_ctrls[i]) {
                    (void)SetControlData(ui->row_ctrls[i], 0, kPopupMenuTag, sizeof(MenuHandle), &mh);
                    SetControlMaximum(ui->row_ctrls[i], (short)(max_c ? max_c : 1));
                    SetControlValue(ui->row_ctrls[i], (short)((v->choice_idx < (int)max_c ? v->choice_idx : 0) + 1));
                }
            }
        }
    }

    if (m->supports_preview) {
        SetRect(&r, m->preview_chk.x, m->preview_chk.y,
                m->preview_chk.x + m->preview_chk.w, m->preview_chk.y + m->preview_chk.h);
        LabPString(title, "Preview");
        ui->preview_ctrl = NewControl(ui->win, &r, title, true,
                                      (short)(m->preview_enabled ? 1 : 0),
                                      0, 1, SP_CTRL_CHECK_BOX, 100);
    }
    if (m->page_count > 1) {
        SetRect(&r, m->prev_btn.x, m->prev_btn.y, m->prev_btn.x + m->prev_btn.w, m->prev_btn.y + m->prev_btn.h);
        LabPString(title, "<");
        ui->prev_ctrl = NewControl(ui->win, &r, title, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 101);
        if (m->page == 0) HiliteControl(ui->prev_ctrl, 255);

        SetRect(&r, m->next_btn.x, m->next_btn.y, m->next_btn.x + m->next_btn.w, m->next_btn.y + m->next_btn.h);
        LabPString(title, ">");
        ui->next_ctrl = NewControl(ui->win, &r, title, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 102);
        if (m->page + 1 >= m->page_count) HiliteControl(ui->next_ctrl, 255);
    }
    SetRect(&r, m->reset_btn.x, m->reset_btn.y, m->reset_btn.x + m->reset_btn.w, m->reset_btn.y + m->reset_btn.h);
    LabPString(title, "Reset");
    ui->reset_ctrl = NewControl(ui->win, &r, title, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 103);

    SetRect(&r, m->cancel_btn.x, m->cancel_btn.y, m->cancel_btn.x + m->cancel_btn.w, m->cancel_btn.y + m->cancel_btn.h);
    LabPString(title, "Cancel");
    ui->cancel_ctrl = NewControl(ui->win, &r, title, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 104);

    SetRect(&r, m->ok_btn.x, m->ok_btn.y, m->ok_btn.x + m->ok_btn.w, m->ok_btn.y + m->ok_btn.h);
    LabPString(title, "OK");
    ui->ok_ctrl = NewControl(ui->win, &r, title, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 105);
    if (ui->ok_ctrl) {
        (void)SetControlData(ui->ok_ctrl, 0, kDefaultButtonTag, sizeof(Boolean), &is_def);
    }
    theme_bg_pop(&saved_bg);
}

static void dlg_paint(SpDlgUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    uint32_t i;
    char hdr[64];
    char mhdr[64];

    boxFill(0, 0, ui->model->width, ui->model->height, bg);
    font(11, bold, fg);
    if (ui->model->page_count > 1) {
        snprintf(hdr, sizeof(hdr), "%s (%d/%d)", ui->model->cmd->label,
                 ui->model->page + 1, ui->model->page_count);
    } else {
        snprintf(hdr, sizeof(hdr), "%s", ui->model->cmd->label);
    }
    sp_utf8_to_macroman(hdr, mhdr, sizeof(mhdr));
    clipped(14, 21, ui->model->width - 28, mhdr);
    boxFill(10, SP_DIALOG_HEADER_HEIGHT - 5, ui->model->width - 20, 1, shade);

    if (ui->model->param_count == 0) {
        font(9, normal, fg);
        label(14, SP_DIALOG_HEADER_HEIGHT + 16, "No adjustable parameters. Click OK to apply.");
    } else {
        for (i = 0; i < ui->model->param_count; ++i) {
            dlg_paint_row_label_and_value(ui, (int)i);
        }
    }

    boxFill(10, ui->model->height - SP_DIALOG_FOOTER_HEIGHT + 2,
            ui->model->width - 20, 1, shade);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

static void dlg_pick_visible_text(SpDlgUi *ui)
{
    uint32_t i;
    if (ui->active_text_idx >= 0 && (uint32_t)ui->active_text_idx < ui->model->param_count &&
        ui->model->rows[ui->active_text_idx].w > 0) {
        return;
    }
    ui->active_text_idx = -1;
    for (i = 0; i < ui->model->param_count; ++i) {
        const SpSchemaParam *p = &ui->model->catalog->params[ui->model->cmd->param_start + ui->model->param_indices[i]];
        if (p->type == SP_PT_TEXT && ui->model->rows[i].w > 0) {
            ui->active_text_idx = (int)i;
            break;
        }
    }
}

static void dlg_flush_preview(SpDlgUi *ui)
{
    char pjson[1664];
    int len;
    if (!ui->model->supports_preview || !ui->cb) return;
    if (!ui->model->preview_enabled) {
        if (ui->preview_sent && ui->cb->on_preview_clear) {
            ui->cb->on_preview_clear(ui->cb->user);
            ui->preview_sent = 0;
        }
        return;
    }
    if (!ui->cb->on_preview_set) return;
    len = sp_dialog_encode_preview_json(ui->model, pjson, sizeof(pjson));
    if (len > 0) {
        ui->cb->on_preview_set(ui->cb->user, pjson, (uint32_t)len);
        ui->preview_sent = 1;
    }
    ui->dirty_preview = 0;
}

int sp_dialog_run_modal(SpDialogModel *m, SpAppState *st,
                        const SpDialogCallbacks *cb)
{
    SpDlgUi ui;
    Rect screen, r, win_bounds;
    Str255 title;
    GrafPtr saved_port;
    ControlActionUPP slider_upp;
    int done = 0, accepted = 0;
    EventRecord ev;
    uint32_t i;

    if (!m || !m->cmd || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;
    ui.cb = cb;
    ui.active_text_idx = -1;
    for (i = 0; i < m->param_count; ++i) {
        const SpSchemaParam *p = &m->catalog->params[m->cmd->param_start + m->param_indices[i]];
        if (p->type == SP_PT_TEXT) { ui.active_text_idx = (int)i; break; }
    }

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (screen.right - m->width) / 2,
            (screen.bottom - m->height + 24) / 2,
            (screen.right + m->width) / 2,
            (screen.bottom + m->height + 24) / 2);
    if (r.top < 42) {
        OffsetRect(&r, 0, 42 - r.top);
    }
    {
        char mtitle[64];
        sp_utf8_to_macroman(m->cmd->label, mtitle, sizeof(mtitle));
        LabPString(title, mtitle);
    }

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kMovableModalClass, kNoWindowAttrs, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    SetWTitle(ui.win, title);
    SetThemeWindowBackground(ui.win, 1, true); /* kThemeBrushDialogBackgroundActive */
    SetRect(&win_bounds, 0, 0, m->width, m->height);
    dlg_build_controls(&ui);
    ShowWindow(ui.win);
    SelectWindow(ui.win);

    slider_upp = NewControlActionUPP(dlg_slider_action);
    s_live_dlg = &ui;

    if (m->supports_preview && m->preview_enabled) {
        ui.dirty_preview = 1;
        ui.preview_dirty_ticks = TickCount();
    }

    while (!done) {
        unsigned delay = 4u;
        /* Debounced live preview dispatch + cooperative preview tile drain. */
        if (ui.dirty_preview && (uint32_t)(TickCount() - ui.preview_dirty_ticks) >= 6u) {
            dlg_flush_preview(&ui);
        }
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0 || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;

        if (ev.what == updateEvt) {
            WindowPtr uwin = (WindowPtr)ev.message;
            if (uwin == ui.win) {
                SetPort(ui.win);
                BeginUpdate(ui.win);
                dlg_paint(&ui);
                EndUpdate(ui.win);
            } else if (uwin && cb && cb->on_update) {
                cb->on_update(cb->user, uwin);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 13 || ch == 3) { accepted = 1; done = 1; }
            else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) { accepted = 0; done = 1; }
            else if (ui.active_text_idx >= 0 &&
                     (uint32_t)ui.active_text_idx < m->param_count &&
                     m->rows[ui.active_text_idx].w > 0) {
                char *tv = m->values[ui.active_text_idx].text_val;
                size_t len = strlen(tv);
                if (ch == 8 && len > 0) tv[len - 1] = '\0';
                else if (ch >= 32 && ch < 127 && len + 1 < SP_DIALOG_TEXT_MAX) {
                    tv[len] = (char)ch;
                    tv[len + 1] = '\0';
                }
                SetPort(ui.win);
                dlg_paint_row_label_and_value(&ui, ui.active_text_idx);
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != ui.win) continue;
            if (part == inDrag) {
                Rect drag_r = screen;
                drag_r.top += 20;
                DragWindow(ui.win, ev.where, &drag_r);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    ControlActionUPP use_upp = NULL;
                    RGBColor saved_bg;
                    short cpart;
                    if (ref >= 1 && ref <= (long)m->param_count) {
                        const SpSchemaParam *pt = &m->catalog->params[m->cmd->param_start + m->param_indices[ref - 1]];
                        if (pt->type == SP_PT_RANGE || pt->type == SP_PT_INT || pt->type == SP_PT_NUMBER) {
                            use_upp = slider_upp;
                        }
                    }
                    theme_bg_push(&saved_bg);
                    cpart = TrackControl(ctrl, local, use_upp);
                    theme_bg_pop(&saved_bg);
                    if (ref == 105 && cpart) { accepted = 1; done = 1; }
                    else if (ref == 104 && cpart) { accepted = 0; done = 1; }
                    else if (ref == 103 && cpart) {
                        sp_dialog_model_reset_defaults(m);
                        dlg_build_controls(&ui);
                        dlg_pick_visible_text(&ui);
                        InvalRect(&win_bounds);
                        ui.dirty_preview = 1;
                        ui.preview_dirty_ticks = TickCount();
                    } else if (ref == 101 && cpart && m->page > 0) {
                        sp_dialog_model_set_page(m, m->page - 1);
                        dlg_build_controls(&ui);
                        dlg_pick_visible_text(&ui);
                        InvalRect(&win_bounds);
                    } else if (ref == 102 && cpart && m->page + 1 < m->page_count) {
                        sp_dialog_model_set_page(m, m->page + 1);
                        dlg_build_controls(&ui);
                        dlg_pick_visible_text(&ui);
                        InvalRect(&win_bounds);
                    } else if (ref == 100 && cpart) {
                        m->preview_enabled = !m->preview_enabled;
                        theme_bg_push(&saved_bg);
                        SetControlValue(ctrl, (short)(m->preview_enabled ? 1 : 0));
                        theme_bg_pop(&saved_bg);
                        dlg_flush_preview(&ui);
                    } else if (ref >= 1 && ref <= (long)m->param_count) {
                        int idx = (int)ref - 1;
                        const SpSchemaParam *p = &m->catalog->params[m->cmd->param_start + m->param_indices[idx]];
                        if (p->type == SP_PT_RANGE || p->type == SP_PT_INT || p->type == SP_PT_NUMBER) {
                            /* Always read back slider value after TrackControl even if mouse moved off-thumb. */
                            m->values[idx].num_val = val_from_slider(p, GetControlValue(ctrl));
                            dlg_paint_row_label_and_value(&ui, idx);
                            ui.dirty_preview = 1;
                            ui.preview_dirty_ticks = TickCount();
                        } else if (cpart) {
                            if (p->type == SP_PT_BOOL) {
                                m->values[idx].bool_val = !m->values[idx].bool_val;
                                theme_bg_push(&saved_bg);
                                SetControlValue(ctrl, (short)(m->values[idx].bool_val ? 1 : 0));
                                theme_bg_pop(&saved_bg);
                            } else if (p->type == SP_PT_CHOICE) {
                                m->values[idx].choice_idx = (int)GetControlValue(ctrl) - 1;
                            }
                            dlg_paint_row_label_and_value(&ui, idx);
                            ui.dirty_preview = 1;
                            ui.preview_dirty_ticks = TickCount();
                        }
                    }
                } else {
                    /* Check clicks on text fields (focus switching) and color swatches. */
                    for (i = 0; i < m->param_count; ++i) {
                        const SpSchemaParam *p = &m->catalog->params[m->cmd->param_start + m->param_indices[i]];
                        const SpDialogRect *rr = &m->rows[i];
                        if (p->type == SP_PT_TEXT && rr->w > 0 &&
                            local.v >= rr->y && local.v < rr->y + rr->h &&
                            local.h >= rr->x + 114 && local.h <= rr->x + rr->w - 4) {
                            int prev_t = ui.active_text_idx;
                            ui.active_text_idx = (int)i;
                            SetPort(ui.win);
                            if (prev_t >= 0 && prev_t != (int)i) dlg_paint_row_label_and_value(&ui, prev_t);
                            dlg_paint_row_label_and_value(&ui, (int)i);
                            break;
                        }
                        if (p->type == SP_PT_COLOR && rr->w > 0 &&
                            local.v >= rr->y && local.v < rr->y + rr->h &&
                            local.h >= rr->x + 112 && local.h <= rr->x + 158) {
                            if (cb && cb->pick_color) {
                                (void)cb->pick_color(cb->user, p->key, m->values[i].rgba);
                            } else {
                                RGBColor in_c, out_c;
                                Point where = {0, 0};
                                Str255 prompt;
                                in_c.red = (unsigned short)(m->values[i].rgba[0] * 257u);
                                in_c.green = (unsigned short)(m->values[i].rgba[1] * 257u);
                                in_c.blue = (unsigned short)(m->values[i].rgba[2] * 257u);
                                LabPString(prompt, p->key);
                                if (GetColor(where, prompt, &in_c, &out_c)) {
                                    m->values[i].rgba[0] = (uint8_t)(out_c.red >> 8);
                                    m->values[i].rgba[1] = (uint8_t)(out_c.green >> 8);
                                    m->values[i].rgba[2] = (uint8_t)(out_c.blue >> 8);
                                    m->values[i].rgba[3] = 255u;
                                }
                            }
                            SetPort(ui.win);
                            dlg_paint_row_label_and_value(&ui, (int)i);
                            ui.dirty_preview = 1;
                            ui.preview_dirty_ticks = TickCount();
                            break;
                        }
                    }
                }
            }
        }
    }

    s_live_dlg = NULL;
    if (slider_upp) DisposeControlActionUPP(slider_upp);
    /* Only clear preview on Cancel/close so OK's OP_EXEC is never blocked by preview.clear;
       engine.rs record_edit clears s.preview = None on commit. */
    if (!accepted && ui.preview_sent && cb && cb->on_preview_clear) {
        cb->on_preview_clear(cb->user);
    }
    dlg_dispose_controls(&ui);
    DisposeWindow(ui.win);
    sp_state_modal_exit(st);
    SetPort(saved_port);
    if (cb && cb->on_update) {
        EventRecord uev;
        int guard = 0;
        while (guard++ < 16 && GetNextEvent(updateMask, &uev)) {
            WindowPtr uw = (WindowPtr)uev.message;
            if (uw) cb->on_update(cb->user, uw);
        }
        SetPort(saved_port);
    }
    return accepted;
}

#endif /* !SP_HOST_TEST */

/* --- Type Tool (T) model, validator, encoder & native TextEdit modal --- */

void sp_text_dlg_init(SpTextDlgModel *m, int is_edit, uint64_t layer_id,
                      float doc_x, float doc_y, const uint8_t rgba[4])
{
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->is_edit = is_edit ? 1 : 0;
    m->layer_id = layer_id;
    snprintf(m->text, sizeof(m->text), "%s", is_edit ? "" : "Hello Mac OS 9");
    m->size_pt = 36;
    m->weight = 400;
    m->align = 0;
    m->doc_x = doc_x;
    m->doc_y = doc_y;
    if (rgba) {
        memcpy(m->rgba, rgba, 4);
    } else {
        m->rgba[0] = 0; m->rgba[1] = 0; m->rgba[2] = 0; m->rgba[3] = 255;
    }
}

int sp_text_validate_input(const char *s)
{
    size_t len = 0;
    uint32_t lines = 1u;
    const unsigned char *p;
    if (!s) return 0;
    p = (const unsigned char *)s;
    while (*p) {
        unsigned char c = *p++;
        len++;
        if (len > SP_TEXT_MAX_BYTES) return 0;
        if ((c < 0x20u && c != '\n' && c != '\r' && c != '\t') || c == 0x7Fu) {
            return 0;
        }
        if (c == '\n') {
            lines++;
            if (lines > SP_TEXT_MAX_LINES) return 0;
        }
    }
    return 1;
}

static void text_json_escape(const char *s, char *out, size_t cap, size_t *pos)
{
    if (!s || !out || *pos >= cap) return;
    if (*pos + 1u < cap) out[(*pos)++] = '"';
    while (*s && *pos + 3u < cap) {
        unsigned char ch = (unsigned char)*s++;
        if (ch == '"' || ch == '\\') {
            out[(*pos)++] = '\\';
            out[(*pos)++] = (char)ch;
        } else if (ch == '\n') {
            out[(*pos)++] = '\\';
            out[(*pos)++] = 'n';
        } else if (ch == '\r') {
            out[(*pos)++] = '\\';
            out[(*pos)++] = 'r';
        } else if (ch == '\t') {
            out[(*pos)++] = '\\';
            out[(*pos)++] = 't';
        } else if (ch >= 0x20u && ch != 0x7Fu) {
            out[(*pos)++] = (char)ch;
        }
    }
    if (*pos + 1u < cap) out[(*pos)++] = '"';
    out[*pos] = '\0';
}

int sp_text_dlg_encode_exec_json(const SpTextDlgModel *m, char *out, size_t cap)
{
    static const char *const kAligns[3] = {"left", "center", "right"};
    char sbuf[24], wbuf[24], xbuf[24], ybuf[24], idbuf[24], cbuf[4][24];
    int sz, wt, al, k, n;
    size_t pos = 0;
    if (!m || !out || cap < 128u) return -1;
    if (!sp_text_validate_input(m->text)) return -1;

    sz = m->size_pt;
    if (sz < 4) sz = 4;
    if (sz > 512) sz = 512;
    wt = m->weight;
    if (wt != 400 && wt != 500 && wt != 600 && wt != 700) wt = 400;
    al = (m->align >= 0 && m->align <= 2) ? m->align : 0;

    sp_fmt_u64(sbuf, (uint64_t)sz);
    sp_fmt_u64(wbuf, (uint64_t)wt);
    sp_fmt_fixed(xbuf, (double)m->doc_x, 1);
    sp_fmt_fixed(ybuf, (double)m->doc_y, 1);
    for (k = 0; k < 4; ++k) sp_fmt_fixed(cbuf[k], (double)m->rgba[k] / 255.0, 3);

    n = snprintf(out, cap, "{\"cmd\":\"%s\",\"params\":{",
                 m->is_edit ? "layer.editText" : "layer.addText");
    if (n <= 0 || (size_t)n >= cap) return -1;
    pos = (size_t)n;
    if (m->is_edit) {
        sp_fmt_u64(idbuf, m->layer_id);
        n = snprintf(out + pos, cap - pos, "\"layer_id\":%s,", idbuf);
        if (n <= 0 || (size_t)n >= cap - pos) return -1;
        pos += (size_t)n;
    }
    {
        const char *tk = "\"text\":";
        size_t tl = strlen(tk);
        if (pos + tl >= cap) return -1;
        memcpy(out + pos, tk, tl); pos += tl; out[pos] = '\0';
        text_json_escape(m->text, out, cap, &pos);
    }
    n = snprintf(out + pos, cap - pos,
                 ",\"size\":%s,\"weight\":%s,\"align\":\"%s\",\"x\":%s,\"y\":%s,"
                 "\"color\":[%s,%s,%s,%s]}}",
                 sbuf, wbuf, kAligns[al], xbuf, ybuf,
                 cbuf[0], cbuf[1], cbuf[2], cbuf[3]);
    if (n <= 0 || (size_t)n >= cap - pos) return -1;
    pos += (size_t)n;
    return (int)pos;
}

#if !defined(SP_HOST_TEST)

enum {
    kTxW = 344,
    kTxH = 248 /* <= 380 px on 640x480 */
};

typedef struct {
    WindowPtr win;
    TEHandle  te;
    SpTextDlgModel *model;
    ControlHandle sl_size;
    MenuHandle wt_menu;
    ControlHandle pop_wt;
    MenuHandle al_menu;
    ControlHandle pop_al;
    ControlHandle btn_cancel;
    ControlHandle btn_ok;
    char err_msg[64];
} SpTextUi;

static SpTextUi *s_live_tx = NULL;

static int weight_to_item(int w)
{
    if (w == 500) return 2;
    if (w == 600) return 3;
    if (w == 700) return 4;
    return 1;
}

static int item_to_weight(int item)
{
    if (item == 2) return 500;
    if (item == 3) return 600;
    if (item == 4) return 700;
    return 400;
}

static void tx_paint_dynamic(SpTextUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    unsigned long col;
    char sbuf[24];

    boxFill(292, 114, 40, 18, bg);
    sp_fmt_u64(sbuf, (uint64_t)ui->model->size_pt);
    font(9, normal, fg);
    label(296, 127, sbuf);

    col = ((unsigned long)ui->model->rgba[0] << 16) |
          ((unsigned long)ui->model->rgba[1] << 8) |
          (unsigned long)ui->model->rgba[2];
    bevel(266, 172, 42, 20, col, 1);

    boxFill(14, 198, 200, 14, bg);
    if (ui->err_msg[0]) {
        font(9, bold, 0xCC2222u);
        clipped(14, 208, 196, ui->err_msg);
    }
    ForeColor(blackColor);
    BackColor(whiteColor);
}

static pascal void tx_slider_action(ControlHandle ctrl, short part)
{
    SpTextUi *ui = s_live_tx;
    (void)part;
    if (!ui || !ctrl) return;
    ui->model->size_pt = (int)GetControlValue(ctrl);
    SetPort(ui->win);
    tx_paint_dynamic(ui);
    theme_bg_apply();
}

static void tx_paint(SpTextUi *ui)
{
    unsigned long bg = LabSurface();
    unsigned long fg = LabText();
    Rect te_box;

    boxFill(0, 0, kTxW, kTxH, bg);
    font(11, bold, fg);
    label(14, 21, ui->model->is_edit ? "Edit Text Layer" : "Add Text Layer");
    boxFill(10, 29, kTxW - 20, 1, shade);

    SetRect(&te_box, 14, 38, kTxW - 14, 102);
    boxFill(te_box.left, te_box.top, te_box.right - te_box.left, te_box.bottom - te_box.top, paper);
    ForeColor(blackColor);
    BackColor(whiteColor);
    FrameRect(&te_box);
    if (ui->te) {
        Rect vr = (*ui->te)->viewRect;
        TEUpdate(&vr, ui->te);
    }

    font(9, normal, fg);
    label(14, 127, "Size (pt)");
    label(14, 155, "Weight");
    label(14, 184, "Align");
    label(222, 184, "Color");
    tx_paint_dynamic(ui);
    boxFill(10, 210, kTxW - 20, 1, shade);
    {
        RGBColor saved_bg;
        theme_bg_push(&saved_bg);
        DrawControls(ui->win);
        theme_bg_pop(&saved_bg);
    }
}

int sp_text_dlg_run_modal(SpTextDlgModel *m, SpAppState *st,
                          const SpDialogCallbacks *cb)
{
    SpTextUi ui;
    Rect screen, r, dest_r, view_r;
    Str255 t;
    Boolean is_def = true;
    GrafPtr saved_port;
    ControlActionUPP sl_upp;
    EventRecord ev;
    int done = 0, accepted = 0;

    if (!m || !st) return 0;
    memset(&ui, 0, sizeof(ui));
    ui.model = m;

    screen = qd.screenBits.bounds;
    SetRect(&r,
            (short)((screen.right - kTxW) / 2),
            (short)((screen.bottom - kTxH + 24) / 2),
            (short)((screen.right + kTxW) / 2),
            (short)((screen.bottom + kTxH + 24) / 2));
    if (r.top < 42) OffsetRect(&r, 0, (short)(42 - r.top));

    GetPort(&saved_port);
    sp_state_modal_enter(st);
    if (CreateNewWindow(kMovableModalClass, kNoWindowAttrs, &r, &ui.win) != 0 || !ui.win) {
        sp_state_modal_exit(st);
        SetPort(saved_port);
        return 0;
    }
    LabPString(t, m->is_edit ? "Edit Text Layer" : "Add Text Layer");
    SetWTitle(ui.win, t);
    (void)SetThemeWindowBackground(ui.win, 1, true);
    SetPort(ui.win);

    SetRect(&view_r, 18, 42, kTxW - 18, 98);
    dest_r = view_r;
    ui.te = TENew(&dest_r, &view_r);
    if (ui.te) {
        size_t tlen = strlen(m->text);
        if (tlen > SP_TEXT_MAX_BYTES) tlen = SP_TEXT_MAX_BYTES;
        TESetText(m->text, (long)tlen, ui.te);
        TEActivate(ui.te);
        TESetSelect(0, (long)tlen, ui.te);
    }

    SetRect(&r, 74, 114, 286, 132);
    {
        RGBColor saved_bg;
        short sz = (short)(m->size_pt < 4 ? 4 : (m->size_pt > 512 ? 512 : m->size_pt));
        theme_bg_push(&saved_bg);
        ui.sl_size = NewControl(ui.win, &r, (ConstStr255Param)"\000", true,
                                sz, 4, 512, SP_CTRL_SLIDER, 1);
        if (ui.sl_size) {
            SetControlMinimum(ui.sl_size, 4);
            SetControlMaximum(ui.sl_size, 512);
            SetControlValue(ui.sl_size, sz);
        }
        theme_bg_pop(&saved_bg);
    }

    ui.wt_menu = NewMenu(942, (ConstStr255Param)"\000");
    if (ui.wt_menu) {
        LabPString(t, "400 Regular");  AppendMenu(ui.wt_menu, t);
        LabPString(t, "500 Medium");   AppendMenu(ui.wt_menu, t);
        LabPString(t, "600 SemiBold"); AppendMenu(ui.wt_menu, t);
        LabPString(t, "700 Bold");     AppendMenu(ui.wt_menu, t);
        InsertMenu(ui.wt_menu, -1);
    }
    SetRect(&r, 74, 141, 210, 163);
    ui.pop_wt = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 0, 942, 0, SP_CTRL_POPUP_BUTTON, 2);
    if (ui.pop_wt && ui.wt_menu) {
        (void)SetControlData(ui.pop_wt, 0, kPopupMenuTag, sizeof(MenuHandle), &ui.wt_menu);
        SetControlMaximum(ui.pop_wt, 4);
        SetControlValue(ui.pop_wt, (short)weight_to_item(m->weight));
    }

    ui.al_menu = NewMenu(943, (ConstStr255Param)"\000");
    if (ui.al_menu) {
        LabPString(t, "Left");   AppendMenu(ui.al_menu, t);
        LabPString(t, "Center"); AppendMenu(ui.al_menu, t);
        LabPString(t, "Right");  AppendMenu(ui.al_menu, t);
        InsertMenu(ui.al_menu, -1);
    }
    SetRect(&r, 74, 170, 210, 192);
    ui.pop_al = NewControl(ui.win, &r, (ConstStr255Param)"\000", true, 0, 943, 0, SP_CTRL_POPUP_BUTTON, 3);
    if (ui.pop_al && ui.al_menu) {
        (void)SetControlData(ui.pop_al, 0, kPopupMenuTag, sizeof(MenuHandle), &ui.al_menu);
        SetControlMaximum(ui.pop_al, 3);
        SetControlValue(ui.pop_al, (short)(m->align + 1));
    }

    LabPString(t, "Cancel");
    SetRect(&r, 206, 218, 268, 240);
    ui.btn_cancel = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 10);
    LabPString(t, "OK");
    SetRect(&r, 276, 218, 330, 240);
    ui.btn_ok = NewControl(ui.win, &r, t, true, 0, 0, 1, SP_CTRL_PUSH_BUTTON, 11);
    if (ui.btn_ok) {
        (void)SetControlData(ui.btn_ok, 0, kDefaultButtonTag, sizeof(Boolean), &is_def);
    }

    ShowWindow(ui.win);
    SelectWindow(ui.win);
    s_live_tx = &ui;
    sl_upp = NewControlActionUPP(tx_slider_action);

    while (!done) {
        unsigned delay = 4u;
        if (ui.te) TEIdle(ui.te);
        if (cb && cb->on_cooperative_idle) {
            delay = cb->on_cooperative_idle(cb->user);
            if (delay == 0 || delay > 15u) delay = 2u;
        }
        if (!WaitNextEvent(everyEvent, &ev, delay, NULL)) continue;
        if (ev.what == updateEvt) {
            WindowPtr uw = (WindowPtr)ev.message;
            if (uw == ui.win) {
                SetPort(ui.win);
                BeginUpdate(ui.win);
                tx_paint(&ui);
                EndUpdate(ui.win);
            } else if (uw && cb && cb->on_update) {
                cb->on_update(cb->user, uw);
            }
        } else if (ev.what == keyDown || ev.what == autoKey) {
            int ch = ev.message & 0xFF;
            if (ch == 3 || (ch == 13 && (ev.modifiers & cmdKey) != 0)) {
                accepted = 1; done = 1;
            } else if (ch == 27 || ((ev.modifiers & cmdKey) && ch == '.')) {
                accepted = 0; done = 1;
            } else if (ui.te) {
                /* Reject control characters matching engine.rs validate_text_input;
                   allow navigation arrow keys (28..31) for TextEdit cursor movement. */
                if ((ch >= 0x20 && ch < 0x7F) || ch == 8 || ch == '\r' || ch == '\t' ||
                    (ch >= 28 && ch <= 31)) {
                    if (ch == 8 || (ch >= 28 && ch <= 31) ||
                        (*ui.te)->teLength < (short)SP_TEXT_MAX_BYTES) {
                        SetPort(ui.win);
                        TEKey((short)ch, ui.te);
                        ui.err_msg[0] = '\0';
                    }
                } else {
                    snprintf(ui.err_msg, sizeof(ui.err_msg), "Control chars rejected.");
                    SetPort(ui.win);
                    tx_paint_dynamic(&ui);
                }
            }
        } else if (ev.what == mouseDown) {
            WindowPtr hit = NULL;
            short part = FindWindow(ev.where, &hit);
            if (hit != ui.win) continue;
            if (part == inDrag) {
                Rect dr = screen;
                dr.top += 20;
                DragWindow(ui.win, ev.where, &dr);
            } else if (part == inContent) {
                Point local = ev.where;
                ControlHandle ctrl = NULL;
                SetPort(ui.win);
                GlobalToLocal(&local);
                if (FindControl(local, ui.win, &ctrl) && ctrl) {
                    long ref = GetControlReference(ctrl);
                    ControlActionUPP use_upp = (ref == 1) ? sl_upp : NULL;
                    RGBColor saved_bg;
                    short cpart;
                    theme_bg_push(&saved_bg);
                    cpart = TrackControl(ctrl, local, use_upp);
                    theme_bg_pop(&saved_bg);
                    if (ref == 1) {
                        m->size_pt = (int)GetControlValue(ctrl);
                        tx_paint_dynamic(&ui);
                    } else if (ref == 2 && cpart) {
                        m->weight = item_to_weight((int)GetControlValue(ctrl));
                    } else if (ref == 3 && cpart) {
                        int al = (int)GetControlValue(ctrl) - 1;
                        m->align = (al >= 0 && al <= 2) ? al : 0;
                    } else if (ref == 10 && cpart) {
                        accepted = 0; done = 1;
                    } else if (ref == 11 && cpart) {
                        accepted = 1; done = 1;
                    }
                } else if (ui.te && local.h >= 14 && local.h <= kTxW - 14 &&
                           local.v >= 38 && local.v <= 102) {
                    TEClick(local, (Boolean)((ev.modifiers & shiftKey) != 0), ui.te);
                } else if (local.h >= 266 && local.h <= 308 &&
                           local.v >= 172 && local.v <= 192) {
                    if (cb && cb->pick_color) {
                        (void)cb->pick_color(cb->user, "Text Color", m->rgba);
                    } else {
                        RGBColor in_c, out_c;
                        Point where = {0, 0};
                        Str255 prompt;
                        in_c.red = (unsigned short)(m->rgba[0] * 257u);
                        in_c.green = (unsigned short)(m->rgba[1] * 257u);
                        in_c.blue = (unsigned short)(m->rgba[2] * 257u);
                        LabPString(prompt, "Text Color");
                        if (GetColor(where, prompt, &in_c, &out_c)) {
                            m->rgba[0] = (uint8_t)(out_c.red >> 8);
                            m->rgba[1] = (uint8_t)(out_c.green >> 8);
                            m->rgba[2] = (uint8_t)(out_c.blue >> 8);
                            m->rgba[3] = 255u;
                        }
                    }
                    SetPort(ui.win);
                    tx_paint_dynamic(&ui);
                }
            }
        }
    }

    if (accepted && ui.te) {
        CharsHandle ch = TEGetText(ui.te);
        long len = (long)(*ui.te)->teLength;
        if (len < 0) len = 0;
        if (len > (long)SP_TEXT_MAX_BYTES) len = (long)SP_TEXT_MAX_BYTES;
        if (ch && *ch && len > 0) {
            long k;
            memcpy(m->text, *ch, (size_t)len);
            m->text[len] = '\0';
            /* Classic Mac CR -> LF for engine layout newlines. */
            for (k = 0; k < len; ++k) {
                if (m->text[k] == '\r') m->text[k] = '\n';
            }
        } else {
            m->text[0] = '\0';
        }
        if (m->text[0] == '\0' || !sp_text_validate_input(m->text)) {
            accepted = 0;
        }
    }

    s_live_tx = NULL;
    if (sl_upp) DisposeControlActionUPP(sl_upp);
    if (ui.te) TEDispose(ui.te);
    KillControls(ui.win);
    if (ui.wt_menu) { DeleteMenu(942); DisposeMenu(ui.wt_menu); }
    if (ui.al_menu) { DeleteMenu(943); DisposeMenu(ui.al_menu); }
    DisposeWindow(ui.win);
    sp_state_modal_exit(st);
    SetPort(saved_port);
    if (cb && cb->on_update) {
        EventRecord uev;
        int guard = 0;
        while (guard++ < 16 && GetNextEvent(updateMask, &uev)) {
            WindowPtr uw = (WindowPtr)uev.message;
            if (uw) cb->on_update(cb->user, uw);
        }
        SetPort(saved_port);
    }
    return accepted;
}

#endif /* !SP_HOST_TEST */
