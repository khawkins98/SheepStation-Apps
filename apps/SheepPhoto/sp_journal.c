#include "sp_journal.h"

#include "SheepHybrid.h"

#include <stdio.h>
#include <string.h>

static uint64_t read_be64(const uint8_t *p)
{
    uint64_t hi = (uint64_t)SheepHybridReadBE32(p);
    uint64_t lo = (uint64_t)SheepHybridReadBE32(p + 4);
    return (hi << 32) | lo;
}

static void write_be64(uint8_t *p, uint64_t v)
{
    SheepHybridWriteBE32(p, (uint32_t)(v >> 32));
    SheepHybridWriteBE32(p + 4, (uint32_t)(v & 0xFFFFFFFFu));
}

uint32_t sp_journal_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int bit;
    if (!data && len > 0) {
        return 0;
    }
    for (i = 0; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        for (bit = 0; bit < 8; ++bit) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

int sp_journal_valid_name(const char *name)
{
    size_t len, i;
    if (!name || name[0] == '\0') {
        return 0;
    }
    len = strlen(name);
    if (len >= SP_JOURNAL_NAME_MAX) {
        return 0;
    }
    if ((len == 1 && name[0] == '.') ||
        (len == 2 && name[0] == '.' && name[1] == '.')) {
        return 0;
    }
    for (i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)name[i];
        /* Reject HFS/POSIX/Windows path separators and control characters. */
        if (c < 0x20u || c == 0x7Fu || c == ':' || c == '/' || c == '\\') {
            return 0;
        }
    }
    return 1;
}

int sp_journal_valid_temp_name(const char *name)
{
    size_t plen = strlen(SP_JOURNAL_TEMP_PREFIX);
    size_t slen = strlen(SP_JOURNAL_TEMP_SUFFIX);
    size_t len, i;
    if (!sp_journal_valid_name(name)) {
        return 0;
    }
    len = strlen(name);
    if (len != plen + 8u + slen) {
        return 0;
    }
    if (memcmp(name, SP_JOURNAL_TEMP_PREFIX, plen) != 0) {
        return 0;
    }
    if (memcmp(name + plen + 8u, SP_JOURNAL_TEMP_SUFFIX, slen) != 0) {
        return 0;
    }
    for (i = 0; i < 8u; ++i) {
        char c = name[plen + i];
        int is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!is_hex) {
            return 0;
        }
    }
    return 1;
}

void sp_journal_format_temp_name(uint32_t nonce, char out[SP_JOURNAL_NAME_MAX])
{
    memset(out, 0, SP_JOURNAL_NAME_MAX);
    snprintf(out, SP_JOURNAL_NAME_MAX, "%s%08x%s",
             SP_JOURNAL_TEMP_PREFIX, (unsigned)nonce, SP_JOURNAL_TEMP_SUFFIX);
}

static int valid_state(uint16_t st)
{
    return st <= (uint16_t)SP_JS_NEEDS_RECOVERY;
}

int sp_journal_encode(const SpJournalRecord *rec, uint8_t out[SP_JOURNAL_RECORD_SIZE])
{
    char expected_temp[SP_JOURNAL_NAME_MAX];
    size_t tlen, dlen;
    uint32_t crc;
    if (!rec || !out) {
        return SP_JE_INVALID;
    }
    if (rec->version != SP_JOURNAL_VERSION || !valid_state(rec->state)) {
        return SP_JE_INVALID;
    }
    if (!sp_journal_valid_temp_name(rec->temp_name) ||
        !sp_journal_valid_name(rec->dest_name)) {
        return SP_JE_INVALID;
    }
    sp_journal_format_temp_name(rec->nonce, expected_temp);
    if (strcmp(rec->temp_name, expected_temp) != 0) {
        return SP_JE_INVALID;
    }
    memset(out, 0, SP_JOURNAL_RECORD_SIZE);
    SheepHybridWriteBE32(out + 0, SP_JOURNAL_MAGIC);
    SheepHybridWriteBE16(out + 4, rec->version);
    SheepHybridWriteBE16(out + 6, rec->state);
    SheepHybridWriteBE32(out + 8, rec->doc_rev);
    write_be64(out + 12, rec->expected_bytes);
    write_be64(out + 20, rec->written_bytes);
    memcpy(out + 28, rec->expected_sha256, 32);
    SheepHybridWriteBE32(out + 60, rec->nonce);
    SheepHybridWriteBE16(out + 64, (uint16_t)rec->vref_num);
    SheepHybridWriteBE16(out + 66, 0u);
    SheepHybridWriteBE32(out + 68, (uint32_t)rec->par_id);
    tlen = strlen(rec->temp_name);
    dlen = strlen(rec->dest_name);
    memcpy(out + 72, rec->temp_name, tlen);
    memcpy(out + 136, rec->dest_name, dlen);
    SheepHybridWriteBE32(out + 200, rec->flags);
    crc = sp_journal_crc32(out, 204);
    SheepHybridWriteBE32(out + 204, crc);
    return SP_JE_OK;
}

