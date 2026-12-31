#ifndef TYPECHECK_CORE_H
#define TYPECHECK_CORE_H

#include "SheepHybrid.h"

#ifdef __cplusplus
extern "C" {
#endif

/* TypeCheck application ops (plain bounded byte replies; transport in kit/SheepHybrid). */
#define TC_APP_OP_UPPER       1u
#define TC_APP_OP_REVERSE     2u
#define TC_APP_OP_STATS       3u
#define TC_APP_OP_COUNT       3u
#define TC_DOC_HANDLE         1u
#define TC_INPUT_TEXT         "Classic Mac OS 9 Hybrid Text 2026"
#define TC_INPUT_LEN          33u
#define TC_OUT_LINE_CAP       96u

typedef enum {
    TC_ST_IDLE = 0,
    TC_ST_OPENING,
    TC_ST_SUBMIT,
    TC_ST_WAIT_REPLY,
    TC_ST_DONE
} tc_state;

typedef struct {
    tc_state state;
    SheepHybridSession hybrid;
    uint32_t active_req_id;
    uint32_t active_op_idx; /* 0..2 => op 1..3 */
    uint32_t doc_rev;       /* tracks broker doc_revs[TC_DOC_HANDLE], starts at 0 */
    uint32_t selected_op_idx;
    int op_ok[TC_APP_OP_COUNT];
    char op_out[TC_APP_OP_COUNT][TC_OUT_LINE_CAP];
    uint32_t start_ticks;
    uint32_t wait_start_ticks;
    uint32_t elapsed_ticks;
    uint8_t req_buf[TC_INPUT_LEN];
    char pkg_hex[17];
    char session_str[36];
    char overall_str[24];
    char detail_str[72];
    int overall_ok;
} tc_session;

/* Reference text transforms matching the TypeCheck 1.0 Wasm module byte-for-byte. */
size_t tc_ref_transform(uint32_t op, const uint8_t *in, size_t in_len, char *out, size_t out_cap);
const char *tc_op_label(uint32_t op_idx);

/* Cooperative session state machine backed by SheepHybridSession. */
void tc_session_reset(tc_session *s, const SheepHybridTransport *tr);
unsigned tc_session_step(tc_session *s, const SheepHybridTransport *tr);
void tc_session_cycle(tc_session *s);
void tc_session_close(tc_session *s, const SheepHybridTransport *tr);

#ifdef __cplusplus
}
#endif

#endif /* TYPECHECK_CORE_H */
