/* Runs one export of a translated module and turns a mistake in it into a
 * status code. This is recovery from mistakes in code you already trust. The
 * module is native code in the app's own address space. */
#ifndef CONTAINED_H
#define CONTAINED_H
#include "contained_entry.h"
#include "cases.h" /* w2c2 -m names this module m5_cases. */
#undef calloc
#undef realloc
#undef free
#undef abort
#include <setjmp.h>
#include <stdint.h>

enum {
    CM_OK = 0,
    CM_TRAP = 1,        /* CM_TRAP + a w2c2 Trap value. */
    CM_STACK = 100,     /* Too little native stack left. */
    CM_STOPPED = 101,   /* The app asked the job to stop. */
    CM_NO_MEMORY = 102, /* Could not create the instance. */
    CM_NOT_RUN = 103,
    CM_SERVICE = 104,   /* A request to the app could not be sent or answered. */
    CM_BUSY = 105       /* This job is already running. Nothing was changed. */
};

enum {
    CM_PAGE = 65536,
    CM_MAX_PAGES = 4,
    CM_CAPACITY = CM_PAGE * CM_MAX_PAGES,
    CM_GUARD = 65536,
    CM_BLOCK = CM_GUARD + CM_CAPACITY + CM_GUARD,
    CM_FILL = 0xA5,
    CM_STACK_RESERVE = 12288 /* Largest frame, runtime helpers and longjmp. */
};

typedef U32 (*cm_export)(m5_casesInstance *, U32, U32);

typedef struct cm_job {
    uint8_t *block; /* CM_BLOCK bytes owned by the app. */
    void *owner;    /* Thread or task currently using the job. */
    jmp_buf recover;
    volatile int reason;
    volatile int stop;
    volatile unsigned long entry_stack;  /* Stack pointer at job entry. */
    volatile unsigned long failed_stack; /* Stack pointer when a check failed. */
    int live;
    int arena_used;
    cm_context context; /* Must directly precede instance. */
    m5_casesInstance instance;
} cm_job;

/* Supplied by the platform: identifies the running thread or task. */
void *cm_port_self(void);

/* Supplied by the platform: sends one request to the app and waits. The app
 * must always reply, with CM_STOPPED if it has stopped the job, so a waiting
 * worker can still end itself. Returns CM_OK and sets *answer, or a reason. */
int cm_port_ask(cm_job *job, U32 value, U32 *answer);

/* App side only. Runs on the caller's thread with no stack limit, so the module
 * must not have a start function. refuse_start.py checks that at build time. */
int cm_open(cm_job *job, uint8_t *block);
void cm_close(cm_job *job);               /* App side, after the worker has ended. */
/* One call at a time per job. An import that calls this for the job it serves
 * gets CM_BUSY: a second call would restart the stack budget and overwrite the
 * place a trap returns to. */
int cm_run(cm_job *job, cm_export function, U32 a, U32 b, size_t stack_size, U32 *result);
void cm_stop(cm_job *job); /* App side, any time. */
long cm_guard_damage(const cm_job *job);
#endif