int sp_journal_decode(const uint8_t raw[SP_JOURNAL_RECORD_SIZE], size_t len,
                      SpJournalRecord *out)
{
    uint32_t magic, stored_crc, calc_crc;
    uint16_t version, state, reserved;
    SpJournalRecord tmp;

    if (!raw || !out || len != SP_JOURNAL_RECORD_SIZE) {
        return SP_JE_CORRUPT_JOURNAL;
    }
    magic = SheepHybridReadBE32(raw + 0);
    if (magic != SP_JOURNAL_MAGIC) {
        return SP_JE_CORRUPT_JOURNAL;
    }
    stored_crc = SheepHybridReadBE32(raw + 204);
    calc_crc = sp_journal_crc32(raw, 204);
    if (stored_crc != calc_crc) {
        return SP_JE_CORRUPT_JOURNAL;
    }
    version = SheepHybridReadBE16(raw + 4);
    state = SheepHybridReadBE16(raw + 6);
    reserved = SheepHybridReadBE16(raw + 66);
    if (version != SP_JOURNAL_VERSION || !valid_state(state) || reserved != 0u) {
        return SP_JE_CORRUPT_JOURNAL;
    }
    /* Require explicit NUL terminator inside both fixed-size filename fields. */
    if (memchr(raw + 72, '\0', SP_JOURNAL_NAME_MAX) == NULL ||
        memchr(raw + 136, '\0', SP_JOURNAL_NAME_MAX) == NULL) {
        return SP_JE_CORRUPT_JOURNAL;
    }
    memset(&tmp, 0, sizeof(tmp));
    tmp.version = version;
    tmp.state = state;
    tmp.doc_rev = SheepHybridReadBE32(raw + 8);
    tmp.expected_bytes = read_be64(raw + 12);
    tmp.written_bytes = read_be64(raw + 20);
    memcpy(tmp.expected_sha256, raw + 28, 32);
    tmp.nonce = SheepHybridReadBE32(raw + 60);
    tmp.vref_num = (int16_t)SheepHybridReadBE16(raw + 64);
    tmp.par_id = (int32_t)SheepHybridReadBE32(raw + 68);
    memcpy(tmp.temp_name, raw + 72, SP_JOURNAL_NAME_MAX);
    memcpy(tmp.dest_name, raw + 136, SP_JOURNAL_NAME_MAX);
    tmp.flags = SheepHybridReadBE32(raw + 200);
    if (!sp_journal_valid_temp_name(tmp.temp_name) ||
        !sp_journal_valid_name(tmp.dest_name)) {
        return SP_JE_CORRUPT_JOURNAL;
    }
    /* Reject a receipt whose temp name does not match its encoded nonce. */
    {
        char expected_temp[SP_JOURNAL_NAME_MAX];
        sp_journal_format_temp_name(tmp.nonce, expected_temp);
        if (strcmp(tmp.temp_name, expected_temp) != 0) {
            return SP_JE_CORRUPT_JOURNAL;
        }
    }
    *out = tmp;
    return SP_JE_OK;
}

static int persist_record(const SpJournalIO *io, const SpJournalRecord *rec)
{
    uint8_t buf[SP_JOURNAL_RECORD_SIZE];
    int rc;
    if (!io || !io->journal_write) {
        return SP_JE_INVALID;
    }
    rc = sp_journal_encode(rec, buf);
    if (rc != SP_JE_OK) {
        return rc;
    }
    return io->journal_write(io->user, buf);
}

