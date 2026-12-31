#include "SheepHybrid.h"

#include <stdio.h>
#include <string.h>

uint16_t SheepHybridReadBE16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

uint32_t SheepHybridReadBE32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           ((uint32_t)p[3]);
}

void SheepHybridWriteBE16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)((v >> 8) & 0xFFu);
    p[1] = (uint8_t)(v & 0xFFu);
}

void SheepHybridWriteBE32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

SheepHybridDiscovery SheepHybridValidateGestalt(
    int err_proto, uint32_t val_proto,
    int err_caps,  uint32_t val_caps,
    int err_check, uint32_t val_check)
{
    SheepHybridDiscovery out;
    memset(&out, 0, sizeof(out));

    if (err_proto != 0 || err_caps != 0 || err_check != 0) {
        out.status = SH_DISCOVERY_ABSENT;
        return out;
    }
    if ((val_proto >> 16) != SH_PROTO_MAGIC_HI || (val_caps >> 16) != SH_CAPS_MAGIC_HI) {
        out.status = SH_DISCOVERY_BAD_MAGIC;
        return out;
    }
    if (val_check != (val_proto ^ val_caps ^ SH_CHECK_SALT)) {
        out.status = SH_DISCOVERY_BAD_KEY;
        return out;
    }
    out.status = SH_DISCOVERY_OK;
    out.major = (uint16_t)((val_proto >> 8) & 0xFFu);
    out.minor = (uint16_t)(val_proto & 0xFFu);
    out.caps = (uint16_t)(val_caps & 0xFFFFu);
    return out;
}

int SheepHybridSelftestDiscoveryGate(void)
{
    const uint32_t vb = SH_GESTALT_PROTO_VAL;
    const uint32_t vc = SH_GESTALT_CAPS_VAL;
    const uint32_t vk = vb ^ vc ^ SH_CHECK_SALT;
    SheepHybridDiscovery r;

    if (vk != SH_GESTALT_CHECK_VAL) {
        return 0;
    }
    r = SheepHybridValidateGestalt(0, vb, 0, vc, 0, vk);
    if (r.status != SH_DISCOVERY_OK ||
        r.major != SH_PROTO_MAJOR ||
        r.minor != SH_PROTO_MINOR ||
        r.caps != SH_CAPS_V10) {
        return 0;
    }
    if (SheepHybridValidateGestalt(-5551, 0, -5551, 0, -5551, 0).status != SH_DISCOVERY_ABSENT) {
        return 0;
    }
    if (SheepHybridValidateGestalt(0, vb, -5551, 0, -5551, 0).status != SH_DISCOVERY_ABSENT) {
        return 0;
    }
    if (SheepHybridValidateGestalt(0, vb, 0, vc, -5551, 0).status != SH_DISCOVERY_ABSENT) {
        return 0;
    }
    if (SheepHybridValidateGestalt(0, 0x12340100u, 0, vc, 0, 0x12340100u ^ vc ^ SH_CHECK_SALT).status
        != SH_DISCOVERY_BAD_MAGIC) {
        return 0;
    }
    if (SheepHybridValidateGestalt(0, vb, 0, vc, 0, vk ^ 1u).status != SH_DISCOVERY_BAD_KEY) {
        return 0;
    }
    return 1;
}

static uint8_t *write_header_v(
    uint8_t *out_pstr,
    uint16_t proto_minor,
    uint16_t op,
    uint16_t flags,
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t viewport_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint32_t expected_rev,
    uint32_t payload_len)
{
    uint8_t *hdr = out_pstr + 1 + SH_WIRE_PREFIX_LEN;
    out_pstr[0] = (uint8_t)(SH_WIRE_BASE_LEN + payload_len);
    memcpy(out_pstr + 1, SH_WIRE_PREFIX, SH_WIRE_PREFIX_LEN);
    memset(hdr, 0, SH_WIRE_HDR_LEN);
    SheepHybridWriteBE16(hdr + 0, SH_PROTO_MAJOR);
    SheepHybridWriteBE16(hdr + 2, proto_minor);
    SheepHybridWriteBE16(hdr + 4, op);
    SheepHybridWriteBE16(hdr + 6, flags);
    SheepHybridWriteBE32(hdr + 8, boot_epoch);
    SheepHybridWriteBE32(hdr + 12, session_id);
    SheepHybridWriteBE32(hdr + 16, session_gen);
    SheepHybridWriteBE32(hdr + 20, viewport_gen);
    SheepHybridWriteBE32(hdr + 24, request_id);
    SheepHybridWriteBE32(hdr + 28, doc_handle);
    SheepHybridWriteBE32(hdr + 32, expected_rev);
    SheepHybridWriteBE32(hdr + 36, payload_len);
    return hdr + SH_WIRE_HDR_LEN;
}

static uint8_t *write_header(
    uint8_t *out_pstr,
    uint16_t op,
    uint16_t flags,
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t viewport_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint32_t expected_rev,
    uint32_t payload_len)
{
    return write_header_v(
        out_pstr, SH_PROTO_MINOR, op, flags,
        boot_epoch, session_id, session_gen, viewport_gen,
        request_id, doc_handle, expected_rev, payload_len);
}

void SheepHybridEncodeHello(uint8_t out_pstr[1 + SH_WIRE_HELLO_LEN], uint32_t request_id)
{
    (void)write_header(out_pstr, SH_OP_HELLO, 0u, 0u, 0u, 0u, 0u, request_id, 0u, 0u, 0u);
}

void SheepHybridEncodeOpenBegin(
    uint8_t out_pstr[1 + SH_WIRE_OPEN_BEGIN_LEN],
    uint32_t boot_epoch,
    uint32_t request_id,
    uint32_t manifest_guest_addr,
    uint32_t manifest_len,
    uint32_t pef_len,
    uint32_t payload_len)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_OPEN_BEGIN, 0u, boot_epoch, 0u, 0u, 0u, request_id, 0u, 0u, 16u);
    SheepHybridWriteBE32(body + 0, manifest_guest_addr);
    SheepHybridWriteBE32(body + 4, manifest_len);
    SheepHybridWriteBE32(body + 8, pef_len);
    SheepHybridWriteBE32(body + 12, payload_len);
}

void SheepHybridEncodeOpenChunk(
    uint8_t out_pstr[1 + SH_WIRE_OPEN_CHUNK_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint16_t is_payload,
    uint32_t chunk_offset,
    uint32_t guest_buf_addr,
    uint32_t chunk_len)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_OPEN_CHUNK, is_payload ? 1u : 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 12u);
    SheepHybridWriteBE32(body + 0, chunk_offset);
    SheepHybridWriteBE32(body + 4, guest_buf_addr);
    SheepHybridWriteBE32(body + 8, chunk_len);
}

void SheepHybridEncodeOpenCommit(
    uint8_t out_pstr[1 + SH_WIRE_OPEN_COMMIT_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id)
{
    (void)write_header(
        out_pstr, SH_OP_OPEN_COMMIT, 0u, boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 0u);
}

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
    uint32_t req_len)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_SUBMIT, 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, doc_handle, expected_rev, 12u);
    SheepHybridWriteBE32(body + 0, app_op);
    SheepHybridWriteBE32(body + 4, req_guest_addr);
    SheepHybridWriteBE32(body + 8, req_len);
}

void SheepHybridEncodePoll(
    uint8_t out_pstr[1 + SH_WIRE_POLL_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t out_guest_addr,
    uint32_t out_cap)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_POLL, 0u, boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 8u);
    SheepHybridWriteBE32(body + 0, out_guest_addr);
    SheepHybridWriteBE32(body + 4, out_cap);
}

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
    uint32_t meta_len)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_STREAM_BEGIN, is_download ? 1u : 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, doc_handle, 0u, 16u);
    SheepHybridWriteBE32(body + 0, stream_kind);
    SheepHybridWriteBE32(body + 4, total_bytes);
    SheepHybridWriteBE32(body + 8, meta_addr);
    SheepHybridWriteBE32(body + 12, meta_len);
}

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
    uint32_t chunk_len)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_STREAM_CHUNK, is_download ? 1u : 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 16u);
    SheepHybridWriteBE32(body + 0, stream_id);
    SheepHybridWriteBE32(body + 4, seq_or_grant);
    SheepHybridWriteBE32(body + 8, guest_buf_addr);
    SheepHybridWriteBE32(body + 12, chunk_len);
}

void SheepHybridEncodeStreamCommit(
    uint8_t out_pstr[1 + SH_WIRE_STREAM_COMMIT_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t doc_handle,
    uint16_t is_download,
    uint32_t stream_id,
    uint32_t sha256_guest_addr)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_STREAM_COMMIT, is_download ? 1u : 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, doc_handle, 0u, 8u);
    SheepHybridWriteBE32(body + 0, stream_id);
    SheepHybridWriteBE32(body + 4, sha256_guest_addr);
}

void SheepHybridEncodeViewportOpen(
    uint8_t out_pstr[1 + SH_WIRE_VIEWPORT_OPEN_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint16_t width,
    uint16_t height,
    uint16_t tile_size,
    uint16_t max_inflight)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_VIEWPORT_OPEN, 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 8u);
    SheepHybridWriteBE16(body + 0, width);
    SheepHybridWriteBE16(body + 2, height);
    SheepHybridWriteBE16(body + 4, tile_size);
    SheepHybridWriteBE16(body + 6, max_inflight);
}

void SheepHybridEncodeTileAck(
    uint8_t out_pstr[1 + SH_WIRE_TILE_ACK_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t viewport_gen,
    uint32_t tile_seq)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_TILE_ACK, 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 8u);
    SheepHybridWriteBE32(body + 0, viewport_gen);
    SheepHybridWriteBE32(body + 4, tile_seq);
}

void SheepHybridEncodeCancel(
    uint8_t out_pstr[1 + SH_WIRE_CANCEL_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t target_request_id)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_CANCEL, 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 4u);
    SheepHybridWriteBE32(body + 0, target_request_id);
}

void SheepHybridEncodeClose(
    uint8_t out_pstr[1 + SH_WIRE_CLOSE_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id)
{
    (void)write_header(
        out_pstr, SH_OP_CLOSE, 0u, boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 0u);
}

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
    uint16_t h)
{
    uint8_t *body = write_header(
        out_pstr, SH_OP_RENDER_TILE, 0u,
        boot_epoch, session_id, session_gen, viewport_gen, request_id, doc_handle, 0u, 12u);
    SheepHybridWriteBE32(body + 0, (uint32_t)x);
    SheepHybridWriteBE32(body + 4, (uint32_t)y);
    SheepHybridWriteBE16(body + 8, w);
    SheepHybridWriteBE16(body + 10, h);
}

void SheepHybridEncodeSurfaceOpen(
    uint8_t out_pstr[1 + SH_WIRE_SURFACE_OPEN_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t width,
    uint32_t height)
{
    uint8_t *body = write_header_v(
        out_pstr, SH_PROTO_V11_MINOR, SH_OP_SURFACE_OPEN, 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 8u);
    SheepHybridWriteBE32(body + 0, width);
    SheepHybridWriteBE32(body + 4, height);
}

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
    uint32_t ts_ms)
{
    uint8_t *body = write_header_v(
        out_pstr, SH_PROTO_V11_MINOR, SH_OP_SURFACE_RENDER, 0u,
        boot_epoch, session_id, session_gen, surface_gen, request_id, doc_handle, 0u, 12u);
    SheepHybridWriteBE32(body + 0, arg0);
    SheepHybridWriteBE32(body + 4, arg1);
    SheepHybridWriteBE32(body + 8, ts_ms);
}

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
    uint32_t last_seq)
{
    uint8_t *body = write_header_v(
        out_pstr, SH_PROTO_V11_MINOR, SH_OP_SURFACE_ACQUIRE, 0u,
        boot_epoch, session_id, session_gen, surface_gen, request_id, 0u, 0u, 16u);
    SheepHybridWriteBE32(body + 0, dst_addr);
    SheepHybridWriteBE32(body + 4, dst_rowbytes);
    SheepHybridWriteBE32(body + 8, packed_wh);
    SheepHybridWriteBE32(body + 12, last_seq);
}

