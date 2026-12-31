#include "SheepHybrid.h"
#include "sp_journal.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FILES 8
#define MAX_FILE_BYTES 65536

typedef struct {
    int used;
    char name[SP_JOURNAL_NAME_MAX];
    uint8_t data[MAX_FILE_BYTES];
    size_t len;
} MemFile;

typedef struct {
    MemFile files[MAX_FILES];
    uint64_t free_bytes;
    int fail_write_after;    /* >= 0: fail write with fail_write_err */
    int fail_write_err;
    int write_calls;
    int rename_err;          /* 0 = normal, else return this error */
    int rename_actually_ran; /* Simulate lost ack after atomic rename succeeded */
    int has_journal;
    uint8_t journal_buf[SP_JOURNAL_RECORD_SIZE];
    int journal_clear_calls;
    int journal_write_calls;
    int delete_calls;
    int fail_delete_err;
    int bind_err;
    int16_t bound_vref;
    int32_t bound_par_id;
    int bind_calls;
    char last_deleted[SP_JOURNAL_NAME_MAX];
} FakeFS;

static MemFile *fs_find(FakeFS *fs, const char *name)
{
    int i;
    for (i = 0; i < MAX_FILES; ++i) {
        if (fs->files[i].used && strcmp(fs->files[i].name, name) == 0) {
            return &fs->files[i];
        }
    }
    return NULL;
}

static MemFile *fs_put(FakeFS *fs, const char *name, const uint8_t *data, size_t len)
{
    MemFile *f = fs_find(fs, name);
    int i;
    if (!f) {
        for (i = 0; i < MAX_FILES; ++i) {
            if (!fs->files[i].used) {
                f = &fs->files[i];
                f->used = 1;
                snprintf(f->name, sizeof(f->name), "%s", name);
                break;
            }
        }
    }
    assert(f != NULL);
    assert(len <= MAX_FILE_BYTES);
    if (data && len > 0) memcpy(f->data, data, len);
    f->len = len;
    return f;
}

static int fake_free_space(void *u, const char *dir, uint64_t *out)
{
    FakeFS *fs = (FakeFS *)u;
    (void)dir;
    *out = fs->free_bytes;
    return SP_JE_OK;
}

static int fake_exists(void *u, const char *dir, const char *name,
                       int *out_exists, uint64_t *out_size)
{
    FakeFS *fs = (FakeFS *)u;
    MemFile *f = fs_find(fs, name);
    (void)dir;
    *out_exists = f ? 1 : 0;
    *out_size = f ? (uint64_t)f->len : 0u;
    return SP_JE_OK;
}

static int fake_temp_create(void *u, const char *dir, const char *temp_name)
{
    FakeFS *fs = (FakeFS *)u;
    (void)dir;
    if (fs_find(fs, temp_name)) return SP_JE_DUP_DEST;
    fs_put(fs, temp_name, NULL, 0);
    return SP_JE_OK;
}

static int fake_temp_write(void *u, const char *dir, const char *temp_name,
                           uint64_t offset, const uint8_t *data, uint32_t len)
{
    FakeFS *fs = (FakeFS *)u;
    MemFile *f = fs_find(fs, temp_name);
    (void)dir;
    if (!f) return SP_JE_IO;
    if (fs->fail_write_after >= 0 && fs->write_calls >= fs->fail_write_after) {
        return fs->fail_write_err;
    }
    assert(offset + len <= MAX_FILE_BYTES);
    memcpy(f->data + offset, data, len);
    if (offset + len > f->len) f->len = (size_t)(offset + len);
    fs->write_calls++;
    return SP_JE_OK;
}

static int fake_temp_flush(void *u, const char *dir, const char *temp_name)
{
    FakeFS *fs = (FakeFS *)u;
    (void)dir;
    return fs_find(fs, temp_name) ? SP_JE_OK : SP_JE_IO;
}