static int hash_file(const SpJournalIO *io, const char *dir, const char *name,
                     int is_temp, uint64_t expected_bytes,
                     uint64_t *out_size, uint8_t out_sha256[32])
{
    if (io->file_hash_sha256) {
        return io->file_hash_sha256(io->user, dir, name, out_size, out_sha256);
    }
    if (!is_temp || !io->temp_read) {
        return SP_JE_INVALID;
    }
    {
        SheepHybridSha256Ctx ctx;
        uint8_t chunk[4096];
        uint64_t offset = 0;
        int exists = 0;
        uint64_t size = 0;
        int rc = io->exists(io->user, dir, name, &exists, &size);
        if (rc != SP_JE_OK) {
            return rc;
        }
        if (!exists) {
            return SP_JE_IO;
        }
        SheepHybridSha256Init(&ctx);
        while (offset < size) {
            uint64_t rem = size - offset;
            uint32_t want = (rem > sizeof(chunk)) ? (uint32_t)sizeof(chunk) : (uint32_t)rem;
            uint32_t got = 0;
            rc = io->temp_read(io->user, dir, name, offset, chunk, want, &got);
            if (rc != SP_JE_OK || got == 0) {
                return (rc != SP_JE_OK) ? rc : SP_JE_IO;
            }
            SheepHybridSha256Update(&ctx, chunk, got);
            offset += got;
            if (offset > expected_bytes && expected_bytes > 0) {
                /* Still read out_size accurately when checking mismatches. */
                if (offset > size) {
                    return SP_JE_IO;
                }
            }
        }
        SheepHybridSha256Final(&ctx, out_sha256);
        *out_size = size;
        return SP_JE_OK;
    }
}

static int file_matches_receipt(const SpJournalIO *io, const char *dir,
                                const char *name, int is_temp,
                                const SpJournalRecord *rec,
                                int *out_exists, int *out_matches)
{
    int exists = 0;
    uint64_t size = 0;
    uint8_t sha[32];
    int rc;

    *out_exists = 0;
    *out_matches = 0;
    rc = io->exists(io->user, dir, name, &exists, &size);
    if (rc != SP_JE_OK) {
        return rc;
    }
    if (!exists) {
        return SP_JE_OK;
    }
    *out_exists = 1;
    if (size != rec->expected_bytes) {
        return SP_JE_OK;
    }
    rc = hash_file(io, dir, name, is_temp, rec->expected_bytes, &size, sha);
    if (rc != SP_JE_OK) {
        return rc;
    }
    if (size == rec->expected_bytes && memcmp(sha, rec->expected_sha256, 32) == 0) {
        *out_matches = 1;
    }
    return SP_JE_OK;
}

static void init_report(SpJournalReconcileReport *r, const SpJournalTx *tx,
                        uint32_t current_doc_rev, const int *doc_dirty)
{
    if (!r) {
        return;
    }
    memset(r, 0, sizeof(*r));
    r->final_state = (SpJournalState)tx->rec.state;
    r->saved_rev = tx->rec.doc_rev;
    r->current_doc_rev = current_doc_rev;
    r->stale_vs_doc = (current_doc_rev != tx->rec.doc_rev) ? 1 : 0;
    r->source_dirty_kept = (doc_dirty && *doc_dirty) ? 1 : 0;
}

