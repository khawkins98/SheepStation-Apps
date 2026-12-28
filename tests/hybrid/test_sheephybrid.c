#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "SheepHybrid.h"

typedef struct {
    int absent;
    int bad_key;
    int trap_calls;
    int proto_minor;
    int open_ready_pending;
    int reply_pending;
    int stale_tiles_left;
    int valid_tile_pending;
    int ack_count;
    uint32_t last_ack_vp;
    uint32_t last_ack_seq;
    uint32_t last_vp_gen;
    uint32_t pending_req;
    uint32_t ticks;
    uint32_t fork_pos;
    uint32_t fork_len;
    uint8_t fork_data[512];
    uint8_t manifest[SH_MANIFEST_LEN];
    uint8_t *last_reply_dst;

    /* Streaming 1.0 fake broker state */
    int inject_upload_busy_once;
    int inject_credit_after_busy;
    int inject_grant_busy_once;
    int inject_bad_dl_sha_echo;
    int inject_short_dl_sha_len;
    int inject_over_credits_begin;
    uint32_t stream_id;
    uint32_t stream_dir;
    uint32_t stream_credits;
    uint32_t stream_bytes;
    uint32_t stream_seq;
    uint32_t stream_doc_handle;
    int stream_commit_reply_pending;
    int stream_credit_event_pending;
    int emit_per_chunk_credits;
    int delay_credit_flush_to_commit;
    int queued_upload_credits;
    int pending_deferred_credits;
    int total_credit_events_polled;
    int stream_dl_credit_evt_pending;
    int stream_dl_chunks_left;
    int stream_dl_window;
    uint32_t stream_dl_offset;
    uint32_t stream_dl_seq;
    uint32_t stream_dl_total;
    uint32_t stream_dl_delivered;
    uint8_t stream_dl_data[128];
    uint8_t stream_up_data[128];
    uint8_t stream_last_sha[32];
    int stream_sha_seen;
    int stream_cancelled;
    uint32_t last_grant_credits;
    const uint8_t *last_upload_chunk_ptr;
    const uint8_t *last_commit_sha_ptr;
    uint8_t *last_dl_poll_dst;
    uint8_t *last_dl_commit_echo_dst;
    uint8_t *last_upload_resp_dst;

    /* 1.1 surface + diagnostics fake broker state */
    uint32_t surf_gen;
    uint32_t surf_w;
    uint32_t surf_h;
    uint32_t surf_seq;
    int inject_surf_err;
    int inject_acq_nodata;
    uint8_t *last_surf_dst;
    uint16_t diag_code;
    char diag_msg[SH_MAX_DIAG_ERR_BYTES];
    char *last_diag_dst;
    uint32_t last_diag_cap_seen;

    /* Interleaved event queue for SheepHybridPump / *_Ex tests */
    int use_evt_queue;
    int evt_q_head;
    int evt_q_tail;
    struct {
        uint16_t code;
        uint32_t d1;
        uint32_t d2;
        uint32_t d3;
        uint8_t data[32];
        const uint8_t *ext_data;
    } evt_q[16];
    uint8_t *last_poll_dst;
} FakeEnv;

static int fake_gestalt(void *user, uint32_t sel, uint32_t *out)
{
    FakeEnv *e = (FakeEnv *)user;
    uint32_t proto = e->proto_minor ? 0x53480101u : SH_GESTALT_PROTO_VAL;
    uint32_t caps = e->proto_minor ? 0x4859003Fu : SH_GESTALT_CAPS_VAL;
    uint32_t check = proto ^ caps ^ SH_CHECK_SALT;
    if (e->absent) return -5551;
    if (sel == SH_GESTALT_PROTO) { *out = proto; return 0; }
    if (sel == SH_GESTALT_CAPS)  { *out = caps;  return 0; }
    if (sel == SH_GESTALT_CHECK) {
        *out = e->bad_key ? (check ^ 1u) : check;
        return 0;
    }
    return -5551;
}

static int fake_read_manifest(void *user, uint8_t out_buf[SH_MANIFEST_LEN])
{
    memcpy(out_buf, ((FakeEnv *)user)->manifest, SH_MANIFEST_LEN);
    return 0;
}

static int fake_open_fork(void *user, uint32_t *out_eof)
{
    FakeEnv *e = (FakeEnv *)user;
    e->fork_pos = 0u;
    *out_eof = e->fork_len;
    return 0;
}

static int fake_seek_fork(void *user, uint32_t offset)
{
    FakeEnv *e = (FakeEnv *)user;
    if (offset > e->fork_len) return -1;
    e->fork_pos = offset;
    return 0;
}

static int fake_read_fork(void *user, uint8_t *dst, uint32_t want, uint32_t *out_got)
{
    FakeEnv *e = (FakeEnv *)user;
    if (e->fork_pos + want > e->fork_len) return -1;
    memcpy(dst, e->fork_data + e->fork_pos, want);
    e->fork_pos += want;
    *out_got = want;
    return 0;
}

static void fake_close_fork(void *user) { (void)user; }
static uint32_t fake_ticks(void *user) { return ((FakeEnv *)user)->ticks; }