void SheepHybridEncodeGetLastError(
    uint8_t out_pstr[1 + SH_WIRE_GET_LAST_ERROR_LEN],
    uint32_t boot_epoch,
    uint32_t session_id,
    uint32_t session_gen,
    uint32_t request_id,
    uint32_t out_addr,
    uint32_t out_cap)
{
    uint32_t clamped = (out_cap > SH_MAX_DIAG_ERR_BYTES) ? SH_MAX_DIAG_ERR_BYTES : out_cap;
    uint8_t *body = write_header_v(
        out_pstr, SH_PROTO_V11_MINOR, SH_OP_GET_LAST_ERROR, 0u,
        boot_epoch, session_id, session_gen, 0u, request_id, 0u, 0u, 8u);
    SheepHybridWriteBE32(body + 0, out_addr);
    SheepHybridWriteBE32(body + 4, clamped);
}

#ifdef SH_ENABLE_HOST_VALIDATION
SheepHybridFrameStatus SheepHybridValidateFrame(
    const uint8_t *raw,
    size_t len,
    uint32_t current_epoch,
    SheepHybridFrameHeader *out_hdr)
{
    SheepHybridFrameHeader hdr;
    const uint8_t *body;

    if (!raw || len < SH_WIRE_BASE_LEN) {
        return SH_FRAME_MALFORMED;
    }
    if (memcmp(raw, SH_WIRE_PREFIX, SH_WIRE_PREFIX_LEN) != 0) {
        return SH_FRAME_MALFORMED;
    }
    hdr.proto_major  = SheepHybridReadBE16(raw + SH_WIRE_PREFIX_LEN + 0);
    hdr.proto_minor  = SheepHybridReadBE16(raw + SH_WIRE_PREFIX_LEN + 2);
    hdr.op           = SheepHybridReadBE16(raw + SH_WIRE_PREFIX_LEN + 4);
    hdr.flags        = SheepHybridReadBE16(raw + SH_WIRE_PREFIX_LEN + 6);
    hdr.boot_epoch   = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 8);
    hdr.session_id   = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 12);
    hdr.session_gen  = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 16);
    hdr.viewport_gen = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 20);
    hdr.request_id   = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 24);
    hdr.doc_handle   = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 28);
    hdr.expected_rev = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 32);
    hdr.payload_len  = SheepHybridReadBE32(raw + SH_WIRE_PREFIX_LEN + 36);
    if (out_hdr) {
        *out_hdr = hdr;
    }

    if (hdr.proto_major != SH_PROTO_MAJOR ||
        (hdr.proto_minor != SH_PROTO_MINOR && hdr.proto_minor != SH_PROTO_V11_MINOR)) {
        return SH_FRAME_UNSUPPORTED_VERSION;
    }
    if (hdr.op < SH_OP_HELLO || hdr.op > SH_OP_GET_LAST_ERROR) {
        return SH_FRAME_MALFORMED;
    }
    if (hdr.op >= SH_OP_SURFACE_OPEN && hdr.proto_minor < SH_PROTO_V11_MINOR) {
        return SH_FRAME_UNSUPPORTED_VERSION;
    }
    if ((size_t)hdr.payload_len != len - SH_WIRE_BASE_LEN) {
        return SH_FRAME_MALFORMED;
    }
    body = raw + SH_WIRE_BASE_LEN;

    if (hdr.op == SH_OP_HELLO) {
        if (hdr.flags != 0u || hdr.payload_len != 0u ||
            (hdr.boot_epoch != 0u && hdr.boot_epoch != current_epoch)) {
            return SH_FRAME_MALFORMED;
        }
        return SH_FRAME_VALID;
    }
    if (hdr.boot_epoch != current_epoch) {
        return SH_FRAME_MALFORMED;
    }

    switch (hdr.op) {
        case SH_OP_OPEN_BEGIN: {
            uint32_t m_len, pef_len, pay_len;
            if (hdr.flags != 0u || hdr.payload_len != 16u) return SH_FRAME_MALFORMED;
            m_len = SheepHybridReadBE32(body + 4);
            pef_len = SheepHybridReadBE32(body + 8);
            pay_len = SheepHybridReadBE32(body + 12);
            if (m_len != SH_MANIFEST_LEN || pef_len == 0u || pay_len == 0u) {
                return SH_FRAME_MALFORMED;
            }
            return SH_FRAME_VALID;
        }
        case SH_OP_OPEN_CHUNK: {
            uint32_t chunk_len;
            if ((hdr.flags & ~1u) != 0u || hdr.payload_len != 12u) return SH_FRAME_MALFORMED;
            chunk_len = SheepHybridReadBE32(body + 8);
            return (chunk_len >= 1u && chunk_len <= SH_MAX_CHUNK)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_OPEN_COMMIT:
        case SH_OP_CLOSE:
            return (hdr.flags == 0u && hdr.payload_len == 0u)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        case SH_OP_SUBMIT: {
            uint32_t req_len;
            if (hdr.flags != 0u || hdr.payload_len != 12u) return SH_FRAME_MALFORMED;
            req_len = SheepHybridReadBE32(body + 8);
            return (req_len <= SH_MAX_CHUNK) ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_POLL: {
            uint32_t out_cap;
            if (hdr.flags != 0u || hdr.payload_len != 8u) return SH_FRAME_MALFORMED;
            out_cap = SheepHybridReadBE32(body + 4);
            return (out_cap <= SH_POLL_MAX_CAP) ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_STREAM_BEGIN: {
            uint32_t total_bytes, meta_len;
            if ((hdr.flags & ~1u) != 0u || hdr.payload_len != 16u) return SH_FRAME_MALFORMED;
            total_bytes = SheepHybridReadBE32(body + 4);
            meta_len = SheepHybridReadBE32(body + 12);
            if (meta_len > SH_MAX_STREAM_META_BYTES) return SH_FRAME_MALFORMED;
            if ((hdr.flags & SH_STREAM_FLAG_DOWNLOAD) != 0u && total_bytes != 0u) {
                return SH_FRAME_MALFORMED;
            }
            return SH_FRAME_VALID;
        }
        case SH_OP_STREAM_CHUNK: {
            if ((hdr.flags & ~1u) != 0u || hdr.payload_len != 16u) return SH_FRAME_MALFORMED;
            if ((hdr.flags & SH_STREAM_FLAG_DOWNLOAD) != 0u) {
                uint32_t grant = SheepHybridReadBE32(body + 4);
                uint32_t buf_addr = SheepHybridReadBE32(body + 8);
                uint32_t chunk_len = SheepHybridReadBE32(body + 12);
                return (grant >= 1u && grant <= SH_STREAM_MAX_CREDITS &&
                        buf_addr == 0u && chunk_len == 0u)
                    ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
            } else {
                uint32_t chunk_len = SheepHybridReadBE32(body + 12);
                return (chunk_len >= 1u && chunk_len <= SH_MAX_CHUNK)
                    ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
            }
        }
        case SH_OP_STREAM_COMMIT:
            return ((hdr.flags & ~1u) == 0u && hdr.payload_len == 8u)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        case SH_OP_VIEWPORT_OPEN: {
            uint16_t tile_size, max_inflight;
            if (hdr.flags != 0u || hdr.payload_len != 8u) return SH_FRAME_MALFORMED;
            tile_size = SheepHybridReadBE16(body + 4);
            max_inflight = SheepHybridReadBE16(body + 6);
            return (tile_size == SH_TILE_SIZE &&
                    max_inflight >= 1u && max_inflight <= SH_TILE_MAX_INFLIGHT)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_TILE_ACK:
            return (hdr.flags == 0u && hdr.payload_len == 8u)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        case SH_OP_CANCEL:
            return (hdr.flags == 0u && hdr.payload_len == 4u)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        case SH_OP_RENDER_TILE: {
            uint16_t w, h;
            if (hdr.flags != 0u || hdr.payload_len != 12u) return SH_FRAME_MALFORMED;
            w = SheepHybridReadBE16(body + 8);
            h = SheepHybridReadBE16(body + 10);
            return (w >= 1u && w <= SH_TILE_SIZE && h >= 1u && h <= SH_TILE_SIZE)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_SURFACE_OPEN: {
            uint32_t w, h;
            if (hdr.flags != 0u || hdr.payload_len != 8u) return SH_FRAME_MALFORMED;
            w = SheepHybridReadBE32(body + 0);
            h = SheepHybridReadBE32(body + 4);
            return (w >= 1u && h >= 1u) ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_SURFACE_RENDER:
            return (hdr.flags == 0u && hdr.payload_len == 12u)
                ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        case SH_OP_SURFACE_ACQUIRE: {
            uint32_t dst_rowbytes;
            if (hdr.flags != 0u || hdr.payload_len != 16u) return SH_FRAME_MALFORMED;
            dst_rowbytes = SheepHybridReadBE32(body + 4);
            return (dst_rowbytes >= 1u) ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        case SH_OP_GET_LAST_ERROR: {
            uint32_t out_cap;
            if (hdr.flags != 0u || hdr.payload_len != 8u) return SH_FRAME_MALFORMED;
            out_cap = SheepHybridReadBE32(body + 4);
            return (out_cap <= SH_MAX_DIAG_ERR_BYTES) ? SH_FRAME_VALID : SH_FRAME_MALFORMED;
        }
        default:
            return SH_FRAME_MALFORMED;
    }
}
#endif /* SH_ENABLE_HOST_VALIDATION */

SheepHybridReply SheepHybridDecodeReply(const uint32_t regs[4])
{
    SheepHybridReply rep;
    uint32_t d0 = regs[0];
    uint32_t tag = d0 & SH_REPLY_TAG_MASK;
    memset(&rep, 0, sizeof(rep));

    if (tag == SH_REPLY_OK_TAG) {
        rep.ok = 1;
        rep.code = (uint16_t)(d0 & 0x7FFFu);
        rep.d1 = regs[1];
        rep.d2 = regs[2];
        rep.d3 = regs[3];
    } else if (tag == SH_REPLY_ERR_TAG) {
        rep.is_error = 1;
        rep.code = (uint16_t)(d0 & 0x7FFFu);
        rep.d1 = regs[1];
        rep.d2 = regs[2];
        rep.d3 = regs[3];
    }
    return rep;
}

SheepHybridHelloReply SheepHybridDecodeHelloReply(const uint32_t regs[4])
{
    SheepHybridReply raw = SheepHybridDecodeReply(regs);
    SheepHybridHelloReply rep;
    memset(&rep, 0, sizeof(rep));
    rep.ok = raw.ok;
    rep.is_error = raw.is_error;
    rep.caps_or_err = raw.code;
    if (raw.ok) {
        rep.major = (uint16_t)((raw.d1 >> 16) & 0xFFFFu);
        rep.minor = (uint16_t)(raw.d1 & 0xFFFFu);
        rep.boot_epoch = raw.d2;
        rep.max_chunk_bytes = raw.d3;
    }
    return rep;
}

const char *SheepHybridErrorName(uint16_t code)
{
    switch (code) {
        case SH_ERR_DISABLED:         return "DISABLED";
        case SH_ERR_BAD_VERSION:      return "BAD_VERSION";
        case SH_ERR_MALFORMED:        return "MALFORMED";
        case SH_ERR_STALE_EPOCH:      return "STALE_EPOCH";
        case SH_ERR_STALE_SESSION:    return "STALE_SESSION";
        case SH_ERR_BUSY:             return "BUSY";
        case SH_ERR_OVERFLOW:         return "OVERFLOW";
        case SH_ERR_UNAPPROVED:       return "UNAPPROVED";
        case SH_ERR_FORBIDDEN_MEM:    return "FORBIDDEN_MEM";
        case SH_ERR_TIMEOUT:          return "TIMEOUT";
        case SH_ERR_CANCELLED:        return "CANCELLED";
        case SH_ERR_INTERNAL:         return "INTERNAL";
        case SH_ERR_REVOKED:          return "REVOKED";
        case SH_ERR_PENDING_APPROVAL: return "PENDING";
        case SH_ERR_STALE_REV:        return "STALE_REV";
        case SH_ERR_WORKER_TRAP:      return "TRAP";
        case SH_ERR_WORKER_EXITED:    return "EXITED";
        case SH_ERR_QUOTA_EXCEEDED:   return "QUOTA";
        case SH_ERR_NO_DATA:          return "NO_DATA";
        default:                      return "ERR_UNKNOWN";
    }
}

static int valid_package_id_char(uint8_t c, int first)
{
    if (c >= 'a' && c <= 'z') return 1;
    if (c >= '0' && c <= '9') return 1;
    if (!first && (c == '.' || c == '_' || c == '-')) return 1;
    return 0;
}

static int decode_padded_string(const uint8_t *src, size_t width, char *dst, int is_pkg_id)
{
    size_t i = 0;
    size_t len = width;
    while (i < width) {
        if (src[i] == 0) {
            len = i;
            break;
        }
        i++;
    }
    if (len == 0) {
        return 0;
    }
    for (i = len; i < width; i++) {
        if (src[i] != 0) {
            return 0;
        }
    }
    for (i = 0; i < len; i++) {
        uint8_t c = src[i];
        if (is_pkg_id) {
            if (!valid_package_id_char(c, i == 0)) return 0;
        } else {
            if (c < 0x21u || c > 0x7Eu) return 0;
        }
        dst[i] = (char)c;
    }
    dst[len] = '\0';
    return 1;
}

int SheepHybridParseManifest(const uint8_t *buf, size_t len, SheepHybridManifest *out)
{
    uint32_t expected_payload_off;
    if (!buf || !out || len != SH_MANIFEST_LEN) {
        return 1;
    }
    if (buf[0] != SH_MANIFEST_MAGIC_0 ||
        buf[1] != SH_MANIFEST_MAGIC_1 ||
        buf[2] != SH_MANIFEST_MAGIC_2 ||
        buf[3] != SH_MANIFEST_MAGIC_3) {
        return 2;
    }

    memset(out, 0, sizeof(*out));
    out->format_major         = SheepHybridReadBE16(buf + 4);
    out->format_minor         = SheepHybridReadBE16(buf + 6);
    out->header_len           = SheepHybridReadBE16(buf + 8);
    out->flags                = SheepHybridReadBE16(buf + 10);
    out->required_features    = SheepHybridReadBE16(buf + 12);
    out->optional_features    = SheepHybridReadBE16(buf + 14);
    out->min_sdk_major        = SheepHybridReadBE16(buf + 16);
    out->min_sdk_minor        = SheepHybridReadBE16(buf + 18);
    out->min_runtime_major    = SheepHybridReadBE16(buf + 20);
    out->min_runtime_minor    = SheepHybridReadBE16(buf + 22);
    out->module_abi_major     = SheepHybridReadBE16(buf + 24);
    out->module_abi_minor     = SheepHybridReadBE16(buf + 26);
    out->pef_offset           = SheepHybridReadBE32(buf + 28);
    out->pef_length           = SheepHybridReadBE32(buf + 32);
    out->payload_offset       = SheepHybridReadBE32(buf + 36);
    out->payload_length       = SheepHybridReadBE32(buf + 40);
    out->requested_mem_mib    = SheepHybridReadBE32(buf + 44);
    out->requested_timeout_ms = SheepHybridReadBE32(buf + 48);
    memcpy(out->pef_sha256, buf + 52, 32);
    memcpy(out->payload_sha256, buf + 84, 32);
    out->sig_offset           = SheepHybridReadBE32(buf + 212);
    out->sig_length           = SheepHybridReadBE32(buf + 216);

    if (out->format_major != SH_PROTO_MAJOR ||
        (out->format_minor != SH_PROTO_MINOR && out->format_minor != SH_PROTO_V11_MINOR)) {
        return 3;
    }
    if (out->format_minor == SH_PROTO_MINOR) {
        if (out->module_abi_major != SH_MODULE_ABI_MAJOR || out->module_abi_minor != SH_MODULE_ABI_MINOR) {
            return 13;
        }
        if (out->header_len != SH_MANIFEST_LEN || out->flags != 0u) {
            return 4;
        }
        if (out->required_features != 0u) {
            return 11;
        }
        if ((out->optional_features & ~SH_FEAT_KNOWN_MASK) != 0u) {
            return 14;
        }
    } else {
        if (out->module_abi_major != SH_MODULE_ABI_MAJOR ||
            (out->module_abi_minor != SH_MODULE_ABI_MINOR && out->module_abi_minor != SH_PROTO_V11_MINOR)) {
            return 13;
        }
        if (out->header_len != SH_MANIFEST_LEN || out->flags != 0u) {
            return 4;
        }
        if ((out->required_features & ~SH_FEAT_V11_KNOWN_MASK) != 0u) {
            return 11;
        }
        if ((out->optional_features & ~SH_FEAT_V11_KNOWN_MASK) != 0u) {
            return 14;
        }
    }
    if (out->requested_mem_mib == 0u || out->requested_timeout_ms == 0u) {
        return 12;
    }
    if (out->pef_offset != 0u || out->pef_length == 0u || out->pef_length > 0x7FFFFFF8u) {
        return 5;
    }
    expected_payload_off = (out->pef_length + 7u) & ~7u;
    if (out->payload_offset != expected_payload_off || out->payload_length == 0u) {
        return 6;
    }
    if (out->payload_offset > 0x7FFFFFFFu ||
        out->payload_length > 0x7FFFFFFFu - out->payload_offset) {
        return 7;
    }
    if (out->sig_length == 0u) {
        if (out->sig_offset != 0u) {
            return 8;
        }
    } else {
        if (out->sig_length < SH_SIG_MIN_TOTAL_LEN || out->sig_length > SH_SIG_MAX_TOTAL_LEN) {
            return 8;
        }
        if (out->sig_offset <= out->payload_offset) {
            return 8;
        }
        if ((uint64_t)out->sig_offset + (uint64_t)out->sig_length !=
            (uint64_t)out->payload_offset + (uint64_t)out->payload_length) {
            return 8;
        }
    }
    if (!decode_padded_string(buf + 116, 64, out->package_id, 1)) {
        return 9;
    }
    if (!decode_padded_string(buf + 180, 32, out->app_version, 0)) {
        return 10;
    }
    return 0;
}

uint32_t SheepHybridFnv1a32(const uint8_t *data, size_t len)
{
    uint32_t h = 0x811C9DC5u;
    size_t i;
    for (i = 0; i < len; i++) {
        h ^= (uint32_t)data[i];
        h *= 0x01000193u;
    }
    return h;
}

/* FIPS 180-4 SHA-256 */
static const uint32_t k_sha256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

#define SH_ROTR(x, n) (((x) >> (n)) | ((x) << (32u - (n))))

static void sha256_transform(SheepHybridSha256Ctx *ctx, const uint8_t data[64])
{
    uint32_t m[64];
    uint32_t a, b, c, d, e, f, g, h, t1, t2;
    size_t i;

    for (i = 0; i < 16; i++) {
        m[i] = SheepHybridReadBE32(data + i * 4);
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = SH_ROTR(m[i - 15], 7u) ^ SH_ROTR(m[i - 15], 18u) ^ (m[i - 15] >> 3);
        uint32_t s1 = SH_ROTR(m[i - 2], 17u) ^ SH_ROTR(m[i - 2], 19u) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }

    a = ctx->state[0];
    b = ctx->state[1];
    c = ctx->state[2];
    d = ctx->state[3];
    e = ctx->state[4];
    f = ctx->state[5];
    g = ctx->state[6];
    h = ctx->state[7];

    for (i = 0; i < 64; i++) {
        uint32_t s1 = SH_ROTR(e, 6u) ^ SH_ROTR(e, 11u) ^ SH_ROTR(e, 25u);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t s0 = SH_ROTR(a, 2u) ^ SH_ROTR(a, 13u) ^ SH_ROTR(a, 22u);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        t1 = h + s1 + ch + k_sha256[i] + m[i];
        t2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
    ctx->state[5] += f;
    ctx->state[6] += g;
    ctx->state[7] += h;
}

void SheepHybridSha256Init(SheepHybridSha256Ctx *ctx)
{
    ctx->datalen = 0u;
    ctx->bitlen = 0u;
    ctx->state[0] = 0x6a09e667u;
    ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u;
    ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu;
    ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu;
    ctx->state[7] = 0x5be0cd19u;
}

void SheepHybridSha256Update(SheepHybridSha256Ctx *ctx, const uint8_t *data, size_t len)
{
    while (len > 0) {
        size_t take = 64u - ctx->datalen;
        if (take > len) {
            take = len;
        }
        memcpy(ctx->data + ctx->datalen, data, take);
        ctx->datalen += (uint32_t)take;
        data += take;
        len -= take;
        if (ctx->datalen == 64u) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512u;
            ctx->datalen = 0u;
        }
    }
}

void SheepHybridSha256Final(SheepHybridSha256Ctx *ctx, uint8_t out_digest[32])
{
    uint32_t i = ctx->datalen;
    ctx->bitlen += (uint64_t)ctx->datalen * 8u;

    ctx->data[i++] = 0x80u;
    if (i > 56u) {
        while (i < 64u) {
            ctx->data[i++] = 0u;
        }
        sha256_transform(ctx, ctx->data);
        i = 0u;
    }
    while (i < 56u) {
        ctx->data[i++] = 0u;
    }
    SheepHybridWriteBE32(ctx->data + 56, (uint32_t)(ctx->bitlen >> 32));
    SheepHybridWriteBE32(ctx->data + 60, (uint32_t)(ctx->bitlen & 0xFFFFFFFFu));
    sha256_transform(ctx, ctx->data);

    for (i = 0; i < 8u; i++) {
        SheepHybridWriteBE32(out_digest + i * 4, ctx->state[i]);
    }
}

void SheepHybridHexLower(const uint8_t *src, size_t len, char *out_str)
{
    static const char k_hex[] = "0123456789abcdef";
    size_t i;
    for (i = 0; i < len; i++) {
        out_str[i * 2]     = k_hex[(src[i] >> 4) & 0x0Fu];
        out_str[i * 2 + 1] = k_hex[src[i] & 0x0Fu];
    }
    out_str[len * 2] = '\0';
}

void SheepHybridPollBudgetInit(
    SheepHybridPollBudget *b,
    uint32_t now_ticks,
    uint32_t max_bytes,
    uint32_t max_ticks)
{
    b->start_ticks = now_ticks;
    b->bytes_drained = 0u;
    b->max_bytes = max_bytes;
    b->max_ticks = max_ticks;
}

int SheepHybridPollBudgetAllow(const SheepHybridPollBudget *b, uint32_t now_ticks)
{
    if (b->bytes_drained >= b->max_bytes) {
        return 0;
    }
    if (b->bytes_drained > 0u && (uint32_t)(now_ticks - b->start_ticks) >= b->max_ticks) {
        return 0;
    }
    return 1;
}

void SheepHybridPollBudgetCharge(SheepHybridPollBudget *b, uint32_t bytes)
{
    if (UINT32_MAX - b->bytes_drained < bytes) {
        b->bytes_drained = UINT32_MAX;
    } else {
        b->bytes_drained += bytes;
    }
}

unsigned SheepHybridIdleDelayTicks(const SheepHybridSession *s, int waiting_for_reply)
{
    if (!s) {
        return 30u;
    }
    switch (s->state) {
        case SH_STATE_OPEN_BEGIN:
        case SH_STATE_OPEN_CHUNK:
        case SH_STATE_OPEN_COMMIT:
            return 1u;
        case SH_STATE_WAIT_OPEN_READY:
            return 10u;
        case SH_STATE_READY:
            return waiting_for_reply ? 2u : 30u;
        case SH_STATE_IDLE:
        case SH_STATE_FAILED:
        case SH_STATE_CLOSED:
        default:
            return 30u;
    }
}

static void close_fork_if_open(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    if (s->fork_open) {
        if (tr && tr->close_fork) {
            tr->close_fork(tr->user);
        }
        s->fork_open = 0;
    }
}

static void fail_session(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t err_code,
    const char *status,
    const char *detail)
{
    SheepHybridClose(s, tr);
    s->last_err_code = err_code;
    snprintf(s->status_str, sizeof(s->status_str), "%s", status);
    snprintf(s->detail_str, sizeof(s->detail_str), "%s", detail);
    s->state = SH_STATE_FAILED;
}

static int verify_zero_pad(const SheepHybridTransport *tr, uint32_t start_off, uint32_t length)
{
    uint8_t pad[8];
    uint32_t got = 0u;
    uint32_t i;

    if (length == 0u) return 1;
    if (length > sizeof(pad)) return 0;
    if (!tr || !tr->seek_fork || !tr->read_fork) return 0;
    if (tr->seek_fork(tr->user, start_off) != 0) return 0;
    if (tr->read_fork(tr->user, pad, length, &got) != 0 || got != length) return 0;
    for (i = 0; i < length; i++) {
        if (pad[i] != 0u) return 0;
    }
    return 1;
}

/*
 * Precondition: `s` must be zero-initialized on first use (or hold a prior
 * valid session state, which is closed before resetting `s`).
 */
int SheepHybridDiscover(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t required_caps)
{
    uint32_t val_b = 0u, val_c = 0u, val_k = 0u;
    int err_b, err_c, err_k;
    uint8_t pstr[1 + SH_WIRE_HELLO_LEN];
    uint32_t regs[4];

    if (!s || !tr || !tr->gestalt || !tr->trap) {
        return 0;
    }
    SheepHybridClose(s, tr);
    memset(s, 0, sizeof(*s));
    s->required_caps = required_caps;
    s->open_timeout_ticks = SH_DEFAULT_OPEN_TIMEOUT_TICKS;

    err_b = tr->gestalt(tr->user, SH_GESTALT_PROTO, &val_b);
    err_c = tr->gestalt(tr->user, SH_GESTALT_CAPS, &val_c);
    err_k = tr->gestalt(tr->user, SH_GESTALT_CHECK, &val_k);
    s->disc = SheepHybridValidateGestalt(err_b, val_b, err_c, val_c, err_k, val_k);

    if (s->disc.status == SH_DISCOVERY_ABSENT) {
        fail_session(s, tr, SH_ERR_DISABLED, "ABSENT", "No hybrid broker (no 0xfe67 call)");
        return 0;
    }
    if (s->disc.status == SH_DISCOVERY_BAD_MAGIC) {
        fail_session(s, tr, SH_ERR_MALFORMED, "BAD_MAGIC", "Gestalt magic mismatch");
        return 0;
    }
    if (s->disc.status == SH_DISCOVERY_BAD_KEY) {
        fail_session(s, tr, SH_ERR_MALFORMED, "BAD_KEY", "Gestalt key mismatch");
        return 0;
    }

    s->hello_attempted = 1;
    SheepHybridEncodeHello(pstr, ++s->next_req_id);
    if (!tr->trap(tr->user, pstr, regs)) {
        fail_session(s, tr, SH_ERR_INTERNAL, "INTERNAL", "Trap dispatch failed in HELLO");
        return 0;
    }
    s->hello = SheepHybridDecodeHelloReply(regs);
    if (!s->hello.ok || s->hello.boot_epoch == 0u) {
        const char *en = s->hello.is_error ? SheepHybridErrorName(s->hello.caps_or_err) : "HELLO_FAIL";
        fail_session(s, tr, s->hello.is_error ? s->hello.caps_or_err : SH_ERR_INTERNAL, en, "HELLO failed");
        return 0;
    }
    if (s->hello.major != SH_PROTO_MAJOR) {
        fail_session(s, tr, SH_ERR_BAD_VERSION, "BAD_VERSION", "Broker protocol mismatch (need 1.x)");
        return 0;
    }
    s->proto_minor = s->hello.minor;
    if ((s->hello.caps_or_err & required_caps) != required_caps) {
        fail_session(s, tr, SH_ERR_BAD_VERSION, "BAD_VERSION", "Broker missing required capability");
        return 0;
    }
    s->boot_epoch = s->hello.boot_epoch;
    s->max_chunk = (s->hello.max_chunk_bytes > 0u && s->hello.max_chunk_bytes < SH_MAX_CHUNK)
        ? s->hello.max_chunk_bytes
        : SH_MAX_CHUNK;
    snprintf(s->status_str, sizeof(s->status_str), "DISCOVERED");
    snprintf(s->detail_str, sizeof(s->detail_str), "Broker ready");
    return 1;
}

int SheepHybridOpen(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t allow_optional_features)
{
    uint32_t eof_len = 0u;
    int merr;

    if (!s || !tr || !tr->read_manifest || !tr->open_fork ||
        !tr->seek_fork || !tr->read_fork || !tr->close_fork) {
        return 0;
    }
    if (s->boot_epoch == 0u) {
        fail_session(s, tr, SH_ERR_STALE_EPOCH, "FAIL", "Open called before discover");
        return 0;
    }
    s->allow_optional_features = allow_optional_features;

    if (tr->read_manifest(tr->user, s->manifest_buf) != 0) {
        fail_session(s, tr, SH_ERR_MALFORMED, "MALFORMED", "Missing or invalid 'ShHM' ID 128");
        return 0;
    }
    merr = SheepHybridParseManifest(s->manifest_buf, SH_MANIFEST_LEN, &s->manifest);
    if (merr != 0) {
        char msg[sizeof(s->detail_str)];
        snprintf(msg, sizeof(msg), "Manifest parse err %d", merr);
        fail_session(s, tr, SH_ERR_MALFORMED, "MALFORMED", msg);
        return 0;
    }
    if ((s->manifest.optional_features & ~allow_optional_features) != 0u) {
        fail_session(s, tr, SH_ERR_MALFORMED, "MALFORMED", "Disallowed manifest optional_features");
        return 0;
    }
    s->manifest_ok = 1;

    if (tr->open_fork(tr->user, &eof_len) != 0) {
        fail_session(s, tr, SH_ERR_INTERNAL, "FAIL", "Open data fork read-only failed");
        return 0;
    }
    s->fork_open = 1;
    if (eof_len != s->manifest.payload_offset + s->manifest.payload_length) {
        fail_session(s, tr, SH_ERR_MALFORMED, "MALFORMED", "Data fork length mismatch");
        return 0;
    }
    s->state = SH_STATE_OPEN_BEGIN;
    snprintf(s->detail_str, sizeof(s->detail_str), "Opening 1.0 session...");
    return 1;
}

static void step_open_begin(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    uint8_t pstr[1 + SH_WIRE_OPEN_BEGIN_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    SheepHybridEncodeOpenBegin(
        pstr,
        s->boot_epoch,
        ++s->next_req_id,
        (uint32_t)(uintptr_t)s->manifest_buf,
        SH_MANIFEST_LEN,
        s->manifest.pef_length,
        s->manifest.payload_length);
    if (!tr->trap(tr->user, pstr, regs)) {
        fail_session(s, tr, SH_ERR_INTERNAL, "INTERNAL", "Trap failed in OPEN_BEGIN");
        return;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        const char *en = rep.is_error ? SheepHybridErrorName(rep.code) : "OPEN_FAIL";
        fail_session(s, tr, rep.is_error ? rep.code : SH_ERR_INTERNAL, en, "OPEN_BEGIN rejected");
        return;
    }
    s->session_id = rep.d1;
    s->session_gen = rep.d2;
    s->last_session_id = rep.d1;
    s->last_session_gen = rep.d2;
    if (rep.d3 > 0u && rep.d3 < s->max_chunk) {
        s->max_chunk = rep.d3;
    }
    s->stream_phase = 0;
    s->stream_offset = 0u;
    if (tr->seek_fork(tr->user, 0u) != 0) {
        fail_session(s, tr, SH_ERR_INTERNAL, "FAIL", "Seek(0) failed");
        return;
    }
    s->state = SH_STATE_OPEN_CHUNK;
    snprintf(s->detail_str, sizeof(s->detail_str), "Streaming package...");
}

static void step_open_chunk(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    int iter;
    for (iter = 0; iter < 2; iter++) {
        uint32_t total = (s->stream_phase == 0)
            ? s->manifest.pef_length
            : s->manifest.payload_length;
        uint32_t rem = total - s->stream_offset;
        uint32_t want, got = 0u;
        uint8_t pstr[1 + SH_WIRE_OPEN_CHUNK_LEN];
        uint32_t regs[4];
        SheepHybridReply rep;

        if (rem == 0u) {
            if (s->stream_phase == 0) {
                s->pad_zero_ok = verify_zero_pad(
                    tr,
                    s->manifest.pef_length,
                    s->manifest.payload_offset - s->manifest.pef_length);
                if (!s->pad_zero_ok) {
                    fail_session(s, tr, SH_ERR_MALFORMED, "MALFORMED", "Non-zero pad bytes");
                    return;
                }
                if (tr->seek_fork(tr->user, s->manifest.payload_offset) != 0) {
                    fail_session(s, tr, SH_ERR_INTERNAL, "FAIL", "Seek(payload) failed");
                    return;
                }
                s->stream_phase = 1;
                s->stream_offset = 0u;
                continue;
            }
            close_fork_if_open(s, tr);
            s->state = SH_STATE_OPEN_COMMIT;
            snprintf(s->detail_str, sizeof(s->detail_str), "Committing package...");
            return;
        }

        want = (rem > s->max_chunk) ? s->max_chunk : rem;
        if (tr->read_fork(tr->user, s->chunk_buf, want, &got) != 0 || got != want) {
            fail_session(s, tr, SH_ERR_INTERNAL, "FAIL", "Fork read failed during stream");
            return;
        }

        SheepHybridEncodeOpenChunk(
            pstr,
            s->boot_epoch,
            s->session_id,
            s->session_gen,
            ++s->next_req_id,
            (uint16_t)s->stream_phase,
            s->stream_offset,
            (uint32_t)(uintptr_t)s->chunk_buf,
            got);
        if (!tr->trap(tr->user, pstr, regs)) {
            fail_session(s, tr, SH_ERR_INTERNAL, "INTERNAL", "Trap failed in OPEN_CHUNK");
            return;
        }
        rep = SheepHybridDecodeReply(regs);
        if (!rep.ok) {
            const char *en = rep.is_error ? SheepHybridErrorName(rep.code) : "CHUNK_FAIL";
            fail_session(s, tr, rep.is_error ? rep.code : SH_ERR_INTERNAL, en, "OPEN_CHUNK rejected");
            return;
        }
        s->stream_offset += got;
    }
}

static void step_open_commit(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    uint8_t pstr[1 + SH_WIRE_OPEN_COMMIT_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    SheepHybridEncodeOpenCommit(
        pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id);
    if (!tr->trap(tr->user, pstr, regs)) {
        fail_session(s, tr, SH_ERR_INTERNAL, "INTERNAL", "Trap failed in OPEN_COMMIT");
        return;
    }
    rep = SheepHybridDecodeReply(regs);
    if (rep.ok || (rep.is_error && rep.code == SH_ERR_PENDING_APPROVAL)) {
        s->wait_start_ticks = tr->ticks ? tr->ticks(tr->user) : 0u;
        s->state = SH_STATE_WAIT_OPEN_READY;
        snprintf(s->detail_str, sizeof(s->detail_str),
                 rep.ok ? "Waiting for OPEN_READY..." : "Awaiting approval...");
        return;
    }
    {
        const char *en = rep.is_error ? SheepHybridErrorName(rep.code) : "COMMIT_FAIL";
        fail_session(s, tr, rep.is_error ? rep.code : SH_ERR_INTERNAL, en, "OPEN_COMMIT rejected");
    }
}

static void step_wait_open_ready(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    SheepHybridReply rep;

    if (!SheepHybridPoll(s, tr, (uint32_t)(uintptr_t)s->chunk_buf, SH_MAX_CHUNK, &rep)) {
        fail_session(s, tr, SH_ERR_INTERNAL, "INTERNAL", "Trap failed in POLL");
        return;
    }
    if (rep.is_error) {
        if (rep.code == SH_ERR_NO_DATA) {
            uint32_t now = tr->ticks ? tr->ticks(tr->user) : 0u;
            uint32_t timeout = s->open_timeout_ticks ? s->open_timeout_ticks : SH_DEFAULT_OPEN_TIMEOUT_TICKS;
            if ((uint32_t)(now - s->wait_start_ticks) >= timeout) {
                fail_session(s, tr, SH_ERR_TIMEOUT, "TIMEOUT", "Timed out waiting for OPEN_READY");
            }
            return;
        }
        fail_session(s, tr, rep.code, SheepHybridErrorName(rep.code), "Wait for OPEN_READY failed");
        return;
    }
    if (rep.ok && rep.code == SH_EVT_OPEN_READY) {
        if (rep.d2 != SH_MODULE_ABI_VER &&
            !(s->proto_minor >= SH_PROTO_V11_MINOR && rep.d2 == SH_ABI_VERSION_V11)) {
            fail_session(s, tr, SH_ERR_BAD_VERSION, "BAD_VERSION", "Worker ABI mismatch (need 1.x)");
            return;
        }
        s->open_ok = 1;
        s->state = SH_STATE_READY;
        snprintf(s->status_str, sizeof(s->status_str), "READY");
        snprintf(s->detail_str, sizeof(s->detail_str), "Session ready");
        return;
    }
    if (rep.ok && (rep.code == SH_EVT_JOB_ERROR || rep.code == SH_EVT_SESSION_CLOSED)) {
        const char *en = (rep.code == SH_EVT_SESSION_CLOSED && rep.d2 == 0u)
            ? "CLOSED" : SheepHybridErrorName((uint16_t)rep.d2);
        fail_session(s, tr, (uint16_t)rep.d2, en, "Session error before OPEN_READY");
    }
}

unsigned SheepHybridStep(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    if (!s || !tr) {
        return 30u;
    }
    switch (s->state) {
        case SH_STATE_OPEN_BEGIN:
            step_open_begin(s, tr);
            return 1u;
        case SH_STATE_OPEN_CHUNK:
            step_open_chunk(s, tr);
            return 1u;
        case SH_STATE_OPEN_COMMIT:
            step_open_commit(s, tr);
            return 1u;
        case SH_STATE_WAIT_OPEN_READY:
            step_wait_open_ready(s, tr);
            return 10u;
        case SH_STATE_READY:
        case SH_STATE_IDLE:
        case SH_STATE_FAILED:
        case SH_STATE_CLOSED:
        default:
            return 30u;
    }
}

int SheepHybridSubmit(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t expected_rev,
    uint32_t app_op,
    uint32_t req_guest_addr,
    uint32_t req_len,
    uint32_t *out_req_id)
{
    uint8_t pstr[1 + SH_WIRE_SUBMIT_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return 0;
    }
    SheepHybridEncodeSubmit(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id, doc_handle, expected_rev, app_op, req_guest_addr, req_len);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "INTERNAL");
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "%s",
                 rep.is_error ? SheepHybridErrorName(rep.code) : "SUBMIT_FAIL");
        return 0;
    }
    if (out_req_id) {
        *out_req_id = rep.d1;
    }
    return 1;
}

int SheepHybridOpenViewport(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint16_t width,
    uint16_t height,
    uint16_t tile_size,
    uint16_t max_inflight,
    uint32_t *out_viewport_gen)
{
    uint8_t pstr[1 + SH_WIRE_VIEWPORT_OPEN_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return 0;
    }
    SheepHybridEncodeViewportOpen(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id, width, height, tile_size, max_inflight);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "INTERNAL");
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "%s",
                 rep.is_error ? SheepHybridErrorName(rep.code) : "VP_FAIL");
        return 0;
    }
    s->viewport_gen = rep.d1;
    if (out_viewport_gen) {
        *out_viewport_gen = rep.d1;
    }
    return 1;
}

int SheepHybridRequestTile(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    int32_t x,
    int32_t y,
    uint16_t w,
    uint16_t h,
    uint32_t *out_req_id)
{
    uint8_t pstr[1 + SH_WIRE_RENDER_TILE_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return 0;
    }
    SheepHybridEncodeRenderTile(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        s->viewport_gen, ++s->next_req_id, doc_handle, x, y, w, h);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "INTERNAL");
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "%s",
                 rep.is_error ? SheepHybridErrorName(rep.code) : "TILE_FAIL");
        return 0;
    }
    if (out_req_id) {
        *out_req_id = rep.d1;
    }
    return 1;
}

