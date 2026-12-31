#include "contained.h"

_Static_assert(offsetof(cm_job, instance) == offsetof(cm_job, context) + sizeof(cm_context),
               "generated code finds the context directly in front of the instance");

enum { MAX_JOBS = 8 };
static cm_job *jobs[MAX_JOBS];

static cm_job *current_job(void) {
    void *self = cm_port_self();
    int i;
    for (i = 0; i < MAX_JOBS; i++)
        if (jobs[i] && jobs[i]->owner == self)
            return jobs[i];
    return NULL;
}

#ifdef CM_TEST_ALLOCATION
int cm_allocations_left = -1; /* Host test: fail the call that finds zero. */
#endif

static void leave(cm_job *job, int reason) __attribute__((noreturn));
static void leave(cm_job *job, int reason) {
    if (!job)
        abort(); /* Generated code ran outside cm_open or cm_run. */
    job->reason = reason;
    longjmp(job->recover, 1);
}

/* w2c2 reports a trap without naming the instance, so look it up by task. */
void trap(Trap kind) { leave(current_job(), CM_TRAP + (int)kind); }

void cm_check_failed(struct wasmModuleInstance *instance) {
    cm_job *job = (cm_job *)(void *)((char *)instance - offsetof(cm_job, instance));
    job->failed_stack = (unsigned long)__builtin_frame_address(0);
    leave(job, job->stop ? CM_STOPPED : CM_STACK);
}

/* The module's one import. */
U32 m5_casesImport3_env3_ask(wasmModuleInstance *instance, U32 value) {
    cm_job *job = (cm_job *)(void *)((char *)instance - offsetof(cm_job, instance));
    U32 answer = 0;
    int reason = cm_port_ask(job, value, &answer);
    if (reason != CM_OK)
        leave(job, reason);
    return answer;
}

void cm_abort(void) { leave(current_job(), CM_NO_MEMORY); }

/* Linear memory comes from the job's own block at full capacity, so growing
 * never moves it and never allocates. Everything else is small and is created
 * by cm_open on the app side. */
void *cm_calloc(size_t count, size_t size) {
    cm_job *job = current_job();
    void *made;
    if (job && size == 1 && count >= CM_PAGE) {
        if (job->arena_used || count > CM_CAPACITY)
            cm_abort();
        job->arena_used = 1;
        return memset(job->block + CM_GUARD, 0, count);
    }
#ifdef CM_TEST_ALLOCATION
    if (cm_allocations_left-- == 0)
        cm_abort();
#endif
    made = calloc(count, size);
    if (!made && count && size)
        cm_abort(); /* wasmTableAllocate does not check for failure. */
    return made;
}

void *cm_realloc(void *old, size_t size) {
    cm_job *job = current_job();
    if (job && old == job->block + CM_GUARD && size <= CM_CAPACITY)
        return old;
    return NULL; /* memory.grow and table.grow report -1. */
}

void cm_free(void *block) {
    int i;
    for (i = 0; i < MAX_JOBS; i++)
        if (jobs[i] && block == jobs[i]->block + CM_GUARD)
            return;
    free(block);
}

int cm_open(cm_job *job, uint8_t *block) {
    int i;
    memset(job, 0, sizeof *job);
    job->block = block;
    job->reason = CM_NOT_RUN;
    for (i = 0; i < MAX_JOBS && jobs[i]; i++) {
    }
    if (i == MAX_JOBS)
        return CM_NO_MEMORY;
    memset(block, CM_FILL, CM_BLOCK);
    jobs[i] = job;
    job->owner = cm_port_self();
    /* Copying data segments can trap, and allocation can fail. */
    if (setjmp(job->recover) == 0) {
        m5_casesInstantiate(&job->instance, NULL);
        job->live = 1;
    }
    job->owner = NULL;
    if (!job->live) {
        m5_casesFreeInstance(&job->instance); /* Accepts a half-built instance. */
        jobs[i] = NULL;
        return job->reason;
    }
    return CM_OK;
}

void cm_close(cm_job *job) {
    int i;
    if (job->live)
        m5_casesFreeInstance(&job->instance);
    job->live = 0;
    for (i = 0; i < MAX_JOBS; i++)
        if (jobs[i] == job)
            jobs[i] = NULL;
}

int cm_run(cm_job *job, cm_export function, U32 a, U32 b, size_t stack_size, U32 *result) {
    unsigned long here = (unsigned long)__builtin_frame_address(0);
    if (job->owner)
        return CM_BUSY;
    job->owner = cm_port_self();
    job->entry_stack = here;
    job->context.stack_limit = here - stack_size + CM_STACK_RESERVE;
    __sync_synchronize();
    if (job->stop) /* A stop that arrived before the limit was written. */
        job->context.stack_limit = ~0ul;
    if (setjmp(job->recover) == 0) {
        U32 value = function(&job->instance, a, b);
        *result = value;
        job->reason = CM_OK;
    }
    job->owner = NULL;
    return job->reason;
}

void cm_stop(cm_job *job) {
    job->stop = 1;
    __sync_synchronize();
    job->context.stack_limit = ~0ul;
}

/* Bytes changed outside the module's current memory, including pages it could
 * have grown into but did not. */
long cm_guard_damage(const cm_job *job) {
    const uint8_t *p = job->block;
    size_t end = CM_GUARD + (size_t)job->instance.m0->size, i;
    long damage = 0;
    for (i = 0; i < CM_GUARD; i++)
        damage += p[i] != CM_FILL;
    for (i = end; i < CM_BLOCK; i++)
        damage += p[i] != CM_FILL;
    return damage;
}
