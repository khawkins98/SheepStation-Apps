#ifndef SHEEPPHOTO_JOURNAL_H
#define SHEEPPHOTO_JOURNAL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Atomic guest-journaled Save Copy recovery engine for SheepPhoto.
 *
 * Pure C11, zero Mac headers, zero heap allocations. All file system and
 * journal persistence operations are injected via SpJournalIO so the state
 * machine can be exhaustively host-tested (disk full, dupFNErr, lost ack,
 * worker crash during Save R while editing R+1, corrupt journal CRC, reset
 * orphan cleanup) and wired to Classic Mac OS 9 File Manager on PowerPC.
 *
 * Invariant: Save Copy NEVER clears source doc_dirty and NEVER mutates
 * current doc_rev.
 */

#define SP_JOURNAL_MAGIC           0x53504A52u /* 'SPJR' */
#define SP_JOURNAL_VERSION         1u
#define SP_JOURNAL_RECORD_SIZE     208u
#define SP_JOURNAL_NAME_MAX        64u
#define SP_JOURNAL_DIR_MAX         128u
#define SP_JOURNAL_TEMP_PREFIX     ".sp-save-"
#define SP_JOURNAL_TEMP_SUFFIX     ".tmp"
#define SP_JOURNAL_HEADROOM_BYTES  65536u /* 64 KiB safety margin */

/* Journal receipt flags (big-endian uint32_t at offset 192). */
#define SP_JFLAG_VERIFIED          0x00000001u
#define SP_JFLAG_ACK_PENDING       0x00000002u
#define SP_JFLAG_COMMITTED         0x00000004u

typedef enum {
    SP_JS_IDLE             = 0,
    SP_JS_STAGING_TEMP     = 1,
    SP_JS_VERIFYING        = 2,
    SP_JS_COMMITTING       = 3,
    SP_JS_DONE             = 4,
    SP_JS_ABORTED_ROLLBACK = 5,
    SP_JS_NEEDS_RECOVERY   = 6
} SpJournalState;

typedef enum {
    SP_JE_OK              = 0,
    SP_JE_INVALID         = -1,
    SP_JE_DISK_FULL       = -2,
    SP_JE_DUP_DEST        = -3, /* Maps Classic Mac dupFNErr: refuse overwrite. */
    SP_JE_IO              = -4,
    SP_JE_VERIFY_MISMATCH = -5,
    SP_JE_LOST_ACK        = -6,
    SP_JE_WORKER_FAILED   = -7,
    SP_JE_CORRUPT_JOURNAL = -8,
    SP_JE_STATE           = -9,
    SP_JE_BUSY            = -10
} SpJournalErr;

typedef enum {
    SP_REC_NONE                = 0,
    SP_REC_CLEARED_DONE        = 1,
    SP_REC_CONFIRMED_COMMITTED = 2,
    SP_REC_KEPT_VERIFIED_TEMP  = 3,
    SP_REC_REMOVED_ORPHAN_TEMP = 4,
    SP_REC_QUARANTINED_CORRUPT = 5,
    SP_REC_NEEDS_TARGET        = 6
} SpRecoveryAction;

typedef struct {
    uint16_t version;
    uint16_t state;
    uint32_t doc_rev;
    uint64_t expected_bytes;
    uint64_t written_bytes;
    uint8_t  expected_sha256[32];
    uint32_t nonce;
    int16_t  vref_num;
    int32_t  par_id;
    char     temp_name[SP_JOURNAL_NAME_MAX];
    char     dest_name[SP_JOURNAL_NAME_MAX];
    uint32_t flags;
} SpJournalRecord;

typedef struct {
    void *user;
    /* Optional: verify and bind the persisted target folder on recovery.
       If this returns non-OK, recovery leaves the journal intact. */
    int (*bind_target)(void *user, int16_t vref_num, int32_t par_id);
    int (*free_space)(void *user, const char *dir, uint64_t *out_bytes);
    int (*exists)(void *user, const char *dir, const char *name,
                  int *out_exists, uint64_t *out_size);
    int (*temp_create)(void *user, const char *dir, const char *temp_name);
    int (*temp_write)(void *user, const char *dir, const char *temp_name,
                      uint64_t offset, const uint8_t *data, uint32_t len);
    int (*temp_flush)(void *user, const char *dir, const char *temp_name);
    int (*temp_read)(void *user, const char *dir, const char *temp_name,
                     uint64_t offset, uint8_t *dst, uint32_t want, uint32_t *out_got);
    /* Optional fast hash for dest/temp; when NULL, temp_read is used for temp. */
    int (*file_hash_sha256)(void *user, const char *dir, const char *name,
                            uint64_t *out_size, uint8_t out_sha256[32]);
    int (*temp_delete)(void *user, const char *dir, const char *temp_name);
    /* Must NOT overwrite an existing dest_name; return SP_JE_DUP_DEST instead.
       Return SP_JE_LOST_ACK if commit outcome is uncertain after crash/timeout. */
    int (*atomic_rename_exclusive)(void *user, const char *dir,
                                   const char *temp_name, const char *dest_name);
    int (*journal_write)(void *user, const uint8_t record[SP_JOURNAL_RECORD_SIZE]);
    int (*journal_read)(void *user, uint8_t out_record[SP_JOURNAL_RECORD_SIZE],
                        int *out_present);
    int (*journal_clear)(void *user);
} SpJournalIO;