int SheepHybridPoll(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t out_guest_addr,
    uint32_t out_cap,
    SheepHybridReply *out_reply)
{
    uint8_t pstr[1 + SH_WIRE_POLL_LEN];
    uint32_t regs[4];

    if (!s || !tr || !tr->trap || !out_reply || s->session_id == 0u || s->boot_epoch == 0u) {
        return 0;
    }
    SheepHybridEncodePoll(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id, out_guest_addr, out_cap);
    if (!tr->trap(tr->user, pstr, regs)) {
        return 0;
    }
    *out_reply = SheepHybridDecodeReply(regs);
    return 1;
}

int SheepHybridAckTile(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t viewport_gen,
    uint32_t tile_seq,
    SheepHybridReply *out_reply)
{
    uint8_t pstr[1 + SH_WIRE_TILE_ACK_LEN];
    uint32_t regs[4];

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return 0;
    }
    SheepHybridEncodeTileAck(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id, viewport_gen, tile_seq);
    if (!tr->trap(tr->user, pstr, regs)) {
        return 0;
    }
    if (out_reply) {
        *out_reply = SheepHybridDecodeReply(regs);
    }
    return 1;
}

int SheepHybridCancel(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t target_request_id,
    SheepHybridReply *out_reply)
{
    uint8_t pstr[1 + SH_WIRE_CANCEL_LEN];
    uint32_t regs[4];

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return 0;
    }
    SheepHybridEncodeCancel(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id, target_request_id);
    if (!tr->trap(tr->user, pstr, regs)) {
        return 0;
    }
    if (out_reply) {
        *out_reply = SheepHybridDecodeReply(regs);
    }
    return 1;
}

