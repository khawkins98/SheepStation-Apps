/* Freestanding PowerPC entry point for cost_count.py. It creates the instance
 * in static memory and calls one export, so the count is the module's own. */
#include "contained_entry.h"
#include "cases.h"
#undef calloc
#undef realloc
#undef free
#undef abort

static struct { cm_context context; m5_casesInstance instance; } job;
static unsigned char pool[65536 * 4 + 4096] __attribute__((aligned(16)));
static size_t used;
static volatile struct { U32 function, a, b, result; } bench;
#ifdef CM_DEPTH_CHECK
unsigned long cm_depth;
#endif

void bench_failed(void) { for (;;) { } }
void trap(Trap kind) { (void)kind; bench_failed(); for (;;) { } }
void cm_check_failed(struct wasmModuleInstance *i) { (void)i; bench_failed(); for (;;) { } }
void cm_abort(void) { bench_failed(); for (;;) { } }
void *cm_calloc(size_t n, size_t size) {
    void *p = pool + used;
    used += (n * size + 15) & ~(size_t)15;
    return p; /* Static storage is already zero. */
}
void *cm_realloc(void *old, size_t size) { (void)old; (void)size; return 0; }
void cm_free(void *p) { (void)p; }

U32 m5_casesImport3_env3_ask(wasmModuleInstance *i, U32 value) { (void)i; return value * 2; }

void bench_open(void) { m5_casesInstantiate(&job.instance, 0); }
void bench_call(void) {
    static U32 (*const functions[])(m5_casesInstance *, U32, U32) = {
        m5_casesExport4_work, m5_casesExport5_calls, m5_casesExport7_recurse, m5_casesExport4_edit};
    bench.result = functions[bench.function](&job.instance, bench.a, bench.b);
}
void *const bench_exports[] = {(void *)bench_open, (void *)bench_call, (void *)&bench,
                               (void *)bench_failed};
