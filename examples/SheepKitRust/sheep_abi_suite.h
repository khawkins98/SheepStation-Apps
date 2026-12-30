/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Shared C <-> Rust ABI verification suite + C reference oracles for
 * SheepKitRust (interactive UI), RustAbiProbe (guest testbench), and host tests.
 */
#ifndef SHEEP_ABI_SUITE_H
#define SHEEP_ABI_SUITE_H

#include "sheep_kit_rust.h"
#include "sheep_kit_sret_probe.h"

#include <stdio.h>
#include <string.h>

typedef struct SheepAbiProbeEntry {
    const char *tag;
    int passed;
    char detail[160];
} SheepAbiProbeEntry;

typedef struct SheepAbiSuiteResult {
    SheepAbiProbeEntry entries[10];
    unsigned pass_count;
    unsigned fail_count;
} SheepAbiSuiteResult;

static inline uint32_t abi_rotl32(uint32_t x, unsigned n)
{
    return (n == 0u) ? x : ((x << n) | (x >> (32u - n)));
}

static inline uint64_t abi_rotl64(uint64_t x, unsigned n)
{
    return (n == 0u) ? x : ((x << n) | (x >> (64u - n)));
}

static inline uint32_t abi_fnv_step(uint32_t h, uint32_t v)
{
    h ^= v;
    h *= 0x01000193u;
    return abi_rotl32(h, 5u);
}

static inline uint32_t abi_bundle_checksum_ref(const SheepAbiBundle *b)
{
    uint32_t h = 0x811C9DC5u;
    h = abi_fnv_step(h, b->magic);
    h = abi_fnv_step(h, b->seq);
    h = abi_fnv_step(h, b->flags);
    h = abi_fnv_step(h, (uint32_t)b->x);
    h = abi_fnv_step(h, (uint32_t)b->y);
    h = abi_fnv_step(h, b->stamp_hi);
    h = abi_fnv_step(h, b->stamp_lo);
    for (size_t i = 0; i < sizeof(b->label); ++i) {
        h = abi_fnv_step(h, (uint32_t)b->label[i]);
    }
    return h;
}

typedef struct AbiCallbackCtx {
    uint32_t count;
    int32_t accum;
    uint32_t xor_magic;
} AbiCallbackCtx;

static int32_t abi_c_accum_cb(uint32_t step, const SheepAbiBundle *bundle,
                              Rect *io_rect, void *raw_ctx)
{
    AbiCallbackCtx *ctx = (AbiCallbackCtx *)raw_ctx;
    if (bundle == NULL || io_rect == NULL || ctx == NULL) {
        return -1;
    }
    if (bundle->magic != SHEEP_BUNDLE_MAGIC ||
        bundle->checksum != abi_bundle_checksum_ref(bundle)) {
        return -2;
    }
    ++ctx->count;
    ctx->accum += bundle->x + bundle->y + (int32_t)step;
    ctx->xor_magic ^= bundle->checksum;
    sheep_tb_offset_rect(io_rect, (int16_t)(step + 1u), (int16_t)(step + 2u));
    return (int32_t)((bundle->seq * 131u) ^ (uint32_t)io_rect->left);
}