void SheepHybridClose(SheepHybridSession *s, const SheepHybridTransport *tr)
{
    uint8_t pstr[1 + SH_WIRE_CLOSE_LEN];
    uint32_t regs[4];

    if (!s) {
        return;
    }
    close_fork_if_open(s, tr);
    if (s->session_id != 0u && s->boot_epoch != 0u && tr && tr->trap) {
        SheepHybridEncodeClose(
            pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id);
        (void)tr->trap(tr->user, pstr, regs);
    }
    s->session_id = 0u;
    s->session_gen = 0u;
    s->viewport_gen = 0u;
    s->open_ok = 0;
    if (s->state != SH_STATE_FAILED) {
        s->state = SH_STATE_CLOSED;
    }
}

int SheepHybridSurfaceOpen(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t width,
    uint32_t height,
    uint32_t *out_surface_gen)
{
    uint8_t pstr[1 + SH_WIRE_SURFACE_OPEN_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        if (s) {
            s->last_err_code = SH_ERR_STALE_SESSION;
        }
        return 0;
    }
    if (s->proto_minor < SH_PROTO_V11_MINOR) {
        s->last_err_code = SH_ERR_BAD_VERSION;
        snprintf(s->status_str, sizeof(s->status_str), "BAD_VERSION");
        return 0;
    }
    if (width == 0u || height == 0u) {
        s->last_err_code = SH_ERR_MALFORMED;
        return 0;
    }
    SheepHybridEncodeSurfaceOpen(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id, width, height);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "INTERNAL");
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "%s",
                 rep.is_error ? SheepHybridErrorName(rep.code) : "SURF_FAIL");
        return 0;
    }
    if (out_surface_gen) {
        *out_surface_gen = rep.d1;
    }
    return 1;
}