typedef struct {
    int active;
    char dir[SP_JOURNAL_DIR_MAX];
    SpJournalRecord rec;
    int last_err;
} SpJournalTx;

typedef struct {
    SpJournalState final_state;
    int err;
    uint32_t saved_rev;
    uint32_t current_doc_rev;
    int stale_vs_doc;       /* 1 if doc moved to R+1 while saving R. */
    int source_dirty_kept;  /* Always 1 when doc_dirty was nonzero. */
    int verified_at_dest;
    int verified_at_temp;
    int temp_cleaned;
} SpJournalReconcileReport;

typedef struct {
    int had_journal;
    int journal_corrupt;
    SpRecoveryAction action;
    SpJournalState prev_state;
    SpJournalState final_state;
    uint32_t doc_rev;
    uint64_t expected_bytes;
    int16_t  vref_num;
    int32_t  par_id;
    char temp_name[SP_JOURNAL_NAME_MAX];
    char dest_name[SP_JOURNAL_NAME_MAX];
} SpJournalRecoveryReport;

/* Pure CRC-32 (IEEE 802.3) and fixed 208-byte big-endian receipt codec. */
uint32_t sp_journal_crc32(const uint8_t *data, size_t len);
int sp_journal_encode(const SpJournalRecord *rec, uint8_t out[SP_JOURNAL_RECORD_SIZE]);
int sp_journal_decode(const uint8_t raw[SP_JOURNAL_RECORD_SIZE], size_t len,
                      SpJournalRecord *out);

/* Filename safety check (rejects empty, separators, "..", control chars). */
int sp_journal_valid_name(const char *name);
int sp_journal_valid_temp_name(const char *name);
void sp_journal_format_temp_name(uint32_t nonce, char out[SP_JOURNAL_NAME_MAX]);

/* Save Copy transaction lifecycle. Caller must zero-init tx before first call. */
int sp_journal_begin(SpJournalTx *tx, const SpJournalIO *io,
                     const char *dir, int16_t vref_num, int32_t par_id,
                     const char *dest_name,
                     uint32_t doc_rev, uint64_t expected_bytes,
                     const uint8_t expected_sha256[32], uint32_t nonce);

int sp_journal_write_chunk(SpJournalTx *tx, const SpJournalIO *io,
                           uint64_t offset, const uint8_t *data, uint32_t len);

/* Bind the broker-verified SHA-256 digest once a streaming download finishes
   staging all expected_bytes, before calling sp_journal_verify. */
int sp_journal_set_expected_sha256(SpJournalTx *tx, const SpJournalIO *io,
                                   const uint8_t expected_sha256[32]);

int sp_journal_verify(SpJournalTx *tx, const SpJournalIO *io);

/* Atomic exclusive commit (refuses dupFNErr overwrites).
   Never clears *doc_dirty and never overwrites doc_rev. */
int sp_journal_commit(SpJournalTx *tx, const SpJournalIO *io,
                      uint32_t current_doc_rev, int *doc_dirty,
                      SpJournalReconcileReport *out_report);

/* Reconcile an uncertain/lost acknowledgement after commit attempt. */
int sp_journal_reconcile_ack(SpJournalTx *tx, const SpJournalIO *io,
                             uint32_t current_doc_rev, int *doc_dirty,
                             SpJournalReconcileReport *out_report);

/* Handle worker crash/disconnect mid-save without disturbing doc_rev or doc_dirty. */
int sp_journal_abort_worker(SpJournalTx *tx, const SpJournalIO *io,
                            uint32_t current_doc_rev, int *doc_dirty,
                            SpJournalReconcileReport *out_report);

/* Relaunch / machine-reset recovery pass over persisted journal receipt. */
int sp_journal_recover(const SpJournalIO *io, const char *dir,
                       SpJournalRecoveryReport *out_report);

const char *sp_journal_state_name(SpJournalState st);
const char *sp_journal_err_name(int err);

#ifdef __cplusplus
}
#endif

#endif /* SHEEPPHOTO_JOURNAL_H */