static int fake_temp_read(void *u, const char *dir, const char *temp_name,
                          uint64_t offset, uint8_t *dst, uint32_t want,
                          uint32_t *out_got)
{
    FakeFS *fs = (FakeFS *)u;
    MemFile *f = fs_find(fs, temp_name);
    uint64_t avail;
    (void)dir;
    if (!f) return SP_JE_IO;
    if (offset >= f->len) {
        *out_got = 0;
        return SP_JE_OK;
    }
    avail = (uint64_t)f->len - offset;
    if (avail > want) avail = want;
    memcpy(dst, f->data + offset, (size_t)avail);
    *out_got = (uint32_t)avail;
    return SP_JE_OK;
}

static int fake_file_hash(void *u, const char *dir, const char *name,
                          uint64_t *out_size, uint8_t out_sha[32])
{
    FakeFS *fs = (FakeFS *)u;
    MemFile *f = fs_find(fs, name);
    SheepHybridSha256Ctx ctx;
    (void)dir;
    if (!f) return SP_JE_IO;
    SheepHybridSha256Init(&ctx);
    SheepHybridSha256Update(&ctx, f->data, f->len);
    SheepHybridSha256Final(&ctx, out_sha);
    *out_size = (uint64_t)f->len;
    return SP_JE_OK;
}

static int fake_bind_target(void *u, int16_t vref_num, int32_t par_id)
{
    FakeFS *fs = (FakeFS *)u;
    fs->bind_calls++;
    if (fs->bind_err != 0) return fs->bind_err;
    fs->bound_vref = vref_num;
    fs->bound_par_id = par_id;
    return SP_JE_OK;
}

static int fake_temp_delete(void *u, const char *dir, const char *temp_name)
{
    FakeFS *fs = (FakeFS *)u;
    MemFile *f = fs_find(fs, temp_name);
    (void)dir;
    fs->delete_calls++;
    snprintf(fs->last_deleted, sizeof(fs->last_deleted), "%s", temp_name);
    if (fs->fail_delete_err != 0) return fs->fail_delete_err;
    if (!f) return SP_JE_OK;
    f->used = 0;
    f->len = 0;
    return SP_JE_OK;
}

static int fake_rename_excl(void *u, const char *dir,
                            const char *temp_name, const char *dest_name)
{
    FakeFS *fs = (FakeFS *)u;
    MemFile *src = fs_find(fs, temp_name);
    (void)dir;
    if (fs->rename_err == SP_JE_LOST_ACK) {
        if (fs->rename_actually_ran && src && !fs_find(fs, dest_name)) {
            snprintf(src->name, sizeof(src->name), "%s", dest_name);
        }
        return SP_JE_LOST_ACK;
    }
    if (fs->rename_err != 0) return fs->rename_err;
    if (!src) return SP_JE_IO;
    if (fs_find(fs, dest_name)) return SP_JE_DUP_DEST;
    snprintf(src->name, sizeof(src->name), "%s", dest_name);
    return SP_JE_OK;
}

static int fake_j_write(void *u, const uint8_t rec[SP_JOURNAL_RECORD_SIZE])
{
    FakeFS *fs = (FakeFS *)u;
    memcpy(fs->journal_buf, rec, SP_JOURNAL_RECORD_SIZE);
    fs->has_journal = 1;
    fs->journal_write_calls++;
    return SP_JE_OK;
}

static int fake_j_read(void *u, uint8_t out[SP_JOURNAL_RECORD_SIZE], int *present)
{
    FakeFS *fs = (FakeFS *)u;
    *present = fs->has_journal;
    if (fs->has_journal) memcpy(out, fs->journal_buf, SP_JOURNAL_RECORD_SIZE);
    return SP_JE_OK;
}

static int fake_j_clear(void *u)
{
    FakeFS *fs = (FakeFS *)u;
    fs->has_journal = 0;
    memset(fs->journal_buf, 0, sizeof(fs->journal_buf));
    fs->journal_clear_calls++;
    return SP_JE_OK;
}

static void init_fs(FakeFS *fs, SpJournalIO *io)
{
    memset(fs, 0, sizeof(*fs));
    fs->free_bytes = 1024u * 1024u;
    fs->fail_write_after = -1;
    memset(io, 0, sizeof(*io));
    io->user = fs;
    io->bind_target = fake_bind_target;
    io->free_space = fake_free_space;
    io->exists = fake_exists;
    io->temp_create = fake_temp_create;
    io->temp_write = fake_temp_write;
    io->temp_flush = fake_temp_flush;
    io->temp_read = fake_temp_read;
    io->file_hash_sha256 = fake_file_hash;
    io->temp_delete = fake_temp_delete;
    io->atomic_rename_exclusive = fake_rename_excl;
    io->journal_write = fake_j_write;
    io->journal_read = fake_j_read;
    io->journal_clear = fake_j_clear;
}

