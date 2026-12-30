#ifndef SHEEP_COUNT_RUST_H
#define SHEEP_COUNT_RUST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SHEEP_RUST_OK = 0,
    SHEEP_RUST_ERR_ARG = -1,
    SHEEP_RUST_ERR_OOM = -2
};

/* Pure no_std + core scalar computation; allocates nothing. */
uint32_t sheep_rust_core_tally(uint32_t count, uint32_t salt);

/* Separate alloc demonstration on the application thread. Writes deterministic
   summary and allocated byte count through explicit output pointers. */
int32_t sheep_rust_alloc_tally(uint32_t count, uint32_t *out_sum, uint32_t *out_bytes);

/* Explicit allocation failure path: attempts to reserve request_bytes via alloc
   and returns SHEEP_RUST_ERR_OOM when the runtime allocator refuses. */
int32_t sheep_rust_alloc_oom_check(uint32_t request_bytes);

/* Runtime hooks provided by C (Mac OS 9 NewPtr/DisposePtr or host test double).
   Allocation is valid only on the Classic application thread. */
void *sheep_rt_alloc(unsigned long size, unsigned long align);
void sheep_rt_free(void *ptr);
void sheep_rt_abort(void);

unsigned long sheep_rt_alloc_calls(void);
unsigned long sheep_rt_live_allocs(void);

#ifdef __cplusplus
}
#endif

#endif
