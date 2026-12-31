/* Force-included before w2c2_base.h (-include contained_entry.h) when the
 * generated module and its host are compiled. It supplies what w2c2 leaves to
 * the embedder: a bound on native stack use and an allocator that is safe to
 * reach from a preemptive task. */
#ifndef CONTAINED_ENTRY_H
#define CONTAINED_ENTRY_H
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct wasmModuleInstance;

/* Must sit directly in front of the generated instance: generated functions
 * receive only the instance pointer. */
typedef struct cm_context {
    volatile unsigned long stack_limit;
    unsigned long reserved; /* Keeps the instance 8-byte aligned on PowerPC. */
} cm_context;

extern void cm_check_failed(struct wasmModuleInstance *instance) __attribute__((noreturn, cold));

#if defined(__powerpc__) || defined(__ppc__) || defined(__PPC__)
/* Reading r1 directly avoids the frame pointer __builtin_frame_address needs. */
register unsigned long cm_stack_register __asm__("r1");
#define CM_STACK_POINTER cm_stack_register
#else
#define CM_STACK_POINTER ((unsigned long)__builtin_frame_address(0))
#endif

/* One load and one compare serve two purposes. The stack must stay above the
 * limit; an app that wants to stop the job raises the limit to the maximum, so
 * the next check fails. The check runs after this function's frame exists, so
 * CM_STACK_RESERVE must exceed the largest generated frame. */
#define CM_CHECK(instance)                                                                   \
    if (__builtin_expect(CM_STACK_POINTER <                                                  \
                         ((const cm_context *)(const void *)(instance))[-1].stack_limit, 0)) \
        cm_check_failed(instance);

#ifndef CM_NO_ENTRY_CHECK
#define W2C2_FUNCTION_ENTER(instance) CM_CHECK(instance)
#endif
#ifdef CM_LOOP_CHECK
#define W2C2_LOOP_START CM_CHECK(instance)
#endif

/* Job memory is far below 4 GiB, so bounds can be compared in 32 bits. */
#ifndef CM_WIDE_BOUNDS
#define W2C2_MEMORY_BELOW_4GB
#endif

/* w2c2 calls the C allocator from memory.grow and table.grow, which run inside
 * the worker. Mac OS 9 workers must not reach the Memory Manager. */
void *cm_calloc(size_t count, size_t size);
void *cm_realloc(void *old, size_t size);
void cm_free(void *block);
void cm_abort(void) __attribute__((noreturn));
#define calloc cm_calloc
#define realloc cm_realloc
#define free cm_free
#define abort cm_abort
#endif
