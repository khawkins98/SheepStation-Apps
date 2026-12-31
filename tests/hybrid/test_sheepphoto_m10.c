#include "sp_m10.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_path_model_and_hit_testing(void)
{
    SpPathModel p;
    int k0, k1, k2, kidx = -1, which = -1;
    char out[2048];
    char tiny[24];
    int n, i;

    sp_m10_path_init(&p);
    assert(p.knot_count == 0);
    assert(p.closed == 0);
    assert(p.fill_rule == SP_M10_FILL_NONZERO);

    /* Empty path emits clear:true */
    n = sp_m10_fmt_path_set(&p, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"path.set\",\"params\":{\"clear\":true}}") == 0);

    /* Reject NaN, Inf, and |v| > 65536 */
    assert(sp_m10_path_add_knot(&p, (double)NAN, 0.0) == -1);
    assert(sp_m10_path_add_knot(&p, 0.0, (double)INFINITY) == -1);
    assert(sp_m10_path_add_knot(&p, 65537.0, 0.0) == -1);
    assert(sp_m10_path_add_knot(&p, 0.0, -65537.0) == -1);
    assert(p.knot_count == 0);

    k0 = sp_m10_path_add_knot(&p, 10.0, 20.0);
    k1 = sp_m10_path_add_knot(&p, 100.0, 20.0);
    k2 = sp_m10_path_add_knot(&p, 55.0, 90.0);
    assert(k0 == 0 && k1 == 1 && k2 == 2);
    assert(p.knot_count == 3);

    /* Corner knot has collapsed handles; handle hit-test must miss */
    assert(sp_m10_path_hit_knot(&p, 12.0, 19.0, 5.0) == 0);
    assert(sp_m10_path_hit_knot(&p, 99.0, 22.0, 5.0) == 1);
    assert(sp_m10_path_hit_knot(&p, 500.0, 500.0, 5.0) == -1);
    assert(sp_m10_path_hit_handle(&p, 10.0, 20.0, 5.0, &kidx, &which) == 0);

    /* Set smooth handles and verify handle hit-testing + smooth mirroring */
    assert(sp_m10_path_set_handles(&p, k0, 0.0, 20.0, 20.0, 20.0, 1) == 0);
    assert(sp_m10_path_set_handles(&p, 99, 0.0, 0.0, 0.0, 0.0, 0) == -1);
    assert(sp_m10_path_set_handles(&p, k0, (double)NAN, 0.0, 0.0, 0.0, 0) == -1);
    assert(sp_m10_path_hit_handle(&p, 21.0, 19.0, 5.0, &kidx, &which) == 1);
    assert(kidx == 0 && which == SP_M10_HANDLE_OUT);
    assert(sp_m10_path_hit_handle(&p, 0.5, 20.5, 5.0, &kidx, &which) == 1);
    assert(kidx == 0 && which == SP_M10_HANDLE_IN);

    /* Moving out handle on a smooth knot mirrors in handle preserving length (10) */
    assert(sp_m10_path_move_handle(&p, k0, SP_M10_HANDLE_OUT, 10.0, 40.0) == 0);
    assert(fabs(p.knots[0].ix - 10.0) < 0.01);
    assert(fabs(p.knots[0].iy - 10.0) < 0.01);

    /* Moving a knot translates its handles by the same delta */
    assert(sp_m10_path_move_knot(&p, k0, 30.0, 50.0) == 0);
    assert(fabs(p.knots[0].ax - 30.0) < 0.01 && fabs(p.knots[0].ay - 50.0) < 0.01);
    assert(fabs(p.knots[0].ox - 30.0) < 0.01 && fabs(p.knots[0].oy - 70.0) < 0.01);
    assert(fabs(p.knots[0].ix - 30.0) < 0.01 && fabs(p.knots[0].iy - 40.0) < 0.01);
    /* Moving a knot so its handle would exceed 65536 fails atomically */
    assert(sp_m10_path_move_knot(&p, k0, 30.0, 65530.0) == -1);
    assert(fabs(p.knots[0].ax - 30.0) < 0.01 && fabs(p.knots[0].ay - 50.0) < 0.01);

    /* Reject bad handle coords */
    assert(sp_m10_path_move_handle(&p, k0, SP_M10_HANDLE_IN, 70000.0, 0.0) == -1);
    assert(sp_m10_path_move_handle(&p, k0, 99, 10.0, 10.0) == -1);

    /* Close toggle + evenOdd rule + path.set encoding */
    assert(sp_m10_path_close(&p, 1) == 0);
    assert(p.closed == 1);
    p.fill_rule = SP_M10_FILL_EVENODD;
    p.inverted = 1;
    n = sp_m10_fmt_path_set(&p, out, sizeof(out));
    assert(n > 0 && (size_t)n == strlen(out));
    assert(strstr(out, "\"cmd\":\"path.set\"") != NULL);
    assert(strstr(out, "\"subpaths\":[{\"closed\":true,\"op\":\"combine\",\"knots\":[") != NULL);
    assert(strstr(out, "\"a\":[30.00,50.00],\"in\":[30.00,40.00],\"out\":[30.00,70.00],\"smooth\":true") != NULL);
    assert(strstr(out, "\"fill_rule\":\"evenOdd\"") != NULL);
    assert(strstr(out, "\"inverted\":true") != NULL);
    assert(sp_m10_fmt_path_set(&p, tiny, sizeof(tiny)) == -1);
    assert(tiny[0] == '\0');

    /* Max knot capacity check (32 allowed, 33 rejected) */
    sp_m10_path_clear(&p);
    assert(p.knot_count == 0 && p.closed == 0);
    for (i = 0; i < SP_M10_MAX_KNOTS; ++i) {
        assert(sp_m10_path_add_knot(&p, (double)i * 2.0, (double)i) == i);
    }
    assert(sp_m10_path_add_knot(&p, 99.0, 99.0) == -1);
    /* Non-finite injected directly into knot rejected by encoder */
    p.knots[0].ax = (double)INFINITY;
    assert(sp_m10_fmt_path_set(&p, out, sizeof(out)) == -1);

    /* path.toSelection */
    n = sp_m10_fmt_path_to_selection(NULL, out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"path.toSelection\",\"params\":{\"mode\":\"replace\"}}") == 0);
    n = sp_m10_fmt_path_to_selection("subtract", out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"path.toSelection\",\"params\":{\"mode\":\"subtract\"}}") == 0);
    assert(sp_m10_fmt_path_to_selection("bogus", out, sizeof(out)) == -1);
    assert(sp_m10_fmt_path_to_selection("add", tiny, 12u) == -1);

    /* path.fillStroke */
    {
        uint8_t fc[4] = { 255u, 0u, 0u, 255u };
        uint8_t sc[4] = { 0u, 255u, 0u, 255u };
        assert(sp_m10_fmt_path_fill_stroke(0, NULL, 0, NULL, 2.0, 100, 0u, out, sizeof(out)) == -1);
        assert(sp_m10_fmt_path_fill_stroke(0, NULL, 1, sc, (double)NAN, 100, 0u, out, sizeof(out)) == -1);
        assert(sp_m10_fmt_path_fill_stroke(0, NULL, 1, sc, 70000.0, 100, 0u, out, sizeof(out)) == -1);
        n = sp_m10_fmt_path_fill_stroke(1, fc, 1, sc, 3.5, 80, 7u, out, sizeof(out));
        assert(n > 0);
        assert(strstr(out, "\"cmd\":\"path.fillStroke\"") != NULL);
        assert(strstr(out, "\"layer_id\":7") != NULL);
        assert(strstr(out, "\"fill_color\":[1.000,0.000,0.000,1.000]") != NULL);
        assert(strstr(out, "\"stroke_color\":[0.000,1.000,0.000,1.000]") != NULL);
        assert(strstr(out, "\"stroke_width\":3.50") != NULL);
        assert(strstr(out, "\"opacity\":0.80") != NULL);
        assert(sp_m10_fmt_path_fill_stroke(1, fc, 0, NULL, 2.0, 100, 0u, tiny, 12u) == -1);
    }

    printf("  [PASS] test_path_model_and_hit_testing\n");
}

