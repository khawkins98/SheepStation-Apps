#ifndef SHEEP_HYBRID_H
#define SHEEP_HYBRID_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SheepHybrid 1.0 shared transport library (pure C11, platform-independent).
 *
 * Implements the 1.0 Gestalt 3-selector discovery gate, OP_DEBUG_STR (0xfe67)
 * wire framing for opcodes 0x0001..0x000E, strict 'ShHM' ID 128 manifest
 * parsing (including optional SHSG v1 signature bounds), FIPS 180-4 SHA-256
 * and FNV-1a32 helpers, idle poll budgets, a cooperative session state machine,
 * and cooperative bidirectional upload/download streaming helpers driven
 * through a caller-supplied vtable.
 *
 * Deliberately carries zero UI toolkit, graphics, or application dependencies.
 */

/* Three-selector Gestalt discovery contract (1.0). */
#define SH_GESTALT_PROTO          0x53684862u /* 'ShHb' */
#define SH_GESTALT_CAPS           0x53684863u /* 'ShHc' */
#define SH_GESTALT_CHECK          0x5368486Bu /* 'ShHk' */
#define SH_PROTO_MAGIC_HI         0x5348u     /* "SH" */
#define SH_CAPS_MAGIC_HI          0x4859u     /* "HY" */
#define SH_CHECK_SALT             0x53684862u

#define SH_GESTALT_PROTO_VAL      0x53480100u
#define SH_GESTALT_CAPS_VAL       0x4859000Fu
#define SH_GESTALT_CHECK_VAL      0x4879496Du

/* Capability bits (low 16 bits of 'ShHc', low 15 bits of HELLO D0). */
#define SH_CAP_DISCOVERY          0x0001u
#define SH_CAP_PKG_STREAM         0x0002u
#define SH_CAP_DOC_STREAM         0x0004u
#define SH_CAP_VIEWPORT_TILES     0x0008u
#define SH_CAPS_V10               0x000Fu

/* Protocol and module ABI versions (1.0 carries no legacy shims). */
#define SH_PROTO_MAJOR            1u
#define SH_PROTO_MINOR            0u
#define SH_MODULE_ABI_MAJOR       1u
#define SH_MODULE_ABI_MINOR       0u
#define SH_MODULE_ABI_VER         0x00010000u

/* Additive Hybrid 1.1 protocol, ABI, capabilities, and feature bits. */
#define SH_PROTO_V11_MINOR        1u
#define SH_ABI_VERSION_V11        0x00010001u
#define SH_CAP_SHM_SURFACE        0x0010u
#define SH_CAP_DIAG_ERR           0x0020u
#define SH_CAPS_V11               0x003Fu
#define SH_FEAT_SURFACE           (1u << 2)
#define SH_FEAT_V11_KNOWN_MASK    0x0007u
#define SH_MAX_DIAG_ERR_BYTES     256u

/* Guest-to-broker opcodes (0x0001..0x000E in 1.0, 0x000F..0x0012 in 1.1). */
#define SH_OP_HELLO               0x0001u
#define SH_OP_OPEN_BEGIN          0x0002u
#define SH_OP_OPEN_CHUNK          0x0003u
#define SH_OP_OPEN_COMMIT         0x0004u
#define SH_OP_SUBMIT              0x0005u
#define SH_OP_POLL                0x0006u
#define SH_OP_STREAM_BEGIN        0x0007u
#define SH_OP_STREAM_CHUNK        0x0008u
#define SH_OP_STREAM_COMMIT       0x0009u
#define SH_OP_VIEWPORT_OPEN       0x000Au
#define SH_OP_TILE_ACK            0x000Bu
#define SH_OP_CANCEL              0x000Cu
#define SH_OP_CLOSE               0x000Du
#define SH_OP_RENDER_TILE         0x000Eu
#define SH_OP_SURFACE_OPEN        0x000Fu
#define SH_OP_SURFACE_RENDER      0x0010u
#define SH_OP_SURFACE_ACQUIRE     0x0011u
#define SH_OP_GET_LAST_ERROR      0x0012u