int sp_journal_begin(SpJournalTx *tx, const SpJournalIO *io,
                     const char *dir, int16_t vref_num, int32_t par_id,
                     const char *dest_name,
                     uint32_t doc_rev, uint64_t expected_bytes,
                     const uint8_t expected_sha256[32], uint32_t nonce)
{
    int exists = 0;
    uint64_t free_bytes = 0;
    uint64_t existing_size = 0;
    uint64_t need_bytes;
    int rc;

    if (!tx || !io || !dir || !dest_name || !expected_sha256) {
        return SP_JE_INVALID;
    }
    if (tx->active) {
        return SP_JE_BUSY;
    }
    if (!io->free_space || !io->exists || !io->temp_create || !io->temp_write ||
        !io->temp_flush || !io->temp_delete || !io->atomic_rename_exclusive ||
        !io->journal_write || !io->journal_read || !io->journal_clear) {
        return SP_JE_INVALID;
    }
    if (strlen(dir) >= SP_JOURNAL_DIR_MAX || !sp_journal_valid_name(dest_name)) {
        return SP_JE_INVALID;
    }

    memset(tx, 0, sizeof(*tx));
    snprintf(tx->dir, sizeof(tx->dir), "%s", dir);
    tx->rec.version = SP_JOURNAL_VERSION;
    tx->rec.state = (uint16_t)SP_JS_ABORTED_ROLLBACK;
    tx->rec.doc_rev = doc_rev;
    tx->rec.expected_bytes = expected_bytes;
    tx->rec.written_bytes = 0;
    memcpy(tx->rec.expected_sha256, expected_sha256, 32);
    tx->rec.nonce = nonce;
    tx->rec.vref_num = vref_num;
    tx->rec.par_id = par_id;
    sp_journal_format_temp_name(nonce, tx->rec.temp_name);
    snprintf(tx->rec.dest_name, sizeof(tx->rec.dest_name), "%s", dest_name);

    /* Never overwrite an existing destination (matches Classic Mac dupFNErr). */
    rc = io->exists(io->user, tx->dir, tx->rec.dest_name, &exists, &existing_size);
    if (rc != SP_JE_OK) {
        tx->last_err = rc;
        return rc;
    }
    if (exists) {
        tx->last_err = SP_JE_DUP_DEST;
        return SP_JE_DUP_DEST;
    }

    /* Check free space including 64 KiB headroom before creating temp file. */
    if (expected_bytes > UINT64_MAX - SP_JOURNAL_HEADROOM_BYTES) {
        tx->last_err = SP_JE_DISK_FULL;
        return SP_JE_DISK_FULL;
    }
    need_bytes = expected_bytes + SP_JOURNAL_HEADROOM_BYTES;
    rc = io->free_space(io->user, tx->dir, &free_bytes);
    if (rc != SP_JE_OK) {
        tx->last_err = rc;
        return rc;
    }
    if (free_bytes < need_bytes) {
        tx->last_err = SP_JE_DISK_FULL;
        return SP_JE_DISK_FULL;
    }

    /* Ensure temp name itself does not collide. */
    exists = 0;
    rc = io->exists(io->user, tx->dir, tx->rec.temp_name, &exists, &existing_size);
    if (rc != SP_JE_OK) {
        tx->last_err = rc;
        return rc;
    }
    if (exists) {
        tx->last_err = SP_JE_BUSY;
        return SP_JE_BUSY;
    }

    /* Persist STAGING_TEMP receipt BEFORE creating temp so a reset sees it. */
    tx->rec.state = (uint16_t)SP_JS_STAGING_TEMP;
    rc = persist_record(io, &tx->rec);
    if (rc != SP_JE_OK) {
        tx->rec.state = (uint16_t)SP_JS_ABORTED_ROLLBACK;
        tx->last_err = rc;
        return rc;
    }

    rc = io->temp_create(io->user, tx->dir, tx->rec.temp_name);
    if (rc != SP_JE_OK) {
        tx->rec.state = (uint16_t)SP_JS_ABORTED_ROLLBACK;
        tx->last_err = rc;
        (void)io->journal_clear(io->user);
        return rc;
    }

    tx->active = 1;
    tx->last_err = SP_JE_OK;
    return SP_JE_OK;
}

static int rollback_temp_and_clear(SpJournalTx *tx, const SpJournalIO *io,
                                   int err, int *out_temp_cleaned)
{
    int del_rc = io->temp_delete(io->user, tx->dir, tx->rec.temp_name);
    if (del_rc != SP_JE_OK) {
        /* Never clear the journal if orphan temp removal failed. */
        tx->rec.state = (uint16_t)SP_JS_NEEDS_RECOVERY;
        tx->rec.flags &= ~SP_JFLAG_ACK_PENDING;
        (void)persist_record(io, &tx->rec);
        tx->active = 0;
        tx->last_err = del_rc;
        if (out_temp_cleaned) {
            *out_temp_cleaned = 0;
        }
        return del_rc;
    }
    (void)io->journal_clear(io->user);
    tx->rec.state = (uint16_t)SP_JS_ABORTED_ROLLBACK;
    tx->rec.flags = 0;
    tx->active = 0;
    tx->last_err = err;
    if (out_temp_cleaned) {
        *out_temp_cleaned = 1;
    }
    return err;
}

int sp_journal_write_chunk(SpJournalTx *tx, const SpJournalIO *io,
                           uint64_t offset, const uint8_t *data, uint32_t len)
{
    int rc;
    if (!tx || !io || (!data && len > 0)) {
        return SP_JE_INVALID;
    }
    if (!tx->active || tx->rec.state != (uint16_t)SP_JS_STAGING_TEMP) {
        return SP_JE_STATE;
    }
    if (offset != tx->rec.written_bytes) {
        return SP_JE_INVALID;
    }
    if (len > tx->rec.expected_bytes - offset) {
        return rollback_temp_and_clear(tx, io, SP_JE_INVALID, NULL);
    }
    if (len == 0) {
        return SP_JE_OK;
    }
    rc = io->temp_write(io->user, tx->dir, tx->rec.temp_name, offset, data, len);
    if (rc != SP_JE_OK) {
        return rollback_temp_and_clear(tx, io, rc, NULL);
    }
    tx->rec.written_bytes += (uint64_t)len;
    rc = persist_record(io, &tx->rec);
    if (rc != SP_JE_OK) {
        return rollback_temp_and_clear(tx, io, rc, NULL);
    }
    return SP_JE_OK;
}