static void compute_sha(const uint8_t *data, size_t len, uint8_t out[32])
{
    SheepHybridSha256Ctx ctx;
    SheepHybridSha256Init(&ctx);
    SheepHybridSha256Update(&ctx, data, len);
    SheepHybridSha256Final(&ctx, out);
}

static void test_crc_and_normal_save_copy(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalTx tx;
    SpJournalReconcileReport rep;
    const uint8_t payload[] = "PCRAFT-V1-LAYERED-TEST-BYTES-0123456789ABCDEF";
    uint8_t sha[32];
    int doc_dirty = 1;
    uint32_t doc_rev = 7;

    memset(&tx, 0, sizeof(tx));

    assert(sp_journal_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);

    init_fs(&fs, &io);
    compute_sha(payload, sizeof(payload) - 1, sha);

    assert(sp_journal_begin(&tx, &io, "vol", -3, 4201, "copy.pcraft", doc_rev,
                            sizeof(payload) - 1, sha, 0xA1B2C3D4u) == SP_JE_OK);
    assert(tx.rec.state == SP_JS_STAGING_TEMP);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload, 16) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 16, payload + 16,
                                  (uint32_t)(sizeof(payload) - 1 - 16)) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    assert(tx.rec.state == SP_JS_VERIFYING);
    assert(sp_journal_commit(&tx, &io, doc_rev, &doc_dirty, &rep) == SP_JE_OK);

    assert(rep.final_state == SP_JS_DONE);
    assert(rep.verified_at_dest == 1);
    assert(rep.stale_vs_doc == 0);
    assert(rep.source_dirty_kept == 1);
    assert(doc_dirty == 1); /* Save Copy NEVER clears source dirty! */
    assert(!fs.has_journal);
    assert(fs_find(&fs, "copy.pcraft") != NULL);
    assert(fs_find(&fs, tx.rec.temp_name) == NULL);
    assert(memcmp(fs_find(&fs, "copy.pcraft")->data, payload, sizeof(payload) - 1) == 0);
}

static void test_disk_full_preflight_and_midstream(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalTx tx;
    const uint8_t payload[] = "0123456789abcdef0123456789abcdef";
    uint8_t sha[32];
    char saved_temp[SP_JOURNAL_NAME_MAX];

    memset(&tx, 0, sizeof(tx));

    init_fs(&fs, &io);
    compute_sha(payload, 32, sha);

    /* Preflight disk full (needs 32 + 65536 headroom). */
    fs.free_bytes = 65536u;
    assert(sp_journal_begin(&tx, &io, "vol", -1, 2, "full.pcraft", 3, 32, sha, 0x11111111u)
           == SP_JE_DISK_FULL);
    assert(!fs.has_journal);
    assert(fs_find(&fs, tx.rec.temp_name) == NULL);

    /* Mid-stream disk full deletes partial temp and clears journal. */
    fs.free_bytes = 256u * 1024u;
    fs.fail_write_after = 1;
    fs.fail_write_err = SP_JE_DISK_FULL;
    assert(sp_journal_begin(&tx, &io, "vol", -1, 2, "full2.pcraft", 4, 32, sha, 0x22222222u)
           == SP_JE_OK);
    snprintf(saved_temp, sizeof(saved_temp), "%s", tx.rec.temp_name);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload, 16) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 16, payload + 16, 16) == SP_JE_DISK_FULL);
    assert(tx.rec.state == SP_JS_ABORTED_ROLLBACK);
    assert(fs_find(&fs, saved_temp) == NULL);
    assert(fs_find(&fs, "full2.pcraft") == NULL);
    assert(!fs.has_journal);
}