static void test_shape_encoders(void)
{
    SpShapeSpec s;
    char out[1024];
    char tiny[24];
    int n;

    sp_m10_shape_init(&s);
    s.x = 10.5;
    s.y = 20.25;
    s.w = 120.0;
    s.h = 80.0;
    s.radius = 12.0;
    s.has_stroke = 1;
    s.stroke_width = 3.0;
    s.stroke_align = SP_M10_STROKE_INSIDE;
    s.stroke_opacity_pct = 75;
    s.opacity_pct = 90;
    strcpy(s.name, "Card\"1");

    n = sp_m10_fmt_shape_rect(&s, out, sizeof(out));
    assert(n > 0 && (size_t)n == strlen(out));
    assert(strstr(out, "\"cmd\":\"shape.addRect\"") != NULL);
    assert(strstr(out, "\"x\":10.50,\"y\":20.25,\"w\":120.00,\"h\":80.00,\"radius\":12.00") != NULL);
    assert(strstr(out, "\"stroke\":{\"width\":3.00,\"color\":[0.000,0.000,0.000,1.000],\"opacity\":0.75,\"align\":\"inside\"}") != NULL);
    assert(strstr(out, "\"opacity\":0.90") != NULL);
    assert(strstr(out, "\"name\":\"Card\\\"1\"") != NULL);
    assert(sp_m10_fmt_shape_rect(&s, tiny, sizeof(tiny)) == -1);

    /* Ellipse with null fill */
    s.has_fill = 0;
    s.has_stroke = 0;
    s.name[0] = '\0';
    n = sp_m10_fmt_shape_ellipse(&s, out, sizeof(out));
    assert(n > 0);
    assert(strstr(out, "\"cmd\":\"shape.addEllipse\"") != NULL);
    assert(strstr(out, "\"fill\":null") != NULL);
    assert(strstr(out, "\"stroke\"") == NULL);
    assert(sp_m10_fmt_shape_ellipse(&s, tiny, sizeof(tiny)) == -1);

    /* Polygon */
    s.has_fill = 1;
    s.sides = 6;
    s.star_ratio_pct = 50;
    s.corner_radius = 4.0;
    n = sp_m10_fmt_shape_polygon(&s, out, sizeof(out));
    assert(n > 0);
    assert(strstr(out, "\"cmd\":\"shape.addPolygon\"") != NULL);
    assert(strstr(out, "\"sides\":6,\"star_ratio\":0.50,\"corner_radius\":4.00") != NULL);
    assert(sp_m10_fmt_shape_polygon(&s, tiny, sizeof(tiny)) == -1);

    /* Line */
    s.x1 = 0.0;
    s.y1 = 5.0;
    s.x2 = 200.0;
    s.y2 = 95.0;
    s.weight = 4.5;
    n = sp_m10_fmt_shape_line(&s, out, sizeof(out));
    assert(n > 0);
    assert(strstr(out, "\"cmd\":\"shape.addLine\"") != NULL);
    assert(strstr(out, "\"x1\":0.00,\"y1\":5.00,\"x2\":200.00,\"y2\":95.00,\"weight\":4.50") != NULL);
    assert(sp_m10_fmt_shape_line(&s, tiny, sizeof(tiny)) == -1);

    /* Non-finite and > 65536 rejection across all 4 shapes */
    s.x = (double)NAN;
    assert(sp_m10_fmt_shape_rect(&s, out, sizeof(out)) == -1);
    assert(sp_m10_fmt_shape_ellipse(&s, out, sizeof(out)) == -1);
    assert(sp_m10_fmt_shape_polygon(&s, out, sizeof(out)) == -1);
    s.x = 10.0;
    s.w = 65537.0;
    assert(sp_m10_fmt_shape_rect(&s, out, sizeof(out)) == -1);
    s.w = 10.0;
    s.x2 = -65537.0;
    assert(sp_m10_fmt_shape_line(&s, out, sizeof(out)) == -1);
    s.x2 = 10.0;
    s.weight = (double)INFINITY;
    assert(sp_m10_fmt_shape_line(&s, out, sizeof(out)) == -1);

    printf("  [PASS] test_shape_encoders\n");
}