static int fake_trap(void *user, const uint8_t *pstr, uint32_t regs[4])
{
    FakeEnv *e = (FakeEnv *)user;
    SheepHybridFrameHeader hdr;
    SheepHybridFrameStatus st;

    e->trap_calls++;
    st = SheepHybridValidateFrame(pstr + 1, pstr[0],
                                  (SheepHybridReadBE16(pstr + 19) == SH_OP_HELLO) ? 1u : 7u,
                                  &hdr);
    assert(st == SH_FRAME_VALID);
    regs[0] = SH_REPLY_OK_TAG;
    regs[1] = regs[2] = regs[3] = 0u;

    switch (hdr.op) {
        case SH_OP_HELLO:
            regs[0] = SH_REPLY_OK_TAG | (e->proto_minor ? SH_CAPS_V11 : SH_CAPS_V10);
            regs[1] = 0x00010000u | (uint32_t)e->proto_minor;
            regs[2] = 7u;
            regs[3] = SH_MAX_CHUNK;
            return 1;
        case SH_OP_OPEN_BEGIN:
            regs[1] = 5u;
            regs[2] = 9u;
            regs[3] = SH_MAX_CHUNK;
            return 1;
        case SH_OP_OPEN_CHUNK:
            return 1;
        case SH_OP_OPEN_COMMIT:
            e->open_ready_pending = 1;
            return 1;
        case SH_OP_VIEWPORT_OPEN:
            e->last_vp_gen = 11u;
            regs[1] = 11u;
            regs[2] = 2u;
            return 1;
        case SH_OP_SUBMIT:
            e->pending_req = hdr.request_id;
            e->reply_pending = 1;
            regs[1] = hdr.request_id;
            return 1;
        case SH_OP_RENDER_TILE:
            e->valid_tile_pending = 1;
            regs[1] = hdr.request_id;
            regs[2] = hdr.viewport_gen;
            return 1;
        case SH_OP_TILE_ACK:
            e->ack_count++;
            e->last_ack_vp = SheepHybridReadBE32(pstr + 55);
            e->last_ack_seq = SheepHybridReadBE32(pstr + 59);
            return 1;
        case SH_OP_STREAM_BEGIN: {
            uint32_t total = SheepHybridReadBE32(pstr + 59);
            uint32_t meta_len = SheepHybridReadBE32(pstr + 67);
            assert(meta_len <= SH_MAX_STREAM_META_BYTES);
            e->stream_id = (hdr.flags == 0u) ? 41u : 52u;
            e->stream_dir = hdr.flags;
            e->stream_doc_handle = hdr.doc_handle;
            e->stream_seq = 0u;
            e->stream_bytes = 0u;
            e->stream_cancelled = 0;
            e->stream_commit_reply_pending = 0;
            e->stream_credit_event_pending = 0;
            if (hdr.flags == SH_STREAM_FLAG_DOWNLOAD) {
                assert(total == 0u);
                e->stream_credits = SH_STREAM_MAX_CREDITS;
                e->stream_dl_credit_evt_pending = 1;
                e->stream_dl_offset = 0u;
                e->stream_dl_seq = 0u;
                e->stream_dl_delivered = 0u;
                e->stream_dl_window = 0;
                e->stream_dl_chunks_left = 3;
            } else {
                e->stream_dl_credit_evt_pending = 0;
                e->stream_dl_chunks_left = 0;
                e->total_credit_events_polled = 0;
                if (e->emit_per_chunk_credits) {
                    e->stream_credits = SH_STREAM_MAX_CREDITS;
                    e->queued_upload_credits = e->delay_credit_flush_to_commit ? 0 : 1;
                    e->pending_deferred_credits = e->delay_credit_flush_to_commit ? 1 : 0;
                } else {
                    e->stream_credits = 1u; /* force credit wait after 1 chunk */
                    e->queued_upload_credits = 0;
                    e->pending_deferred_credits = 0;
                }
            }
            regs[1] = e->stream_id;
            regs[2] = e->inject_over_credits_begin ? 99u : e->stream_credits;
            regs[3] = SH_MAX_CHUNK;
            return 1;
        }
        case SH_OP_STREAM_CHUNK: {
            uint32_t sid = SheepHybridReadBE32(pstr + 55);
            uint32_t seq = SheepHybridReadBE32(pstr + 59);
            uint32_t baddr = SheepHybridReadBE32(pstr + 63);
            uint32_t clen = SheepHybridReadBE32(pstr + 67);
            assert(sid == e->stream_id);
            if (hdr.flags == SH_STREAM_FLAG_DOWNLOAD) {
                assert(baddr == 0u && clen == 0u);
                assert(seq >= 1u && seq <= SH_STREAM_MAX_CREDITS);
                if (e->inject_grant_busy_once) {
                    e->inject_grant_busy_once = 0;
                    regs[0] = SH_REPLY_ERR_TAG | SH_ERR_BUSY;
                    return 1;
                }
                e->last_grant_credits = seq;
                e->stream_credits = seq;
                regs[1] = sid;
                regs[2] = e->stream_credits;
                regs[3] = e->stream_dl_delivered;
                return 1;
            }
            if (e->inject_upload_busy_once) {
                e->inject_upload_busy_once = 0;
                e->inject_credit_after_busy = 1;
                e->stream_credit_event_pending = 1;
                regs[0] = SH_REPLY_ERR_TAG | SH_ERR_BUSY;
                return 1;
            }
            assert(seq == e->stream_seq);
            assert(clen >= 1u && clen <= SH_MAX_CHUNK);
            if (e->last_upload_chunk_ptr && e->stream_bytes + clen <= sizeof(e->stream_up_data)) {
                memcpy(e->stream_up_data + e->stream_bytes, e->last_upload_chunk_ptr, clen);
            }
            e->stream_bytes += clen;
            e->stream_seq++;
            if (e->emit_per_chunk_credits) {
                /* Mirror real 0.4 broker: credit refills to SH_STREAM_MAX_CREDITS + 1 queued evt/chunk. */
                if (e->delay_credit_flush_to_commit) {
                    e->pending_deferred_credits++;
                } else {
                    e->queued_upload_credits++;
                }
                e->stream_credits = SH_STREAM_MAX_CREDITS;
            } else if (e->stream_credits > 0u) {
                e->stream_credits--;
            }
            regs[1] = sid;
            regs[2] = e->stream_credits;
            regs[3] = e->stream_bytes;
            return 1;
        }
        case SH_OP_STREAM_COMMIT: {
            uint32_t sid = SheepHybridReadBE32(pstr + 55);
            assert(sid == e->stream_id);
            assert(hdr.doc_handle == e->stream_doc_handle);
            e->stream_sha_seen = 0;
            if (e->last_commit_sha_ptr) {
                memcpy(e->stream_last_sha, e->last_commit_sha_ptr, 32u);
                e->stream_sha_seen = 1;
            }
            if (e->emit_per_chunk_credits && e->delay_credit_flush_to_commit) {
                e->queued_upload_credits += e->pending_deferred_credits;
                e->pending_deferred_credits = 0;
            }
            e->stream_commit_reply_pending = 1;
            regs[1] = sid;
            regs[2] = (hdr.flags == SH_STREAM_FLAG_DOWNLOAD) ? e->stream_dl_total : e->stream_bytes;
            return 1;
        }
        case SH_OP_CANCEL: {
            uint32_t target = SheepHybridReadBE32(pstr + 55);
            if (target == e->stream_id && e->stream_id != 0u) {
                e->stream_cancelled = 1;
                e->stream_id = 0u;
            }
            regs[1] = target;
            regs[2] = 1u;
            return 1;
        }
        case SH_OP_POLL:
            if (e->use_evt_queue && e->evt_q_head < e->evt_q_tail) {
                int idx = e->evt_q_head++;
                uint32_t out_cap = SheepHybridReadBE32(pstr + 59);
                if (e->evt_q[idx].d3 > 0u && e->last_poll_dst) {
                    const uint8_t *src = e->evt_q[idx].ext_data
                        ? e->evt_q[idx].ext_data
                        : e->evt_q[idx].data;
                    if (e->evt_q[idx].d3 <= out_cap) {
                        memcpy(e->last_poll_dst, src, e->evt_q[idx].d3);
                    }
                }
                regs[0] = SH_REPLY_OK_TAG | e->evt_q[idx].code;
                regs[1] = e->evt_q[idx].d1;
                regs[2] = e->evt_q[idx].d2;
                regs[3] = e->evt_q[idx].d3;
                return 1;
            }
            if (e->open_ready_pending) {
                e->open_ready_pending = 0;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_OPEN_READY;
                regs[1] = 5u;
                regs[2] = e->proto_minor ? SH_ABI_VERSION_V11 : SH_MODULE_ABI_VER;
                return 1;
            }
            if (e->stream_credit_event_pending) {
                e->stream_credit_event_pending = 0;
                e->stream_credits = 2u;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_STREAM_CREDIT;
                regs[1] = e->stream_id;
                regs[2] = 2u;
                return 1;
            }
            if (e->queued_upload_credits > 0) {
                e->queued_upload_credits--;
                e->total_credit_events_polled++;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_STREAM_CREDIT;
                regs[1] = e->stream_id;
                regs[2] = SH_STREAM_MAX_CREDITS;
                return 1;
            }
            if (e->stream_dl_credit_evt_pending) {
                e->stream_dl_credit_evt_pending = 0;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_STREAM_CREDIT;
                regs[1] = e->stream_id;
                regs[2] = e->stream_dl_total;
                return 1;
            }
            if (e->stream_dl_chunks_left > 0 && e->stream_dir == SH_STREAM_FLAG_DOWNLOAD) {
                uint32_t rem = e->stream_dl_total - e->stream_dl_offset;
                uint32_t take = (e->stream_dl_chunks_left == 1) ? rem : 16u;
                if (e->last_dl_poll_dst) {
                    memcpy(e->last_dl_poll_dst, e->stream_dl_data + e->stream_dl_offset, take);
                }
                e->stream_dl_offset += take;
                e->stream_dl_delivered += take;
                e->stream_dl_chunks_left--;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_STREAM_CHUNK;
                regs[1] = e->stream_id;
                regs[2] = e->stream_dl_seq++;
                regs[3] = take;
                return 1;
            }
            if (e->stream_commit_reply_pending) {
                e->stream_commit_reply_pending = 0;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_JOB_REPLY;
                regs[1] = e->stream_id;
                if (e->stream_dir == SH_STREAM_FLAG_DOWNLOAD) {
                    regs[2] = e->stream_dl_total;
                    regs[3] = e->inject_short_dl_sha_len ? 0u : 32u;
                    if (e->last_dl_commit_echo_dst) {
                        memcpy(e->last_dl_commit_echo_dst, e->stream_last_sha, 32u);
                        if (e->inject_bad_dl_sha_echo) {
                            e->last_dl_commit_echo_dst[0] ^= 0xFFu;
                        }
                    }
                } else {
                    if (e->last_upload_resp_dst) {
                        memcpy(e->last_upload_resp_dst, "BOUND!", 6);
                    }
                    regs[2] = e->stream_bytes;
                    regs[3] = 6u;
                }
                return 1;
            }
            if (e->reply_pending) {
                e->reply_pending = 0;
                if (e->last_reply_dst) {
                    memcpy(e->last_reply_dst, "OK!", 3);
                }
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_JOB_REPLY;
                regs[1] = e->pending_req;
                regs[2] = 2u;
                regs[3] = 3u;
                return 1;
            }
            if (e->stale_tiles_left > 0) {
                e->stale_tiles_left--;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_TILE_FRAME;
                regs[1] = 99u; /* stale viewport_gen */
                regs[2] = 100u + (uint32_t)e->stale_tiles_left;
                regs[3] = 0u;  /* 0-byte stale frame must still charge budget */
                return 1;
            }
            if (e->valid_tile_pending) {
                e->valid_tile_pending = 0;
                regs[0] = SH_REPLY_OK_TAG | SH_EVT_TILE_FRAME;
                regs[1] = e->last_vp_gen;
                regs[2] = 4u;
                regs[3] = 16u;
                return 1;
            }
            regs[0] = SH_REPLY_ERR_TAG | SH_ERR_NO_DATA;
            return 1;
        case SH_OP_CLOSE:
            return 1;
        case SH_OP_SURFACE_OPEN: {
            uint32_t w = SheepHybridReadBE32(pstr + 55);
            uint32_t h = SheepHybridReadBE32(pstr + 59);
            assert(hdr.proto_minor == SH_PROTO_V11_MINOR);
            if (e->inject_surf_err) {
                e->inject_surf_err = 0;
                e->diag_code = SH_ERR_QUOTA_EXCEEDED;
                snprintf(e->diag_msg, sizeof(e->diag_msg), "Surface quota exceeded");
                regs[0] = SH_REPLY_ERR_TAG | SH_ERR_QUOTA_EXCEEDED;
                return 1;
            }
            e->surf_gen++;
            e->surf_w = w;
            e->surf_h = h;
            e->surf_seq = 0u;
            regs[1] = e->surf_gen;
            regs[2] = w;
            regs[3] = h;
            return 1;
        }
        case SH_OP_SURFACE_RENDER: {
            assert(hdr.proto_minor == SH_PROTO_V11_MINOR);
            if (hdr.viewport_gen != e->surf_gen) {
                e->diag_code = SH_ERR_STALE_SESSION;
                snprintf(e->diag_msg, sizeof(e->diag_msg), "Stale surface gen");
                regs[0] = SH_REPLY_ERR_TAG | SH_ERR_STALE_SESSION;
                return 1;
            }
            e->surf_seq++;
            regs[1] = hdr.request_id;
            regs[2] = e->surf_seq;
            return 1;
        }
        case SH_OP_SURFACE_ACQUIRE: {
            uint32_t rowbytes = SheepHybridReadBE32(pstr + 59);
            uint32_t packed_wh = SheepHybridReadBE32(pstr + 63);
            uint32_t last_seq = SheepHybridReadBE32(pstr + 67);
            uint32_t w = (packed_wh >> 16) & 0xFFFFu;
            uint32_t h = packed_wh & 0xFFFFu;
            assert(hdr.proto_minor == SH_PROTO_V11_MINOR);
            if (e->inject_acq_nodata) {
                e->inject_acq_nodata = 0;
                regs[0] = SH_REPLY_ERR_TAG | SH_ERR_NO_DATA;
                return 1;
            }
            if (w != e->surf_w || h != e->surf_h || rowbytes < w * 4u) {
                e->diag_code = SH_ERR_MALFORMED;
                snprintf(e->diag_msg, sizeof(e->diag_msg), "Bad acquire dims");
                regs[0] = SH_REPLY_ERR_TAG | SH_ERR_MALFORMED;
                return 1;
            }
            if (e->surf_seq == 0u || e->surf_seq == last_seq) {
                regs[1] = e->surf_seq;
                regs[2] = packed_wh;
                regs[3] = 0u;
                return 1;
            }
            if (e->last_surf_dst) {
                uint32_t y;
                for (y = 0u; y < h; y++) {
                    memset(e->last_surf_dst + y * rowbytes, (int)(0x40u + e->surf_seq), w * 4u);
                }
            }
            regs[1] = e->surf_seq;
            regs[2] = packed_wh;
            regs[3] = 1u;
            return 1;
        }
        case SH_OP_GET_LAST_ERROR: {
            uint32_t cap = SheepHybridReadBE32(pstr + 59);
            uint32_t mlen = (uint32_t)strlen(e->diag_msg);
            assert(hdr.proto_minor == SH_PROTO_V11_MINOR);
            assert(cap <= SH_MAX_DIAG_ERR_BYTES);
            e->last_diag_cap_seen = cap;
            if (mlen > cap) {
                mlen = cap;
            }
            if (e->last_diag_dst && mlen > 0u) {
                memcpy(e->last_diag_dst, e->diag_msg, mlen);
            }
            regs[1] = mlen;
            regs[2] = e->diag_code;
            return 1;
        }
        default:
            return 0;
    }
}