static void test_competing_dest_dup_refusal(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalTx tx;
    SpJournalReconcileReport rep;
    const uint8_t orig[] = "ORIGINAL-USER-FILE-MUST-SURVIVE";
    const uint8_t payload[] = "NEW-COPY-BYTES-NEVER-OVERWRITE";
    uint8_t sha[32];
    int doc_dirty = 1;

    memset(&tx, 0, sizeof(tx));

    init_fs(&fs, &io);
    compute_sha(payload, sizeof(payload) - 1, sha);
    fs_put(&fs, "taken.pcraft", orig, sizeof(orig) - 1);

    /* Rejected before temp creation. */
    assert(sp_journal_begin(&tx, &io, "vol", -1, 2, "taken.pcraft", 1,
                            sizeof(payload) - 1, sha, 0x33333333u) == SP_JE_DUP_DEST);
    assert(memcmp(fs_find(&fs, "taken.pcraft")->data, orig, sizeof(orig) - 1) == 0);

    /* Competing file created mid-save before commit(). */
    assert(sp_journal_begin(&tx, &io, "vol", -1, 2, "race.pcraft", 2,
                            sizeof(payload) - 1, sha, 0x44444444u) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload,
                                  (uint32_t)(sizeof(payload) - 1)) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    fs_put(&fs, "race.pcraft", orig, sizeof(orig) - 1);

    assert(sp_journal_commit(&tx, &io, 2, &doc_dirty, &rep) == SP_JE_DUP_DEST);
    assert(rep.final_state == SP_JS_ABORTED_ROLLBACK);
    assert(rep.temp_cleaned == 1);
    assert(doc_dirty == 1);
    assert(fs_find(&fs, tx.rec.temp_name) == NULL);
    assert(memcmp(fs_find(&fs, "race.pcraft")->data, orig, sizeof(orig) - 1) == 0);
}

static void test_lost_ack_and_worker_crash_rev_r_vs_r_plus_1(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalTx tx;
    SpJournalReconcileReport rep;
    const uint8_t payload[] = "REV-R-SNAPSHOT-CONTENT-FOR-SAVE-COPY";
    uint8_t sha[32];
    int doc_dirty = 1;
    uint32_t doc_rev = 10;

    memset(&tx, 0, sizeof(tx));

    /* Case A: Lost ack where rename actually succeeded while doc moved to R+1. */
    init_fs(&fs, &io);
    compute_sha(payload, sizeof(payload) - 1, sha);
    assert(sp_journal_begin(&tx, &io, "vol", -2, 100, "ackA.pcraft", doc_rev,
                            sizeof(payload) - 1, sha, 0x55555555u) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload,
                                  (uint32_t)(sizeof(payload) - 1)) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    fs.rename_err = SP_JE_LOST_ACK;
    fs.rename_actually_ran = 1;
    doc_rev = 11; /* User kept editing while save R was committing! */
    assert(sp_journal_commit(&tx, &io, doc_rev, &doc_dirty, &rep) == SP_JE_LOST_ACK);
    assert(tx.rec.state == SP_JS_COMMITTING);
    assert(sp_journal_reconcile_ack(&tx, &io, doc_rev, &doc_dirty, &rep) == SP_JE_OK);
    assert(rep.final_state == SP_JS_DONE);
    assert(rep.verified_at_dest == 1);
    assert(rep.saved_rev == 10);
    assert(rep.current_doc_rev == 11);
    assert(rep.stale_vs_doc == 1);
    assert(doc_rev == 11);   /* Never clobbered with stale R! */
    assert(doc_dirty == 1);  /* R+1 edits remain dirty! */

    /* Case B: Lost ack where rename did NOT happen -> verified temp kept! */
    init_fs(&fs, &io);
    memset(&tx, 0, sizeof(tx));
    assert(sp_journal_begin(&tx, &io, "vol", -2, 100, "ackB.pcraft", 10,
                            sizeof(payload) - 1, sha, 0x66666666u) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload,
                                  (uint32_t)(sizeof(payload) - 1)) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    fs.rename_err = SP_JE_LOST_ACK;
    fs.rename_actually_ran = 0;
    assert(sp_journal_commit(&tx, &io, 11, &doc_dirty, &rep) == SP_JE_LOST_ACK);
    assert(sp_journal_reconcile_ack(&tx, &io, 11, &doc_dirty, &rep) == SP_JE_LOST_ACK);
    assert(rep.final_state == SP_JS_NEEDS_RECOVERY);
    assert(rep.verified_at_temp == 1);
    assert(fs_find(&fs, tx.rec.temp_name) != NULL);
    assert(fs.has_journal == 1);
    assert(doc_dirty == 1);

    /* Case C: Worker crash mid-save R while doc is already at R+1. */
    init_fs(&fs, &io);
    memset(&tx, 0, sizeof(tx));
    assert(sp_journal_begin(&tx, &io, "vol", -2, 100, "crash.pcraft", 20,
                            sizeof(payload) - 1, sha, 0x77777777u) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload, 12) == SP_JE_OK);
    doc_rev = 21;
    assert(sp_journal_abort_worker(&tx, &io, doc_rev, &doc_dirty, &rep)
           == SP_JE_WORKER_FAILED);
    assert(rep.final_state == SP_JS_ABORTED_ROLLBACK);
    assert(rep.saved_rev == 20);
    assert(rep.current_doc_rev == 21);
    assert(rep.stale_vs_doc == 1);
    assert(rep.temp_cleaned == 1);
    assert(doc_rev == 21);
    assert(doc_dirty == 1);
    assert(fs_find(&fs, tx.rec.temp_name) == NULL);
    assert(!fs.has_journal);
}