int SheepHybridSurfaceRender(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t surface_gen,
    uint32_t arg0,
    uint32_t arg1,
    uint32_t ts_ms,
    uint32_t *out_req_id)
{
    uint8_t pstr[1 + SH_WIRE_SURFACE_RENDER_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        if (s) {
            s->last_err_code = SH_ERR_STALE_SESSION;
        }
        return 0;
    }
    if (s->proto_minor < SH_PROTO_V11_MINOR) {
        s->last_err_code = SH_ERR_BAD_VERSION;
        snprintf(s->status_str, sizeof(s->status_str), "BAD_VERSION");
        return 0;
    }
    SheepHybridEncodeSurfaceRender(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        surface_gen, ++s->next_req_id, doc_handle, arg0, arg1, ts_ms);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "INTERNAL");
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "%s",
                 rep.is_error ? SheepHybridErrorName(rep.code) : "SURF_FAIL");
        return 0;
    }
    if (out_req_id) {
        *out_req_id = rep.d1;
    }
    return 1;
}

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
    int *out_updated)
{
    uint8_t pstr[1 + SH_WIRE_SURFACE_ACQUIRE_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (out_updated) {
        *out_updated = 0;
    }
    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        if (s) {
            s->last_err_code = SH_ERR_STALE_SESSION;
        }
        return 0;
    }
    if (s->proto_minor < SH_PROTO_V11_MINOR) {
        s->last_err_code = SH_ERR_BAD_VERSION;
        snprintf(s->status_str, sizeof(s->status_str), "BAD_VERSION");
        return 0;
    }
    if (!dst_buf || dst_rowbytes == 0u || w == 0u || h == 0u ||
        w > 0xFFFFu || h > 0xFFFFu || w > dst_rowbytes / 4u) {
        s->last_err_code = SH_ERR_MALFORMED;
        return 0;
    }
    SheepHybridEncodeSurfaceAcquire(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        surface_gen, ++s->next_req_id,
        (uint32_t)(uintptr_t)dst_buf, dst_rowbytes,
        (w << 16) | h, last_seq);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "INTERNAL");
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (rep.is_error && rep.code == SH_ERR_NO_DATA) {
        if (out_seq) *out_seq = last_seq;
        if (out_w) *out_w = w;
        if (out_h) *out_h = h;
        if (out_updated) *out_updated = 0;
        return 1;
    }
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        snprintf(s->status_str, sizeof(s->status_str), "%s",
                 rep.is_error ? SheepHybridErrorName(rep.code) : "ACQ_FAIL");
        return 0;
    }
    if (out_seq) *out_seq = rep.d1;
    if (out_w) *out_w = (rep.d2 >> 16) & 0xFFFFu;
    if (out_h) *out_h = rep.d2 & 0xFFFFu;
    if (out_updated) *out_updated = (rep.d3 != 0u) ? 1 : 0;
    return 1;
}