/* Wire envelope lengths (excluding the leading Pascal length byte). */
#define SH_WIRE_PREFIX            "[SHEEP-HYBRID]"
#define SH_WIRE_PREFIX_LEN        14u
#define SH_WIRE_HDR_LEN           40u
#define SH_WIRE_BASE_LEN          (SH_WIRE_PREFIX_LEN + SH_WIRE_HDR_LEN)
#define SH_MAX_INLINE_PAYLOAD     201u

#define SH_WIRE_HELLO_LEN           SH_WIRE_BASE_LEN
#define SH_WIRE_OPEN_BEGIN_LEN      (SH_WIRE_BASE_LEN + 16u)
#define SH_WIRE_OPEN_CHUNK_LEN      (SH_WIRE_BASE_LEN + 12u)
#define SH_WIRE_OPEN_COMMIT_LEN     SH_WIRE_BASE_LEN
#define SH_WIRE_SUBMIT_LEN          (SH_WIRE_BASE_LEN + 12u)
#define SH_WIRE_POLL_LEN            (SH_WIRE_BASE_LEN + 8u)
#define SH_WIRE_STREAM_BEGIN_LEN    (SH_WIRE_BASE_LEN + 16u)
#define SH_WIRE_STREAM_CHUNK_LEN    (SH_WIRE_BASE_LEN + 16u)
#define SH_WIRE_STREAM_COMMIT_LEN   (SH_WIRE_BASE_LEN + 8u)
#define SH_WIRE_VIEWPORT_OPEN_LEN   (SH_WIRE_BASE_LEN + 8u)
#define SH_WIRE_TILE_ACK_LEN        (SH_WIRE_BASE_LEN + 8u)
#define SH_WIRE_CANCEL_LEN          (SH_WIRE_BASE_LEN + 4u)
#define SH_WIRE_CLOSE_LEN           SH_WIRE_BASE_LEN
#define SH_WIRE_RENDER_TILE_LEN     (SH_WIRE_BASE_LEN + 12u)
#define SH_WIRE_SURFACE_OPEN_LEN    (SH_WIRE_BASE_LEN + 8u)
#define SH_WIRE_SURFACE_RENDER_LEN  (SH_WIRE_BASE_LEN + 12u)
#define SH_WIRE_SURFACE_ACQUIRE_LEN (SH_WIRE_BASE_LEN + 16u)
#define SH_WIRE_GET_LAST_ERROR_LEN  (SH_WIRE_BASE_LEN + 8u)

/* Reply register D0 tags. */
#define SH_REPLY_TAG_MASK         0xFFFF8000u
#define SH_REPLY_OK_TAG           0x53480000u
#define SH_REPLY_ERR_TAG          0x53488000u

/* Error codes (1..19; D0 = 0x53488000 | code). */
#define SH_ERR_DISABLED           1u
#define SH_ERR_BAD_VERSION        2u
#define SH_ERR_MALFORMED          3u
#define SH_ERR_STALE_EPOCH        4u
#define SH_ERR_STALE_SESSION      5u
#define SH_ERR_BUSY               6u
#define SH_ERR_OVERFLOW           7u
#define SH_ERR_UNAPPROVED         8u
#define SH_ERR_FORBIDDEN_MEM      9u
#define SH_ERR_TIMEOUT            10u
#define SH_ERR_CANCELLED          11u
#define SH_ERR_INTERNAL           12u
#define SH_ERR_REVOKED            13u
#define SH_ERR_PENDING_APPROVAL   14u
#define SH_ERR_STALE_REV          15u
#define SH_ERR_WORKER_TRAP        16u
#define SH_ERR_WORKER_EXITED      17u
#define SH_ERR_QUOTA_EXCEEDED     18u
#define SH_ERR_NO_DATA            19u

