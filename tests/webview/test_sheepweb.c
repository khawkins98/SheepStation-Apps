#include "sw_abi.h"
#include "sw_state.h"
#include "sw_wire.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_envelope_layout(void)
{
    uint8_t env[WV_ENVELOPE_PSTR_LEN];
    const uint8_t *b = env + 1u;

    assert(WV_ENVELOPE_LEN == 47u);
    assert(WV_ENVELOPE_PSTR_LEN == 48u);

    sw_encode_hello(env);
    assert(env[0] == 47u);
    assert(memcmp(b + 0, "[SHEEP-WEBVIEW]", 15u) == 0);
    assert(sw_get_be32(b + 15) == 0x53485756u);
    assert(sw_get_be16(b + 19) == 1u);
    assert(sw_get_be16(b + 21) == 0u);
    assert(sw_get_be16(b + 23) == WV_OP_HELLO);
    assert(sw_get_be16(b + 25) == 0u);
    assert(sw_get_be32(b + 27) == 0u);
    assert(sw_get_be32(b + 31) == 0u);
    assert(sw_get_be32(b + 35) == 0u);
    assert(sw_get_be32(b + 39) == 0u);
    assert(sw_get_be32(b + 43) == 0u);

    sw_encode_open_tab(env, 0x12345678u, 800u, 540u, 0x00201000u, 24u);
    assert(env[0] == 47u);
    assert(sw_get_be16(b + 23) == WV_OP_OPEN_TAB);
    assert(sw_get_be16(b + 25) == 0u);
    assert(sw_get_be32(b + 27) == 0x12345678u);
    assert(sw_get_be32(b + 31) == ((800u << 16) | 540u));
    assert(sw_get_be32(b + 35) == 0x00201000u);
    assert(sw_get_be32(b + 39) == 24u);
    assert(sw_get_be32(b + 43) == 0u);

    sw_encode_close_tab(env, 7u, 3u);
    assert(sw_get_be16(b + 23) == WV_OP_CLOSE_TAB);
    assert(sw_get_be16(b + 25) == 3u);
    assert(sw_get_be32(b + 27) == 7u);

    sw_encode_navigate(env, 7u, 2u, 0x00300000u, 42u);
    assert(sw_get_be16(b + 23) == WV_OP_NAVIGATE);
    assert(sw_get_be16(b + 25) == 2u);
    assert(sw_get_be32(b + 31) == 0x00300000u);
    assert(sw_get_be32(b + 35) == 42u);

    sw_encode_nav_action(env, 7u, 2u, WV_NAV_ZOOM_IN);
    assert(sw_get_be16(b + 23) == WV_OP_NAV_ACTION);
    assert(sw_get_be32(b + 31) == WV_NAV_ZOOM_IN);

    sw_encode_resize(env, 7u, 2u, 1024u, 600u);
    assert(sw_get_be16(b + 23) == WV_OP_RESIZE);
    assert(sw_get_be32(b + 31) == ((1024u << 16) | 600u));

    sw_encode_set_visible(env, 7u, 2u, 0u);
    assert(sw_get_be16(b + 23) == WV_OP_SET_VISIBLE);
    assert(sw_get_be32(b + 31) == 0u);

    sw_encode_mouse(env, 7u, 2u, WV_MOUSE_DBLCLICK, 0x0200u, 123u, 456u);
    assert(sw_get_be16(b + 23) == WV_OP_MOUSE);
    assert(sw_get_be32(b + 31) == ((WV_MOUSE_DBLCLICK << 16) | 0x0200u));
    assert(sw_get_be32(b + 35) == ((123u << 16) | 456u));

    sw_encode_scroll(env, 7u, 2u, 50u, 80u, -12, -280);
    assert(sw_get_be16(b + 23) == WV_OP_SCROLL);
    assert(sw_get_be32(b + 31) == ((50u << 16) | 80u));
    assert((int16_t)(sw_get_be32(b + 35) >> 16) == -12);
    assert((int16_t)(sw_get_be32(b + 35) & 0xFFFFu) == -280);

    sw_encode_key(env, 7u, 2u, WV_KEY_AUTO, 0x0010u, 0x24u, 0x0Du);
    assert(sw_get_be16(b + 23) == WV_OP_KEY);
    assert(sw_get_be32(b + 31) == ((WV_KEY_AUTO << 16) | 0x0010u));
    assert(sw_get_be32(b + 35) == ((0x24u << 16) | 0x0Du));

    sw_encode_get_state(env, 7u, 2u, 0x00400000u, WV_MAX_STATE_BYTES);
    assert(sw_get_be16(b + 23) == WV_OP_GET_STATE);
    assert(sw_get_be32(b + 31) == 0x00400000u);
    assert(sw_get_be32(b + 35) == 4096u);

    sw_encode_acquire_frame(env, 7u, 2u, 0x00500000u, 3200u, 800u, 540u, 99u);
    assert(sw_get_be16(b + 23) == WV_OP_ACQUIRE_FRAME);
    assert(sw_get_be32(b + 31) == 0x00500000u);
    assert(sw_get_be32(b + 35) == 3200u);
    assert(sw_get_be32(b + 39) == ((800u << 16) | 540u));
    assert(sw_get_be32(b + 43) == 99u);

    /* State flag cursor extraction. */
    assert(sw_state_cursor(WV_ST_LOADING | (WV_CURSOR_HAND << WV_ST_CURSOR_SHIFT)) == WV_CURSOR_HAND);
    assert(sw_state_cursor(WV_ST_MUTED | (WV_CURSOR_IBEAM << WV_ST_CURSOR_SHIFT)) == WV_CURSOR_IBEAM);
    assert(sw_state_cursor(WV_ST_CAN_BACK) == WV_CURSOR_ARROW);
}