static void build_pkg(FakeEnv *e, uint16_t opt_features)
{
    uint32_t pef_len = 61u;
    uint32_t pay_off = 64u;
    uint32_t pay_len = 32u;
    SheepHybridSha256Ctx ctx;
    uint8_t pef_sha[32], pay_sha[32];

    memset(e->fork_data, 0, sizeof(e->fork_data));
    memcpy(e->fork_data, "Joy!peffpwpc", 12);
    memset(e->fork_data + 12, 0x42, pef_len - 12);
    memcpy(e->fork_data + pay_off, "\x00asm\x01\x00\x00\x00", 8);
    memset(e->fork_data + pay_off + 8, 0x24, pay_len - 8);
    e->fork_len = pay_off + pay_len;

    SheepHybridSha256Init(&ctx);
    SheepHybridSha256Update(&ctx, e->fork_data, pef_len);
    SheepHybridSha256Final(&ctx, pef_sha);

    SheepHybridSha256Init(&ctx);
    SheepHybridSha256Update(&ctx, e->fork_data + pay_off, pay_len);
    SheepHybridSha256Final(&ctx, pay_sha);

    memset(e->manifest, 0, SH_MANIFEST_LEN);
    memcpy(e->manifest, "SHM1", 4);
    SheepHybridWriteBE16(e->manifest + 4, 1u);
    SheepHybridWriteBE16(e->manifest + 6, 0u);
    SheepHybridWriteBE16(e->manifest + 8, SH_MANIFEST_LEN);
    SheepHybridWriteBE16(e->manifest + 14, opt_features);
    SheepHybridWriteBE16(e->manifest + 16, 1u);
    SheepHybridWriteBE16(e->manifest + 18, 0u);
    SheepHybridWriteBE16(e->manifest + 20, 1u);
    SheepHybridWriteBE16(e->manifest + 22, 0u);
    SheepHybridWriteBE16(e->manifest + 24, 1u);
    SheepHybridWriteBE16(e->manifest + 26, 0u);
    SheepHybridWriteBE32(e->manifest + 32, pef_len);
    SheepHybridWriteBE32(e->manifest + 36, pay_off);
    SheepHybridWriteBE32(e->manifest + 40, pay_len);
    SheepHybridWriteBE32(e->manifest + 44, 16u);
    SheepHybridWriteBE32(e->manifest + 48, 30000u);
    memcpy(e->manifest + 52, pef_sha, 32);
    memcpy(e->manifest + 84, pay_sha, 32);
    memcpy(e->manifest + 116, "com.example.hybridtest", 22);
    memcpy(e->manifest + 180, "1.0.0", 5);
}

typedef struct {
    int calls;
    uint32_t last_vp;
    uint32_t last_seq;
    uint32_t last_len;
} TileCbCtx;

static int on_test_tile(
    void *user,
    uint32_t vp_gen,
    uint32_t tile_seq,
    const uint8_t *pixels,
    uint32_t byte_len)
{
    TileCbCtx *c = (TileCbCtx *)user;
    (void)pixels;
    c->calls++;
    c->last_vp = vp_gen;
    c->last_seq = tile_seq;
    c->last_len = byte_len;
    return 0;
}

typedef struct {
    int job_replies;
    uint32_t last_job_req;
    uint32_t last_job_rev;
    uint32_t last_job_len;
    uint8_t last_job_data[32];
    int job_errors;
    uint32_t last_err_req;
    uint16_t last_err_code;
    int tiles;
    uint32_t last_tile_vp;
    uint32_t last_tile_seq;
    uint32_t last_tile_len;
    uint8_t last_tile_data[32];
    int stream_chunks;
    uint32_t last_chunk_sid;
    uint32_t last_chunk_seq;
    uint32_t last_chunk_len;
    uint8_t last_chunk_data[32];
    int stream_credits;
    uint32_t last_credit_sid;
    uint32_t last_credit_val;
    int session_closed;
    uint16_t last_close_err;
} MuxCtx;

static void mux_job_reply(void *ctx, uint32_t req_id, uint32_t rev, const uint8_t *data, uint32_t len)
{
    MuxCtx *m = (MuxCtx *)ctx;
    m->job_replies++;
    m->last_job_req = req_id;
    m->last_job_rev = rev;
    m->last_job_len = len;
    if (len > 0u && len <= sizeof(m->last_job_data)) memcpy(m->last_job_data, data, len);
}

static void mux_job_error(void *ctx, uint32_t req_id, uint16_t err_code, uint32_t detail)
{
    MuxCtx *m = (MuxCtx *)ctx;
    (void)detail;
    m->job_errors++;
    m->last_err_req = req_id;
    m->last_err_code = err_code;
}

static void mux_tile_frame(void *ctx, uint32_t vp_gen, uint32_t seq, const uint8_t *pixels, uint32_t len)
{
    MuxCtx *m = (MuxCtx *)ctx;
    m->tiles++;
    m->last_tile_vp = vp_gen;
    m->last_tile_seq = seq;
    m->last_tile_len = len;
    if (len > 0u && len <= sizeof(m->last_tile_data)) memcpy(m->last_tile_data, pixels, len);
}

static void mux_stream_chunk(void *ctx, uint32_t sid, uint32_t seq, const uint8_t *data, uint32_t len)
{
    MuxCtx *m = (MuxCtx *)ctx;
    m->stream_chunks++;
    m->last_chunk_sid = sid;
    m->last_chunk_seq = seq;
    m->last_chunk_len = len;
    if (len > 0u && len <= sizeof(m->last_chunk_data)) memcpy(m->last_chunk_data, data, len);
}

static void mux_stream_credit(void *ctx, uint32_t sid, uint32_t val)
{
    MuxCtx *m = (MuxCtx *)ctx;
    m->stream_credits++;
    m->last_credit_sid = sid;
    m->last_credit_val = val;
}