static void test_adjustment_layers(void)
{
    static const char *const kWantKeys[SP_ADJ_COUNT] = {
        "levels", "curves", "hueSaturation", "colorBalance",
        "brightnessContrast", "invert", "posterize", "threshold",
        "exposure", "vibrance", "blackWhite", "photoFilter",
        "channelMixer", "gradientMap", "selectiveColor"
    };
    char out[1024];
    char tiny[20];
    int i, n;

    for (i = 0; i < SP_ADJ_COUNT; ++i) {
        assert(strcmp(sp_m10_adj_kind_key((SpAdjLayerKind)i), kWantKeys[i]) == 0);
        assert(sp_m10_adj_kind_label((SpAdjLayerKind)i)[0] != '\0');
        n = sp_m10_fmt_add_adjustment((SpAdjLayerKind)i, NULL, out, sizeof(out));
        assert(n > 0 && (size_t)n == strlen(out));
        assert(strstr(out, "\"cmd\":\"layer.addAdjustment\"") != NULL);
        assert(strstr(out, kWantKeys[i]) != NULL);
        assert(strstr(out, sp_m10_adj_default_params((SpAdjLayerKind)i)) != NULL);
    }

    assert(strcmp(sp_m10_adj_kind_key(SP_ADJ_COUNT), "") == 0);
    assert(sp_m10_fmt_add_adjustment(SP_ADJ_COUNT, NULL, out, sizeof(out)) == -1);

    /* Custom params JSON + edit */
    n = sp_m10_fmt_add_adjustment(SP_ADJ_BRIGHTNESS_CONTRAST,
                                  "{\"brightness\":25,\"contrast\":-10}",
                                  out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"layer.addAdjustment\",\"params\":{"
                       "\"kind\":\"brightnessContrast\","
                       "\"params\":{\"brightness\":25,\"contrast\":-10}}}") == 0);

    n = sp_m10_fmt_edit_adjustment(17u, SP_ADJ_POSTERIZE, "{\"levels\":6}", out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"layer.editAdjustment\",\"params\":{"
                       "\"layer_id\":17,\"kind\":\"posterize\","
                       "\"params\":{\"levels\":6}}}") == 0);

    n = sp_m10_fmt_edit_adjustment(0u, SP_ADJ_INVERT, NULL, out, sizeof(out));
    assert(n > 0);
    assert(strcmp(out, "{\"cmd\":\"layer.editAdjustment\",\"params\":{"
                       "\"kind\":\"invert\",\"params\":{}}}") == 0);

    /* Invalid JSON params (including escaped NUL) rejected */
    assert(sp_m10_fmt_add_adjustment(SP_ADJ_LEVELS, "{bad", out, sizeof(out)) == -1);
    assert(sp_m10_fmt_add_adjustment(SP_ADJ_LEVELS, "[1,2]", out, sizeof(out)) == -1);
    assert(sp_m10_fmt_add_adjustment(SP_ADJ_LEVELS, "{\"k\":\"a\\u0000b\"}", out, sizeof(out)) == -1);
    assert(sp_m10_fmt_edit_adjustment(1u, SP_ADJ_LEVELS, "{\"k\":\"\\u0000\"}", out, sizeof(out)) == -1);
    assert(sp_m10_fmt_edit_adjustment(1u, SP_ADJ_LEVELS, "{}", tiny, sizeof(tiny)) == -1);

    printf("  [PASS] test_adjustment_layers\n");
}