int sp_journal_set_expected_sha256(SpJournalTx *tx, const SpJournalIO *io,
                                   const uint8_t expected_sha256[32])
{
    int rc;
    if (!tx || !io || !expected_sha256) {
        return SP_JE_INVALID;
    }
    if (!tx->active || tx->rec.state != (uint16_t)SP_JS_STAGING_TEMP ||
        (tx->rec.flags & SP_JFLAG_VERIFIED) != 0u) {
        return SP_JE_STATE;
    }
    if (tx->rec.written_bytes != tx->rec.expected_bytes) {
        return SP_JE_STATE;
    }
    memcpy(tx->rec.expected_sha256, expected_sha256, 32);
    rc = persist_record(io, &tx->rec);
    if (rc != SP_JE_OK) {
        return rollback_temp_and_clear(tx, io, rc, NULL);
    }
    tx->last_err = SP_JE_OK;
    return SP_JE_OK;
}

int sp_journal_verify(SpJournalTx *tx, const SpJournalIO *io)
{
    int exists = 0;
    int matches = 0;
    int rc;

    if (!tx || !io) {
        return SP_JE_INVALID;
    }
    if (!tx->active || tx->rec.state != (uint16_t)SP_JS_STAGING_TEMP) {
        return SP_JE_STATE;
    }
    if (tx->rec.written_bytes != tx->rec.expected_bytes) {
        return rollback_temp_and_clear(tx, io, SP_JE_VERIFY_MISMATCH, NULL);
    }

    rc = io->temp_flush(io->user, tx->dir, tx->rec.temp_name);
    if (rc != SP_JE_OK) {
        return rollback_temp_and_clear(tx, io, rc, NULL);
    }

    tx->rec.state = (uint16_t)SP_JS_VERIFYING;
    rc = persist_record(io, &tx->rec);
    if (rc != SP_JE_OK) {
        return rollback_temp_and_clear(tx, io, rc, NULL);
    }

    rc = file_matches_receipt(io, tx->dir, tx->rec.temp_name, 1, &tx->rec,
                              &exists, &matches);
    if (rc != SP_JE_OK || !exists || !matches) {
        int err = (rc != SP_JE_OK) ? rc : SP_JE_VERIFY_MISMATCH;
        return rollback_temp_and_clear(tx, io, err, NULL);
    }

    tx->rec.flags |= SP_JFLAG_VERIFIED;
    rc = persist_record(io, &tx->rec);
    if (rc != SP_JE_OK) {
        return rollback_temp_and_clear(tx, io, rc, NULL);
    }
    tx->last_err = SP_JE_OK;
    return SP_JE_OK;
}

int sp_journal_commit(SpJournalTx *tx, const SpJournalIO *io,
                      uint32_t current_doc_rev, int *doc_dirty,
                      SpJournalReconcileReport *out_report)
{
    int dest_exists = 0;
    uint64_t dest_size = 0;
    int rc;

    if (!tx || !io) {
        return SP_JE_INVALID;
    }
    if (!tx->active || tx->rec.state != (uint16_t)SP_JS_VERIFYING ||
        (tx->rec.flags & SP_JFLAG_VERIFIED) == 0u) {
        return SP_JE_STATE;
    }

    /* Re-check destination right before commit to catch competing creation. */
    rc = io->exists(io->user, tx->dir, tx->rec.dest_name, &dest_exists, &dest_size);
    if (rc != SP_JE_OK) {
        int rbc = rollback_temp_and_clear(tx, io, rc, NULL);
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = rbc;
        }
        return rbc;
    }
    if (dest_exists) {
        int cleaned = 0;
        /* Never delete or overwrite the competing destination! */
        int rbc = rollback_temp_and_clear(tx, io, SP_JE_DUP_DEST, &cleaned);
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = rbc;
            out_report->temp_cleaned = cleaned;
        }
        return rbc;
    }

    tx->rec.state = (uint16_t)SP_JS_COMMITTING;
    tx->rec.flags |= SP_JFLAG_ACK_PENDING;
    rc = persist_record(io, &tx->rec);
    if (rc != SP_JE_OK) {
        int cleaned = 0;
        int rbc = rollback_temp_and_clear(tx, io, rc, &cleaned);
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = rbc;
            out_report->temp_cleaned = cleaned;
        }
        return rbc;
    }

    rc = io->atomic_rename_exclusive(io->user, tx->dir,
                                     tx->rec.temp_name, tx->rec.dest_name);
    if (rc == SP_JE_OK) {
        tx->rec.state = (uint16_t)SP_JS_DONE;
        tx->rec.flags = (tx->rec.flags | SP_JFLAG_COMMITTED) & ~SP_JFLAG_ACK_PENDING;
        tx->active = 0;
        tx->last_err = SP_JE_OK;
        (void)io->journal_clear(io->user);
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = SP_JE_OK;
            out_report->verified_at_dest = 1;
        }
        return SP_JE_OK;
    }

    if (rc == SP_JE_LOST_ACK) {
        /* Outcome unknown; keep journal in COMMITTING so caller reconciles. */
        tx->last_err = SP_JE_LOST_ACK;
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = SP_JE_LOST_ACK;
        }
        return SP_JE_LOST_ACK;
    }

    {
        int cleaned = 0;
        int rbc = rollback_temp_and_clear(tx, io, rc, &cleaned);
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = rbc;
            out_report->temp_cleaned = cleaned;
        }
        return rbc;
    }
}