static inline void abi_run_scalar(uint32_t cycle, SheepAbiProbeEntry *out)
{
    uint32_t a = 0x80001234u ^ (cycle * 0x01010101u);
    int32_t b = -0x1234567 + (int32_t)(cycle * 17u);
    uint64_t c = 0x0123456789ABCDEFULL ^ ((uint64_t)cycle << 40);
    int64_t d = -9876543210123LL + (int64_t)cycle;
    uint64_t got_u = 0ULL, exp_u;
    int64_t got_i = 0LL, exp_i;
    uint32_t got_dig, exp_dig;

    exp_u = (c + ((uint64_t)a * 0x0001000100010001ULL)) ^ (((uint64_t)(uint32_t)b) << 17);
    exp_i = d - ((int64_t)b * 1009LL) + ((int64_t)a * 37LL);
    exp_dig = (uint32_t)(exp_u >> 32) ^ abi_rotl32((uint32_t)exp_u, 7u)
              ^ abi_rotl32((uint32_t)(((uint64_t)exp_i) >> 32), 13u) ^ (uint32_t)(uint64_t)exp_i;

    got_dig = sheep_abi_scalar_fold(a, b, c, d, &got_u, &got_i);
    out->tag = "SCALAR";
    out->passed = (got_u == exp_u && got_i == exp_i && got_dig == exp_dig);
    snprintf(out->detail, sizeof(out->detail),
             "u64=%08lx%08lx i64_lo=%08lx dig=%08lx exp=%08lx",
             (unsigned long)(got_u >> 32), (unsigned long)(got_u & 0xFFFFFFFFu),
             (unsigned long)((uint64_t)got_i & 0xFFFFFFFFu),
             (unsigned long)got_dig, (unsigned long)exp_dig);
}

static inline void abi_run_interleaved_fp(uint32_t cycle, SheepAbiProbeEntry *out)
{
    uint32_t ints[16];
    double fps[16];
    double exp_sum = 0.0, got_sum = 0.0;
    uint64_t exp_tag = 0x123456789ABCDEF0ULL, got_tag = 0ULL;
    uint32_t exp_dig, got_dig;

    for (unsigned idx = 0u; idx < 16u; ++idx) {
        double mag = 1.25 + 0.5 * (double)idx + 0.25 * (double)(cycle & 3u);
        ints[idx] = (0x100u + idx * 17u) ^ (cycle * 13u);
        fps[idx] = (idx & 1u) ? -mag : mag;
        exp_sum += fps[idx] * ((double)idx + 1.0);
        int64_t q = (int64_t)(fps[idx] * 4.0);
        exp_tag = abi_rotl64(exp_tag, 5u) ^ ((uint64_t)ints[idx] * 0x9E3779B9ULL) ^ (uint64_t)q;
    }
    exp_dig = (uint32_t)(exp_tag >> 32) ^ (uint32_t)exp_tag;

    got_dig = sheep_abi_interleaved_fp(
        ints[0], fps[0], ints[1], fps[1], ints[2], fps[2], ints[3], fps[3],
        ints[4], fps[4], ints[5], fps[5], ints[6], fps[6], ints[7], fps[7],
        ints[8], fps[8], ints[9], fps[9], ints[10], fps[10], ints[11], fps[11],
        ints[12], fps[12], ints[13], fps[13], ints[14], fps[14], ints[15], fps[15],
        &got_sum, &got_tag);

    out->tag = "INTERLEAVED_FP";
    out->passed = (got_sum == exp_sum && got_tag == exp_tag && got_dig == exp_dig);
    snprintf(out->detail, sizeof(out->detail),
             "args=32 sum=%.2f exp=%.2f dig=%08lx",
             got_sum, exp_sum, (unsigned long)got_dig);
}

static inline void abi_run_point_shim(uint32_t cycle, SheepAbiProbeEntry *out)
{
    Rect r;
    Point hit_pt, miss_pt, edge_pt;
    uint8_t hit = 0u, miss = 1u, edge_miss = 1u, dummy_hit = 0u;
    int32_t rc1, rc2;

    sheep_tb_set_rect(&r, (int16_t)(10 + (int)(cycle & 7u)), 20, 110, 120);
    hit_pt.v = 30;
    hit_pt.h = (int16_t)(25 + (int)(cycle & 7u));
    miss_pt.v = 5;
    miss_pt.h = 25;
    edge_pt.v = 120;
    edge_pt.h = 110;

    rc1 = sheep_abi_point_shim_probe(&r, &hit_pt, &miss_pt, &hit, &miss);
    rc2 = sheep_abi_point_shim_probe(&r, &hit_pt, &edge_pt, &dummy_hit, &edge_miss);

    out->tag = "POINT_SHIM";
    out->passed = (rc1 == SHEEP_ABI_OK && rc2 == SHEEP_ABI_OK &&
                   hit == 1u && miss == 0u && dummy_hit == 1u && edge_miss == 0u);
    snprintf(out->detail, sizeof(out->detail),
             "hit=%u miss=%u edge=%u rc=%ld",
             (unsigned)hit, (unsigned)miss, (unsigned)edge_miss, (long)rc1);
}