static void test_json_parser(void)
{
    SwTabStateJson js;
    const char *normal =
        "{\"url\":\"https://example.com/a?x=1&y=2\","
        "\"title\":\"Hello \\\"World\\\" \\\\ Test\","
        "\"loading\":1,\"progress\":73,\"can_back\":1,\"can_fwd\":0,"
        "\"muted\":1,\"cursor\":2,\"hover\":\"https://en.wikipedia.org/\","
        "\"frame_seq\":42,\"w\":800,\"h\":540}";

    assert(sw_parse_state_json(normal, strlen(normal), &js) == 1);
    assert(strcmp(js.url, "https://example.com/a?x=1&y=2") == 0);
    assert(strcmp(js.title, "Hello \"World\" \\ Test") == 0);
    assert(js.loading == 1u);
    assert(js.progress == 73u);
    assert(js.can_back == 1u);
    assert(js.can_fwd == 0u);
    assert(js.muted == 1u);
    assert(js.cursor == WV_CURSOR_IBEAM);
    assert(strcmp(js.hover, "https://en.wikipedia.org/") == 0);
    assert(js.frame_seq == 42u);
    assert(js.w == 800u && js.h == 540u);

    /* Embedded \u0000 must NOT truncate strings or abort parsing subsequent fields. */
    const char *with_nul =
        "{\"url\":\"https://example.com/\",\"title\":\"A\\u0000B\\u0043\","
        "\"loading\":false,\"progress\":150,\"can_back\":true,\"cursor\":1,"
        "\"extra\":{\"nested\":[1,2,\"x\\u0000y\",null]},\"frame_seq\":7}";
    assert(sw_parse_state_json(with_nul, strlen(with_nul), &js) == 1);
    assert(strcmp(js.title, "ABC") == 0);
    assert(js.loading == 0u);
    assert(js.progress == 100u); /* clamped */
    assert(js.can_back == 1u);
    assert(js.cursor == WV_CURSOR_HAND);
    assert(js.frame_seq == 7u);

    /* Surrogate pair + unicode punctuation handling. */
    const char *surr = "{\"title\":\"Clip \\uD83D\\uDE00 \\u2014 End\\u2026\"}";
    assert(sw_parse_state_json(surr, strlen(surr), &js) == 1);
    assert(strcmp(js.title, "Clip ? - End...") == 0);

    /* Truncated inputs, malformed escapes, raw control bytes, oversized buffers. */
    assert(sw_parse_state_json("", 0u, &js) == 0);
    assert(sw_parse_state_json("{", 1u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"unterm", 16u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"bad\\q\"}", 17u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"bad\\u12\"}", 19u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"a\nb\"}", 15u, &js) == 0);
    assert(sw_parse_state_json("[]", 2u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"x\"}", WV_MAX_STATE_BYTES + 1u, &js) == 0);

    /* Trailing non-whitespace garbage after '}' must be rejected; trailing ws is valid. */
    assert(sw_parse_state_json("{} junk", 7u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"ok\"} junk", 19u, &js) == 0);
    assert(sw_parse_state_json("{\"title\":\"ok\"}  \n", 17u, &js) == 1);
    assert(strcmp(js.title, "ok") == 0);
    assert(sw_parse_state_json("{} \t\r\n", 6u, &js) == 1);

    /* Nesting depth limit (depth > 16 rejected in json_skip_value). */
    {
        char deep[128];
        size_t pos = 0u;
        int d;
        memcpy(deep + pos, "{\"x\":", 5u); pos += 5u;
        for (d = 0; d < 16; ++d) deep[pos++] = '[';
        deep[pos++] = '0';
        for (d = 0; d < 16; ++d) deep[pos++] = ']';
        deep[pos++] = '}';
        assert(sw_parse_state_json(deep, pos, &js) == 1);

        pos = 0u;
        memcpy(deep + pos, "{\"x\":", 5u); pos += 5u;
        for (d = 0; d < 17; ++d) deep[pos++] = '[';
        deep[pos++] = '0';
        for (d = 0; d < 17; ++d) deep[pos++] = ']';
        deep[pos++] = '}';
        assert(sw_parse_state_json(deep, pos, &js) == 0);
    }

    /* Strict integer rejection on known protocol fields. */
    assert(sw_parse_state_json("{\"progress\":-1}", 15u, &js) == 0);
    assert(sw_parse_state_json("{\"progress\":1.5}", 16u, &js) == 0);
    assert(sw_parse_state_json("{\"progress\":1e2}", 16u, &js) == 0);
    assert(sw_parse_state_json("{\"progress\":01}", 15u, &js) == 0);
    assert(sw_parse_state_json("{\"frame_seq\":-5}", 16u, &js) == 0);
    assert(sw_parse_state_json("{\"frame_seq\":01}", 16u, &js) == 0);
    assert(sw_parse_state_json("{\"w\":12.0}", 10u, &js) == 0);
    assert(sw_parse_state_json("{\"h\":1e3}", 9u, &js) == 0);
    assert(sw_parse_state_json("{\"cursor\":00}", 13u, &js) == 0);
    assert(sw_parse_state_json("{\"loading\":-1}", 14u, &js) == 0);
    assert(sw_parse_state_json("{\"muted\":01}", 12u, &js) == 0);
    assert(sw_parse_state_json("{\"progress\":0}", 14u, &js) == 1);
    assert(js.progress == 0u);

    /* Unknown fields keep flexible RFC 8259 numeric skipping. */
    assert(sw_parse_state_json("{\"unknown\":-1.5e2,\"progress\":50}", 32u, &js) == 1);
    assert(js.progress == 50u);

    /* \b, \f -> ' ', raw 0x7F dropped, UTF-8 high bytes collapsed in title/hover. */
    {
        const char *esc = "{\"title\":\"a\\bb\\fc\\x7Fd\",\"hover\":\"caf\\xC3\\xA9\"}";
        assert(sw_parse_state_json(esc, strlen(esc), &js) == 0); /* \x is invalid JSON escape */
        const char raw_san[] = "{\"title\":\"a\\bb\\fc\x7F" "d caf\xC3\xA9\",\"hover\":\"ok\x7F\xE2\x80\xA6\"}";
        assert(sw_parse_state_json(raw_san, sizeof(raw_san) - 1u, &js) == 1);
        assert(strcmp(js.title, "a b cd caf?") == 0);
        assert(strcmp(js.hover, "ok?") == 0);
    }

    /* Lone high surrogate emits '?'; high surrogate + non-low surrogate rejected. */
    assert(sw_parse_state_json("{\"title\":\"x\\uD83Dy\"}", 20u, &js) == 1);
    assert(strcmp(js.title, "x?y") == 0);
    assert(sw_parse_state_json("{\"title\":\"\\uD83D\\u0041\"}", 24u, &js) == 0);
}