/* POLL event kinds (1..7; D0 = 0x53480000 | kind). */
#define SH_EVT_JOB_REPLY          1u
#define SH_EVT_JOB_ERROR          2u
#define SH_EVT_TILE_FRAME         3u
#define SH_EVT_STREAM_CREDIT      4u
#define SH_EVT_STREAM_CHUNK       5u
#define SH_EVT_OPEN_READY         6u
#define SH_EVT_SESSION_CLOSED     7u

/* Package manifest ('ShHM' ID 128) constants. */
#define SH_MANIFEST_RES_TYPE      0x5368484Du /* 'ShHM' */
#define SH_MANIFEST_RES_ID        128
#define SH_MANIFEST_LEN           220u
#define SH_MANIFEST_MAGIC_0       'S'
#define SH_MANIFEST_MAGIC_1       'H'
#define SH_MANIFEST_MAGIC_2       'M'
#define SH_MANIFEST_MAGIC_3       '1'
#define SH_FEAT_VIEWPORT_TILES    0x0001u
#define SH_FEAT_STREAMS           0x0002u
#define SH_FEAT_KNOWN_MASK        0x0003u
#define SH_OPT_VIEWPORT_TILES     SH_FEAT_VIEWPORT_TILES

/* Optional SHSG v1 signature block bounds (1.0). */
#define SH_SIG_MIN_TOTAL_LEN      83u
#define SH_SIG_MAX_TOTAL_LEN      225u

/* Frozen 1.0 runtime budgets. */
#define SH_MAX_CHUNK              32768u
#define SH_MAX_STREAM_META_BYTES  4096u
#define SH_MAX_STREAM_RESP_BYTES  65536u
#define SH_STREAM_MAX_CREDITS     4u
#define SH_STREAM_FLAG_UPLOAD     0u
#define SH_STREAM_FLAG_DOWNLOAD   1u
#define SH_POLL_MAX_CAP           262144u
#define SH_TILE_SIZE              256u
#define SH_TILE_RGBA8_BYTES       (SH_TILE_SIZE * SH_TILE_SIZE * 4u)
#define SH_TILE_MAX_INFLIGHT      2u
#define SH_IDLE_BYTE_BUDGET       524288u
#define SH_IDLE_MAX_TICKS         1u

/* Default cooperative timeouts at 60 Hz. */
#define SH_DEFAULT_OPEN_TIMEOUT_TICKS  1800u
#define SH_DEFAULT_REPLY_TIMEOUT_TICKS 600u

typedef enum {
    SH_DISCOVERY_OK = 0,
    SH_DISCOVERY_ABSENT = 1,
    SH_DISCOVERY_BAD_MAGIC = 2,
    SH_DISCOVERY_BAD_KEY = 3
} SheepHybridDiscoveryStatus;

typedef struct {
    SheepHybridDiscoveryStatus status;
    uint16_t major;
    uint16_t minor;
    uint16_t caps;
} SheepHybridDiscovery;

typedef struct {
    int ok;
    int is_error;
    uint16_t code;
    uint32_t d1;
    uint32_t d2;
    uint32_t d3;
} SheepHybridReply;

typedef struct {
    int ok;
    int is_error;
    uint16_t caps_or_err;
    uint16_t major;
    uint16_t minor;
    uint32_t boot_epoch;
    uint32_t max_chunk_bytes;
} SheepHybridHelloReply;

typedef struct {
    uint16_t format_major;
    uint16_t format_minor;
    uint16_t header_len;
    uint16_t flags;
    uint16_t required_features;
    uint16_t optional_features;
    uint16_t min_sdk_major;
    uint16_t min_sdk_minor;
    uint16_t min_runtime_major;
    uint16_t min_runtime_minor;
    uint16_t module_abi_major;
    uint16_t module_abi_minor;
    uint32_t pef_offset;
    uint32_t pef_length;
    uint32_t payload_offset;
    uint32_t payload_length;
    uint32_t requested_mem_mib;
    uint32_t requested_timeout_ms;
    uint8_t  pef_sha256[32];
    uint8_t  payload_sha256[32];
    char     package_id[65];
    char     app_version[33];
    uint32_t sig_offset;
    uint32_t sig_length;
} SheepHybridManifest;