static void test_corrupt_journal_and_reset_recovery(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalRecord rec;
    SpJournalRecoveryReport rrep;
    const uint8_t good[] = "COMPLETE-VERIFIED-UNACKNOWLEDGED-COPY";
    const uint8_t partial[] = "PARTIAL";
    uint8_t sha[32];
    uint8_t raw[SP_JOURNAL_RECORD_SIZE];

    compute_sha(good, sizeof(good) - 1, sha);
    memset(&rec, 0, sizeof(rec));
    rec.version = SP_JOURNAL_VERSION;
    rec.state = SP_JS_STAGING_TEMP;
    rec.doc_rev = 5;
    rec.expected_bytes = sizeof(good) - 1;
    rec.written_bytes = sizeof(partial) - 1;
    memcpy(rec.expected_sha256, sha, 32);
    rec.nonce = 0xCAFEBABEu;
    rec.vref_num = -7;
    rec.par_id = 987654;
    sp_journal_format_temp_name(rec.nonce, rec.temp_name);
    snprintf(rec.dest_name, sizeof(rec.dest_name), "out.pcraft");

    /* encode() must reject mismatched temp_name vs nonce. */
    {
        SpJournalRecord bad = rec;
        sp_journal_format_temp_name(0xDEADBEEFu, bad.temp_name);
        assert(sp_journal_encode(&bad, raw) == SP_JE_INVALID);
    }

    /* Truncated / CRC-flipped / bad-magic journal rejected without deleting anything. */
    init_fs(&fs, &io);
    assert(sp_journal_encode(&rec, raw) == SP_JE_OK);
    assert(sp_journal_decode(raw, SP_JOURNAL_RECORD_SIZE - 1, &rec) == SP_JE_CORRUPT_JOURNAL);
    raw[10] ^= 0x01u;
    assert(sp_journal_decode(raw, sizeof(raw), &rec) == SP_JE_CORRUPT_JOURNAL);
    raw[10] ^= 0x01u;
    memcpy(fs.journal_buf, raw, sizeof(raw));
    fs.journal_buf[12] ^= 0x80u;
    fs.has_journal = 1;
    fs_put(&fs, rec.temp_name, partial, sizeof(partial) - 1);
    assert(sp_journal_recover(&io, "vol", &rrep) == SP_JE_CORRUPT_JOURNAL);
    assert(rrep.journal_corrupt == 1);
    assert(rrep.action == SP_REC_QUARANTINED_CORRUPT);
    assert(fs.delete_calls == 0);
    assert(fs_find(&fs, rec.temp_name) != NULL);

    /* Reject path-traversal names. */
    assert(!sp_journal_valid_name("../evil"));
    assert(!sp_journal_valid_name("Disk:evil"));
    assert(!sp_journal_valid_name("a/b"));
    assert(!sp_journal_valid_temp_name("important.pcraft"));

    /* Machine reset with partial orphan temp -> removed cleanly! */
    init_fs(&fs, &io);
    assert(sp_journal_encode(&rec, fs.journal_buf) == SP_JE_OK);
    fs.has_journal = 1;
    fs_put(&fs, rec.temp_name, partial, sizeof(partial) - 1);
    assert(sp_journal_recover(&io, "vol", &rrep) == SP_JE_OK);
    assert(rrep.action == SP_REC_REMOVED_ORPHAN_TEMP);
    assert(fs_find(&fs, rec.temp_name) == NULL);
    assert(!fs.has_journal);

    /* Machine reset with complete verified temp -> kept intact for user inspection! */
    init_fs(&fs, &io);
    rec.state = SP_JS_VERIFYING;
    rec.written_bytes = sizeof(good) - 1;
    assert(sp_journal_encode(&rec, fs.journal_buf) == SP_JE_OK);
    fs.has_journal = 1;
    fs_put(&fs, rec.temp_name, good, sizeof(good) - 1);
    assert(sp_journal_recover(&io, "vol", &rrep) == SP_JE_OK);
    assert(rrep.action == SP_REC_KEPT_VERIFIED_TEMP);
    assert(rrep.final_state == SP_JS_NEEDS_RECOVERY);
    assert(fs_find(&fs, rec.temp_name) != NULL);
    assert(fs_find(&fs, "out.pcraft") == NULL);

    /* Machine reset where COMMITTING actually landed at destination -> confirmed! */
    init_fs(&fs, &io);
    rec.state = SP_JS_COMMITTING;
    assert(sp_journal_encode(&rec, fs.journal_buf) == SP_JE_OK);
    fs.has_journal = 1;
    fs_put(&fs, "out.pcraft", good, sizeof(good) - 1);
    assert(sp_journal_recover(&io, "vol", &rrep) == SP_JE_OK);
    assert(rrep.action == SP_REC_CONFIRMED_COMMITTED);
    assert(rrep.final_state == SP_JS_DONE);
    assert(rrep.vref_num == -7 && rrep.par_id == 987654);
    assert(fs.bind_calls == 1 && fs.bound_vref == -7 && fs.bound_par_id == 987654);
    assert(!fs.has_journal);

    /* Folder bind failure leaves journal intact (NEEDS_TARGET). */
    init_fs(&fs, &io);
    fs.bind_err = SP_JE_IO;
    assert(sp_journal_encode(&rec, fs.journal_buf) == SP_JE_OK);
    fs.has_journal = 1;
    assert(sp_journal_recover(&io, "vol", &rrep) == SP_JE_IO);
    assert(rrep.action == SP_REC_NEEDS_TARGET);
    assert(rrep.final_state == SP_JS_NEEDS_RECOVERY);
    assert(fs.has_journal == 1 && fs.journal_clear_calls == 0);
}

