/* Native run of the same generated C that ships to the guest. Each case runs in
 * its own child process and on a thread with a small stack, so a case the
 * checks miss shows up as a signal or a wrong answer instead of ending the run. */
#include "contained.h"
#include "case_table.h"
#include <pthread.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

/* STACK_SPARE is what must be left when the check fires: room for the largest
 * frame guest_build.sh accepts (4096), the runtime helpers and longjmp. */
enum { STACK = 256 * 1024, BUDGET = STACK - 16384, STACK_SPARE = 8192, COUNT = sizeof cm_cases / sizeof cm_cases[0] };

void *cm_port_self(void) { return (void *)pthread_self(); }

static int nested = CM_NOT_RUN; /* Set by nested_child: the import calls cm_run. */

int cm_port_ask(cm_job *job, U32 value, U32 *answer) {
    if (nested != CM_NOT_RUN)
        nested = cm_run(job, m5_casesExport7_service, 1, value, BUDGET, answer);
    *answer = value * 2;
    return CM_OK;
}

struct call { cm_job *job; cm_export function; U32 a, b, result; int reason; };

static void *worker(void *p) {
    struct call *c = p;
    c->reason = cm_run(c->job, c->function, c->a, c->b, BUDGET, &c->result);
    return NULL;
}

static void on_thread(struct call *c, int stop_after_ms) {
    pthread_attr_t attr;
    pthread_t thread;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, STACK);
    if (pthread_create(&thread, &attr, worker, c)) _exit(90);
    if (stop_after_ms) {
        usleep((useconds_t)stop_after_ms * 1000);
        cm_stop(c->job);
    }
    pthread_join(thread, NULL);
}

static uint8_t block[CM_BLOCK];

/* 0 = as expected, 1 = wrong outcome, 2 = guard damage, 3 = retry failed. */
static int child(const struct cm_case *k) {
    static cm_job job, retry;
    struct call c = {&job, k->function, k->a, k->b, 0, 0};
    struct call again = {&retry, m5_casesExport4_work, 1, 4, 0, 0};
    if (cm_open(&job, block)) return 4;
    alarm(10);
    on_thread(&c, 0);
    if (cm_guard_damage(&job)) return 2;
    if (c.reason != k->reason || (c.reason == CM_OK && c.result != k->value)) return 1;
    cm_close(&job);
    if (cm_open(&retry, block)) return 4;
    on_thread(&again, 0);
    return again.reason == CM_OK && again.result == 0x708394u ? 0 : 3;
}

static int stop_child(void) {
    static cm_job job;
    struct call c = {&job, m5_casesExport7_forever, 1, 1, 0, 0};
    if (cm_open(&job, block)) return 4;
    alarm(10);
    on_thread(&c, 50);
    return c.reason == CM_STOPPED && !cm_guard_damage(&job) ? 0 : 1;
}

/* A native write into the guard must be noticed, or the witness is worthless. */
static int control_child(void) {
    static cm_job job;
    if (cm_open(&job, block)) return 4;
    block[CM_GUARD + 0x21000] ^= 1;
    return cm_guard_damage(&job) == 1 ? 0 : 1;
}

/* Creating an instance allocates on the app side. Fail each allocation in turn. */
extern int cm_allocations_left;
static int allocation_child(void) {
    static cm_job job;
    int allowed, refused = 0;
    for (allowed = 0; allowed < 8; allowed++) {
        int reason;
        cm_allocations_left = allowed;
        reason = cm_open(&job, block);
        cm_allocations_left = -1;
        if (reason == CM_OK) {
            cm_close(&job);
            return refused >= 2 ? 0 : 1;
        }
        if (reason != CM_NO_MEMORY) return 1;
        refused++;
    }
    return 1;
}

/* The check must fire while there is still stack to recover with. */
static int reserve_child(void) {
    static cm_job job;
    struct call c = {&job, m5_casesExport7_recurse, 0x7fffffff, 1, 0, 0};
    if (cm_open(&job, block)) return 4;
    on_thread(&c, 0);
    return c.reason == CM_STACK && job.entry_stack - job.failed_stack <= BUDGET - STACK_SPARE ? 0 : 1;
}

/* A nested cm_run is refused, and the outer call still finishes. */
static int nested_child(void) {
    static cm_job job;
    struct call c = {&job, m5_casesExport7_service, 5, 10, 0, 0};
    if (cm_open(&job, block)) return 4;
    alarm(10);
    nested = CM_OK;
    on_thread(&c, 0);
    return nested == CM_BUSY && c.reason == CM_OK && c.result == 120 ? 0 : 1;
}

/* One job loops while another traps; only the second may end. */
static int pair_child(void) {
    static cm_job job, other;
    static uint8_t second[CM_BLOCK];
    struct call loop = {&other, m5_casesExport7_forever, 1, 1, 0, CM_NOT_RUN};
    struct call bad = {&job, m5_casesExport7_store32, 0x21000, 1, 0, 0};
    pthread_t thread;
    int ok;
    if (cm_open(&job, block) || cm_open(&other, second)) return 4;
    alarm(10);
    if (pthread_create(&thread, NULL, worker, &loop)) return 4;
    usleep(20000);
    on_thread(&bad, 0);
    ok = bad.reason == CM_TRAP + trapMemoryOutOfBounds && loop.reason == CM_NOT_RUN;
    cm_stop(&other);
    pthread_join(thread, NULL);
    return ok && loop.reason == CM_STOPPED ? 0 : 1;
}

static int report(const char *name, int status) {
    static const char *const why[] = {"ok", "wrong outcome", "guard damage", "retry failed", "open failed"};
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return 0;
    if (WIFSIGNALED(status)) printf("MISS %-20s killed by signal %d\n", name, WTERMSIG(status));
    else printf("MISS %-20s %s\n", name, WEXITSTATUS(status) < 5 ? why[WEXITSTATUS(status)] : "?");
    return 1;
}

static const struct { const char *name; int (*run)(void); } extra[] = {
    {"stop-request", stop_child}, {"guard-control", control_child},
    {"allocation-fails", allocation_child}, {"two-at-once", pair_child},
    {"stack-reserve", reserve_child}, {"nested-run", nested_child},
};

int main(void) {
    enum { EXTRA = sizeof extra / sizeof extra[0] };
    int i, status, missed = 0;
    for (i = 0; i < COUNT + EXTRA; i++) {
        pid_t pid;
        fflush(stdout);
        pid = fork();
        if (!pid) _exit(i < COUNT ? child(&cm_cases[i]) : extra[i - COUNT].run());
        waitpid(pid, &status, 0);
        missed += report(i < COUNT ? cm_cases[i].name : extra[i - COUNT].name, status);
    }
    printf("HOST %s cases=%d missed=%d\n", ARM, COUNT + EXTRA, missed);
    return missed != 0;
}