typedef enum {
    SH_FRAME_VALID = 0,
    SH_FRAME_MALFORMED = 1,
    SH_FRAME_UNSUPPORTED_VERSION = 2
} SheepHybridFrameStatus;

typedef struct {
    uint16_t proto_major;
    uint16_t proto_minor;
    uint16_t op;
    uint16_t flags;
    uint32_t boot_epoch;
    uint32_t session_id;
    uint32_t session_gen;
    uint32_t viewport_gen;
    uint32_t request_id;
    uint32_t doc_handle;
    uint32_t expected_rev;
    uint32_t payload_len;
} SheepHybridFrameHeader;

typedef struct {
    uint32_t start_ticks;
    uint32_t bytes_drained;
    uint32_t max_bytes;
    uint32_t max_ticks;
} SheepHybridPollBudget;

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  data[64];
    uint32_t datalen;
} SheepHybridSha256Ctx;

typedef enum {
    SH_STATE_IDLE = 0,
    SH_STATE_OPEN_BEGIN,
    SH_STATE_OPEN_CHUNK,
    SH_STATE_OPEN_COMMIT,
    SH_STATE_WAIT_OPEN_READY,
    SH_STATE_READY,
    SH_STATE_FAILED,
    SH_STATE_CLOSED
} SheepHybridState;

/*
 * Caller-supplied platform vtable. Allows pure C11 host testing without Mac
 * headers while linking cleanly into Classic Mac OS 9 PowerPC applications.
 */
typedef struct {
    void *user;
    int (*gestalt)(void *user, uint32_t selector, uint32_t *out_val);
    int (*trap)(void *user, const uint8_t *pstr, uint32_t out_regs[4]);
    int (*read_manifest)(void *user, uint8_t out_buf[SH_MANIFEST_LEN]);
    int (*open_fork)(void *user, uint32_t *out_eof);
    int (*seek_fork)(void *user, uint32_t offset);
    int (*read_fork)(void *user, uint8_t *dst, uint32_t want, uint32_t *out_got);
    void (*close_fork)(void *user);
    uint32_t (*ticks)(void *user);
} SheepHybridTransport;

typedef struct {
    SheepHybridState state;
    int fork_open;
    int manifest_ok;
    int open_ok;
    int hello_attempted;
    SheepHybridDiscovery disc;
    SheepHybridHelloReply hello;
    SheepHybridManifest manifest;
    uint32_t boot_epoch;
    uint32_t session_id;
    uint32_t session_gen;
    uint32_t last_session_id;
    uint32_t last_session_gen;
    uint32_t viewport_gen;
    uint32_t max_chunk;
    uint32_t next_req_id;
    int stream_phase; /* 0 = PEF, 1 = payload */
    uint32_t stream_offset;
    int pad_zero_ok;
    uint32_t wait_start_ticks;
    uint32_t open_timeout_ticks;
    uint16_t required_caps;
    uint16_t allow_optional_features;
    uint16_t proto_minor;
    uint16_t last_err_code;
    char status_str[24];
    char detail_str[72];
    uint8_t manifest_buf[SH_MANIFEST_LEN];
    uint8_t chunk_buf[SH_MAX_CHUNK];
} SheepHybridSession;

/* Return 0 to stop draining tiles, non-zero to continue within budget. */
typedef int (*SheepHybridTileCallback)(
    void *user,
    uint32_t viewport_gen,
    uint32_t tile_seq,
    const uint8_t *pixels,
    uint32_t byte_len);

/*
 * Event demultiplexer callbacks for SheepHybridPump and *_Ex helpers.
 * Buffer pointers (`data`, `pixels`) are borrowed and valid only for the
 * duration of the callback. Callbacks must not re-enter SheepHybridPump or
 * any SheepHybrid*Ex helper on the same session.
 */
