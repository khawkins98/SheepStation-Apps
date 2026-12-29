#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../examples/SheepCountRust/sheep_count_rust.h"

enum { kCoreSalt = 0x13572468u };

static uint32_t rotl32(uint32_t x, unsigned n)
{
    return (x << n) | (x >> (32u - n));
}

static uint32_t c_reference_core_tally(uint32_t count, uint32_t salt)
{
    uint32_t acc = 0x811c9dc5u ^ salt;
    uint32_t steps = count > 4096u ? 4096u : count;
    for (uint32_t i = 0u; i <= steps; ++i) {
        acc ^= i * 0x9e3779b1u + count;
        acc = rotl32(acc, 5u) * 0x01000193u;
    }
    return acc ^ (count << 16);
}

static uint32_t c_reference_alloc_sum(uint32_t count, uint32_t *out_bytes)
{
    uint32_t len = (count % 32u) + 4u;
    uint32_t sum = 0u;
    char text[48];
    int n;

    for (uint32_t i = 0u; i < len; ++i) {
        sum += (i + 1u) * (count + 3u);
    }
    n = snprintf(text, sizeof(text), "n=%lu sum=%08lx",
                 (unsigned long)len, (unsigned long)sum);
    assert(n > 0);
    if (out_bytes != NULL) {
        *out_bytes = (uint32_t)(len * 4u + (uint32_t)n);
    }
    return sum ^ (uint32_t)n;
}

#ifndef RUST_HOST_ORACLE_ONLY
enum { kHostMaxAllocBytes = 1024UL * 1024UL };
static unsigned long g_alloc_calls = 0UL;
static unsigned long g_live_allocs = 0UL;

void *sheep_rt_alloc(unsigned long size, unsigned long align)
{
    void *p;

    if (size == 0UL || align == 0UL || align > 16UL ||
        (align & (align - 1UL)) != 0UL || size > kHostMaxAllocBytes) {
        return NULL;
    }
    p = malloc((size_t)size);
    if (p == NULL || (((uintptr_t)p) & (uintptr_t)(align - 1UL)) != 0u) {
        free(p);
        return NULL;
    }
    ++g_alloc_calls;
    ++g_live_allocs;
    return p;
}

void sheep_rt_free(void *ptr)
{
    if (ptr != NULL) {
        free(ptr);
        if (g_live_allocs > 0UL) {
            --g_live_allocs;
        }
    }
}

void sheep_rt_abort(void)
{
    abort();
}

/* Prebuilt host std/alloc rlibs reference rust_eh_personality even under
   panic=abort; our panic handler aborts and never unwinds. */
void rust_eh_personality(void);
void rust_eh_personality(void)
{
    abort();
}

unsigned long sheep_rt_alloc_calls(void)
{
    return g_alloc_calls;
}

unsigned long sheep_rt_live_allocs(void)
{
    return g_live_allocs;
}
#endif

int main(void)
{
    uint32_t b0 = 0u, b1 = 0u;
    uint32_t c0 = c_reference_core_tally(0u, kCoreSalt);
    uint32_t c1 = c_reference_core_tally(1u, kCoreSalt);
    uint32_t c2 = c_reference_core_tally(2u, kCoreSalt);
    uint32_t a0 = c_reference_alloc_sum(0u, &b0);
    uint32_t a1 = c_reference_alloc_sum(1u, &b1);

    assert(c0 != c1);
    assert(c1 != c2);
    assert(c0 != c_reference_core_tally(0u, kCoreSalt + 1u));
    assert(a0 != a1);
    assert(b0 > 0u && b1 > 0u);

#ifdef RUST_HOST_ORACLE_ONLY
    printf("SheepCountRust C reference checks passed (c0=0x%08lx c1=0x%08lx)\n",
           (unsigned long)c0, (unsigned long)c1);
#else
    static const uint32_t counts[] = {0u, 1u, 2u, 3u, 7u, 31u, 32u, 64u, 4096u, 5000u};
    for (size_t i = 0u; i < sizeof(counts) / sizeof(counts[0]); ++i) {
        uint32_t cnt = counts[i];
        assert(sheep_rust_core_tally(cnt, kCoreSalt) == c_reference_core_tally(cnt, kCoreSalt));
        assert(sheep_rust_core_tally(cnt, kCoreSalt + 7u) == c_reference_core_tally(cnt, kCoreSalt + 7u));

        uint32_t r_sum = 0u, r_bytes = 0u, exp_bytes = 0u;
        uint32_t exp_sum = c_reference_alloc_sum(cnt, &exp_bytes);
        assert(sheep_rust_alloc_tally(cnt, &r_sum, &r_bytes) == SHEEP_RUST_OK);
        assert(r_sum == exp_sum);
        assert(r_bytes == exp_bytes);
        assert(sheep_rt_live_allocs() == 0UL);
    }

    uint32_t dummy = 0u;
    assert(sheep_rust_alloc_tally(0u, NULL, &dummy) == SHEEP_RUST_ERR_ARG);
    assert(sheep_rust_alloc_tally(0u, &dummy, NULL) == SHEEP_RUST_ERR_ARG);
    assert(sheep_rust_alloc_oom_check(0u) == SHEEP_RUST_ERR_ARG);
    assert(sheep_rust_alloc_oom_check(64u * 1024u * 1024u) == SHEEP_RUST_ERR_OOM);
    assert(sheep_rt_live_allocs() == 0UL);
    assert(sheep_rt_alloc_calls() > 0UL);
    printf("SheepCountRust host C vs Rust differential passed (calls=%lu live=%lu)\n",
           sheep_rt_alloc_calls(), sheep_rt_live_allocs());
#endif
    return 0;
}