static void test_hardening_edge_cases(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalTx tx;
    SpJournalReconcileReport rep;
    const uint8_t payload[] = "HARDENING-VERIFIED-TEMP-PAYLOAD-BYTES";
    const uint8_t rival[] = "COMPETING-DESTINATION-DO-NOT-TOUCH";
    uint8_t sha[32];
    int doc_dirty = 1;

    compute_sha(payload, sizeof(payload) - 1, sha);

    /* 1. file_hash_sha256 == NULL falls back to temp_read for verify(). */
    init_fs(&fs, &io);
    io.file_hash_sha256 = NULL;
    memset(&tx, 0, sizeof(tx));
    assert(sp_journal_begin(&tx, &io, "vol", -3, 77, "fallback.pcraft", 1,
                            sizeof(payload) - 1, sha, 0x12345678u) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload,
                                  (uint32_t)(sizeof(payload) - 1)) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    assert(tx.rec.flags & SP_JFLAG_VERIFIED);

    /* 2. temp_delete() failure keeps journal in NEEDS_RECOVERY (never clears!). */
    init_fs(&fs, &io);
    fs.fail_delete_err = SP_JE_IO;
    fs.fail_write_after = 0;
    fs.fail_write_err = SP_JE_DISK_FULL;
    memset(&tx, 0, sizeof(tx));
    assert(sp_journal_begin(&tx, &io, "vol", -3, 77, "nodel.pcraft", 2,
                            sizeof(payload) - 1, sha, 0x23456789u) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload, 8) == SP_JE_IO);
    assert(tx.rec.state == SP_JS_NEEDS_RECOVERY);
    assert(fs.has_journal == 1 && fs.journal_clear_calls == 0);

    /* 3. dest_exists && !dest_match preserves verified temp_name! */
    init_fs(&fs, &io);
    memset(&tx, 0, sizeof(tx));
    assert(sp_journal_begin(&tx, &io, "vol", -3, 77, "conflict.pcraft", 5,
                            sizeof(payload) - 1, sha, 0x3456789Au) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload,
                                  (uint32_t)(sizeof(payload) - 1)) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    fs.rename_err = SP_JE_LOST_ACK;
    fs.rename_actually_ran = 0;
    assert(sp_journal_commit(&tx, &io, 6, &doc_dirty, &rep) == SP_JE_LOST_ACK);
    fs_put(&fs, "conflict.pcraft", rival, sizeof(rival) - 1);
    assert(sp_journal_reconcile_ack(&tx, &io, 6, &doc_dirty, &rep) == SP_JE_DUP_DEST);
    assert(rep.final_state == SP_JS_NEEDS_RECOVERY);
    assert(rep.verified_at_temp == 1);
    assert(rep.temp_cleaned == 0);
    assert(fs_find(&fs, tx.rec.temp_name) != NULL);
    assert(memcmp(fs_find(&fs, "conflict.pcraft")->data, rival, sizeof(rival) - 1) == 0);
    assert(fs.has_journal == 1);
}