typedef struct {
    void (*on_job_reply)(
        void *user_ctx,
        uint32_t request_id,
        uint32_t doc_rev,
        const uint8_t *data,
        uint32_t byte_len);
    void (*on_job_error)(
        void *user_ctx,
        uint32_t request_id,
        uint16_t err_code,
        uint32_t detail);
    void (*on_tile_frame)(
        void *user_ctx,
        uint32_t viewport_gen,
        uint32_t tile_seq,
        const uint8_t *pixels,
        uint32_t byte_len);
    void (*on_stream_chunk)(
        void *user_ctx,
        uint32_t stream_id,
        uint32_t seq,
        const uint8_t *data,
        uint32_t byte_len);
    void (*on_stream_credit)(
        void *user_ctx,
        uint32_t stream_id,
        uint32_t credits_or_total);
    void (*on_session_closed)(
        void *user_ctx,
        uint16_t err_code);
    void *user_ctx;
} SheepHybridEventHandlers;

/* Big-endian helpers. */
uint16_t SheepHybridReadBE16(const uint8_t *p);
uint32_t SheepHybridReadBE32(const uint8_t *p);
void SheepHybridWriteBE16(uint8_t *p, uint16_t v);
void SheepHybridWriteBE32(uint8_t *p, uint32_t v);

/* 3-selector Gestalt discovery verifier and self-test. */
SheepHybridDiscovery SheepHybridValidateGestalt(
    int err_proto, uint32_t val_proto,
    int err_caps,  uint32_t val_caps,
    int err_check, uint32_t val_check);
int SheepHybridSelftestDiscoveryGate(void);

/* 1.0 Pascal-string wire encoders for opcodes 0x0001..0x000E. */
void SheepHybridEncodeHello(
    uint8_t out_pstr[1 + SH_WIRE_HELLO_LEN],
    uint32_t request_id);
void SheepHybridEncodeOpenBegin(
    uint8_t out_pstr[1 + SH_WIRE_OPEN_BEGIN_LEN],
    uint32_t boot_epoch,
    uint32_t request_id,
    uint32_t manifest_guest_addr,
    uint32_t manifest_len,
    uint32_t pef_len,
    uint32_t payload_len);