static void test_actions_model_and_encoders(void)
{
    SpActionsModel m;
    char out[2048];
    char tiny[20];
    int n, i;
    const char *list_reply =
        "{\"recording\":false,\"count\":2,\"truncated\":false,\"steps\":["
        "{\"cmd\":\"image.adjustments.invert\",\"params\":{}},"
        "{\"cmd\":\"filter.blur.gaussianBlur\",\"params\":{\"radius\":3.5}}"
        "]}";
    const char *rec_stop_reply = "{\"recording\":false,\"steps\":2}";
    const char *rec_start_reply = "{\"recording\":true,\"steps\":2}";

    sp_m10_actions_init(&m);
    assert(m.recording == 0 && m.selected == -1 && m.step_count == 0);

    n = sp_m10_fmt_action_record_start(0, out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"action.recordStart\",\"params\":{\"append\":false}}") == 0);
    n = sp_m10_fmt_action_record_start(1, out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"action.recordStart\",\"params\":{\"append\":true}}") == 0);
    n = sp_m10_fmt_action_record_stop(out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"action.recordStop\",\"params\":{}}") == 0);
    n = sp_m10_fmt_action_list(out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"action.list\",\"params\":{}}") == 0);
    assert(sp_m10_fmt_action_list(tiny, sizeof(tiny)) == -1);

    /* Parse action.recordStart & action.recordStop (integer "steps") */
    assert(sp_m10_actions_parse_reply(&m, rec_start_reply, strlen(rec_start_reply)) == 0);
    assert(m.recording == 1 && m.reported_count == 2);
    assert(sp_m10_actions_parse_reply(&m, rec_stop_reply, strlen(rec_stop_reply)) == 0);
    assert(m.recording == 0 && m.reported_count == 2);

    /* Parse action.list (array "steps") */
    assert(sp_m10_actions_parse_reply(&m, list_reply, strlen(list_reply)) == 0);
    assert(m.recording == 0 && m.step_count == 2 && m.reported_count == 2 && m.truncated == 0);
    assert(strcmp(m.steps[0].cmd, "image.adjustments.invert") == 0);
    assert(strcmp(m.steps[0].label, "invert") == 0);
    assert(strcmp(m.steps[0].params_json, "{}") == 0);
    assert(strcmp(m.steps[1].cmd, "filter.blur.gaussianBlur") == 0);
    assert(strcmp(m.steps[1].params_json, "{\"radius\":3.5}") == 0);

    /* Encode action.play */
    n = sp_m10_fmt_action_play(&m, out, sizeof(out));
    assert(n > 0 && (size_t)n == strlen(out));
    assert(strcmp(out, "{\"cmd\":\"action.play\",\"params\":{\"steps\":["
                       "{\"cmd\":\"image.adjustments.invert\",\"params\":{}},"
                       "{\"cmd\":\"filter.blur.gaussianBlur\",\"params\":{\"radius\":3.5}}]}}") == 0);
    assert(sp_m10_fmt_action_play(&m, tiny, sizeof(tiny)) == -1);

    /* Delete step updates count and selection */
    m.selected = 1;
    assert(sp_m10_actions_delete_step(&m, 0) == 0);
    assert(m.step_count == 1 && m.selected == 0);
    assert(strcmp(m.steps[0].cmd, "filter.blur.gaussianBlur") == 0);
    assert(sp_m10_actions_delete_step(&m, 5) == -1);

    /* Reject nested action.* and document.new in action.play */
    strcpy(m.steps[0].cmd, "action.play");
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);
    strcpy(m.steps[0].cmd, "action.recordStart");
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);
    strcpy(m.steps[0].cmd, "document.new");
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);

    /* Reject step_count > 64 */
    m.step_count = SP_M10_MAX_ACTION_STEPS + 1;
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);

    /* Parse > 64 steps sets truncated=1 and clamps step_count to 64 */
    {
        char big[4096];
        size_t pos = 0u;
        pos += (size_t)snprintf(big + pos, sizeof(big) - pos,
                                "{\"recording\":false,\"count\":66,\"steps\":[");
        for (i = 0; i < 66; ++i) {
            if (i > 0) big[pos++] = ',';
            pos += (size_t)snprintf(big + pos, sizeof(big) - pos,
                                    "{\"cmd\":\"edit.clear\",\"params\":{}}");
        }
        pos += (size_t)snprintf(big + pos, sizeof(big) - pos, "]}");
        assert(sp_m10_actions_parse_reply(&m, big, pos) == 0);
        assert(m.step_count == SP_M10_MAX_ACTION_STEPS);
        assert(m.reported_count == 66);
        assert(m.truncated == 1);
    }

    /* Malformed JSON & escaped NUL rejected atomically without wiping existing steps */
    {
        const char *good = "{\"recording\":false,\"steps\":[{\"cmd\":\"edit.clear\",\"params\":{}}]}";
        const char *no_cmd = "{\"steps\":[{\"params\":{}}]}";
        const char *nul_cmd = "{\"steps\":[{\"cmd\":\"acti\\u0000on.play\",\"params\":{}}]}";
        const char *nul_param = "{\"steps\":[{\"cmd\":\"edit.clear\",\"params\":{\"x\":\"a\\u0000b\"}}]}";
        assert(sp_m10_actions_parse_reply(&m, good, strlen(good)) == 0);
        assert(m.step_count == 1 && m.reported_count == 1);
        assert(sp_m10_actions_parse_reply(&m, "{bad", 4u) == -1);
        assert(sp_m10_actions_parse_reply(&m, no_cmd, strlen(no_cmd)) == -1);
        assert(sp_m10_actions_parse_reply(&m, nul_cmd, strlen(nul_cmd)) == -1);
        assert(sp_m10_actions_parse_reply(&m, nul_param, strlen(nul_param)) == -1);
        assert(m.step_count == 1 && strcmp(m.steps[0].cmd, "edit.clear") == 0);
    }

    /* action.play rejects escaped NUL and non-object params_json, normalizes "null" -> {} */
    strcpy(m.steps[0].params_json, "{\"x\":\"a\\u0000b\"}");
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);
    strcpy(m.steps[0].params_json, "[1,2]");
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);
    strcpy(m.steps[0].params_json, "123");
    assert(sp_m10_fmt_action_play(&m, out, sizeof(out)) == -1);
    strcpy(m.steps[0].params_json, "null");
    n = sp_m10_fmt_action_play(&m, out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"action.play\",\"params\":{\"steps\":[{\"cmd\":\"edit.clear\",\"params\":{}}]}}") == 0);

    sp_m10_actions_clear(&m);
    assert(m.step_count == 0 && m.reported_count == 0 && m.selected == -1);
    n = sp_m10_fmt_action_play(&m, out, sizeof(out));
    assert(n > 0 && strcmp(out, "{\"cmd\":\"action.play\",\"params\":{\"steps\":[]}}") == 0);

    printf("  [PASS] test_actions_model_and_encoders\n");
}

int main(void)
{
    printf("SheepPhoto M10 models & encoders unit tests:\n");
    test_path_model_and_hit_testing();
    test_shape_encoders();
    test_adjustment_layers();
    test_actions_model_and_encoders();
    printf("ALL PASSED\n");
    return 0;
}