static void test_streaming_deferred_sha256_commit(void)
{
    FakeFS fs;
    SpJournalIO io;
    SpJournalTx tx;
    SpJournalReconcileReport rep;
    const uint8_t payload[] = "STREAMED-SAVE-COPY-CHUNKED-PAYLOAD-DATA";
    uint8_t zero_sha[32];
    uint8_t real_sha[32];
    size_t total = sizeof(payload) - 1;
    int doc_dirty = 1;

    memset(zero_sha, 0, sizeof(zero_sha));
    compute_sha(payload, total, real_sha);

    init_fs(&fs, &io);
    memset(&tx, 0, sizeof(tx));
    assert(sp_journal_begin(&tx, &io, "vol", -3, 99, "streamed.pcraft", 4,
                            total, zero_sha, 0xABCDEF01u) == SP_JE_OK);
    /* Cannot bind SHA before all expected_bytes are staged. */
    assert(sp_journal_set_expected_sha256(&tx, &io, real_sha) == SP_JE_STATE);
    assert(sp_journal_write_chunk(&tx, &io, 0, payload, 16) == SP_JE_OK);
    assert(sp_journal_write_chunk(&tx, &io, 16, payload + 16,
                                  (uint32_t)(total - 16)) == SP_JE_OK);
    assert(sp_journal_set_expected_sha256(&tx, &io, real_sha) == SP_JE_OK);
    assert(sp_journal_verify(&tx, &io) == SP_JE_OK);
    /* Cannot change SHA once verified. */
    assert(sp_journal_set_expected_sha256(&tx, &io, zero_sha) == SP_JE_STATE);
    assert(sp_journal_commit(&tx, &io, 5, &doc_dirty, &rep) == SP_JE_OK);
    assert(rep.final_state == SP_JS_DONE);
    assert(rep.verified_at_dest == 1);
    assert(rep.stale_vs_doc == 1);
    assert(doc_dirty == 1 && rep.source_dirty_kept == 1);
    assert(fs_find(&fs, "streamed.pcraft") != NULL);
    assert(fs.has_journal == 0);
}

int main(void)
{
    test_crc_and_normal_save_copy();
    test_disk_full_preflight_and_midstream();
    test_competing_dest_dup_refusal();
    test_lost_ack_and_worker_crash_rev_r_vs_r_plus_1();
    test_corrupt_journal_and_reset_recovery();
    test_hardening_edge_cases();
    test_streaming_deferred_sha256_commit();
    printf("test_sheepphoto_journal: ALL TESTS PASSED\n");
    return 0;
}