void SheepHybridEncodeOpenChunk(
    uint8_t out_pstr[1 + SH_WIRE_OPEN_CHUNK_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint16_t is_payload,
    uint32_t chunk_offset,
    uint32_t guest_buf_addr,
    uint32_t chunk_len);
void SheepHybridEncodeOpenCommit(
    uint8_t out_pstr[1 + SH_WIRE_OPEN_COMMIT_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id);
void SheepHybridEncodeSubmit(
    uint8_t out_pstr[1 + SH_WIRE_SUBMIT_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint32_t expected_rev,
    uint32_t app_op,
    uint32_t req_guest_addr,
    uint32_t req_len);
void SheepHybridEncodePoll(
    uint8_t out_pstr[1 + SH_WIRE_POLL_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t out_guest_addr,
    uint32_t out_cap);
void SheepHybridEncodeStreamBegin(
    uint8_t out_pstr[1 + SH_WIRE_STREAM_BEGIN_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint16_t is_download,
    uint32_t stream_kind,
    uint32_t total_bytes,
    uint32_t meta_addr,
    uint32_t meta_len);
void SheepHybridEncodeStreamChunk(
    uint8_t out_pstr[1 + SH_WIRE_STREAM_CHUNK_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint16_t is_download,
    uint32_t stream_id,
    uint32_t seq_or_grant,
    uint32_t guest_buf_addr,
    uint32_t chunk_len);
void SheepHybridEncodeStreamCommit(
    uint8_t out_pstr[1 + SH_WIRE_STREAM_COMMIT_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint16_t is_download,
    uint32_t stream_id,
    uint32_t sha256_guest_addr);
void SheepHybridEncodeViewportOpen(
    uint8_t out_pstr[1 + SH_WIRE_VIEWPORT_OPEN_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint16_t width,
    uint16_t height,
    uint16_t tile_size,
    uint16_t max_inflight);
void SheepHybridEncodeTileAck(
    uint8_t out_pstr[1 + SH_WIRE_TILE_ACK_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t viewport_gen,
    uint32_t tile_seq);
void SheepHybridEncodeCancel(
    uint8_t out_pstr[1 + SH_WIRE_CANCEL_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t target_request_id);
void SheepHybridEncodeClose(
    uint8_t out_pstr[1 + SH_WIRE_CLOSE_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id);
void SheepHybridEncodeRenderTile(
    uint8_t out_pstr[1 + SH_WIRE_RENDER_TILE_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t viewport_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    int32_t x,
    int32_t y,
    uint16_t w,
    uint16_t h);

/* Additive 1.1 Pascal-string wire encoders for opcodes 0x000F..0x0012. */
void SheepHybridEncodeSurfaceOpen(
    uint8_t out_pstr[1 + SH_WIRE_SURFACE_OPEN_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t width,
    uint32_t height);
void SheepHybridEncodeSurfaceRender(
    uint8_t out_pstr[1 + SH_WIRE_SURFACE_RENDER_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t surface_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint32_t arg0,
    uint32_t arg1,
    uint32_t ts_ms);
void SheepHybridEncodeSurfaceAcquire(
    uint8_t out_pstr[1 + SH_WIRE_SURFACE_ACQUIRE_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t surface_gen,
    uint32_t request_id,
    uint32_t dst_addr,
    uint32_t dst_rowbytes,
    uint32_t packed_wh,
    uint32_t last_seq);
void SheepHybridEncodeGetLastError(
    uint8_t out_pstr[1 + SH_WIRE_GET_LAST_ERROR_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t out_addr,
    uint32_t out_cap);

#ifdef SH_ENABLE_HOST_VALIDATION
/* Host/test-only wire frame validator (raw frame without leading Pascal length byte). */
SheepHybridFrameStatus SheepHybridValidateFrame(
    const uint8_t *raw,
    size_t len,
    uint32_t current_epoch,
    SheepHybridFrameHeader *out_hdr);
#endif

/* Reply decoders & error names. */
SheepHybridReply SheepHybridDecodeReply(const uint32_t regs[4]);
SheepHybridHelloReply SheepHybridDecodeHelloReply(const uint32_t regs[4]);
const char *SheepHybridErrorName(uint16_t code);

/* Strict 220-byte 'ShHM' ID 128 manifest parser for format 1.0. */
int SheepHybridParseManifest(const uint8_t *buf, size_t len, SheepHybridManifest *out);

/* FNV-1a 32-bit, FIPS 180-4 SHA-256, and lowercase hex encoding. */
uint32_t SheepHybridFnv1a32(const uint8_t *data, size_t len);
void SheepHybridSha256Init(SheepHybridSha256Ctx *ctx);
void SheepHybridSha256Update(SheepHybridSha256Ctx *ctx, const uint8_t *data, size_t len);
void SheepHybridSha256Final(SheepHybridSha256Ctx *ctx, uint8_t out_digest[32]);
void SheepHybridHexLower(const uint8_t *src, size_t len, char *out_str);

/* Adaptive idle poll budget (<= 512 KiB and <= 1 tick per idle pass). */
void SheepHybridPollBudgetInit(
    SheepHybridPollBudget *b,
    uint32_t now_ticks,
    uint32_t max_bytes,
    uint32_t max_ticks);
int SheepHybridPollBudgetAllow(const SheepHybridPollBudget *b, uint32_t now_ticks);
void SheepHybridPollBudgetCharge(SheepHybridPollBudget *b, uint32_t bytes);

/* Adaptive WaitNextEvent idle delay ticks based on session state. */
unsigned SheepHybridIdleDelayTicks(const SheepHybridSession *s, int waiting_for_reply);

/* Cooperative session API. */
int SheepHybridDiscover(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t required_caps);
int SheepHybridOpen(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t allow_optional_features);
unsigned SheepHybridStep(
    SheepHybridSession *s,
    const SheepHybridTransport *tr);
int SheepHybridSubmit(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t expected_rev,
    uint32_t app_op,
    uint32_t req_guest_addr,
    uint32_t req_len,
    uint32_t *out_req_id);
int SheepHybridOpenViewport(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t width,
    uint16_t height,
    uint16_t tile_size,
    uint16_t max_inflight,
    uint32_t *out_viewport_gen);
int SheepHybridRequestTile(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    int32_t x,
    int32_t y,
    uint16_t w,
    uint16_t h,
    uint32_t *out_req_id);
int SheepHybridPoll(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t out_guest_addr,
    uint32_t out_cap,
    SheepHybridReply *out_reply);
int SheepHybridAckTile(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t viewport_gen,
    uint32_t tile_seq,
    SheepHybridReply *out_reply);
int SheepHybridCancel(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t target_request_id,
    SheepHybridReply *out_reply);
void SheepHybridClose(
    SheepHybridSession *s,
    const SheepHybridTransport *tr);

/* Additive 1.1 surface and diagnostics helpers (return SH_ERR_BAD_VERSION on 1.0 hosts). */
int SheepHybridSurfaceOpen(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t width,
    uint32_t height,
    uint32_t *out_surface_gen);
int SheepHybridSurfaceRender(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t surface_gen,
    uint32_t arg0,
    uint32_t arg1,
    uint32_t ts_ms,
    uint32_t *out_req_id);
int SheepHybridSurfaceAcquire(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t surface_gen,
    uint8_t *dst_buf,
    uint32_t dst_rowbytes,
    uint32_t w,
    uint32_t h,
    uint32_t last_seq,
    uint32_t *out_seq,
    uint32_t *out_w,
    uint32_t *out_h,
    int *out_updated);
int SheepHybridGetLastError(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    char *out_buf,
    uint32_t out_cap,
    uint32_t *out_len,
    uint16_t *out_code);

/*
 * Central bounded POLL event demultiplexer. Drains ready events into the
 * caller-supplied `dst_buf` (`0 < dst_cap <= SH_POLL_MAX_CAP`) within one idle
 * budget (SH_IDLE_BYTE_BUDGET / SH_IDLE_MAX_TICKS) and routes every event kind
 * to the matching callback in `handlers`. Pass a 256 KiB (SH_TILE_RGBA8_BYTES)
 * buffer when expecting full viewport tiles or >32 KiB job replies.
 * Stale tile frames are ACKed cleanly. Oversized event lengths (d3 > dst_cap)
 * fail with s->last_err_code = SH_ERR_OVERFLOW without invoking the callback.
 * Returns 0 on success (including NO_DATA or budget exhaustion), or -1 on
 * transport, reply, overflow, or SH_EVT_SESSION_CLOSED error.
 */
int SheepHybridPump(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    const SheepHybridEventHandlers *handlers,
    uint32_t *out_events_handled);

/*
 * Cooperative bounded tile-drain helper. Polls under budget until NO_DATA,
 * budget exhaustion, error, or callback returning 0. Stale viewport_gen frames
 * are acknowledged cleanly and charged at least 64 bytes against the budget.
 * Returns number of matching tiles delivered (>= 0), or -1 on transport/reply error.
 * The *_Ex variant routes interleaved non-tile events via `handlers` instead of
 * ignoring them or aborting on non-fatal job errors.
 */
int SheepHybridDrainTiles(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    SheepHybridPollBudget *budget,
    SheepHybridTileCallback on_tile,
    void *user,
    SheepHybridReply *out_last_reply);

int SheepHybridDrainTilesEx(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    SheepHybridPollBudget *budget,
    SheepHybridTileCallback on_tile,
    void *user,
    const SheepHybridEventHandlers *handlers,
    SheepHybridReply *out_last_reply);

/*
 * Cooperative bidirectional streaming helpers (1.0).
 * Zero retained caller pointers: all buffers are passed transiently per call.
 *
 * The *_Ex variants route interleaved non-matching events through `handlers`
 * using s->chunk_buf (32 KiB) for compact non-tile events (except
 * DownloadPollEx, which polls into `dst_buf`, and UploadCommitEx, which polls
 * into `resp_buf` when `resp_cap >= SH_MAX_CHUNK`). Callers expecting 256 KiB
 * TILE_FRAME events should drain via SheepHybridPump() or
 * SheepHybridDrainTilesEx() with a 256 KiB buffer.
 */
typedef enum {
    SH_STREAM_DIR_UPLOAD = 0,
    SH_STREAM_DIR_DOWNLOAD = 1
} SheepHybridStreamDir;

typedef enum {
    SH_STREAM_IDLE = 0,
    SH_STREAM_ACTIVE = 1,
    SH_STREAM_COMMITTING = 2,
    SH_STREAM_DONE = 3,
    SH_STREAM_FAILED = 4,
    SH_STREAM_CANCELLED = 5
} SheepHybridStreamState;

typedef enum {
    SH_STREAM_RC_OK = 0,
    SH_STREAM_RC_PENDING = 1,
    SH_STREAM_RC_CHUNK = 2,
    SH_STREAM_RC_CREDIT = 3,
    SH_STREAM_RC_ERROR = -1
} SheepHybridStreamRc;

typedef struct {
    SheepHybridStreamState state;
    SheepHybridStreamDir dir;
    uint32_t session_id;
    uint32_t session_gen;
    uint32_t doc_handle;
    uint32_t stream_id;
    uint32_t stream_kind;
    uint32_t total_bytes;
    int      total_known;
    uint32_t bytes_transferred;
    uint32_t next_seq;
    uint32_t credits_avail;
    uint32_t max_chunk_bytes;
    uint32_t inflight_consumed;
    uint32_t pending_grant;
    uint32_t reply_len;
    uint32_t reply_d2;
    uint8_t  sha256[32];
    int      sha256_ready;
    SheepHybridSha256Ctx sha_ctx;
    uint16_t last_err_code;
} SheepHybridStream;

SheepHybridStreamRc SheepHybridStreamUploadBegin(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t stream_kind,
    uint32_t total_bytes,
    const uint8_t *meta_buf,
    uint32_t meta_len);

SheepHybridStreamRc SheepHybridStreamUploadChunk(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    const uint8_t *buf,
    uint32_t chunk_len,
    uint32_t *out_credits);

SheepHybridStreamRc SheepHybridStreamUploadChunkEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    const uint8_t *buf,
    uint32_t chunk_len,
    uint32_t *out_credits,
    const SheepHybridEventHandlers *handlers);

SheepHybridStreamRc SheepHybridStreamUploadCommit(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *resp_buf,
    uint32_t resp_cap,
    uint32_t *out_resp_len);

SheepHybridStreamRc SheepHybridStreamUploadCommitEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *resp_buf,
    uint32_t resp_cap,
    uint32_t *out_resp_len,
    const SheepHybridEventHandlers *handlers);

SheepHybridStreamRc SheepHybridStreamDownloadBegin(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t stream_kind,
    const uint8_t *meta_buf,
    uint32_t meta_len);

SheepHybridStreamRc SheepHybridStreamDownloadPoll(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    uint32_t *out_len,
    uint32_t *out_seq);

SheepHybridStreamRc SheepHybridStreamDownloadPollEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    uint32_t *out_len,
    uint32_t *out_seq,
    const SheepHybridEventHandlers *handlers);

SheepHybridStreamRc SheepHybridStreamDownloadGrant(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t grant_credits,
    uint32_t *out_credits);

SheepHybridStreamRc SheepHybridStreamDownloadCommit(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t out_sha256[32]);

SheepHybridStreamRc SheepHybridStreamDownloadCommitEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t out_sha256[32],
    const SheepHybridEventHandlers *handlers);

int SheepHybridStreamCancel(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    SheepHybridReply *out_reply);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_HYBRID_H */