int SheepHybridGetLastError(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    char *out_buf,
    uint32_t out_cap,
    uint32_t *out_len,
    uint16_t *out_code)
{
    uint8_t pstr[1 + SH_WIRE_GET_LAST_ERROR_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;
    uint32_t cap;
    uint32_t n;

    if (out_len) *out_len = 0u;
    if (out_code) *out_code = 0u;
    if (!s || !tr || !tr->trap || s->boot_epoch == 0u) {
        if (s) {
            s->last_err_code = SH_ERR_STALE_EPOCH;
        }
        return 0;
    }
    if (s->proto_minor < SH_PROTO_V11_MINOR) {
        s->last_err_code = SH_ERR_BAD_VERSION;
        snprintf(s->status_str, sizeof(s->status_str), "BAD_VERSION");
        return 0;
    }
    cap = (out_cap > SH_MAX_DIAG_ERR_BYTES) ? SH_MAX_DIAG_ERR_BYTES : out_cap;
    if (cap > 0u && !out_buf) {
        s->last_err_code = SH_ERR_MALFORMED;
        return 0;
    }
    SheepHybridEncodeGetLastError(
        pstr, s->boot_epoch, s->session_id, s->session_gen,
        ++s->next_req_id,
        (cap > 0u) ? (uint32_t)(uintptr_t)out_buf : 0u, cap);
    if (!tr->trap(tr->user, pstr, regs)) {
        s->last_err_code = SH_ERR_INTERNAL;
        return 0;
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        s->last_err_code = rep.is_error ? rep.code : SH_ERR_INTERNAL;
        return 0;
    }
    /* Contract v1.1 OP_GET_LAST_ERROR reply: d0=OK, d1=bytes_written, d2=last_err_code, d3=0. */
    n = (rep.d1 > cap) ? cap : rep.d1;
    if (out_cap > 0u && n >= out_cap) {
        n = out_cap - 1u;
    }
    if (cap > 0u && out_buf) {
        out_buf[n] = '\0';
    }
    if (out_code) *out_code = (uint16_t)(rep.d2 & 0xFFFFu);
    if (out_len) *out_len = n;
    return 1;
}

static uint32_t event_budget_charge(const SheepHybridReply *rep)
{
    if (rep->code == SH_EVT_JOB_REPLY ||
        rep->code == SH_EVT_TILE_FRAME ||
        rep->code == SH_EVT_STREAM_CHUNK) {
        return (rep->d3 > 0u) ? rep->d3 : 64u;
    }
    return 64u;
}

static int dispatch_poll_event(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    const SheepHybridReply *rep,
    const uint8_t *buf,
    uint32_t dst_cap,
    const SheepHybridEventHandlers *handlers)
{
    if ((rep->code == SH_EVT_JOB_REPLY ||
         rep->code == SH_EVT_TILE_FRAME ||
         rep->code == SH_EVT_STREAM_CHUNK) &&
        rep->d3 > dst_cap) {
        s->last_err_code = SH_ERR_OVERFLOW;
        return -1;
    }
    switch (rep->code) {
        case SH_EVT_JOB_REPLY:
            if (handlers && handlers->on_job_reply) {
                handlers->on_job_reply(handlers->user_ctx, rep->d1, rep->d2, buf, rep->d3);
            }
            break;
        case SH_EVT_JOB_ERROR:
            if (handlers && handlers->on_job_error) {
                handlers->on_job_error(handlers->user_ctx, rep->d1, (uint16_t)rep->d2, rep->d3);
            }
            break;
        case SH_EVT_TILE_FRAME:
            if (rep->d1 != s->viewport_gen) {
                (void)SheepHybridAckTile(s, tr, rep->d1, rep->d2, NULL);
            } else if (handlers && handlers->on_tile_frame) {
                handlers->on_tile_frame(handlers->user_ctx, rep->d1, rep->d2, buf, rep->d3);
            }
            break;
        case SH_EVT_STREAM_CREDIT:
            if (handlers && handlers->on_stream_credit) {
                handlers->on_stream_credit(handlers->user_ctx, rep->d1, rep->d2);
            }
            break;
        case SH_EVT_STREAM_CHUNK:
            if (handlers && handlers->on_stream_chunk) {
                handlers->on_stream_chunk(handlers->user_ctx, rep->d1, rep->d2, buf, rep->d3);
            }
            break;
        case SH_EVT_OPEN_READY:
            if (s->state == SH_STATE_WAIT_OPEN_READY) {
                if (rep->d2 == SH_MODULE_ABI_VER ||
                    (s->proto_minor >= SH_PROTO_V11_MINOR && rep->d2 == SH_ABI_VERSION_V11)) {
                    s->open_ok = 1;
                    s->state = SH_STATE_READY;
                    snprintf(s->status_str, sizeof(s->status_str), "READY");
                    snprintf(s->detail_str, sizeof(s->detail_str), "Session ready");
                } else {
                    fail_session(s, tr, SH_ERR_BAD_VERSION, "BAD_VERSION", "Worker ABI mismatch (need 1.x)");
                }
            }
            break;
        case SH_EVT_SESSION_CLOSED: {
            const uint16_t err = rep->d2 ? (uint16_t)rep->d2 : SH_ERR_WORKER_EXITED;
            s->open_ok = 0;
            s->last_err_code = err;
            if (handlers && handlers->on_session_closed) {
                handlers->on_session_closed(handlers->user_ctx, err);
            }
            break;
        }
        default:
            break;
    }
    return 0;
}

int SheepHybridPump(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    const SheepHybridEventHandlers *handlers,
    uint32_t *out_events_handled)
{
    SheepHybridPollBudget budget;
    uint32_t handled = 0u;
    uint32_t now;

    if (out_events_handled) {
        *out_events_handled = 0u;
    }
    if (!s || !tr || !dst_buf || dst_cap == 0u) {
        if (s) {
            s->last_err_code = SH_ERR_MALFORMED;
        }
        return -1;
    }
    if (dst_cap > SH_POLL_MAX_CAP) {
        s->last_err_code = SH_ERR_OVERFLOW;
        return -1;
    }
    now = tr->ticks ? tr->ticks(tr->user) : 0u;
    SheepHybridPollBudgetInit(&budget, now, SH_IDLE_BYTE_BUDGET, SH_IDLE_MAX_TICKS);

    while (SheepHybridPollBudgetAllow(&budget, tr->ticks ? tr->ticks(tr->user) : 0u)) {
        SheepHybridReply rep;
        if (!SheepHybridPoll(s, tr, (uint32_t)(uintptr_t)dst_buf, dst_cap, &rep)) {
            s->last_err_code = SH_ERR_INTERNAL;
            if (out_events_handled) {
                *out_events_handled = handled;
            }
            return -1;
        }
        if (rep.is_error) {
            if (rep.code == SH_ERR_NO_DATA) {
                break;
            }
            s->last_err_code = rep.code;
            if (out_events_handled) {
                *out_events_handled = handled;
            }
            return -1;
        }
        if (!rep.ok) {
            break;
        }
        if (dispatch_poll_event(s, tr, &rep, dst_buf, dst_cap, handlers) != 0) {
            if (out_events_handled) {
                *out_events_handled = handled;
            }
            return -1;
        }
        SheepHybridPollBudgetCharge(&budget, event_budget_charge(&rep));
        handled++;
        if (rep.code == SH_EVT_SESSION_CLOSED) {
            if (out_events_handled) {
                *out_events_handled = handled;
            }
            return -1;
        }
    }
    if (out_events_handled) {
        *out_events_handled = handled;
    }
    return 0;
}

int SheepHybridDrainTilesEx(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    SheepHybridPollBudget *budget,
    SheepHybridTileCallback on_tile,
    void *user,
    const SheepHybridEventHandlers *handlers,
    SheepHybridReply *out_last_reply)
{
    int delivered = 0;
    if (!s || !tr || !dst_buf || !budget) {
        return -1;
    }
    while (SheepHybridPollBudgetAllow(budget, tr->ticks ? tr->ticks(tr->user) : 0u)) {
        SheepHybridReply rep;
        if (!SheepHybridPoll(s, tr, (uint32_t)(uintptr_t)dst_buf, dst_cap, &rep)) {
            return -1;
        }
        if (out_last_reply) {
            *out_last_reply = rep;
        }
        if (rep.is_error) {
            if (rep.code == SH_ERR_NO_DATA) {
                return delivered;
            }
            return -1;
        }
        if (rep.ok && rep.code == SH_EVT_TILE_FRAME) {
            uint32_t charge = (rep.d3 > 0u) ? rep.d3 : 64u;
            if (rep.d3 > dst_cap) {
                s->last_err_code = SH_ERR_OVERFLOW;
                return -1;
            }
            SheepHybridPollBudgetCharge(budget, charge);
            if (rep.d1 != s->viewport_gen) {
                (void)SheepHybridAckTile(s, tr, rep.d1, rep.d2, NULL);
                continue;
            }
            delivered++;
            if (on_tile && !on_tile(user, rep.d1, rep.d2, dst_buf, rep.d3)) {
                return delivered;
            }
            continue;
        }
        if (handlers) {
            if (dispatch_poll_event(s, tr, &rep, dst_buf, dst_cap, handlers) != 0) {
                return -1;
            }
            SheepHybridPollBudgetCharge(budget, event_budget_charge(&rep));
            if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
                return -1;
            }
            continue;
        }
        if (rep.ok && (rep.code == SH_EVT_JOB_ERROR || rep.code == SH_EVT_SESSION_CLOSED)) {
            return -1;
        }
        SheepHybridPollBudgetCharge(budget, 64u);
    }
    return delivered;
}

int SheepHybridDrainTiles(
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    SheepHybridPollBudget *budget,
    SheepHybridTileCallback on_tile,
    void *user,
    SheepHybridReply *out_last_reply)
{
    return SheepHybridDrainTilesEx(s, tr, dst_buf, dst_cap, budget, on_tile, user, NULL, out_last_reply);
}

static SheepHybridStreamRc stream_fail(SheepHybridStream *st, uint16_t err_code)
{
    st->last_err_code = err_code ? err_code : SH_ERR_INTERNAL;
    st->state = SH_STREAM_FAILED;
    return SH_STREAM_RC_ERROR;
}

static int stream_session_matches(const SheepHybridStream *st, const SheepHybridSession *s)
{
    return st && s && s->session_id != 0u && s->boot_epoch != 0u &&
           st->session_id == s->session_id && st->session_gen == s->session_gen;
}

SheepHybridStreamRc SheepHybridStreamUploadBegin(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t stream_kind,
    uint32_t total_bytes,
    const uint8_t *meta_buf,
    uint32_t meta_len)
{
    uint8_t pstr[1 + SH_WIRE_STREAM_BEGIN_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    memset(st, 0, sizeof(*st));
    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (meta_len > SH_MAX_STREAM_META_BYTES || (meta_len > 0u && !meta_buf)) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }

    SheepHybridEncodeStreamBegin(
        pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id,
        doc_handle, SH_STREAM_FLAG_UPLOAD, stream_kind, total_bytes,
        (meta_len > 0u) ? (uint32_t)(uintptr_t)meta_buf : 0u, meta_len);
    if (!tr->trap(tr->user, pstr, regs)) {
        return stream_fail(st, SH_ERR_INTERNAL);
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        return stream_fail(st, rep.is_error ? rep.code : SH_ERR_INTERNAL);
    }

    st->state = SH_STREAM_ACTIVE;
    st->dir = SH_STREAM_DIR_UPLOAD;
    st->session_id = s->session_id;
    st->session_gen = s->session_gen;
    st->doc_handle = doc_handle;
    st->stream_id = rep.d1;
    st->stream_kind = stream_kind;
    st->total_bytes = total_bytes;
    st->total_known = 1;
    st->credits_avail = (rep.d2 > 0u)
        ? ((rep.d2 > SH_STREAM_MAX_CREDITS) ? SH_STREAM_MAX_CREDITS : rep.d2)
        : SH_STREAM_MAX_CREDITS;
    st->max_chunk_bytes = (rep.d3 > 0u && rep.d3 <= SH_MAX_CHUNK) ? rep.d3 : SH_MAX_CHUNK;
    SheepHybridSha256Init(&st->sha_ctx);
    return SH_STREAM_RC_OK;
}

