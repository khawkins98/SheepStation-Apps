#include "typecheck_core.h"

#include <stdio.h>
#include <string.h>

size_t tc_ref_transform(uint32_t op, const uint8_t *in, size_t in_len, char *out, size_t out_cap)
{
    size_t i;
    if (!out || out_cap == 0) {
        return 0;
    }
    if (op == TC_APP_OP_UPPER) {
        if (in_len + 1 > out_cap) return 0;
        for (i = 0; i < in_len; i++) {
            uint8_t b = in[i];
            out[i] = (char)((b >= 'a' && b <= 'z') ? (b - 32u) : b);
        }
        out[in_len] = '\0';
        return in_len;
    }
    if (op == TC_APP_OP_REVERSE) {
        if (in_len + 1 > out_cap) return 0;
        for (i = 0; i < in_len; i++) {
            out[i] = (char)in[in_len - 1u - i];
        }
        out[in_len] = '\0';
        return in_len;
    }
    if (op == TC_APP_OP_STATS) {
        unsigned long words = 0u;
        unsigned long vowels = 0u;
        int in_word = 0;
        uint32_t fnv = SheepHybridFnv1a32(in, in_len);
        int n;
        for (i = 0; i < in_len; i++) {
            uint8_t b = in[i];
            int is_space = (b == 0x20u || b == 0x09u || b == 0x0Au || b == 0x0Du);
            if (is_space) {
                in_word = 0;
            } else if (!in_word) {
                words++;
                in_word = 1;
            }
            {
                uint8_t low = (uint8_t)(b | 0x20u);
                if (low == 'a' || low == 'e' || low == 'i' || low == 'o' || low == 'u') {
                    vowels++;
                }
            }
        }
        n = snprintf(
            out, out_cap, "LEN=%lu WORDS=%lu VOWELS=%lu FNV=%08lx",
            (unsigned long)in_len, words, vowels, (unsigned long)fnv);
        if (n < 0 || (size_t)n >= out_cap) return 0;
        return (size_t)n;
    }
    return 0;
}

const char *tc_op_label(uint32_t op_idx)
{
    switch (op_idx) {
        case 0u: return "UPPER";
        case 1u: return "REVERSE";
        case 2u: return "STATS";
        default: return "UNKNOWN";
    }
}

void tc_session_close(tc_session *s, const SheepHybridTransport *tr)
{
    if (!s) {
        return;
    }
    SheepHybridClose(&s->hybrid, tr);
}

static void finish_with(
    tc_session *s,
    const SheepHybridTransport *tr,
    const char *overall,
    const char *detail,
    int ok)
{
    char detail_copy[sizeof(s->detail_str)];
    snprintf(detail_copy, sizeof(detail_copy), "%s", detail ? detail : "");
    SheepHybridClose(&s->hybrid, tr);
    s->elapsed_ticks = (tr && tr->ticks) ? (tr->ticks(tr->user) - s->start_ticks) : 0u;
    snprintf(s->overall_str, sizeof(s->overall_str), "%s", overall);
    snprintf(s->detail_str, sizeof(s->detail_str), "%s", detail_copy);
    s->overall_ok = ok;
    s->state = TC_ST_DONE;
}

void tc_session_reset(tc_session *s, const SheepHybridTransport *tr)
{
    uint32_t saved_sel = s->selected_op_idx;
    uint32_t i;

    SheepHybridClose(&s->hybrid, tr);
    memset(s, 0, sizeof(*s));
    s->selected_op_idx = (saved_sel < TC_APP_OP_COUNT) ? saved_sel : 0u;
    snprintf(s->session_str, sizeof(s->session_str), "N/A");
    snprintf(s->overall_str, sizeof(s->overall_str), "RUNNING");
    snprintf(s->detail_str, sizeof(s->detail_str), "Discovering 1.0 broker...");
    for (i = 0; i < TC_APP_OP_COUNT; i++) {
        snprintf(s->op_out[i], sizeof(s->op_out[i]), "(pending)");
    }
    s->start_ticks = (tr && tr->ticks) ? tr->ticks(tr->user) : 0u;

    if (!SheepHybridDiscover(&s->hybrid, tr, SH_CAP_DISCOVERY)) {
        finish_with(s, tr, s->hybrid.status_str, s->hybrid.detail_str, 0);
        return;
    }
    if (!SheepHybridOpen(&s->hybrid, tr, 0u)) {
        finish_with(s, tr, s->hybrid.status_str, s->hybrid.detail_str, 0);
        return;
    }
    SheepHybridHexLower(s->hybrid.manifest.payload_sha256, 8, s->pkg_hex);
    snprintf(s->detail_str, sizeof(s->detail_str), "%s", s->hybrid.detail_str);
    s->state = TC_ST_OPENING;
}

void tc_session_cycle(tc_session *s)
{
    s->selected_op_idx = (s->selected_op_idx + 1u) % TC_APP_OP_COUNT;
}

static void step_opening(tc_session *s, const SheepHybridTransport *tr)
{
    (void)SheepHybridStep(&s->hybrid, tr);
    if (s->hybrid.session_id != 0u) {
        snprintf(s->session_str, sizeof(s->session_str), "%lu / %lu",
                 (unsigned long)s->hybrid.session_id,
                 (unsigned long)s->hybrid.session_gen);
    }
    if (s->hybrid.state == SH_STATE_READY) {
        s->active_op_idx = 0u;
        s->doc_rev = 0u;
        s->state = TC_ST_SUBMIT;
        snprintf(s->detail_str, sizeof(s->detail_str), "Worker ready; submitting transforms...");
    } else if (s->hybrid.state == SH_STATE_FAILED) {
        finish_with(s, tr, s->hybrid.status_str, s->hybrid.detail_str, 0);
    } else {
        snprintf(s->detail_str, sizeof(s->detail_str), "%s", s->hybrid.detail_str);
    }
}

