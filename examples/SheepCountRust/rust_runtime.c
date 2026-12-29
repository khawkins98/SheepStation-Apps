#include "sheep_count_rust.h"

#include <Multiverse.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    kMaxRustAllocBytes = 1024UL * 1024UL,
    kMaxRustAllocAlign = 16UL
};

static unsigned long g_alloc_calls = 0UL;
static unsigned long g_live_allocs = 0UL;

/* AIX/XCOFF codegen lowers LLVM memory intrinsics to triple-underscore
   runtime helpers that Retro68's newlib/InterfaceLib does not export. */
void *___memcpy(void *dst, const void *src, size_t n);
void *___memmove(void *dst, const void *src, size_t n);
void *___memset(void *dst, int c, size_t n);
int ___memcmp(const void *a, const void *b, size_t n);
void ___bzero(void *dst, size_t n);

void *___memcpy(void *dst, const void *src, size_t n)
{
    return memcpy(dst, src, n);
}

void *___memmove(void *dst, const void *src, size_t n)
{
    return memmove(dst, src, n);
}

void *___memset(void *dst, int c, size_t n)
{
    return memset(dst, c, n);
}

int ___memcmp(const void *a, const void *b, size_t n)
{
    return memcmp(a, b, n);
}

void ___bzero(void *dst, size_t n)
{
    memset(dst, 0, n);
}

void *sheep_rt_alloc(unsigned long size, unsigned long align)
{
    Ptr p;

    if (size == 0UL || align == 0UL || align > kMaxRustAllocAlign ||
        (align & (align - 1UL)) != 0UL || size > kMaxRustAllocBytes) {
        return NULL;
    }

    /* Classic Mac OS Memory Manager calls belong solely on the application thread. */
    p = NewPtr((Size)size);
    if (p == NULL) {
        return NULL;
    }
    if ((((uintptr_t)p) & (uintptr_t)(align - 1UL)) != 0u) {
        DisposePtr(p);
        return NULL;
    }

    ++g_alloc_calls;
    ++g_live_allocs;
    return (void *)p;
}

void sheep_rt_free(void *ptr)
{
    if (ptr != NULL) {
        DisposePtr((Ptr)ptr);
        if (g_live_allocs > 0UL) {
            --g_live_allocs;
        }
    }
}

void sheep_rt_abort(void)
{
    ExitToShell();
    for (;;) {
    }
}

unsigned long sheep_rt_alloc_calls(void)
{
    return g_alloc_calls;
}

unsigned long sheep_rt_live_allocs(void)
{
    return g_live_allocs;
}