static inline void abi_run_large_outptr(uint32_t cycle, SheepAbiProbeEntry *out)
{
    SheepAbiBundle bundle;
    const uint8_t lbl[] = "SheepKitABI";
    SheepLayoutDesc ev_desc, fs_desc;
    EventRecord ev;
    FSSpec fs;
    uint32_t rt_digest = 0u;
    int32_t rc_b, rc_rt;
    uint32_t exp_chk;

    memset(&bundle, 0, sizeof(bundle));
    rc_b = sheep_abi_fill_bundle(cycle + 1u, -42, 314, 0x1122334455667788ULL + cycle,
                                 lbl, (uint32_t)(sizeof(lbl) - 1u), &bundle);
    exp_chk = abi_bundle_checksum_ref(&bundle);

    memset(&ev, 0, sizeof(ev));
    ev.what = 3;
    ev.message = 0x12340041u;
    ev.when = 1000u + cycle;
    ev.where.v = 40;
    ev.where.h = 80;
    ev.modifiers = 0x0100u;

    memset(&fs, 0, sizeof(fs));
    fs.vRefNum = -1;
    fs.parID = 2;
    fs.name[0] = 4;
    memcpy(fs.name + 1, "Test", 4);

    sheep_abi_fill_layout_desc(kSheepLayoutEventRecord, &ev_desc);
    sheep_abi_fill_layout_desc(kSheepLayoutFSSpec, &fs_desc);
    rc_rt = sheep_abi_roundtrip_event_fsspec(&ev_desc, &ev, &fs_desc, &fs, &rt_digest);

    out->tag = "LARGE_OUTPTR";
    out->passed = (rc_b == SHEEP_ABI_OK && rc_rt == SHEEP_ABI_OK &&
                   bundle.magic == SHEEP_BUNDLE_MAGIC &&
                   bundle.checksum == exp_chk &&
                   (uint32_t)ev.message == (0x12340041u ^ 0x00FF00FFu) &&
                   (uint32_t)ev.when == (1000u + cycle + 17u) &&
                   ev.where.v == 43 && ev.where.h == 85 &&
                   (uint16_t)ev.modifiers == 0u &&
                   (int32_t)fs.parID == 44 && fs.name[0] == 5 && memcmp(fs.name + 1, "Test!", 5) == 0);
    snprintf(out->detail, sizeof(out->detail),
             "bundle=%08lx ev_when=%lu fs_par=%ld name_len=%u",
             (unsigned long)bundle.checksum, (unsigned long)ev.when,
             (long)fs.parID, (unsigned)fs.name[0]);
}

static inline void abi_run_cb_c_to_rust(uint32_t cycle, SheepAbiProbeEntry *out)
{
    SheepRustTransformFn fn = sheep_abi_get_rust_callback();
    Point pt = { (int16_t)(12 + (int)(cycle & 3u)), (int16_t)(34 + (int)(cycle & 7u)) };
    RGBColor c = {0, 0, 0};
    uint32_t got = 0u;
    uint16_t exp_r, exp_g, exp_b;
    uint32_t exp_ret;
    uint32_t idx = 7u + cycle;

    exp_r = (uint16_t)(((int32_t)pt.h * 257 + (int32_t)idx * 13) & 0xFFFF);
    exp_g = (uint16_t)(((int32_t)pt.v * 257 + (int32_t)idx * 29) & 0xFFFF);
    exp_b = (uint16_t)((exp_r ^ exp_g) ^ 0x5A5Au);
    exp_ret = (((uint32_t)exp_r) << 16) | ((uint32_t)exp_g ^ (uint32_t)exp_b);

    if (fn != NULL) {
        got = fn(idx, &pt, &c);
    }
    out->tag = "CALLBACK_C_TO_RUST";
    out->passed = (fn != NULL && got == exp_ret &&
                   c.red == exp_r && c.green == exp_g && c.blue == exp_b);
    snprintf(out->detail, sizeof(out->detail),
             "got=%08lx rgb=(%u,%u,%u)",
             (unsigned long)got, (unsigned)c.red, (unsigned)c.green, (unsigned)c.blue);
}