SheepHybridStreamRc SheepHybridStreamUploadChunkEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    const uint8_t *buf,
    uint32_t chunk_len,
    uint32_t *out_credits,
    const SheepHybridEventHandlers *handlers)
{
    uint8_t pstr[1 + SH_WIRE_STREAM_CHUNK_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;
    uint32_t poll_addr = handlers ? (uint32_t)(uintptr_t)s->chunk_buf : 0u;
    uint32_t poll_cap = handlers ? SH_MAX_CHUNK : 0u;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    if (!tr || !tr->trap || !stream_session_matches(st, s)) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (st->state != SH_STREAM_ACTIVE || st->dir != SH_STREAM_DIR_UPLOAD) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (!buf || chunk_len == 0u || chunk_len > st->max_chunk_bytes || chunk_len > SH_MAX_CHUNK) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (st->bytes_transferred > UINT32_MAX - chunk_len ||
        st->bytes_transferred + chunk_len > st->total_bytes) {
        return stream_fail(st, SH_ERR_OVERFLOW);
    }

    if (st->credits_avail == 0u) {
        int i;
        int got_credit = 0;
        for (i = 0; i < (handlers ? 64 : 1); i++) {
            if (!SheepHybridPoll(s, tr, poll_addr, poll_cap, &rep)) {
                return stream_fail(st, SH_ERR_INTERNAL);
            }
            if (rep.is_error) {
                if (rep.code == SH_ERR_NO_DATA) {
                    return SH_STREAM_RC_PENDING;
                }
                return stream_fail(st, rep.code);
            }
            if (rep.ok && rep.code == SH_EVT_STREAM_CREDIT && rep.d1 == st->stream_id) {
                st->credits_avail = (rep.d2 > SH_STREAM_MAX_CREDITS) ? SH_STREAM_MAX_CREDITS : rep.d2;
                if (out_credits) {
                    *out_credits = st->credits_avail;
                }
                if (st->credits_avail == 0u) {
                    return SH_STREAM_RC_PENDING;
                }
                got_credit = 1;
                break;
            }
            if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
                if (handlers) {
                    (void)dispatch_poll_event(s, tr, &rep, s->chunk_buf, SH_MAX_CHUNK, handlers);
                } else {
                    s->open_ok = 0;
                    s->last_err_code = rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED;
                }
                return stream_fail(st, rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED);
            }
            if (rep.ok && rep.code == SH_EVT_JOB_ERROR && (!handlers || rep.d1 == st->stream_id)) {
                return stream_fail(st, (uint16_t)rep.d2);
            }
            if (handlers) {
                if (dispatch_poll_event(s, tr, &rep, s->chunk_buf, SH_MAX_CHUNK, handlers) != 0) {
                    return stream_fail(st, s->last_err_code);
                }
                continue;
            }
            return stream_fail(st, SH_ERR_MALFORMED);
        }
        if (!got_credit) {
            return SH_STREAM_RC_PENDING;
        }
    }

    SheepHybridEncodeStreamChunk(
        pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id,
        SH_STREAM_FLAG_UPLOAD, st->stream_id, st->next_seq,
        (uint32_t)(uintptr_t)buf, chunk_len);
    if (!tr->trap(tr->user, pstr, regs)) {
        return stream_fail(st, SH_ERR_INTERNAL);
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        if (rep.is_error && rep.code == SH_ERR_BUSY) {
            st->credits_avail = 0u;
            if (out_credits) {
                *out_credits = 0u;
            }
            return SH_STREAM_RC_PENDING;
        }
        return stream_fail(st, rep.is_error ? rep.code : SH_ERR_INTERNAL);
    }

    SheepHybridSha256Update(&st->sha_ctx, buf, (size_t)chunk_len);
    st->bytes_transferred += chunk_len;
    st->next_seq++;
    st->credits_avail = (rep.d2 > SH_STREAM_MAX_CREDITS) ? SH_STREAM_MAX_CREDITS : rep.d2;
    /*
     * The 1.0 broker emits HYBRID_EVT_STREAM_CREDIT after StreamBegin and after
     * every upload chunk. Opportunistically drain a bounded batch here so large
     * uploads keep the broker event queue lean.
     */
    {
        int i;
        for (i = 0; i < 8; i++) {
            if (!SheepHybridPoll(s, tr, poll_addr, poll_cap, &rep)) {
                return stream_fail(st, SH_ERR_INTERNAL);
            }
            if (rep.is_error) {
                if (rep.code == SH_ERR_NO_DATA) {
                    break;
                }
                return stream_fail(st, rep.code);
            }
            if (rep.ok && rep.code == SH_EVT_STREAM_CREDIT && rep.d1 == st->stream_id) {
                st->credits_avail = (rep.d2 > SH_STREAM_MAX_CREDITS) ? SH_STREAM_MAX_CREDITS : rep.d2;
                continue;
            }
            if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
                if (handlers) {
                    (void)dispatch_poll_event(s, tr, &rep, s->chunk_buf, SH_MAX_CHUNK, handlers);
                } else {
                    s->open_ok = 0;
                    s->last_err_code = rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED;
                }
                return stream_fail(st, rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED);
            }
            if (rep.ok && rep.code == SH_EVT_JOB_ERROR && (!handlers || rep.d1 == st->stream_id)) {
                return stream_fail(st, (uint16_t)rep.d2);
            }
            if (handlers) {
                if (dispatch_poll_event(s, tr, &rep, s->chunk_buf, SH_MAX_CHUNK, handlers) != 0) {
                    return stream_fail(st, s->last_err_code);
                }
                continue;
            }
            return stream_fail(st, SH_ERR_MALFORMED);
        }
    }
    if (out_credits) {
        *out_credits = st->credits_avail;
    }
    return SH_STREAM_RC_OK;
}

SheepHybridStreamRc SheepHybridStreamUploadChunk(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    const uint8_t *buf,
    uint32_t chunk_len,
    uint32_t *out_credits)
{
    return SheepHybridStreamUploadChunkEx(st, s, tr, buf, chunk_len, out_credits, NULL);
}

SheepHybridStreamRc SheepHybridStreamUploadCommitEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *resp_buf,
    uint32_t resp_cap,
    uint32_t *out_resp_len,
    const SheepHybridEventHandlers *handlers)
{
    uint8_t pstr[1 + SH_WIRE_STREAM_COMMIT_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;
    int use_scratch = (handlers != NULL && resp_cap < SH_MAX_CHUNK);
    uint8_t *poll_buf;
    uint32_t poll_cap;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    if (st->state == SH_STREAM_DONE && st->dir == SH_STREAM_DIR_UPLOAD) {
        if (out_resp_len) {
            *out_resp_len = st->reply_len;
        }
        return SH_STREAM_RC_OK;
    }
    if (!tr || !tr->trap || !stream_session_matches(st, s)) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (st->dir != SH_STREAM_DIR_UPLOAD) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (resp_cap > SH_POLL_MAX_CAP || (resp_cap > 0u && !resp_buf)) {
        return stream_fail(st, SH_ERR_OVERFLOW);
    }

    if (st->state == SH_STREAM_ACTIVE) {
        if (st->bytes_transferred != st->total_bytes) {
            return stream_fail(st, SH_ERR_MALFORMED);
        }
        if (!st->sha256_ready) {
            SheepHybridSha256Final(&st->sha_ctx, st->sha256);
            st->sha256_ready = 1;
        }
        SheepHybridEncodeStreamCommit(
            pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id,
            st->doc_handle, SH_STREAM_FLAG_UPLOAD, st->stream_id,
            (uint32_t)(uintptr_t)st->sha256);
        if (!tr->trap(tr->user, pstr, regs)) {
            return stream_fail(st, SH_ERR_INTERNAL);
        }
        rep = SheepHybridDecodeReply(regs);
        if (!rep.ok) {
            if (rep.is_error && rep.code == SH_ERR_BUSY) {
                return SH_STREAM_RC_PENDING;
            }
            return stream_fail(st, rep.is_error ? rep.code : SH_ERR_INTERNAL);
        }
        st->state = SH_STREAM_COMMITTING;
    }

    if (st->state != SH_STREAM_COMMITTING) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }

    poll_buf = use_scratch ? s->chunk_buf : resp_buf;
    poll_cap = use_scratch ? SH_MAX_CHUNK : resp_cap;

    /* Drain any queued per-chunk STREAM_CREDIT (and interleaved) events ahead of JOB_REPLY. */
    {
        int i;
        for (i = 0; i < 64; i++) {
            if (!SheepHybridPoll(
                    s, tr, (poll_cap > 0u) ? (uint32_t)(uintptr_t)poll_buf : 0u, poll_cap, &rep)) {
                return stream_fail(st, SH_ERR_INTERNAL);
            }
            if (rep.is_error) {
                if (rep.code == SH_ERR_NO_DATA) {
                    return SH_STREAM_RC_PENDING;
                }
                return stream_fail(st, rep.code);
            }
            if (rep.ok && rep.code == SH_EVT_STREAM_CREDIT && rep.d1 == st->stream_id) {
                st->credits_avail = (rep.d2 > SH_STREAM_MAX_CREDITS) ? SH_STREAM_MAX_CREDITS : rep.d2;
                continue;
            }
            if (rep.ok && rep.code == SH_EVT_JOB_REPLY && rep.d1 == st->stream_id) {
                if (use_scratch) {
                    if (rep.d3 > resp_cap) {
                        return stream_fail(st, SH_ERR_OVERFLOW);
                    }
                    if (rep.d3 > 0u) {
                        memcpy(resp_buf, s->chunk_buf, (size_t)rep.d3);
                    }
                }
                st->reply_d2 = rep.d2;
                st->reply_len = rep.d3;
                st->state = SH_STREAM_DONE;
                if (out_resp_len) {
                    *out_resp_len = rep.d3;
                }
                return SH_STREAM_RC_OK;
            }
            if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
                if (handlers) {
                    (void)dispatch_poll_event(s, tr, &rep, poll_buf, poll_cap, handlers);
                } else {
                    s->open_ok = 0;
                    s->last_err_code = rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED;
                }
                return stream_fail(st, rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED);
            }
            if (rep.ok && rep.code == SH_EVT_JOB_ERROR && (!handlers || rep.d1 == st->stream_id)) {
                return stream_fail(st, (uint16_t)rep.d2);
            }
            if (handlers) {
                if (dispatch_poll_event(s, tr, &rep, poll_buf, poll_cap, handlers) != 0) {
                    return stream_fail(st, s->last_err_code);
                }
                continue;
            }
            return stream_fail(st, SH_ERR_MALFORMED);
        }
    }
    return SH_STREAM_RC_PENDING;
}

SheepHybridStreamRc SheepHybridStreamUploadCommit(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *resp_buf,
    uint32_t resp_cap,
    uint32_t *out_resp_len)
{
    return SheepHybridStreamUploadCommitEx(st, s, tr, resp_buf, resp_cap, out_resp_len, NULL);
}

SheepHybridStreamRc SheepHybridStreamDownloadBegin(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t doc_handle,
    uint32_t stream_kind,
    const uint8_t *meta_buf,
    uint32_t meta_len)
{
    uint8_t pstr[1 + SH_WIRE_STREAM_BEGIN_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    memset(st, 0, sizeof(*st));
    if (!s || !tr || !tr->trap || s->session_id == 0u || s->boot_epoch == 0u) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (meta_len > SH_MAX_STREAM_META_BYTES || (meta_len > 0u && !meta_buf)) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }

    SheepHybridEncodeStreamBegin(
        pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id,
        doc_handle, SH_STREAM_FLAG_DOWNLOAD, stream_kind, 0u,
        (meta_len > 0u) ? (uint32_t)(uintptr_t)meta_buf : 0u, meta_len);
    if (!tr->trap(tr->user, pstr, regs)) {
        return stream_fail(st, SH_ERR_INTERNAL);
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        return stream_fail(st, rep.is_error ? rep.code : SH_ERR_INTERNAL);
    }

    st->state = SH_STREAM_ACTIVE;
    st->dir = SH_STREAM_DIR_DOWNLOAD;
    st->session_id = s->session_id;
    st->session_gen = s->session_gen;
    st->doc_handle = doc_handle;
    st->stream_id = rep.d1;
    st->stream_kind = stream_kind;
    st->credits_avail = (rep.d2 > 0u)
        ? ((rep.d2 > SH_STREAM_MAX_CREDITS) ? SH_STREAM_MAX_CREDITS : rep.d2)
        : SH_STREAM_MAX_CREDITS;
    st->max_chunk_bytes = (rep.d3 > 0u && rep.d3 <= SH_MAX_CHUNK) ? rep.d3 : SH_MAX_CHUNK;
    SheepHybridSha256Init(&st->sha_ctx);
    return SH_STREAM_RC_OK;
}

