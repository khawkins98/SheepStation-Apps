/* Native run of the same generated C that ships to the guest. Each case runs in
 * its own child process and on a thread with a small stack, so a case the
 * checks miss shows up as a signal or a wrong answer instead of ending the run. */
#include "contained.h"
#include "case_table.h"
#include <pthread.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

enum { STACK = 256 * 1024, COUNT = sizeof cm_cases / sizeof cm_cases[0] };

void *cm_port_self(void) { return (void *)pthread_self(); }

struct call { cm_job *job; cm_export function; U32 a, b, result; int reason; };

static void *worker(void *p) {
    struct call *c = p;
    c->reason = cm_run(c->job, c->function, c->a, c->b, STACK - 16384, &c->result);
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

static int report(const char *name, int status) {
    static const char *const why[] = {"ok", "wrong outcome", "guard damage", "retry failed", "open failed"};
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return 0;
    if (WIFSIGNALED(status)) printf("MISS %-20s killed by signal %d\n", name, WTERMSIG(status));
    else printf("MISS %-20s %s\n", name, WEXITSTATUS(status) < 5 ? why[WEXITSTATUS(status)] : "?");
    return 1;
}

int main(void) {
    int i, status, missed = 0;
    for (i = 0; i < COUNT + 2; i++) {
        pid_t pid;
        fflush(stdout);
        pid = fork();
        if (!pid) _exit(i < COUNT ? child(&cm_cases[i]) : i == COUNT ? stop_child() : control_child());
        waitpid(pid, &status, 0);
        missed += report(i < COUNT ? cm_cases[i].name : i == COUNT ? "stop-request" : "guard-control", status);
    }
    printf("HOST %s cases=%d missed=%d\n", ARM, COUNT + 2, missed);
    return missed != 0;
}