static void step_submit(tc_session *s, const SheepHybridTransport *tr)
{
    uint32_t app_op = s->active_op_idx + 1u;
    uint32_t req_id = 0u;

    memcpy(s->req_buf, TC_INPUT_TEXT, TC_INPUT_LEN);
    /* Broker starts doc_revs[doc_handle] at 0 and rejects non-zero mismatches with STALE_REV. */
    if (!SheepHybridSubmit(
            &s->hybrid, tr, TC_DOC_HANDLE, s->doc_rev, app_op,
            (uint32_t)(uintptr_t)s->req_buf, TC_INPUT_LEN, &req_id)) {
        finish_with(s, tr, s->hybrid.status_str, "SUBMIT rejected", 0);
        return;
    }
    s->active_req_id = req_id;
    s->wait_start_ticks = tr->ticks ? tr->ticks(tr->user) : 0u;
    s->state = TC_ST_WAIT_REPLY;
    snprintf(s->detail_str, sizeof(s->detail_str), "Waiting for %s reply...", tc_op_label(s->active_op_idx));
}

static void step_wait_reply(tc_session *s, const SheepHybridTransport *tr)
{
    SheepHybridReply rep;
    uint32_t idx = s->active_op_idx;
    uint32_t app_op;

    if (idx >= TC_APP_OP_COUNT) {
        finish_with(s, tr, "FAIL", "Invalid op index", 0);
        return;
    }
    app_op = idx + 1u;

    if (!SheepHybridPoll(
            &s->hybrid, tr, (uint32_t)(uintptr_t)s->hybrid.chunk_buf, SH_MAX_CHUNK, &rep)) {
        finish_with(s, tr, "INTERNAL", "Trap failed in POLL", 0);
        return;
    }
    if (rep.is_error) {
        if (rep.code == SH_ERR_NO_DATA) {
            uint32_t now = tr->ticks ? tr->ticks(tr->user) : 0u;
            if ((uint32_t)(now - s->wait_start_ticks) >= SH_DEFAULT_REPLY_TIMEOUT_TICKS) {
                finish_with(s, tr, "TIMEOUT", "Timed out waiting for reply", 0);
            }
            return;
        }
        finish_with(s, tr, SheepHybridErrorName(rep.code), "POLL error", 0);
        return;
    }
    if (rep.ok && rep.code == SH_EVT_JOB_REPLY) {
        char expected[TC_OUT_LINE_CAP];
        size_t exp_len = tc_ref_transform(
            app_op, (const uint8_t *)TC_INPUT_TEXT, TC_INPUT_LEN, expected, sizeof(expected));
        size_t copy_len = (rep.d3 < (TC_OUT_LINE_CAP - 1u)) ? (size_t)rep.d3 : (TC_OUT_LINE_CAP - 1u);

        if (rep.d1 != s->active_req_id) {
            finish_with(s, tr, "FAIL", "Reply request_id mismatch", 0);
            return;
        }
        memcpy(s->op_out[idx], s->hybrid.chunk_buf, copy_len);
        s->op_out[idx][copy_len] = '\0';

        if (rep.d3 != (uint32_t)exp_len || memcmp(s->hybrid.chunk_buf, expected, exp_len) != 0) {
            char msg[sizeof(s->detail_str)];
            snprintf(msg, sizeof(msg), "%s output mismatch", tc_op_label(idx));
            finish_with(s, tr, "FAIL", msg, 0);
            return;
        }
        s->doc_rev = (rep.d2 != 0u) ? rep.d2 : (s->doc_rev + 1u);
        s->op_ok[idx] = 1;
        if (idx + 1u < TC_APP_OP_COUNT) {
            s->active_op_idx = idx + 1u;
            s->state = TC_ST_SUBMIT;
            snprintf(s->detail_str, sizeof(s->detail_str), "Running %s...", tc_op_label(s->active_op_idx));
        } else {
            finish_with(s, tr, "PASS", s->hybrid.manifest.package_id, 1);
        }
        return;
    }
    if (rep.ok && rep.code == SH_EVT_JOB_ERROR) {
        finish_with(s, tr, SheepHybridErrorName((uint16_t)rep.d2), "Worker returned error", 0);
        return;
    }
    if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
        finish_with(s, tr, "EXITED", "Session closed by host", 0);
    }
}

unsigned tc_session_step(tc_session *s, const SheepHybridTransport *tr)
{
    switch (s->state) {
        case TC_ST_IDLE:
            tc_session_reset(s, tr);
            return 1u;
        case TC_ST_OPENING:
            step_opening(s, tr);
            return SheepHybridIdleDelayTicks(&s->hybrid, 0);
        case TC_ST_SUBMIT:
            step_submit(s, tr);
            return 1u;
        case TC_ST_WAIT_REPLY:
            step_wait_reply(s, tr);
            return SheepHybridIdleDelayTicks(&s->hybrid, 1);
        case TC_ST_DONE:
        default:
            return SheepHybridIdleDelayTicks(&s->hybrid, 0);
    }
}