SheepHybridStreamRc SheepHybridStreamDownloadPollEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    uint32_t *out_len,
    uint32_t *out_seq,
    const SheepHybridEventHandlers *handlers)
{
    SheepHybridReply rep;
    int i;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    if (!tr || !tr->trap || !stream_session_matches(st, s)) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (st->state != SH_STREAM_ACTIVE || st->dir != SH_STREAM_DIR_DOWNLOAD) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (!dst_buf || dst_cap > SH_POLL_MAX_CAP) {
        return stream_fail(st, SH_ERR_OVERFLOW);
    }

    for (i = 0; i < (handlers ? 64 : 1); i++) {
        if (!SheepHybridPoll(s, tr, (uint32_t)(uintptr_t)dst_buf, dst_cap, &rep)) {
            return stream_fail(st, SH_ERR_INTERNAL);
        }
        if (rep.is_error) {
            if (rep.code == SH_ERR_NO_DATA) {
                return SH_STREAM_RC_PENDING;
            }
            return stream_fail(st, rep.code);
        }
        if (rep.ok && rep.code == SH_EVT_STREAM_CREDIT && (!handlers || rep.d1 == st->stream_id)) {
            if (rep.d1 != st->stream_id || st->total_known) {
                return stream_fail(st, SH_ERR_MALFORMED);
            }
            st->total_bytes = rep.d2;
            st->total_known = 1;
            if (out_len) {
                *out_len = rep.d2;
            }
            if (out_seq) {
                *out_seq = 0u;
            }
            return SH_STREAM_RC_CREDIT;
        }
        if (rep.ok && rep.code == SH_EVT_STREAM_CHUNK && (!handlers || rep.d1 == st->stream_id)) {
            if (rep.d1 != st->stream_id || rep.d2 != st->next_seq) {
                return stream_fail(st, SH_ERR_MALFORMED);
            }
            if (rep.d3 > dst_cap || rep.d3 > st->max_chunk_bytes) {
                return stream_fail(st, SH_ERR_OVERFLOW);
            }
            if (st->bytes_transferred > UINT32_MAX - rep.d3) {
                return stream_fail(st, SH_ERR_OVERFLOW);
            }
            if (st->total_known && st->bytes_transferred + rep.d3 > st->total_bytes) {
                return stream_fail(st, SH_ERR_OVERFLOW);
            }
            if (rep.d3 > 0u) {
                SheepHybridSha256Update(&st->sha_ctx, dst_buf, (size_t)rep.d3);
            }
            st->bytes_transferred += rep.d3;
            st->next_seq++;
            st->inflight_consumed++;
            if (st->credits_avail > 0u) {
                st->credits_avail--;
            }
            if (out_len) {
                *out_len = rep.d3;
            }
            if (out_seq) {
                *out_seq = rep.d2;
            }
            return SH_STREAM_RC_CHUNK;
        }
        if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
            if (handlers) {
                (void)dispatch_poll_event(s, tr, &rep, dst_buf, dst_cap, handlers);
            } else {
                s->open_ok = 0;
                s->last_err_code = rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED;
            }
            return stream_fail(st, rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED);
        }
        if (rep.ok && rep.code == SH_EVT_JOB_ERROR && (!handlers || rep.d1 == st->stream_id)) {
            return stream_fail(st, (uint16_t)rep.d2);
        }
        if (handlers) {
            if (dispatch_poll_event(s, tr, &rep, dst_buf, dst_cap, handlers) != 0) {
                return stream_fail(st, s->last_err_code);
            }
            continue;
        }
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    return SH_STREAM_RC_PENDING;
}

SheepHybridStreamRc SheepHybridStreamDownloadPoll(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t *dst_buf,
    uint32_t dst_cap,
    uint32_t *out_len,
    uint32_t *out_seq)
{
    return SheepHybridStreamDownloadPollEx(st, s, tr, dst_buf, dst_cap, out_len, out_seq, NULL);
}

SheepHybridStreamRc SheepHybridStreamDownloadGrant(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint32_t grant_credits,
    uint32_t *out_credits)
{
    uint8_t pstr[1 + SH_WIRE_STREAM_CHUNK_LEN];
    uint32_t regs[4];
    SheepHybridReply rep;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    if (!tr || !tr->trap || !stream_session_matches(st, s)) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (st->state != SH_STREAM_ACTIVE || st->dir != SH_STREAM_DIR_DOWNLOAD) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (grant_credits < 1u || grant_credits > SH_STREAM_MAX_CREDITS) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (!st->total_known) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    if (grant_credits > st->inflight_consumed) {
        return stream_fail(st, SH_ERR_BUSY);
    }

    SheepHybridEncodeStreamChunk(
        pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id,
        SH_STREAM_FLAG_DOWNLOAD, st->stream_id, grant_credits, 0u, 0u);
    if (!tr->trap(tr->user, pstr, regs)) {
        return stream_fail(st, SH_ERR_INTERNAL);
    }
    rep = SheepHybridDecodeReply(regs);
    if (!rep.ok) {
        if (rep.is_error && rep.code == SH_ERR_BUSY) {
            st->pending_grant = grant_credits;
            return SH_STREAM_RC_PENDING;
        }
        return stream_fail(st, rep.is_error ? rep.code : SH_ERR_INTERNAL);
    }

    st->pending_grant = 0u;
    st->credits_avail = rep.d2;
    if (st->inflight_consumed > grant_credits) {
        st->inflight_consumed -= grant_credits;
    } else {
        st->inflight_consumed = 0u;
    }
    if (out_credits) {
        *out_credits = st->credits_avail;
    }
    return SH_STREAM_RC_OK;
}

SheepHybridStreamRc SheepHybridStreamDownloadCommitEx(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t out_sha256[32],
    const SheepHybridEventHandlers *handlers)
{
    uint8_t pstr[1 + SH_WIRE_STREAM_COMMIT_LEN];
    uint8_t echo_local[32];
    uint8_t *echo_dst;
    uint32_t regs[4];
    SheepHybridReply rep;
    uint8_t *poll_buf;
    uint32_t poll_cap;
    int i;

    if (!st) {
        return SH_STREAM_RC_ERROR;
    }
    /* Guard against out_sha256 aliasing st->sha256 before zeroing/polling. */
    echo_dst = (out_sha256 && out_sha256 != st->sha256) ? out_sha256 : echo_local;
    if (st->state == SH_STREAM_DONE && st->dir == SH_STREAM_DIR_DOWNLOAD) {
        if (out_sha256 && out_sha256 != st->sha256) {
            memcpy(out_sha256, st->sha256, 32u);
        }
        return SH_STREAM_RC_OK;
    }
    if (!tr || !tr->trap || !stream_session_matches(st, s)) {
        return stream_fail(st, SH_ERR_STALE_SESSION);
    }
    if (st->dir != SH_STREAM_DIR_DOWNLOAD) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }

    if (st->state == SH_STREAM_ACTIVE) {
        if (!st->total_known || st->bytes_transferred != st->total_bytes) {
            return stream_fail(st, SH_ERR_MALFORMED);
        }
        if (!st->sha256_ready) {
            SheepHybridSha256Final(&st->sha_ctx, st->sha256);
            st->sha256_ready = 1;
        }
        SheepHybridEncodeStreamCommit(
            pstr, s->boot_epoch, s->session_id, s->session_gen, ++s->next_req_id,
            st->doc_handle, SH_STREAM_FLAG_DOWNLOAD, st->stream_id,
            (uint32_t)(uintptr_t)st->sha256);
        if (!tr->trap(tr->user, pstr, regs)) {
            return stream_fail(st, SH_ERR_INTERNAL);
        }
        rep = SheepHybridDecodeReply(regs);
        if (!rep.ok) {
            if (rep.is_error && rep.code == SH_ERR_BUSY) {
                return SH_STREAM_RC_PENDING;
            }
            return stream_fail(st, rep.is_error ? rep.code : SH_ERR_INTERNAL);
        }
        st->state = SH_STREAM_COMMITTING;
    }

    if (st->state != SH_STREAM_COMMITTING) {
        return stream_fail(st, SH_ERR_MALFORMED);
    }

    poll_buf = handlers ? s->chunk_buf : echo_dst;
    poll_cap = handlers ? SH_MAX_CHUNK : 32u;

    for (i = 0; i < (handlers ? 64 : 1); i++) {
        memset(poll_buf, 0, 32u);
        if (!SheepHybridPoll(s, tr, (uint32_t)(uintptr_t)poll_buf, poll_cap, &rep)) {
            return stream_fail(st, SH_ERR_INTERNAL);
        }
        if (rep.is_error) {
            if (rep.code == SH_ERR_NO_DATA) {
                return SH_STREAM_RC_PENDING;
            }
            return stream_fail(st, rep.code);
        }
        if (rep.ok && rep.code == SH_EVT_JOB_REPLY && rep.d1 == st->stream_id) {
            if (rep.d2 != st->total_bytes) {
                memset(poll_buf, 0, 32u);
                return stream_fail(st, SH_ERR_MALFORMED);
            }
            if (rep.d3 != 32u || memcmp(poll_buf, st->sha256, 32u) != 0) {
                memset(poll_buf, 0, 32u);
                return stream_fail(st, SH_ERR_MALFORMED);
            }
            st->reply_d2 = rep.d2;
            st->reply_len = rep.d3;
            st->state = SH_STREAM_DONE;
            if (out_sha256 && out_sha256 != st->sha256) {
                memcpy(out_sha256, st->sha256, 32u);
            }
            return SH_STREAM_RC_OK;
        }
        if (rep.ok && rep.code == SH_EVT_SESSION_CLOSED) {
            if (handlers) {
                (void)dispatch_poll_event(s, tr, &rep, poll_buf, poll_cap, handlers);
            } else {
                s->open_ok = 0;
                s->last_err_code = rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED;
            }
            return stream_fail(st, rep.d2 ? (uint16_t)rep.d2 : SH_ERR_WORKER_EXITED);
        }
        if (rep.ok && rep.code == SH_EVT_JOB_ERROR && (!handlers || rep.d1 == st->stream_id)) {
            return stream_fail(st, (uint16_t)rep.d2);
        }
        if (handlers) {
            if (dispatch_poll_event(s, tr, &rep, poll_buf, poll_cap, handlers) != 0) {
                return stream_fail(st, s->last_err_code);
            }
            continue;
        }
        return stream_fail(st, SH_ERR_MALFORMED);
    }
    return SH_STREAM_RC_PENDING;
}

SheepHybridStreamRc SheepHybridStreamDownloadCommit(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    uint8_t out_sha256[32])
{
    return SheepHybridStreamDownloadCommitEx(st, s, tr, out_sha256, NULL);
}

int SheepHybridStreamCancel(
    SheepHybridStream *st,
    SheepHybridSession *s,
    const SheepHybridTransport *tr,
    SheepHybridReply *out_reply)
{
    int rc = 1;
    if (!st) {
        return 0;
    }
    if (st->stream_id != 0u && s && tr && tr->trap && stream_session_matches(st, s)) {
        rc = SheepHybridCancel(s, tr, st->stream_id, out_reply);
    }
    st->stream_id = 0u;
    st->credits_avail = 0u;
    st->pending_grant = 0u;
    st->inflight_consumed = 0u;
    st->state = SH_STREAM_CANCELLED;
    return rc;
}