static int reconcile_committing(const SpJournalIO *io, const char *dir,
                                SpJournalRecord *rec,
                                int *out_dest_ok, int *out_temp_ok,
                                int *out_temp_cleaned, int *out_dest_conflict)
{
    int dest_exists = 0, dest_match = 0;
    int temp_exists = 0, temp_match = 0;
    int rc;

    *out_dest_ok = 0;
    *out_temp_ok = 0;
    *out_temp_cleaned = 0;
    *out_dest_conflict = 0;

    rc = file_matches_receipt(io, dir, rec->dest_name, 0, rec,
                              &dest_exists, &dest_match);
    if (rc != SP_JE_OK) {
        return rc;
    }
    if (dest_exists && dest_match) {
        *out_dest_ok = 1;
        rec->state = (uint16_t)SP_JS_DONE;
        rec->flags = (rec->flags | SP_JFLAG_COMMITTED) & ~SP_JFLAG_ACK_PENDING;
        (void)io->journal_clear(io->user);
        return SP_JE_OK;
    }
    if (dest_exists && !dest_match) {
        *out_dest_conflict = 1;
        /* Check whether our verified temp copy still exists before deleting anything. */
        rc = file_matches_receipt(io, dir, rec->temp_name, 1, rec,
                                  &temp_exists, &temp_match);
        if (rc == SP_JE_OK && temp_exists && temp_match) {
            *out_temp_ok = 1;
            rec->state = (uint16_t)SP_JS_NEEDS_RECOVERY;
            rec->flags = (rec->flags | SP_JFLAG_VERIFIED) & ~SP_JFLAG_ACK_PENDING;
            (void)persist_record(io, rec);
            return SP_JE_DUP_DEST;
        }
        if (temp_exists) {
            if (io->temp_delete(io->user, dir, rec->temp_name) == SP_JE_OK) {
                *out_temp_cleaned = 1;
            } else {
                rec->state = (uint16_t)SP_JS_NEEDS_RECOVERY;
                rec->flags &= ~SP_JFLAG_ACK_PENDING;
                (void)persist_record(io, rec);
                return SP_JE_IO;
            }
        }
        rec->state = (uint16_t)SP_JS_ABORTED_ROLLBACK;
        rec->flags = 0;
        (void)io->journal_clear(io->user);
        return SP_JE_DUP_DEST;
    }

    rc = file_matches_receipt(io, dir, rec->temp_name, 1, rec,
                              &temp_exists, &temp_match);
    if (rc != SP_JE_OK) {
        return rc;
    }
    if (temp_exists && temp_match) {
        /* Complete verified temp remains intact for user inspection/retry. */
        *out_temp_ok = 1;
        rec->state = (uint16_t)SP_JS_NEEDS_RECOVERY;
        rec->flags = (rec->flags | SP_JFLAG_VERIFIED) & ~SP_JFLAG_ACK_PENDING;
        (void)persist_record(io, rec);
        return SP_JE_LOST_ACK;
    }

    if (temp_exists) {
        if (io->temp_delete(io->user, dir, rec->temp_name) == SP_JE_OK) {
            *out_temp_cleaned = 1;
        } else {
            rec->state = (uint16_t)SP_JS_NEEDS_RECOVERY;
            rec->flags &= ~SP_JFLAG_ACK_PENDING;
            (void)persist_record(io, rec);
            return SP_JE_IO;
        }
    }
    rec->state = (uint16_t)SP_JS_ABORTED_ROLLBACK;
    rec->flags = 0;
    (void)io->journal_clear(io->user);
    return SP_JE_LOST_ACK;
}