static void mux_session_closed(void *ctx, uint16_t err_code)
{
    MuxCtx *m = (MuxCtx *)ctx;
    m->session_closed++;
    m->last_close_err = err_code;
}

static void push_evt(FakeEnv *e, uint16_t code, uint32_t d1, uint32_t d2, uint32_t d3, const void *data)
{
    int idx = e->evt_q_tail++;
    assert(idx < 16);
    e->evt_q[idx].code = code;
    e->evt_q[idx].d1 = d1;
    e->evt_q[idx].d2 = d2;
    e->evt_q[idx].d3 = d3;
    e->evt_q[idx].ext_data = NULL;
    if (d3 > 0u && data) {
        if (d3 <= sizeof(e->evt_q[idx].data)) {
            memcpy(e->evt_q[idx].data, data, d3);
        } else {
            e->evt_q[idx].ext_data = (const uint8_t *)data;
        }
    }
}

int main(void)
{
    static SheepHybridSession s;
    FakeEnv env;
    SheepHybridTransport tr;
    SheepHybridPollBudget budget;
    SheepHybridReply rep;
    SheepHybridStream st;
    SheepHybridSha256Ctx sctx;
    uint8_t dig[32], exp_sha[32], dl_sha[32];
    char hex[65];
    uint8_t tile_buf[64];
    uint8_t up_buf[40], up_resp[32], dl_chunk[32], dl_accum[64];
    uint8_t meta_buf[16];
    uint32_t req_id = 0u, vp_gen = 0u, credits = 0u, resp_len = 0u;
    uint32_t dl_len = 0u, dl_seq = 0u, dl_pos = 0u;
    TileCbCtx tcb;
    int i, drained;
    SheepHybridStreamRc src;

    /* 1.0 constants check (no legacy shims). */
    assert(SH_PROTO_MAJOR == 1u);
    assert(SH_PROTO_MINOR == 0u);
    assert(SH_MODULE_ABI_VER == 0x00010000u);
    assert(SH_GESTALT_PROTO_VAL == 0x53480100u);
    assert(SH_GESTALT_CAPS_VAL == 0x4859000Fu);
    assert(SH_GESTALT_CHECK_VAL == 0x4879496Du);
    assert(SH_FEAT_VIEWPORT_TILES == 0x0001u);
    assert(SH_FEAT_STREAMS == 0x0002u);
    assert(SH_FEAT_KNOWN_MASK == 0x0003u);
    assert(SH_MAX_STREAM_META_BYTES == 4096u);
    assert(SheepHybridSelftestDiscoveryGate() == 1);

    /* FIPS 180-4 SHA-256 and FNV-1a32 vectors. */
    SheepHybridSha256Init(&sctx);
    SheepHybridSha256Update(&sctx, (const uint8_t *)"abc", 3);
    SheepHybridSha256Final(&sctx, dig);
    SheepHybridHexLower(dig, 32, hex);
    assert(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    assert(SheepHybridFnv1a32((const uint8_t *)"SHEEP-HYBRID-S1!", 16) == 0xB7DE55B7u);

    /* Poll budget bounds (<= 512 KiB, <= 1 tick). */
    SheepHybridPollBudgetInit(&budget, 50u, SH_IDLE_BYTE_BUDGET, SH_IDLE_MAX_TICKS);
    assert(SheepHybridPollBudgetAllow(&budget, 50u) == 1);
    SheepHybridPollBudgetCharge(&budget, 262144u);
    assert(SheepHybridPollBudgetAllow(&budget, 50u) == 1);
    assert(SheepHybridPollBudgetAllow(&budget, 51u) == 0);
    SheepHybridPollBudgetCharge(&budget, 262144u);
    assert(SheepHybridPollBudgetAllow(&budget, 50u) == 0);

    memset(&env, 0, sizeof(env));
    build_pkg(&env, SH_FEAT_KNOWN_MASK);
    tr.user = &env;
    tr.gestalt = fake_gestalt;
    tr.trap = fake_trap;
    tr.read_manifest = fake_read_manifest;
    tr.open_fork = fake_open_fork;
    tr.seek_fork = fake_seek_fork;
    tr.read_fork = fake_read_fork;
    tr.close_fork = fake_close_fork;
    tr.ticks = fake_ticks;

    /* 1. Absent broker must make zero trap calls. */
    env.absent = 1;
    memset(&s, 0, sizeof(s));
    assert(SheepHybridDiscover(&s, &tr, SH_CAP_DISCOVERY) == 0);
    assert(strcmp(s.status_str, "ABSENT") == 0);
    assert(env.trap_calls == 0);

    /* 2. Bad check key must make zero trap calls. */
    env.absent = 0;
    env.bad_key = 1;
    assert(SheepHybridDiscover(&s, &tr, SH_CAP_DISCOVERY) == 0);
    assert(strcmp(s.status_str, "BAD_KEY") == 0);
    assert(env.trap_calls == 0);

    /* 3. Disallowed optional_features rejected on open. */
    env.bad_key = 0;
    assert(SheepHybridDiscover(&s, &tr, SH_CAP_VIEWPORT_TILES) == 1);
    assert(SheepHybridOpen(&s, &tr, SH_FEAT_VIEWPORT_TILES) == 0);
    assert(s.state == SH_STATE_FAILED);

    /* 4. Full lifecycle with feat=3 (tiles + streams). */
    assert(SheepHybridDiscover(&s, &tr, SH_CAP_VIEWPORT_TILES | SH_CAP_DOC_STREAM) == 1);
    assert(SheepHybridOpen(&s, &tr, SH_FEAT_KNOWN_MASK) == 1);
    assert(SheepHybridIdleDelayTicks(&s, 0) == 1u);
    for (i = 0; i < 16 && s.state != SH_STATE_READY; i++) {
        (void)SheepHybridStep(&s, &tr);
    }
    assert(s.state == SH_STATE_READY && s.open_ok == 1);
    assert(SheepHybridOpenViewport(&s, &tr, 256u, 256u, 256u, 2u, &vp_gen) == 1);
    assert(vp_gen == 11u);

    env.last_reply_dst = s.chunk_buf;
    assert(SheepHybridSubmit(&s, &tr, 1u, 1u, 0x1001u, 0x1000u, 4u, &req_id) == 1);
    assert(SheepHybridPoll(&s, &tr, 0x2000u, 64u, &rep) == 1);
    assert(rep.ok && rep.code == SH_EVT_JOB_REPLY && rep.d1 == req_id && rep.d3 == 3u);
    assert(memcmp(s.chunk_buf, "OK!", 3) == 0);

    /* Stale 0-byte tile frames are ACKed cleanly and charged against budget. */
    env.ticks = 10u;
    env.stale_tiles_left = 2;
    assert(SheepHybridRequestTile(&s, &tr, 1u, 0, 0, 256u, 256u, &req_id) == 1);
    memset(&tcb, 0, sizeof(tcb));
    SheepHybridPollBudgetInit(&budget, 10u, SH_IDLE_BYTE_BUDGET, SH_IDLE_MAX_TICKS);
    drained = SheepHybridDrainTiles(&s, &tr, tile_buf, sizeof(tile_buf), &budget, on_test_tile, &tcb, &rep);
    assert(drained == 1);
    assert(tcb.calls == 1 && tcb.last_vp == 11u && tcb.last_seq == 4u && tcb.last_len == 16u);
    assert(env.ack_count == 2);
    assert(budget.bytes_drained == 144u);

    /* 5. Streaming 0.4: meta_len > 4096 rejected on both upload and download begin. */
    memset(meta_buf, 0x5A, sizeof(meta_buf));
    assert(SheepHybridStreamUploadBegin(&st, &s, &tr, 1u, 1u, 40u, meta_buf, SH_MAX_STREAM_META_BYTES + 1u)
           == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED);
    assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 1u, meta_buf, SH_MAX_STREAM_META_BYTES + 1u)
           == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED);

    /* 6. Upload flow with BUSY backpressure + STREAM_CREDIT recovery + commit reply. */
    for (i = 0; i < (int)sizeof(up_buf); i++) up_buf[i] = (uint8_t)(0x10 + i);
    SheepHybridSha256Init(&sctx);
    SheepHybridSha256Update(&sctx, up_buf, sizeof(up_buf));
    SheepHybridSha256Final(&sctx, exp_sha);

    assert(SheepHybridStreamUploadBegin(&st, &s, &tr, 1u, 7u, sizeof(up_buf), meta_buf, 8u)
           == SH_STREAM_RC_OK);
    assert(st.stream_id == 41u && st.credits_avail == 1u);

    /* Chunk 0 succeeds and consumes the sole credit (credits_avail -> 0). */
    env.last_upload_chunk_ptr = up_buf;
    assert(SheepHybridStreamUploadChunk(&st, &s, &tr, up_buf, 20u, &credits) == SH_STREAM_RC_OK);
    assert(credits == 0u && st.bytes_transferred == 20u && st.next_seq == 1u);

    /* Chunk 1 with 0 credits and NO_DATA returns PENDING without advancing state. */
    env.last_upload_chunk_ptr = up_buf + 20u;
    assert(SheepHybridStreamUploadChunk(&st, &s, &tr, up_buf + 20u, 20u, &credits)
           == SH_STREAM_RC_PENDING);
    assert(st.bytes_transferred == 20u && st.next_seq == 1u);

    /* Inject credit event -> poll drains credit and sends chunk 1 cleanly. */
    env.stream_credit_event_pending = 1;
    env.inject_upload_busy_once = 1;
    assert(SheepHybridStreamUploadChunk(&st, &s, &tr, up_buf + 20u, 20u, &credits)
           == SH_STREAM_RC_PENDING); /* BUSY on send */
    assert(st.credits_avail == 0u && st.bytes_transferred == 20u);

    /* Retry drains credit event raised by BUSY path and succeeds. */
    assert(SheepHybridStreamUploadChunk(&st, &s, &tr, up_buf + 20u, 20u, &credits)
           == SH_STREAM_RC_OK);
    assert(st.bytes_transferred == 40u && st.next_seq == 2u);
    assert(memcmp(env.stream_up_data, up_buf, sizeof(up_buf)) == 0);

    /* Overflow guard rejects extra bytes beyond total_bytes. */
    assert(SheepHybridStreamUploadChunk(&st, &s, &tr, up_buf, 1u, &credits) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_OVERFLOW);

    /* Restore active state for commit check. */
    st.state = SH_STREAM_ACTIVE;
    env.last_commit_sha_ptr = st.sha256;
    env.last_upload_resp_dst = up_resp;
    src = SheepHybridStreamUploadCommit(&st, &s, &tr, up_resp, sizeof(up_resp), &resp_len);
    assert(src == SH_STREAM_RC_OK && st.state == SH_STREAM_DONE);
    assert(resp_len == 6u && memcmp(up_resp, "BOUND!", 6) == 0);
    assert(env.stream_sha_seen == 1 && memcmp(env.stream_last_sha, exp_sha, 32u) == 0);

    /* 7. Download flow: BEGIN(total=0) -> CREDIT(total) -> 3 CHUNKs -> GRANT(1..4, BUSY) -> COMMIT. */
    env.stream_dl_total = 44u;
    for (i = 0; i < 44; i++) env.stream_dl_data[i] = (uint8_t)(0xA0 + i);
    SheepHybridSha256Init(&sctx);
    SheepHybridSha256Update(&sctx, env.stream_dl_data, 44u);
    SheepHybridSha256Final(&sctx, exp_sha);

    assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 9u, meta_buf, 4u) == SH_STREAM_RC_OK);
    assert(st.stream_id == 52u && st.credits_avail == 4u && st.total_known == 0);

    /* First poll yields STREAM_CREDIT with total_bytes=44. */
    env.last_dl_poll_dst = dl_chunk;
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_CREDIT);
    assert(st.total_known == 1 && st.total_bytes == 44u && dl_len == 44u);

    /* Next 3 polls deliver all 44 bytes (16 + 16 + 12). */
    dl_pos = 0u;
    for (i = 0; i < 3; i++) {
        assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
               == SH_STREAM_RC_CHUNK);
        assert(dl_seq == (uint32_t)i);
        memcpy(dl_accum + dl_pos, dl_chunk, dl_len);
        dl_pos += dl_len;
    }
    assert(dl_pos == 44u && st.bytes_transferred == 44u);
    assert(memcmp(dl_accum, env.stream_dl_data, 44u) == 0);

    /* Grant bounds: 0 and 5 rejected; BUSY handled cooperatively; 2 accepted. */
    assert(SheepHybridStreamDownloadGrant(&st, &s, &tr, 0u, &credits) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED);
    st.state = SH_STREAM_ACTIVE;
    assert(SheepHybridStreamDownloadGrant(&st, &s, &tr, 5u, &credits) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED);
    st.state = SH_STREAM_ACTIVE;
    env.inject_grant_busy_once = 1;
    assert(SheepHybridStreamDownloadGrant(&st, &s, &tr, 2u, &credits) == SH_STREAM_RC_PENDING);
    assert(st.pending_grant == 2u);
    assert(SheepHybridStreamDownloadGrant(&st, &s, &tr, 2u, &credits) == SH_STREAM_RC_OK);
    assert(st.pending_grant == 0u && credits == 2u && env.last_grant_credits == 2u);

    /* Download commit with matching SHA-256 succeeds. */
    env.last_commit_sha_ptr = st.sha256;
    env.last_dl_commit_echo_dst = dl_sha;
    env.inject_bad_dl_sha_echo = 0;
    assert(SheepHybridStreamDownloadCommit(&st, &s, &tr, dl_sha) == SH_STREAM_RC_OK);
    assert(memcmp(dl_sha, exp_sha, 32u) == 0);

    /* Download commit SHA mismatch rejected when broker echoes wrong digest. */
    env.stream_dl_total = 16u;
    assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 9u, NULL, 0u) == SH_STREAM_RC_OK);
    env.stream_dl_chunks_left = 1;
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_CREDIT);
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_CHUNK);
    env.last_commit_sha_ptr = st.sha256;
    env.last_dl_commit_echo_dst = dl_sha;
    env.inject_bad_dl_sha_echo = 1;
    assert(SheepHybridStreamDownloadCommit(&st, &s, &tr, dl_sha) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED && st.state == SH_STREAM_FAILED);

    /* Verify cancel clears stream state cleanly. */
    assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 9u, NULL, 0u) == SH_STREAM_RC_OK);
    assert(SheepHybridStreamCancel(&st, &s, &tr, &rep) == 1);
    assert(st.state == SH_STREAM_CANCELLED && st.stream_id == 0u && env.stream_cancelled == 1);

    /* Hardening #2: unexpected non-STREAM_CREDIT event in UploadChunk fails MALFORMED. */
    assert(SheepHybridStreamUploadBegin(&st, &s, &tr, 1u, 7u, 20u, NULL, 0u) == SH_STREAM_RC_OK);
    st.credits_avail = 0u;
    env.valid_tile_pending = 1;
    assert(SheepHybridStreamUploadChunk(&st, &s, &tr, up_buf, 20u, &credits) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED && st.state == SH_STREAM_FAILED);
    env.valid_tile_pending = 0;

    /* Hardening #3 & #4: DownloadGrant before total_known, dup CREDIT, grant > inflight_consumed. */
    env.inject_over_credits_begin = 1;
    assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 9u, NULL, 0u) == SH_STREAM_RC_OK);
    env.inject_over_credits_begin = 0;
    assert(st.credits_avail == SH_STREAM_MAX_CREDITS); /* clamped to 4 */
    assert(SheepHybridStreamDownloadGrant(&st, &s, &tr, 1u, &credits) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED);
    st.state = SH_STREAM_ACTIVE;
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_CREDIT);
    /* grant > inflight_consumed (0) rejected client-side as BUSY. */
    assert(SheepHybridStreamDownloadGrant(&st, &s, &tr, 1u, &credits) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_BUSY);
    st.state = SH_STREAM_ACTIVE;
    /* Duplicate STREAM_CREDIT rejected as MALFORMED. */
    env.stream_dl_credit_evt_pending = 1;
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED);

    /* Hardening #5: DownloadCommit rejects missing/short SHA-256 echo (rep.d3 != 32). */
    env.stream_dl_total = 16u;
    assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 9u, NULL, 0u) == SH_STREAM_RC_OK);
    env.stream_dl_chunks_left = 1;
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_CREDIT);
    assert(SheepHybridStreamDownloadPoll(&st, &s, &tr, dl_chunk, sizeof(dl_chunk), &dl_len, &dl_seq)
           == SH_STREAM_RC_CHUNK);
    env.last_commit_sha_ptr = st.sha256;
    env.last_dl_commit_echo_dst = dl_sha;
    env.inject_bad_dl_sha_echo = 0;
    env.inject_short_dl_sha_len = 1;
    assert(SheepHybridStreamDownloadCommit(&st, &s, &tr, dl_sha) == SH_STREAM_RC_ERROR);
    assert(st.last_err_code == SH_ERR_MALFORMED && st.state == SH_STREAM_FAILED);
    env.inject_short_dl_sha_len = 0;

    /* 9. Regression: broker emits STREAM_CREDIT on StreamBegin AND after every upload chunk.
     *    Test A: credits arrive immediately (drained opportunistically during UploadChunk).
     *    Test B: all 101 credits backlog ahead of JOB_REPLY (drained bounded 64/call in Commit). */
    {
        uint8_t bulk_chunk[16];
        int mode;
        for (i = 0; i < (int)sizeof(bulk_chunk); i++) bulk_chunk[i] = (uint8_t)(0x30 + i);
        for (mode = 0; mode < 2; mode++) {
            int calls = 0;
            env.emit_per_chunk_credits = 1;
            env.delay_credit_flush_to_commit = mode;
            env.last_upload_chunk_ptr = bulk_chunk;
            env.last_upload_resp_dst = up_resp;
            env.last_commit_sha_ptr = NULL;
            SheepHybridSha256Init(&sctx);
            for (i = 0; i < 100; i++) {
                SheepHybridSha256Update(&sctx, bulk_chunk, sizeof(bulk_chunk));
            }
            SheepHybridSha256Final(&sctx, exp_sha);

            assert(SheepHybridStreamUploadBegin(&st, &s, &tr, 1u, 7u,
                                                100u * (uint32_t)sizeof(bulk_chunk),
                                                meta_buf, 4u) == SH_STREAM_RC_OK);
            for (i = 0; i < 100; i++) {
                assert(SheepHybridStreamUploadChunk(&st, &s, &tr, bulk_chunk,
                                                    (uint32_t)sizeof(bulk_chunk),
                                                    &credits) == SH_STREAM_RC_OK);
                assert(credits <= SH_STREAM_MAX_CREDITS);
            }
            if (mode == 0) {
                assert(env.queued_upload_credits == 0);
            } else {
                assert(env.pending_deferred_credits == 101);
            }
            env.last_commit_sha_ptr = st.sha256;
            src = SH_STREAM_RC_PENDING;
            for (calls = 0; calls < 16 && src == SH_STREAM_RC_PENDING; calls++) {
                src = SheepHybridStreamUploadCommit(&st, &s, &tr, up_resp,
                                                    (uint32_t)sizeof(up_resp), &resp_len);
            }
            assert(src == SH_STREAM_RC_OK && st.state == SH_STREAM_DONE);
            assert(mode == 0 ? (calls == 1) : (calls == 2));
            assert(resp_len == 6u && memcmp(up_resp, "BOUND!", 6) == 0);
            assert(env.queued_upload_credits == 0);
            assert(env.total_credit_events_polled == 101);
            assert(env.stream_sha_seen == 1 && memcmp(env.stream_last_sha, exp_sha, 32u) == 0);
            env.emit_per_chunk_credits = 0;
            env.delay_credit_flush_to_commit = 0;
        }
    }

    assert(SheepHybridCancel(&s, &tr, req_id, &rep) == 1);
    assert(rep.ok && rep.d1 == req_id && rep.d2 == 1u);

    SheepHybridClose(&s, &tr);
    assert(s.state == SH_STATE_CLOSED && s.session_id == 0u);

    /* Signed SHSG v1 package bounds: payload_sha256 covers only wasm_len while OPEN_CHUNK streams all. */
    {
        uint32_t sig_len = 112u;
        uint32_t orig_pay_len = 32u;
        uint32_t pay_off = 64u;
        memset(&env, 0, sizeof(env));
        build_pkg(&env, SH_FEAT_KNOWN_MASK);
        /* Append 112 dummy signature bytes after wasm_len without modifying payload_sha256. */
        memset(env.fork_data + pay_off + orig_pay_len, 0xCC, sig_len);
        env.fork_len = pay_off + orig_pay_len + sig_len;
        SheepHybridWriteBE32(env.manifest + 40, orig_pay_len + sig_len);
        SheepHybridWriteBE32(env.manifest + 212, pay_off + orig_pay_len);
        SheepHybridWriteBE32(env.manifest + 216, sig_len);
        {
            SheepHybridManifest parsed_m;
            assert(SheepHybridParseManifest(env.manifest, SH_MANIFEST_LEN, &parsed_m) == 0);
            assert(parsed_m.sig_offset == pay_off + orig_pay_len);
            assert(parsed_m.sig_length == sig_len);
        }
        assert(SheepHybridDiscover(&s, &tr, SH_CAP_VIEWPORT_TILES | SH_CAP_DOC_STREAM) == 1);
        assert(SheepHybridOpen(&s, &tr, SH_FEAT_KNOWN_MASK) == 1);
        for (i = 0; i < 16 && s.state != SH_STATE_READY; i++) {
            (void)SheepHybridStep(&s, &tr);
        }
        assert(s.state == SH_STATE_READY);
        SheepHybridClose(&s, &tr);
        /* Reject legacy 0.4 manifest. */
        SheepHybridWriteBE16(env.manifest + 4, 0u);
        SheepHybridWriteBE16(env.manifest + 6, 4u);
        {
            SheepHybridManifest parsed_m;
            assert(SheepHybridParseManifest(env.manifest, SH_MANIFEST_LEN, &parsed_m) != 0);
        }
    }

    /* 8. All 19 error names defined. */
    for (i = 1; i <= 19; i++) {
        assert(strcmp(SheepHybridErrorName((uint16_t)i), "ERR_UNKNOWN") != 0);
    }

    /* 10. Central POLL demultiplexer SheepHybridPump and *_Ex interleaved routing. */
    {
        MuxCtx mux;
        SheepHybridEventHandlers handlers;
        uint32_t handled = 0u;
        uint8_t tile_px[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        uint8_t chunk_bytes[] = "CHK123";
        uint8_t job_bytes[] = "REPLY";
        uint8_t upload_data[] = "UPDATA01";
        uint8_t dl_data[] = "DLDATA02";
        uint8_t resp_small[8];
        uint8_t dl_buf[16];
        uint8_t dl_sha_out[32];

        memset(&env, 0, sizeof(env));
        build_pkg(&env, SH_FEAT_KNOWN_MASK);
        memset(&s, 0, sizeof(s));
        assert(SheepHybridDiscover(&s, &tr, SH_CAP_VIEWPORT_TILES | SH_CAP_DOC_STREAM) == 1);
        assert(SheepHybridOpen(&s, &tr, SH_FEAT_KNOWN_MASK) == 1);
        for (i = 0; i < 16 && s.state != SH_STATE_READY; i++) {
            (void)SheepHybridStep(&s, &tr);
        }
        assert(s.state == SH_STATE_READY);
        assert(SheepHybridOpenViewport(&s, &tr, 256u, 256u, 256u, 2u, &vp_gen) == 1);

        memset(&mux, 0, sizeof(mux));
        memset(&handlers, 0, sizeof(handlers));
        handlers.on_job_reply = mux_job_reply;
        handlers.on_job_error = mux_job_error;
        handlers.on_tile_frame = mux_tile_frame;
        handlers.on_stream_chunk = mux_stream_chunk;
        handlers.on_stream_credit = mux_stream_credit;
        handlers.on_session_closed = mux_session_closed;
        handlers.user_ctx = &mux;

        /* 10a. SheepHybridPump routes all event kinds + ACKs stale tile without dropping. */
        env.use_evt_queue = 1;
        env.evt_q_head = env.evt_q_tail = 0;
        env.last_poll_dst = s.chunk_buf;
        env.ack_count = 0;
        push_evt(&env, SH_EVT_TILE_FRAME, 99u, 7u, 0u, NULL);          /* stale -> auto-ACK */
        push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 8u, 8u, tile_px);    /* matching tile */
        push_evt(&env, SH_EVT_JOB_REPLY, 101u, 3u, 5u, job_bytes);
        push_evt(&env, SH_EVT_STREAM_CREDIT, 41u, 4u, 0u, NULL);
        push_evt(&env, SH_EVT_STREAM_CHUNK, 52u, 0u, 6u, chunk_bytes);
        push_evt(&env, SH_EVT_JOB_ERROR, 102u, SH_ERR_BUSY, 0u, NULL);
        push_evt(&env, SH_EVT_SESSION_CLOSED, 0u, SH_ERR_CANCELLED, 0u, NULL);

        assert(SheepHybridPump(&s, &tr, s.chunk_buf, SH_MAX_CHUNK, &handlers, &handled) == -1);
        assert(handled == 7u);
        assert(s.open_ok == 0 && s.last_err_code == SH_ERR_CANCELLED);
        assert(env.ack_count == 1 && env.last_ack_vp == 99u && env.last_ack_seq == 7u);
        assert(mux.tiles == 1 && mux.last_tile_vp == vp_gen && mux.last_tile_seq == 8u &&
               mux.last_tile_len == 8u && memcmp(mux.last_tile_data, tile_px, 8u) == 0);
        assert(mux.job_replies == 1 && mux.last_job_req == 101u && mux.last_job_rev == 3u &&
               mux.last_job_len == 5u && memcmp(mux.last_job_data, job_bytes, 5u) == 0);
        assert(mux.stream_credits == 1 && mux.last_credit_sid == 41u && mux.last_credit_val == 4u);
        assert(mux.stream_chunks == 1 && mux.last_chunk_sid == 52u && mux.last_chunk_seq == 0u &&
               mux.last_chunk_len == 6u && memcmp(mux.last_chunk_data, chunk_bytes, 6u) == 0);
        assert(mux.job_errors == 1 && mux.last_err_req == 102u && mux.last_err_code == SH_ERR_BUSY);
        assert(mux.session_closed == 1 && mux.last_close_err == SH_ERR_CANCELLED);
        s.open_ok = 1;

        /* 10a-large. Full 256 KiB TILE_FRAME and 48 KiB (>32 KiB) JOB_REPLY via SheepHybridPump. */
        {
            static uint8_t big_tile[SH_TILE_RGBA8_BYTES];
            static uint8_t big_reply[49152u];
            static uint8_t pump_buf[SH_TILE_RGBA8_BYTES];
            uint32_t k;
            for (k = 0u; k < SH_TILE_RGBA8_BYTES; k++) big_tile[k] = (uint8_t)(k * 31u + 7u);
            for (k = 0u; k < sizeof(big_reply); k++) big_reply[k] = (uint8_t)(k * 17u + 3u);

            memset(&mux, 0, sizeof(mux));
            env.evt_q_head = env.evt_q_tail = 0;
            env.last_poll_dst = pump_buf;
            env.ticks = 30u;
            push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 21u, SH_TILE_RGBA8_BYTES, big_tile);
            assert(SheepHybridPump(&s, &tr, pump_buf, sizeof(pump_buf), &handlers, &handled) == 0);
            assert(handled == 1u && mux.tiles == 1 && mux.last_tile_seq == 21u &&
                   mux.last_tile_len == SH_TILE_RGBA8_BYTES);
            assert(memcmp(pump_buf, big_tile, SH_TILE_RGBA8_BYTES) == 0);

            memset(&mux, 0, sizeof(mux));
            env.evt_q_head = env.evt_q_tail = 0;
            push_evt(&env, SH_EVT_JOB_REPLY, 501u, 11u, (uint32_t)sizeof(big_reply), big_reply);
            assert(SheepHybridPump(&s, &tr, pump_buf, sizeof(pump_buf), &handlers, &handled) == 0);
            assert(handled == 1u && mux.job_replies == 1 && mux.last_job_req == 501u &&
                   mux.last_job_len == (uint32_t)sizeof(big_reply));
            assert(memcmp(pump_buf, big_reply, sizeof(big_reply)) == 0);

            /* Forged/oversized rep->d3 > dst_cap must fail SH_ERR_OVERFLOW without calling callback. */
            {
                const uint16_t overflow_evts[3] = {
                    SH_EVT_JOB_REPLY, SH_EVT_TILE_FRAME, SH_EVT_STREAM_CHUNK
                };
                int oi;
                for (oi = 0; oi < 3; oi++) {
                    uint8_t tiny[16];
                    memset(&mux, 0, sizeof(mux));
                    env.evt_q_head = env.evt_q_tail = 0;
                    env.last_poll_dst = NULL;
                    push_evt(&env, overflow_evts[oi],
                             (overflow_evts[oi] == SH_EVT_TILE_FRAME) ? vp_gen : 600u,
                             1u, 64u, NULL);
                    s.last_err_code = 0u;
                    assert(SheepHybridPump(&s, &tr, tiny, (uint32_t)sizeof(tiny), &handlers, &handled) == -1);
                    assert(handled == 0u && s.last_err_code == SH_ERR_OVERFLOW);
                    assert(mux.job_replies == 0 && mux.tiles == 0 && mux.stream_chunks == 0);
                }
            }
            /* dst_cap > SH_POLL_MAX_CAP rejected with SH_ERR_OVERFLOW. */
            assert(SheepHybridPump(&s, &tr, pump_buf, SH_POLL_MAX_CAP + 1u, &handlers, &handled) == -1);
            assert(s.last_err_code == SH_ERR_OVERFLOW);
        }

        /* 10b. Interleaved TILE_FRAME + JOB_REPLY + foreign STREAM_CREDIT/CHUNK during UploadChunkEx/CommitEx. */
        memset(&mux, 0, sizeof(mux));
        env.evt_q_head = env.evt_q_tail = 0;
        env.last_upload_chunk_ptr = upload_data;
        env.last_poll_dst = s.chunk_buf;
        assert(SheepHybridStreamUploadBegin(&st, &s, &tr, 1u, 7u, 8u, NULL, 0u) == SH_STREAM_RC_OK);
        st.credits_avail = 0u; /* force credit poll before send */
        push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 12u, 8u, tile_px);
        push_evt(&env, SH_EVT_JOB_REPLY, 201u, 9u, 5u, job_bytes);
        push_evt(&env, SH_EVT_STREAM_CREDIT, 999u, 2u, 0u, NULL);       /* foreign stream */
        push_evt(&env, SH_EVT_STREAM_CHUNK, 998u, 1u, 6u, chunk_bytes); /* foreign stream */
        push_evt(&env, SH_EVT_STREAM_CREDIT, st.stream_id, 2u, 0u, NULL);
        assert(SheepHybridStreamUploadChunkEx(&st, &s, &tr, upload_data, 8u, &credits, &handlers)
               == SH_STREAM_RC_OK);
        assert(mux.tiles == 1 && mux.job_replies == 1 && mux.stream_credits == 1 && mux.stream_chunks == 1);

        env.evt_q_head = env.evt_q_tail = 0;
        push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 13u, 8u, tile_px);
        push_evt(&env, SH_EVT_STREAM_CHUNK, 997u, 2u, 6u, chunk_bytes);
        push_evt(&env, SH_EVT_JOB_REPLY, st.stream_id, 8u, 6u, "BOUND!");
        assert(SheepHybridStreamUploadCommitEx(&st, &s, &tr, resp_small, sizeof(resp_small), &resp_len, &handlers)
               == SH_STREAM_RC_OK);
        assert(resp_len == 6u && memcmp(resp_small, "BOUND!", 6u) == 0);
        assert(mux.tiles == 2 && mux.stream_chunks == 2);

        /* 10c. Interleaved events during DownloadPollEx & DownloadCommitEx (no 32-byte echo corruption). */
        memset(&mux, 0, sizeof(mux));
        env.evt_q_head = env.evt_q_tail = 0;
        env.stream_dl_total = 8u;
        assert(SheepHybridStreamDownloadBegin(&st, &s, &tr, 1u, 9u, NULL, 0u) == SH_STREAM_RC_OK);
        env.last_poll_dst = dl_buf;
        push_evt(&env, SH_EVT_JOB_REPLY, 301u, 1u, 5u, job_bytes);
        push_evt(&env, SH_EVT_STREAM_CREDIT, 888u, 3u, 0u, NULL);
        push_evt(&env, SH_EVT_STREAM_CREDIT, st.stream_id, 8u, 0u, NULL);
        assert(SheepHybridStreamDownloadPollEx(&st, &s, &tr, dl_buf, sizeof(dl_buf), &dl_len, &dl_seq, &handlers)
               == SH_STREAM_RC_CREDIT);
        assert(dl_len == 8u && st.total_bytes == 8u);

        push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 14u, 8u, tile_px);
        push_evt(&env, SH_EVT_STREAM_CHUNK, 887u, 5u, 6u, chunk_bytes);
        push_evt(&env, SH_EVT_STREAM_CHUNK, st.stream_id, 0u, 8u, dl_data);
        assert(SheepHybridStreamDownloadPollEx(&st, &s, &tr, dl_buf, sizeof(dl_buf), &dl_len, &dl_seq, &handlers)
               == SH_STREAM_RC_CHUNK);
        assert(dl_len == 8u && memcmp(dl_buf, dl_data, 8u) == 0);
        assert(mux.job_replies == 1 && mux.stream_credits == 1 && mux.tiles == 1 && mux.stream_chunks == 1);

        env.last_poll_dst = s.chunk_buf;
        SheepHybridSha256Init(&sctx);
        SheepHybridSha256Update(&sctx, dl_data, 8u);
        SheepHybridSha256Final(&sctx, exp_sha);
        push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 15u, 8u, tile_px);
        push_evt(&env, SH_EVT_JOB_REPLY, 302u, 2u, 5u, job_bytes);
        push_evt(&env, SH_EVT_JOB_REPLY, st.stream_id, 8u, 32u, exp_sha);
        assert(SheepHybridStreamDownloadCommitEx(&st, &s, &tr, dl_sha_out, &handlers) == SH_STREAM_RC_OK);
        assert(memcmp(dl_sha_out, exp_sha, 32u) == 0);
        assert(mux.tiles == 2 && mux.job_replies == 2);

        /* 10d. DrainTilesEx routes interleaved JOB_REPLY + STREAM_CREDIT + STREAM_CHUNK while delivering tile. */
        memset(&mux, 0, sizeof(mux));
        memset(&tcb, 0, sizeof(tcb));
        env.evt_q_head = env.evt_q_tail = 0;
        env.last_poll_dst = tile_buf;
        env.ticks = 20u;
        push_evt(&env, SH_EVT_JOB_REPLY, 401u, 1u, 5u, job_bytes);
        push_evt(&env, SH_EVT_STREAM_CREDIT, 777u, 2u, 0u, NULL);
        push_evt(&env, SH_EVT_STREAM_CHUNK, 776u, 0u, 6u, chunk_bytes);
        push_evt(&env, SH_EVT_TILE_FRAME, vp_gen, 16u, 8u, tile_px);
        SheepHybridPollBudgetInit(&budget, 20u, SH_IDLE_BYTE_BUDGET, SH_IDLE_MAX_TICKS);
        drained = SheepHybridDrainTilesEx(&s, &tr, tile_buf, sizeof(tile_buf), &budget, on_test_tile, &tcb, &handlers, &rep);
        assert(drained == 1 && tcb.calls == 1 && tcb.last_seq == 16u);
        assert(mux.job_replies == 1 && mux.stream_credits == 1 && mux.stream_chunks == 1);

        env.use_evt_queue = 0;
        SheepHybridClose(&s, &tr);
    }

    /* 11. Additive 1.1 surface + diagnostics API: 1.0 rejection and 1.1 happy/error paths. */
    {
        uint32_t sgen = 0u, sseq = 0u, sw = 0u, sh = 0u, diag_len = 0u;
        uint16_t diag_code = 0u;
        int updated = 0;
        int prev_traps;
        uint8_t surf_buf[8 * 4 * 4];
        char diag_buf[320];
        SheepHybridManifest pm;

        /* 11a. Against a 1.0 host, all four 1.1 ops fail locally with SH_ERR_BAD_VERSION (0 traps). */
        memset(&env, 0, sizeof(env));
        env.proto_minor = 0;
        build_pkg(&env, SH_FEAT_KNOWN_MASK);
        memset(&s, 0, sizeof(s));
        assert(SheepHybridDiscover(&s, &tr, SH_CAP_DISCOVERY) == 1);
        assert(s.proto_minor == 0u);
        assert(SheepHybridOpen(&s, &tr, SH_FEAT_KNOWN_MASK) == 1);
        for (i = 0; i < 16 && s.state != SH_STATE_READY; i++) {
            (void)SheepHybridStep(&s, &tr);
        }
        assert(s.state == SH_STATE_READY);
        prev_traps = env.trap_calls;
        assert(SheepHybridSurfaceOpen(&s, &tr, 4u, 4u, &sgen) == 0 && s.last_err_code == SH_ERR_BAD_VERSION);
        assert(SheepHybridSurfaceRender(&s, &tr, 1u, 1u, 0u, 0u, 16u, &req_id) == 0 && s.last_err_code == SH_ERR_BAD_VERSION);
        assert(SheepHybridSurfaceAcquire(&s, &tr, 1u, surf_buf, 16u, 4u, 4u, 0u, &sseq, &sw, &sh, &updated) == 0 &&
               s.last_err_code == SH_ERR_BAD_VERSION);
        assert(SheepHybridGetLastError(&s, &tr, diag_buf, sizeof(diag_buf), &diag_len, &diag_code) == 0 &&
               s.last_err_code == SH_ERR_BAD_VERSION);
        assert(env.trap_calls == prev_traps);
        SheepHybridClose(&s, &tr);

        /* 11b. 1.1 manifest accepts required_features=4 and module_abi=1.1, rejects unknown bit 8. */
        SheepHybridWriteBE16(env.manifest + 6, 1u);
        SheepHybridWriteBE16(env.manifest + 12, SH_FEAT_SURFACE);
        SheepHybridWriteBE16(env.manifest + 14, 0u);
        SheepHybridWriteBE16(env.manifest + 26, 1u);
        assert(SheepHybridParseManifest(env.manifest, SH_MANIFEST_LEN, &pm) == 0);
        assert(pm.required_features == SH_FEAT_SURFACE && pm.module_abi_minor == 1u);
        SheepHybridWriteBE16(env.manifest + 12, 0x0008u);
        assert(SheepHybridParseManifest(env.manifest, SH_MANIFEST_LEN, &pm) != 0);
        SheepHybridWriteBE16(env.manifest + 12, SH_FEAT_SURFACE);

        /* 11c. Against a 1.1 host, 1.0 + 1.1 ops work end-to-end with diagnostics and clamping. */
        env.proto_minor = 1;
        memset(&s, 0, sizeof(s));
        assert(SheepHybridDiscover(&s, &tr, SH_CAP_SHM_SURFACE | SH_CAP_DIAG_ERR) == 1);
        assert(s.proto_minor == 1u);
        assert(SheepHybridOpen(&s, &tr, SH_FEAT_V11_KNOWN_MASK) == 1);
        for (i = 0; i < 16 && s.state != SH_STATE_READY; i++) {
            (void)SheepHybridStep(&s, &tr);
        }
        assert(s.state == SH_STATE_READY);

        /* Surface open error path + GET_LAST_ERROR clamp (>256 -> 256). */
        env.inject_surf_err = 1;
        assert(SheepHybridSurfaceOpen(&s, &tr, 4u, 4u, &sgen) == 0);
        assert(s.last_err_code == SH_ERR_QUOTA_EXCEEDED);
        env.last_diag_dst = diag_buf;
        assert(SheepHybridGetLastError(&s, &tr, diag_buf, sizeof(diag_buf), &diag_len, &diag_code) == 1);
        assert(env.last_diag_cap_seen == SH_MAX_DIAG_ERR_BYTES);
        assert(diag_code == SH_ERR_QUOTA_EXCEEDED);
        assert(strcmp(diag_buf, "Surface quota exceeded") == 0);
        assert(diag_len == (uint32_t)strlen(diag_buf));

        /* Truncation check: out_len must match strlen(out_buf) == out_cap - 1. */
        {
            char small_diag[8];
            env.last_diag_dst = small_diag;
            assert(SheepHybridGetLastError(&s, &tr, small_diag, sizeof(small_diag), &diag_len, &diag_code) == 1);
            assert(diag_len == sizeof(small_diag) - 1u);
            assert(strlen(small_diag) == diag_len);
            assert(strcmp(small_diag, "Surface") == 0);
        }

        /* Anti-swap check: bytes_written (12) != last_err_code (7). */
        {
            char distinct_diag[32];
            memset(distinct_diag, 0x5A, sizeof(distinct_diag));
            env.diag_code = 7u;
            snprintf(env.diag_msg, sizeof(env.diag_msg), "Twelve bytes");
            env.last_diag_dst = distinct_diag;
            assert(SheepHybridGetLastError(&s, &tr, distinct_diag, sizeof(distinct_diag), &diag_len, &diag_code) == 1);
            assert(diag_len == 12u);
            assert(diag_code == 7u);
            assert(strcmp(distinct_diag, "Twelve bytes") == 0);
        }

        /* Surface open, render, acquire (strided rowbytes), unchanged seq, NO_DATA, and validation. */
        assert(SheepHybridSurfaceOpen(&s, &tr, 4u, 4u, &sgen) == 1 && sgen == 1u);
        assert(SheepHybridSurfaceRender(&s, &tr, 1u, sgen + 99u, 0u, 0u, 16u, &req_id) == 0);
        assert(s.last_err_code == SH_ERR_STALE_SESSION);
        assert(SheepHybridSurfaceRender(&s, &tr, 1u, sgen, 12u, 34u, 100u, &req_id) == 1);
        memset(surf_buf, 0, sizeof(surf_buf));
        env.last_surf_dst = surf_buf;
        assert(SheepHybridSurfaceAcquire(&s, &tr, sgen, surf_buf, 32u, 4u, 4u, 0u, &sseq, &sw, &sh, &updated) == 1);
        assert(updated == 1 && sseq == 1u && sw == 4u && sh == 4u);
        assert(surf_buf[0] == 0x41u && surf_buf[15] == 0x41u && surf_buf[16] == 0u);
        /* Same last_seq returns ok with updated=0. */
        assert(SheepHybridSurfaceAcquire(&s, &tr, sgen, surf_buf, 32u, 4u, 4u, sseq, &sseq, &sw, &sh, &updated) == 1);
        assert(updated == 0);
        /* NO_DATA maps to ok with updated=0. */
        env.inject_acq_nodata = 1;
        assert(SheepHybridSurfaceAcquire(&s, &tr, sgen, surf_buf, 32u, 4u, 4u, 0u, &sseq, &sw, &sh, &updated) == 1);
        assert(updated == 0);
        /* Undersized rowbytes rejected locally. */
        assert(SheepHybridSurfaceAcquire(&s, &tr, sgen, surf_buf, 8u, 4u, 4u, 0u, &sseq, &sw, &sh, &updated) == 0);
        assert(s.last_err_code == SH_ERR_MALFORMED);
        SheepHybridClose(&s, &tr);

        /* 11d. Wire validator rejects 1.1 op with proto_minor=0 and accepts with proto_minor=1. */
        {
            uint8_t pstr[1 + SH_WIRE_SURFACE_OPEN_LEN];
            SheepHybridFrameHeader hdr;
            SheepHybridEncodeSurfaceOpen(pstr, 7u, 1u, 1u, 99u, 320u, 240u);
            assert(SheepHybridValidateFrame(pstr + 1, pstr[0], 7u, &hdr) == SH_FRAME_VALID);
            pstr[1 + SH_WIRE_PREFIX_LEN + 3] = 0u; /* force proto_minor = 0 */
            assert(SheepHybridValidateFrame(pstr + 1, pstr[0], 7u, &hdr) == SH_FRAME_UNSUPPORTED_VERSION);
        }
    }

    printf("test_sheephybrid 1.0/1.1: PASS\n");
    return 0;
}