static inline void abi_run_cb_rust_to_c(uint32_t cycle, SheepAbiProbeEntry *out)
{
    Rect io_rect;
    AbiCallbackCtx ctx = {0u, 0, 0u};
    uint32_t digest = 0u;
    int32_t rc;
    uint32_t steps = 4u + (cycle & 1u);

    sheep_tb_set_rect(&io_rect, 10, 20, 110, 120);
    rc = sheep_abi_invoke_c_callback(abi_c_accum_cb, &ctx, steps, &io_rect, &digest);

    int16_t expected_dx = (int16_t)((steps * (steps + 1u)) / 2u);
    int16_t expected_dy = (int16_t)(expected_dx + (int16_t)steps);

    out->tag = "CALLBACK_RUST_TO_C";
    out->passed = (rc == SHEEP_ABI_OK && ctx.count == steps && digest != 0u &&
                   io_rect.left == (10 + expected_dx) &&
                   io_rect.top == (20 + expected_dy) &&
                   io_rect.right == (110 + expected_dx) &&
                   io_rect.bottom == (120 + expected_dy));
    snprintf(out->detail, sizeof(out->detail),
             "steps=%lu rect=(%d,%d,%d,%d) dig=%08lx",
             (unsigned long)ctx.count, io_rect.top, io_rect.left,
             io_rect.bottom, io_rect.right, (unsigned long)digest);
}

static inline void abi_run_sret_isolated(uint32_t cycle, SheepAbiProbeEntry *out)
{
    uint32_t seed = 0x2468ACE0u ^ (cycle * 0x11111111u);
    SheepIsolatedS16 sret = sheep_isolated_sret16(seed);
    SheepIsolatedS16 outp;
    uint32_t exp_a = seed ^ 0xA5A55A5Au;
    uint32_t exp_b = abi_rotl32(exp_a, 7u) + 0x13579BDFu;
    uint32_t exp_c = abi_rotl32(exp_b, 27u) ^ 0x2468ACE0u;
    uint32_t exp_d = exp_a + exp_b + exp_c;

    memset(&outp, 0, sizeof(outp));
    sheep_isolated_out16(seed, &outp);

    out->tag = "SRET_ISOLATED";
    out->passed = (sret.a == outp.a && sret.b == outp.b &&
                   sret.c == outp.c && sret.d == outp.d &&
                   sret.a == exp_a && sret.b == exp_b &&
                   sret.c == exp_c && sret.d == exp_d);
    snprintf(out->detail, sizeof(out->detail),
             "a=%08lx d=%08lx match_out=%d",
             (unsigned long)sret.a, (unsigned long)sret.d,
             (int)(memcmp(&sret, &outp, sizeof(sret)) == 0));
}

static inline void abi_run_layout_guard(SheepAbiProbeEntry *out)
{
    static const SheepLayoutKind kKinds[7] = {
        kSheepLayoutPoint,
        kSheepLayoutRect,
        kSheepLayoutRGBColor,
        kSheepLayoutEventRecord,
        kSheepLayoutFSSpec,
        kSheepLayoutCInfoPBRec,
        kSheepLayoutHParamBlockRec
    };
    int all_ok = 1;
    uint32_t checked = 0u;

    for (size_t i = 0; i < 7u; ++i) {
        SheepLayoutDesc desc;
        if (sheep_abi_fill_layout_desc((uint32_t)kKinds[i], &desc) != SHEEP_ABI_OK ||
            sheep_abi_verify_layout(&desc) != SHEEP_ABI_OK) {
            all_ok = 0;
        } else {
            ++checked;
        }
    }

    out->tag = "LAYOUT_GUARD";
    out->passed = (all_ok && checked == 7u);
    snprintf(out->detail, sizeof(out->detail), "verified=%lu/7", (unsigned long)checked);
}