int sp_journal_reconcile_ack(SpJournalTx *tx, const SpJournalIO *io,
                             uint32_t current_doc_rev, int *doc_dirty,
                             SpJournalReconcileReport *out_report)
{
    int dest_ok = 0, temp_ok = 0, cleaned = 0, conflict = 0;
    int rc;

    if (!tx || !io) {
        return SP_JE_INVALID;
    }
    if (tx->rec.state != (uint16_t)SP_JS_COMMITTING &&
        tx->rec.state != (uint16_t)SP_JS_NEEDS_RECOVERY) {
        return SP_JE_STATE;
    }
    rc = reconcile_committing(io, tx->dir, &tx->rec,
                              &dest_ok, &temp_ok, &cleaned, &conflict);
    tx->last_err = rc;
    if (rc == SP_JE_OK || rc == SP_JE_DUP_DEST || !temp_ok) {
        tx->active = 0;
    }
    init_report(out_report, tx, current_doc_rev, doc_dirty);
    if (out_report) {
        out_report->err = rc;
        out_report->verified_at_dest = dest_ok;
        out_report->verified_at_temp = temp_ok;
        out_report->temp_cleaned = cleaned;
    }
    return rc;
}

int sp_journal_abort_worker(SpJournalTx *tx, const SpJournalIO *io,
                            uint32_t current_doc_rev, int *doc_dirty,
                            SpJournalReconcileReport *out_report)
{
    int cleaned = 0;
    if (!tx || !io) {
        return SP_JE_INVALID;
    }
    if (!tx->active) {
        return SP_JE_STATE;
    }
    /* If commit was already in flight, reconcile rather than deleting blindly. */
    if (tx->rec.state == (uint16_t)SP_JS_COMMITTING) {
        return sp_journal_reconcile_ack(tx, io, current_doc_rev, doc_dirty, out_report);
    }
    {
        int rbc = rollback_temp_and_clear(tx, io, SP_JE_WORKER_FAILED, &cleaned);
        init_report(out_report, tx, current_doc_rev, doc_dirty);
        if (out_report) {
            out_report->err = rbc;
            out_report->temp_cleaned = cleaned;
        }
        return rbc;
    }
}