static void test_url_normalizer(void)
{
    char out[WV_MAX_URL_LEN + 1u];
    size_t len = 0u;
    char long_url[WV_MAX_URL_LEN + 32u];

    assert(sw_normalize_url("youtube.com", 11u, out, sizeof(out), &len) == SW_URL_OK);
    assert(strcmp(out, "https://youtube.com") == 0);
    assert(len == 19u);

    assert(sw_normalize_url("  \t HTTPS://Example.COM/path?a=1 \r\n", 35u, out, sizeof(out), &len) == SW_URL_OK);
    assert(strcmp(out, "HTTPS://Example.COM/path?a=1") == 0);

    assert(sw_normalize_url("http://localhost:8080/index.html", 32u, out, sizeof(out), &len) == SW_URL_OK);
    assert(strcmp(out, "http://localhost:8080/index.html") == 0);

    assert(sw_normalize_url("example.com:8443/test", 21u, out, sizeof(out), &len) == SW_URL_OK);
    assert(strcmp(out, "https://example.com:8443/test") == 0);

    assert(sw_normalize_url("   \t\n", 5u, out, sizeof(out), &len) == SW_URL_EMPTY);
    assert(sw_normalize_url("", 0u, out, sizeof(out), &len) == SW_URL_EMPTY);

    /* Dangerous / disallowed schemes must be rejected. */
    assert(sw_normalize_url("file:///etc/passwd", 18u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);
    assert(sw_normalize_url("FILE:///System", 14u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);
    assert(sw_normalize_url("javascript:alert(1)", 19u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);
    assert(sw_normalize_url("JaVaScRiPt:void(0)", 18u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);
    assert(sw_normalize_url("data:text/html,<h1>x</h1>", 25u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);
    assert(sw_normalize_url("about:blank", 11u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);
    assert(sw_normalize_url("ftp://example.com/a", 19u, out, sizeof(out), &len) == SW_URL_BLOCKED_SCHEME);

    /* Control chars & invalid prefixes (empty host, backslashes, embedded NUL). */
    assert(sw_normalize_url("https://example.com/\r\nX: y", 26u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("https://", 8u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("//example.com", 13u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("https://?foo", 12u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("https://#bar", 12u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("http://:80", 10u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("http://\\evil.com", 16u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("\\evil.com", 9u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("https://foo\\bar.com/x", 21u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("foo\\bar.com/x", 13u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);
    assert(sw_normalize_url("https://example.com/\0bad", 24u, out, sizeof(out), &len) == SW_URL_BAD_CHARS);

    /* Exact 2048 accepted, 2049 rejected. */
    memcpy(long_url, "https://", 8u);
    memset(long_url + 8u, 'a', WV_MAX_URL_LEN - 8u);
    long_url[WV_MAX_URL_LEN] = '\0';
    assert(sw_normalize_url(long_url, WV_MAX_URL_LEN, out, sizeof(out), &len) == SW_URL_OK);
    assert(len == WV_MAX_URL_LEN);

    long_url[WV_MAX_URL_LEN] = 'b';
    long_url[WV_MAX_URL_LEN + 1u] = '\0';
    assert(sw_normalize_url(long_url, WV_MAX_URL_LEN + 1u, out, sizeof(out), &len) == SW_URL_TOO_LONG);
}

static void test_state_and_tabs(void)
{
    SwBrowserState st;
    SwTabStateJson js;
    char status[256];
    char lbl[96];
    int i;

    sw_state_init(&st);
    assert(sw_state_tab_count(&st) == 0u);
    assert(sw_state_active(&st) == NULL);

    /* Check all 5 default bookmarks. */
    assert(strcmp(sw_bookmark(0)->title, "YouTube") == 0);
    assert(strcmp(sw_bookmark(0)->url, "https://www.youtube.com/") == 0);
    assert(strcmp(sw_bookmark(1)->title, "Big Buck Bunny (YouTube)") == 0);
    assert(strcmp(sw_bookmark(1)->url, "https://www.youtube.com/watch?v=aqz-KE-bpKQ") == 0);
    assert(strcmp(sw_bookmark(2)->title, "Wikipedia") == 0);
    assert(strcmp(sw_bookmark(2)->url, "https://en.wikipedia.org/wiki/Main_Page") == 0);
    assert(strcmp(sw_bookmark(3)->title, "Hacker News") == 0);
    assert(strcmp(sw_bookmark(3)->url, "https://news.ycombinator.com/") == 0);
    assert(strcmp(sw_bookmark(4)->title, "Example.com") == 0);
    assert(strcmp(sw_bookmark(4)->url, "https://example.com/") == 0);
    assert(sw_bookmark(5) == NULL);

    for (i = 0; i < (int)SW_UI_MAX_TABS; ++i) {
        assert(sw_state_add_tab(&st, (uint16_t)(i + 1), sw_bookmark((size_t)i)->url) == i);
    }
    assert(sw_state_tab_count(&st) == 4u);
    assert(st.active_idx == 3);
    assert(sw_state_add_tab(&st, 99u, "https://example.com/") == -1);
    assert(sw_state_find_by_host_id(&st, 2u) == 1);

    assert(sw_state_select_tab(&st, 1) == 1);
    assert(st.active_idx == 1);
    memset(&js, 0, sizeof(js));
    strcpy(js.title, "Big Buck Bunny");
    strcpy(js.hover, "https://www.youtube.com/watch?v=aqz-KE-bpKQ");
    js.loading = 1u;
    js.progress = 55u;
    js.muted = 1u;
    sw_state_apply_json(sw_state_active(&st), &js);

    sw_tab_label(sw_state_active_const(&st), lbl, sizeof(lbl));
    assert(strcmp(lbl, "Big Buck Bunny") == 0);

    sw_format_status(&st, 0, NULL, status, sizeof(status));
    assert(strstr(status, "Host Web Service disabled") != NULL);

    sw_format_status(&st, 1, NULL, status, sizeof(status));
    assert(strstr(status, "[Muted]") != NULL);
    assert(strstr(status, "youtube.com") != NULL);

    sw_state_active(&st)->hover[0] = '\0';
    sw_format_status(&st, 1, NULL, status, sizeof(status));
    assert(strstr(status, "Loading 55%") != NULL);
    assert(strstr(status, "[Muted]") != NULL);

    /* Close middle tab and verify compaction & active index stability. */
    assert(sw_state_close_tab(&st, 1) == 1);
    assert(sw_state_tab_count(&st) == 3u);
    assert(sw_state_find_by_host_id(&st, 3u) == 1);
    assert(st.active_idx == 1);

    /* Closing a tab left of active must keep focus on the same tab identity. */
    assert(sw_state_select_tab(&st, 2) == 1);
    assert(sw_state_active_const(&st)->host_tab_id == 4u);
    assert(sw_state_close_tab(&st, 0) == 1);
    assert(sw_state_tab_count(&st) == 2u);
    assert(st.active_idx == 1);
    assert(sw_state_active_const(&st)->host_tab_id == 4u);

    /* Closing a tab right of active preserves active tab identity. */
    assert(sw_state_select_tab(&st, 0) == 1);
    assert(sw_state_active_const(&st)->host_tab_id == 3u);
    assert(sw_state_close_tab(&st, 1) == 1);
    assert(st.active_idx == 0);
    assert(sw_state_active_const(&st)->host_tab_id == 3u);

    assert(sw_state_close_tab(&st, 0) == 1);
    assert(sw_state_tab_count(&st) == 0u);
    assert(st.active_idx == -1);
}

static void test_layout_and_clamp(void)
{
    static const int kRes[][2] = {
        { 640, 480 },
        { 800, 600 },
        { 1152, 870 }
    };
    size_t i;

    for (i = 0; i < sizeof(kRes) / sizeof(kRes[0]); ++i) {
        int sw = kRes[i][0];
        int sh = kRes[i][1];
        int x = 0, y = 0, w = 0, h = 0;
        int vw = 0, vh = 0;
        SwLayout l;
        SwRect url_r, mute_r, tr, cr, nr;

        sw_initial_window_rect(sw, sh, &x, &y, &w, &h);
        assert(x >= 0 && y >= SW_MENUBAR_H + SW_TITLEBAR_H);
        assert(x + w <= sw);
        assert(y + h <= sh - SW_CONTROL_STRIP_H);

        sw_compute_layout(w, h, &l);
        assert(l.toolbar.h == SW_TOOLBAR_H);
        assert(l.tabstrip.h == SW_TABSTRIP_H);
        assert(l.scrollbar.w == SW_SCROLLBAR_W);
        assert(l.statusbar.h == SW_STATUSBAR_H);
        assert(l.viewport.x + l.viewport.w == l.scrollbar.x);
        assert(l.viewport.y + l.viewport.h == l.statusbar.y);

        sw_toolbar_button_rect(&l, SW_TBTN_MUTE, &mute_r);
        sw_url_bar_rect(&l, &url_r);
        assert(mute_r.w == 26 && mute_r.h == 24);
        assert(mute_r.x + mute_r.w <= l.win_w - 22);
        assert(url_r.w >= 80);
        assert(url_r.x + url_r.w <= mute_r.x - 4);
        assert(l.growbox.w == 15 && l.growbox.h == 15);
        assert(l.growbox.x == l.win_w - 15 && l.growbox.y == l.win_h - 15);

        {
            SwRect th_r;
            sw_throbber_rect(&l, &th_r);
            assert(th_r.w == 16 && th_r.h == 16);
            assert(th_r.x >= mute_r.x + mute_r.w + 4);
            assert(th_r.x + th_r.w <= l.win_w - 4);
        }

        sw_tab_rect(&l, 4u, 3u, &tr, &cr);
        assert(tr.x + tr.w <= l.win_w);
        assert(cr.x >= tr.x && cr.x + cr.w <= tr.x + tr.w);

        sw_new_tab_rect(&l, 2u, &nr);
        assert(nr.w == 20 && nr.x + nr.w <= l.win_w);

        sw_clamp_viewport_dims(l.viewport.w, l.viewport.h, &vw, &vh);
        assert(vw >= (int)WV_MIN_W && vw <= (int)WV_MAX_W);
        assert(vh >= (int)WV_MIN_H && vh <= (int)WV_MAX_H);
        assert((uint32_t)vw * (uint32_t)vh * 4u <= SW_MAX_VIEWPORT_BYTES);
    }

    /* Extreme 1600x1200 request exceeds 6 MiB raw (7.68 MiB) and must clamp down. */
    {
        int vw = 0, vh = 0;
        sw_clamp_viewport_dims(1600, 1200, &vw, &vh);
        assert(vw >= (int)WV_MIN_W && vw <= (int)WV_MAX_W);
        assert(vh >= (int)WV_MIN_H && vh <= (int)WV_MAX_H);
        assert((uint32_t)vw * (uint32_t)vh * 4u <= SW_MAX_VIEWPORT_BYTES);
    }

    /* Tiny request clamps up to protocol minimum. */
    {
        int vw = 0, vh = 0;
        sw_clamp_viewport_dims(10, 20, &vw, &vh);
        assert(vw == (int)WV_MIN_W && vh == (int)WV_MIN_H);
    }

    /* Minimum window size (320x220) keeps layout, toolbar, and tabs bounded. */
    {
        SwLayout l;
        SwRect url_r, mute_r, tr, cr, nr, sr;
        sw_compute_layout(SW_MIN_WIN_W, SW_MIN_WIN_H, &l);
        assert(l.viewport.w >= 120 && l.viewport.h >= 60);
        assert(l.viewport.x + l.viewport.w == l.scrollbar.x);
        assert(l.viewport.y + l.viewport.h == l.statusbar.y);
        sw_toolbar_button_rect(&l, SW_TBTN_MUTE, &mute_r);
        sw_url_bar_rect(&l, &url_r);
        assert(mute_r.x + mute_r.w <= l.win_w);
        assert(url_r.w >= 80);
        sw_tab_rect(&l, 4u, 3u, &tr, &cr);
        assert(tr.w >= 60 && cr.w == 11 && cr.h == 11);
        sw_new_tab_rect(&l, 1u, &nr);
        assert(nr.w == 20 && nr.x + nr.w <= l.win_w);
        sw_new_tab_rect(&l, 0u, &nr);
        assert(nr.x == 4 && nr.w == 20);
        sw_new_tab_rect(&l, 3u, &nr);
        assert(nr.w == 20 && nr.x + nr.w <= l.win_w);
        sw_new_tab_rect(&l, SW_UI_MAX_TABS, &nr);
        assert(nr.w == 0 && nr.h == 0);
        assert(l.growbox.w == 15 && l.growbox.h == 15);
        assert(l.growbox.x == l.win_w - 15 && l.growbox.y == l.win_h - 15);
        {
            SwRect th_r;
            sw_throbber_rect(&l, &th_r);
            assert(th_r.w == 16 && th_r.h == 16);
            assert(th_r.x >= mute_r.x + mute_r.w + 4);
            assert(th_r.x + th_r.w <= l.win_w - 4);
        }
        sw_scroll_button_rect(&l, SW_SBTN_DOWN, &sr);
        assert(sr.h >= 12 && sr.y + sr.h <= l.scrollbar.y + l.scrollbar.h);
    }

    /* Max signed 16-bit dimensions (32767x32767) clamp safely with zero overflow. */
    {
        int vw = 0, vh = 0;
        sw_clamp_viewport_dims(32767, 32767, &vw, &vh);
        assert(vw >= (int)WV_MIN_W && vw <= (int)WV_MAX_W);
        assert(vh >= (int)WV_MIN_H && vh <= (int)WV_MAX_H);
        assert((uint32_t)vw * (uint32_t)vh * 4u <= SW_MAX_VIEWPORT_BYTES);
    }
}

static int rgb_lum(uint32_t rgb)
{
    int r = (int)((rgb >> 16) & 0xFFu);
    int g = (int)((rgb >> 8) & 0xFFu);
    int b = (int)(rgb & 0xFFu);
    return (r * 299 + g * 587 + b * 114) / 1000;
}

static void test_theme_palette(void)
{
    SwThemePalette plat_act, plat_ina, onyx_act, onyx_ina;

    /* Platinum (light) */
    sw_derive_theme_palette(0xDDDDDDu, 0x000000u, 1, &plat_act);
    sw_derive_theme_palette(0xDDDDDDu, 0x000000u, 0, &plat_ina);
    assert(plat_act.tab_active == 0xDDDDDDu);
    assert(rgb_lum(plat_act.trough) < rgb_lum(plat_act.tab_inactive));
    assert(rgb_lum(plat_act.tab_inactive) < rgb_lum(plat_act.tab_active));
    assert(rgb_lum(plat_act.hi_edge) > rgb_lum(plat_act.tab_active));
    assert(rgb_lum(plat_act.lo_edge) < rgb_lum(plat_act.tab_active));
    assert(rgb_lum(plat_act.separator) < rgb_lum(plat_act.lo_edge));
    assert(rgb_lum(plat_act.text_active) < rgb_lum(plat_act.text_inactive));
    assert(rgb_lum(plat_ina.text_inactive) > rgb_lum(plat_act.text_inactive));

    /* Kaleidoscope Onyx (dark) */
    sw_derive_theme_palette(0x2A2A2Au, 0xEEEEEEu, 1, &onyx_act);
    sw_derive_theme_palette(0x2A2A2Au, 0xEEEEEEu, 0, &onyx_ina);
    assert(onyx_act.tab_active == 0x2A2A2Au);
    assert(rgb_lum(onyx_act.trough) < rgb_lum(onyx_act.tab_inactive));
    assert(rgb_lum(onyx_act.tab_inactive) < rgb_lum(onyx_act.tab_active));
    assert(rgb_lum(onyx_act.hi_edge) > rgb_lum(onyx_act.tab_active));
    /* No harsh pure-white bevels on dark themes. */
    assert(rgb_lum(onyx_act.hi_edge) < 128);
    assert(rgb_lum(onyx_act.lo_edge) < rgb_lum(onyx_act.tab_active));
    assert(rgb_lum(onyx_act.text_active) > rgb_lum(onyx_act.text_inactive));
    assert(rgb_lum(onyx_act.text_inactive) > rgb_lum(onyx_act.tab_active));
    assert(rgb_lum(onyx_ina.text_inactive) < rgb_lum(onyx_act.text_inactive));
}

int main(void)
{
    test_envelope_layout();
    test_json_parser();
    test_url_normalizer();
    test_state_and_tabs();
    test_layout_and_clamp();
    test_theme_palette();
    printf("PASS test_sheepweb\n");
    return 0;
}