static inline void abi_run_layout_mismatch_neg(SheepAbiProbeEntry *out)
{
    SheepLayoutDesc bad_fs;
    FSSpec sentinel;
    FSSpec expected;
    int32_t rc;

    sheep_abi_fill_layout_desc(kSheepLayoutFSSpec, &bad_fs);
    /* Simulate natural 4-byte struct padding instead of mac68k 2-byte packing. */
    bad_fs.size = 72u;
    bad_fs.align = 4u;
    bad_fs.offsets[1] = 4u;
    bad_fs.offsets[2] = 8u;

    memset(&sentinel, 0xA5, sizeof(sentinel));
    sentinel.vRefNum = -7;
    sentinel.parID = 12345;
    expected = sentinel;

    rc = sheep_abi_guard_fsspec_update(&bad_fs, &sentinel, 1, 999);
    out->tag = "LAYOUT_MISMATCH_NEG";
    out->passed = (rc == SHEEP_ABI_ERR_LAYOUT_MISMATCH &&
                   memcmp(&sentinel, &expected, sizeof(sentinel)) == 0);
    snprintf(out->detail, sizeof(out->detail),
             "rc=%ld untouched=%d",
             (long)rc, (int)(memcmp(&sentinel, &expected, sizeof(sentinel)) == 0));
}

static inline void abi_run_oom_live_buf(uint32_t cycle, SheepAbiProbeEntry *out)
{
    uint32_t live_before = (uint32_t)sheep_rt_live_allocs();
    uint32_t during = 0xFFFFFFFFu;
    uint32_t after = 0xFFFFFFFFu;
    uint32_t crc = 0u;
    uint32_t live_len = 2048u + (cycle & 3u) * 256u;
    int32_t rc = sheep_abi_oom_live_buffer_probe(live_len, 4u * 1024u * 1024u,
                                                 &during, &after, &crc);

    out->tag = "OOM_LIVE_BUF";
    out->passed = (rc == SHEEP_ABI_OK && during > live_before &&
                   after == live_before && crc != 0u);
    snprintf(out->detail, sizeof(out->detail),
             "before=%lu during=%lu after=%lu crc=%08lx rc=%ld",
             (unsigned long)live_before, (unsigned long)during,
             (unsigned long)after, (unsigned long)crc, (long)rc);
}

static inline void abi_run_single_probe(unsigned index, uint32_t cycle, SheepAbiProbeEntry *out)
{
    switch (index) {
    case 0: abi_run_scalar(cycle, out); break;
    case 1: abi_run_interleaved_fp(cycle, out); break;
    case 2: abi_run_point_shim(cycle, out); break;
    case 3: abi_run_large_outptr(cycle, out); break;
    case 4: abi_run_cb_c_to_rust(cycle, out); break;
    case 5: abi_run_cb_rust_to_c(cycle, out); break;
    case 6: abi_run_sret_isolated(cycle, out); break;
    case 7: abi_run_layout_guard(out); break;
    case 8: abi_run_layout_mismatch_neg(out); break;
    case 9: abi_run_oom_live_buf(cycle, out); break;
    default:
        out->tag = "UNKNOWN";
        out->passed = 0;
        snprintf(out->detail, sizeof(out->detail), "bad index");
        break;
    }
}

static inline void abi_run_full_suite(uint32_t cycle, SheepAbiSuiteResult *res)
{
    memset(res, 0, sizeof(*res));
    for (unsigned i = 0u; i < 10u; ++i) {
        abi_run_single_probe(i, cycle, &res->entries[i]);
        if (res->entries[i].passed) {
            ++res->pass_count;
        } else {
            ++res->fail_count;
        }
    }
}

#endif /* SHEEP_ABI_SUITE_H */