int sp_journal_recover(const SpJournalIO *io, const char *dir,
                       SpJournalRecoveryReport *out_report)
{
    uint8_t raw[SP_JOURNAL_RECORD_SIZE];
    int present = 0;
    SpJournalRecord rec;
    int rc;

    if (!io || !dir || !io->journal_read || !io->journal_clear ||
        !io->exists || !io->temp_delete) {
        return SP_JE_INVALID;
    }
    if (out_report) {
        memset(out_report, 0, sizeof(*out_report));
    }

    rc = io->journal_read(io->user, raw, &present);
    if (rc != SP_JE_OK) {
        return rc;
    }
    if (!present) {
        return SP_JE_OK;
    }
    if (out_report) {
        out_report->had_journal = 1;
    }

    rc = sp_journal_decode(raw, sizeof(raw), &rec);
    if (rc != SP_JE_OK) {
        if (out_report) {
            out_report->journal_corrupt = 1;
            out_report->action = SP_REC_QUARANTINED_CORRUPT;
            out_report->final_state = SP_JS_NEEDS_RECOVERY;
        }
        /* Do NOT delete any file named inside a corrupt receipt. */
        return SP_JE_CORRUPT_JOURNAL;
    }

    if (out_report) {
        out_report->prev_state = (SpJournalState)rec.state;
        out_report->doc_rev = rec.doc_rev;
        out_report->expected_bytes = rec.expected_bytes;
        out_report->vref_num = rec.vref_num;
        out_report->par_id = rec.par_id;
        snprintf(out_report->temp_name, sizeof(out_report->temp_name), "%s", rec.temp_name);
        snprintf(out_report->dest_name, sizeof(out_report->dest_name), "%s", rec.dest_name);
    }

    /* Bind to the exact persisted target folder before inspecting or clearing anything. */
    if (io->bind_target) {
        int brc = io->bind_target(io->user, rec.vref_num, rec.par_id);
        if (brc != SP_JE_OK) {
            if (out_report) {
                out_report->action = SP_REC_NEEDS_TARGET;
                out_report->final_state = SP_JS_NEEDS_RECOVERY;
            }
            return brc;
        }
    }

    if (rec.state == (uint16_t)SP_JS_DONE ||
        rec.state == (uint16_t)SP_JS_IDLE ||
        rec.state == (uint16_t)SP_JS_ABORTED_ROLLBACK) {
        (void)io->journal_clear(io->user);
        if (out_report) {
            out_report->action = SP_REC_CLEARED_DONE;
            out_report->final_state = SP_JS_IDLE;
        }
        return SP_JE_OK;
    }

    if (rec.state == (uint16_t)SP_JS_COMMITTING) {
        int dest_ok = 0, temp_ok = 0, cleaned = 0, conflict = 0;
        rc = reconcile_committing(io, dir, &rec,
                                  &dest_ok, &temp_ok, &cleaned, &conflict);
        if (out_report) {
            out_report->final_state = (SpJournalState)rec.state;
            if (dest_ok) {
                out_report->action = SP_REC_CONFIRMED_COMMITTED;
            } else if (temp_ok) {
                out_report->action = SP_REC_KEPT_VERIFIED_TEMP;
            } else {
                out_report->action = SP_REC_REMOVED_ORPHAN_TEMP;
            }
        }
        return dest_ok ? SP_JE_OK : rc;
    }

    /* STAGING_TEMP, VERIFYING, NEEDS_RECOVERY: preserve verified temp; remove orphan partial. */
    {
        int temp_exists = 0, temp_match = 0;
        rc = file_matches_receipt(io, dir, rec.temp_name, 1, &rec,
                                  &temp_exists, &temp_match);
        if (rc != SP_JE_OK) {
            return rc;
        }
        if (temp_exists && temp_match) {
            rec.state = (uint16_t)SP_JS_NEEDS_RECOVERY;
            rec.flags |= SP_JFLAG_VERIFIED;
            (void)persist_record(io, &rec);
            if (out_report) {
                out_report->action = SP_REC_KEPT_VERIFIED_TEMP;
                out_report->final_state = SP_JS_NEEDS_RECOVERY;
            }
            return SP_JE_OK;
        }
        if (temp_exists) {
            int drc = io->temp_delete(io->user, dir, rec.temp_name);
            if (drc != SP_JE_OK) {
                rec.state = (uint16_t)SP_JS_NEEDS_RECOVERY;
                (void)persist_record(io, &rec);
                if (out_report) {
                    out_report->action = SP_REC_NEEDS_TARGET;
                    out_report->final_state = SP_JS_NEEDS_RECOVERY;
                }
                return drc;
            }
        }
        (void)io->journal_clear(io->user);
        if (out_report) {
            out_report->action = SP_REC_REMOVED_ORPHAN_TEMP;
            out_report->final_state = SP_JS_IDLE;
        }
        return SP_JE_OK;
    }
}

const char *sp_journal_state_name(SpJournalState st)
{
    switch (st) {
    case SP_JS_IDLE:             return "IDLE";
    case SP_JS_STAGING_TEMP:     return "STAGING_TEMP";
    case SP_JS_VERIFYING:        return "VERIFYING";
    case SP_JS_COMMITTING:       return "COMMITTING";
    case SP_JS_DONE:             return "DONE";
    case SP_JS_ABORTED_ROLLBACK: return "ABORTED_ROLLBACK";
    case SP_JS_NEEDS_RECOVERY:   return "NEEDS_RECOVERY";
    default:                     return "UNKNOWN";
    }
}

const char *sp_journal_err_name(int err)
{
    switch (err) {
    case SP_JE_OK:              return "OK";
    case SP_JE_INVALID:         return "INVALID";
    case SP_JE_DISK_FULL:       return "ERR_DISK_FULL";
    case SP_JE_DUP_DEST:        return "dupFNErr";
    case SP_JE_IO:              return "ERR_IO";
    case SP_JE_VERIFY_MISMATCH: return "ERR_VERIFY_MISMATCH";
    case SP_JE_LOST_ACK:        return "ERR_LOST_ACK";
    case SP_JE_WORKER_FAILED:   return "ERR_WORKER_FAILED";
    case SP_JE_CORRUPT_JOURNAL: return "ERR_CORRUPT_JOURNAL";
    case SP_JE_STATE:           return "ERR_STATE";
    case SP_JE_BUSY:            return "ERR_BUSY";
    default:                    return "ERR_UNKNOWN";
    }
}
