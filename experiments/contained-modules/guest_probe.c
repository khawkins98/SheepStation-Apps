/* Mac OS 9 probe. The app owns the document, the memory and the events; the
 * module runs as a preemptive Multiprocessing Services task. The task always
 * ends itself, so MPTerminateTask is never needed.
 *
 * testbench_io.h comes from a SheepStation checkout (see guest_build.sh). */
#include "testbench_io.h"
#include "contained.h"
#include "case_table.h"

/* The pinned interfaces do not declare Multiprocessing Services. */
extern int32_t MPCreateQueue(void **queue);
extern int32_t MPDeleteQueue(void *queue);
extern int32_t MPWaitOnQueue(void *queue, void **p1, void **p2, void **p3, int32_t timeout);
extern int32_t MPCreateTask(int32_t (*entry)(void *), void *parameter, uint32_t stack_size, void *notify,
                            void *p1, void *p2, uint32_t options, void **task);
extern int32_t MPNotifyQueue(void *queue, void *p1, void *p2, void *p3);
extern int32_t MPSetQueueReserve(void *queue, uint32_t count);
extern void *MPCurrentTaskID(void);
extern uint32_t MPProcessors(void);

enum { STACK = 65536, STACK_HEADROOM = 4096, COUNT = sizeof cm_cases / sizeof cm_cases[0] };

void *cm_port_self(void) { return MPCurrentTaskID(); }

static TbLog journal;
static uint8_t *block;
static void *queue, *requests, *replies;
static volatile U32 issued, stale_replies; /* Written by the worker. */
static cm_job job;
static unsigned long turns, longest_gap, failures, jobs_run, requests_served;

/* Worker side. Only messages cross; the worker never calls the Toolbox. */
int cm_port_ask(cm_job *asking, U32 value, U32 *answer) {
    void *id, *status, *result;
    U32 mine = ++issued;
    if (MPNotifyQueue(requests, asking, (void *)mine, (void *)value) != noErr)
        return CM_SERVICE;
    for (;;) {
        if (MPWaitOnQueue(replies, &id, &status, &result, 0x7fffffff) != noErr)
            return CM_SERVICE;
        if ((U32)id == mine)
            break;
        stale_replies++; /* An answer to an earlier request. */
    }
    *answer = (U32)result;
    return (int)(int32_t)status;
}

typedef struct { cm_export function; U32 a, b, result; int reason; cm_job *job; } Call;

static int32_t worker(void *p) {
    Call *c = p;
    c->reason = cm_run(c->job ? c->job : &job, c->function, c->a, c->b, STACK - STACK_HEADROOM, &c->result);
    return 4242;
}

/* Starts a task and keeps taking events until it ends. stop_after: ticks to
 * wait before asking it to stop, 0 = at once, -1 = never. Returns the ticks
 * between the request and the end, or -1 if the task never reported back. */
static long run(Call *c, long stop_after) {
    void *task, *p1, *p2, *p3;
    unsigned long start = TickCount(), last = start, asked = 0, now;
    turns = longest_gap = 0;
    c->reason = CM_NOT_RUN;
    c->result = 0;
    if (MPCreateTask(worker, c, STACK, queue, c, NULL, 0, &task) != noErr)
        return -1;
    jobs_run++;
    if (stop_after == 0) {
        cm_stop(&job);
        asked = TickCount();
    }
    while (MPWaitOnQueue(queue, &p1, &p2, &p3, 0) != noErr) {
        EventRecord event;
        while (MPWaitOnQueue(requests, &p1, &p2, &p3, 0) == noErr) {
            (void)MPNotifyQueue(replies, p2, (void *)CM_OK, (void *)((U32)p3 * 2u));
            requests_served++;
        }
        (void)WaitNextEvent(everyEvent, &event, 1, NULL);
        now = TickCount();
        turns++;
        if (now - last > longest_gap) longest_gap = now - last;
        last = now;
        if (stop_after > 0 && !asked && now - start >= (unsigned long)stop_after) {
            cm_stop(&job);
            asked = now;
        }
        if (now - start > 1800) /* The task may still run: never reuse its memory. */
            return -1;
    }
    if (p1 != c || (int32_t)p3 != 4242)
        return -1;
    return asked ? (long)(TickCount() - asked) : 0;
}

static void idle(unsigned long ticks) {
    unsigned long start = TickCount();
    EventRecord event;
    while (TickCount() - start < ticks)
        (void)WaitNextEvent(everyEvent, &event, 1, NULL);
}

static void check(const char *name, int ok, const char *detail) {
    if (!ok) failures++;
    tb_log_line(&journal, "%s %s %s", ok ? "PASS" : "FAIL", name, detail);
}

static int finish(void) {
    char line[96];
    sprintf(line, "END jobs=%lu failures=%lu", jobs_run, failures);
    tb_log_line(&journal, "%s", line);
    tb_log_close(&journal);
    (void)tb_report_auto(failures ? 1u : 0u);
    return failures != 0;
}

/* A task that never reported may still be writing. Stop testing. */
static void lost(const char *name) {
    check(name, 0, "task did not report back");
    finish();
    ExitToShell();
}

static int recovers(void) {
    Call again = {m5_casesExport4_work, 1, 4, 0, 0};
    int ok = cm_open(&job, block) == CM_OK;
    if (ok && run(&again, -1) < 0) lost("retry");
    ok = ok && again.reason == CM_OK && again.result == 0x708394u && !cm_guard_damage(&job);
    cm_close(&job);
    return ok;
}

static void all_cases(void) {
    char detail[160];
    int i;
    for (i = 0; i < COUNT; i++) {
        const struct cm_case *k = &cm_cases[i];
        Call c = {k->function, k->a, k->b, 0, 0};
#ifdef CM_NO_ENTRY_CHECK
        if (k->reason == CM_STACK) continue; /* Left to the control at the end. */
#endif
        long damage;
        unsigned long used;
        if (cm_open(&job, block) != CM_OK) {
            check(k->name, 0, "could not create the instance");
            continue;
        }
        if (run(&c, -1) < 0) lost(k->name);
        damage = cm_guard_damage(&job);
        used = job.entry_stack - job.failed_stack;
        int ok = c.reason == k->reason && c.result == k->value && damage == 0;
        cm_close(&job);
        if (k->reason != CM_OK) ok = recovers() && ok;
        sprintf(detail, "reason=%d want=%d result=%08lx guard=%ld", c.reason, k->reason,
                (unsigned long)c.result, damage);
        if (c.reason == CM_STACK)
            sprintf(detail + strlen(detail), " stack_used=%lu of %d", used, STACK);
        check(k->name, ok, detail);
    }
}

static void stop_request(void) {
    char detail[160];
    Call c = {m5_casesExport7_forever, 1, 1, 0, 0};
    long delay;
    int ok = cm_open(&job, block) == CM_OK;
    delay = run(&c, 60);
    if (delay < 0) lost("stop-request");
    ok = ok && c.reason == CM_STOPPED && !cm_guard_damage(&job) && turns >= 20;
    cm_close(&job);
    ok = recovers() && ok;
    sprintf(detail, "reason=%d stop_ticks=%ld", c.reason, delay);
    check("stop-request", ok, detail);
}

static void responsive(void) { /* App events while a module loops. */
    char detail[96];
    Call c = {m5_casesExport7_forever, 1, 1, 0, 0};
    (void)cm_open(&job, block);
    if (run(&c, 300) < 0) lost("events-during-loop");
    sprintf(detail, "turns=%lu longest_gap_ticks=%lu in 300 ticks", turns, longest_gap);
    check("events-during-loop", turns >= 100 && longest_gap <= 30, detail);
    cm_close(&job);
}

/* Stops a job while one of its requests is known to be unanswered.
 * Returns 0 only if every step was observed; otherwise the step that failed. */
static int stop_with_request_open(unsigned long hold) {
    void *task, *p1, *p2, *p3;
    unsigned long start;
    U32 stale_before = stale_replies, issued_before = issued;
    Call c = {m5_casesExport7_service, 3, 21, 0, CM_NOT_RUN, NULL};
    int step = 0;
    if (cm_open(&job, block) != CM_OK) return 1;
    if (MPCreateTask(worker, &c, STACK, queue, &c, NULL, 0, &task) != noErr) return 2;
    jobs_run++;
    for (start = TickCount(); MPWaitOnQueue(requests, &p1, &p2, &p3, 0) != noErr;) {
        if (TickCount() - start > 600) lost("service-stop");
        idle(1);
    }
    if (p1 != &job || (U32)p2 != issued_before + 1 || (U32)p3 != 21) step = 3;
    cm_stop(&job);
    if (hold) {
        idle(hold);
        if (c.reason != CM_NOT_RUN) step = 4; /* It must still be waiting. */
    }
    /* An answer to an older request must not satisfy this one. */
    if (MPNotifyQueue(replies, (void *)issued_before, (void *)CM_OK, (void *)999) != noErr) step = 5;
    if (hold) {
        idle(5);
        if (c.reason != CM_NOT_RUN || stale_replies != stale_before + 1) step = 6;
    }
    if (MPNotifyQueue(replies, (void *)(issued_before + 1), (void *)CM_STOPPED, NULL) != noErr) lost("service-stop");
    for (start = TickCount(); MPWaitOnQueue(queue, &p1, &p2, &p3, 0) != noErr;) {
        if (TickCount() - start > 600) lost("service-stop");
        idle(1);
    }
    if (p1 != &c || (int32_t)p3 != 4242 || c.reason != CM_STOPPED) step = 7;
    if (issued != issued_before + 1 || stale_replies != stale_before + 1) step = 8;
    /* Count each queue separately: nothing may be left in any of them. */
    if (MPWaitOnQueue(requests, &p1, &p2, &p3, 0) == noErr) step = 9;
    if (MPWaitOnQueue(replies, &p1, &p2, &p3, 0) == noErr) step = 10;
    if (MPWaitOnQueue(queue, &p1, &p2, &p3, 0) == noErr) step = 11;
    if (cm_guard_damage(&job)) step = 12;
    cm_close(&job);
    return step;
}

static void service_stop(void) {
    char detail[96];
    Call silent = {m5_casesExport4_work, 1, 4, 0, 0, NULL};
    unsigned long served = requests_served;
    int step = stop_with_request_open(30);
    int ok = recovers() && step == 0;
    sprintf(detail, "failed_step=%d stale_discarded=%lu", step, (unsigned long)stale_replies);
    check("service-stop", ok, detail);
    /* Control: a job that asks for nothing must not look like one that did. */
    ok = cm_open(&job, block) == CM_OK && run(&silent, -1) == 0 && requests_served == served;
    cm_close(&job);
    check("service-missing", ok, "no request seen from a job that makes none");
}

/* w2c2 reports a trap without saying which instance trapped. While one job
 * loops, let another fail: the first must keep running until asked to stop. */
static void two_at_once(void) {
    static cm_job other;
    char detail[96];
    void *task, *p1, *p2, *p3;
    volatile uint32_t *counter;
    uint32_t seen;
    Call loop = {m5_casesExport7_forever, 1, 1, 0, CM_NOT_RUN, &other};
    Call bad = {m5_casesExport7_store32, 0x21000, 1, 0, 0, NULL};
    uint8_t *second = (uint8_t *)NewPtr(CM_BLOCK);
    unsigned long start;
    int ok = second && cm_open(&other, second) == CM_OK && cm_open(&job, block) == CM_OK;
    if (!ok) {
        check("two-at-once", 0, "could not create both instances");
        return;
    }
    counter = (volatile uint32_t *)(void *)(other.instance.m0->data + 0x10000);
    if (MPCreateTask(worker, &loop, STACK, queue, &loop, NULL, 0, &task) != noErr) lost("two-at-once");
    jobs_run++;
    for (start = TickCount(); !*counter && TickCount() - start < 300;) {
        EventRecord event;
        (void)WaitNextEvent(everyEvent, &event, 1, NULL);
    }
    ok = *counter != 0;
    if (run(&bad, -1) < 0) lost("two-at-once"); /* Also fails if the loop ended first. */
    ok = ok && bad.reason == CM_TRAP + trapMemoryOutOfBounds && loop.reason == CM_NOT_RUN;
    seen = *counter;
    for (start = TickCount(); *counter == seen && TickCount() - start < 300;) {
        EventRecord event;
        (void)WaitNextEvent(everyEvent, &event, 1, NULL);
    }
    ok = ok && *counter != seen; /* Still running after its neighbour failed. */
    cm_stop(&other);
    for (start = TickCount(); MPWaitOnQueue(queue, &p1, &p2, &p3, 0) != noErr;) {
        EventRecord event;
        (void)WaitNextEvent(everyEvent, &event, 1, NULL);
        if (TickCount() - start > 1800) lost("two-at-once");
    }
    ok = ok && p1 == &loop && loop.reason == CM_STOPPED;
    ok = ok && !cm_guard_damage(&job) && !cm_guard_damage(&other);
    sprintf(detail, "failed=%d stopped=%d", bad.reason, loop.reason);
    cm_close(&job);
    cm_close(&other);
    DisposePtr((Ptr)second);
    check("two-at-once", ok, detail);
}

/* The document lives in the app. The module edits a copy. */
static void document(void) {
    static uint8_t text[4096], expected[4096], before[4096];
    Call c = {m5_casesExport4_edit, sizeof text, 0, 0, 0};
    U32 at;
    int i, attempt, partial = 0, ok = 1;
    for (i = 0; i < (int)sizeof text; i++) {
        text[i] = before[i] = (uint8_t)('a' + i % 26);
        expected[i] = text[i] ^ 0x20;
    }
    for (attempt = 0; attempt < 2; attempt++) {
        uint8_t *copy;
        ok = ok && cm_open(&job, block) == CM_OK;
        at = m5_casesExport10_docaddress(&job.instance, 0, 0);
        copy = job.instance.m0->data + at;
        memcpy(copy, text, sizeof text);
        c.b = (U32)attempt; /* First try divides by zero halfway through. */
        if (run(&c, -1) < 0) lost("document");
        if (attempt == 0) {
            partial = memcmp(copy, before, sizeof text) != 0;
            ok = ok && c.reason == CM_TRAP + trapDivByZero;
        }
        if (c.reason == CM_OK)
            memcpy(text, copy, sizeof text);
        if (attempt == 0)
            ok = ok && memcmp(text, before, sizeof text) == 0;
        cm_close(&job);
    }
    ok = ok && partial && memcmp(text, expected, sizeof text) == 0;
    check("document-survives", ok, partial ? "module copy was half edited, app copy was not" : "no partial edit seen");
}

static void guard_control(void) {
    long damage;
    (void)cm_open(&job, block);
    block[CM_GUARD + 0x21000] ^= 1;
    damage = cm_guard_damage(&job);
    cm_close(&job);
    check("guard-control", damage == 1, "one native byte changed on purpose");
}

/* Repeats failures and stops, then checks that nothing was left behind. */
static void cycles(void) {
    char detail[160];
    static const struct { cm_export function; U32 a, b; long stop; int reason; } mix[] = {
        {m5_casesExport7_store32, 0x21000, 1, -1, CM_TRAP + trapMemoryOutOfBounds},
        {m5_casesExport7_recurse, 0x7fffffff, 1, -1, CM_STACK},
        {m5_casesExport7_forever, 1, 1, 1, CM_STOPPED},
        {m5_casesExport7_forever, 1, 1, 0, CM_STOPPED},
    }; /* Every fifth cycle stops a job with an unanswered request. */
    long free_before = FreeMem(), free_after, bad = 0, slowest = 0, i;
    for (i = 0; i < 1000; i++) {
        int kind = (int)(i % 5);
        Call c = {mix[kind % 4].function, mix[kind % 4].a, mix[kind % 4].b, 0, 0, NULL};
        long delay;
        if (kind == 4) {
            bad += stop_with_request_open(0) != 0;
            continue;
        }
        if (cm_open(&job, block) != CM_OK) { bad++; break; }
        delay = run(&c, mix[kind].stop);
        if (delay < 0) lost("cycles");
        if (delay > slowest) slowest = delay;
        bad += c.reason != mix[kind].reason || cm_guard_damage(&job) != 0;
        cm_close(&job);
    }
    free_after = FreeMem();
    sprintf(detail, "cycles=%ld bad=%ld slowest_stop_ticks=%ld free_change=%ld", i, bad, slowest,
            free_after - free_before);
    check("mixed-cycles", bad == 0 && i == 1000 && free_after == free_before && recovers(), detail);
}

int main(void) {
    gt_init_toolbox();
    (void)tb_log_open(&journal, "contained.txt", 1u);
    tb_log_line(&journal, "BEGIN contained-modules arm=%s cases=%d processors=%lu", ARM, COUNT,
                (unsigned long)MPProcessors());
    { /* Ask Mac OS itself whether virtual memory is running in this boot. */
        long vm = 0, logical = 0, physical = 0;
        OSErr err = Gestalt('vm  ', &vm);
        (void)Gestalt('lram', &logical);
        (void)Gestalt('ram ', &physical);
        tb_log_line(&journal, "GUEST-VM err=%d attributes=%08lx running=%ld logical_mb=%ld physical_mb=%ld",
                    err, (unsigned long)vm, vm & 1, logical >> 20, physical >> 20);
    }
    block = (uint8_t *)NewPtr(CM_BLOCK);
    if (!block || MPCreateQueue(&queue) != noErr || MPCreateQueue(&requests) != noErr ||
        MPCreateQueue(&replies) != noErr || MPSetQueueReserve(queue, 2) != noErr ||
        MPSetQueueReserve(requests, 2) != noErr || MPSetQueueReserve(replies, 4) != noErr) {
        check("setup", 0, "no memory or no queues");
        return finish();
    }
#ifdef CM_NO_ENTRY_CHECK
    { /* Control: w2c2 as shipped, with recursion 16 times deeper than the stack. */
        char detail[96];
        Call c = {m5_casesExport7_recurse, 16384, 1, 0, 0};
        all_cases();
        (void)cm_open(&job, block);
        tb_log_line(&journal, "NOTE starting unbounded recursion on a %d byte stack", STACK);
        tb_log_flush(&journal);
        if (run(&c, -1) < 0) lost("unchecked-recursion");
        sprintf(detail, "reason=%d result=%08lx", c.reason, (unsigned long)c.result);
        check("unchecked-recursion", c.reason != CM_OK, detail);
    }
#else
    all_cases();
    stop_request();
    responsive();
    two_at_once();
    service_stop();
    document();
    guard_control();
    cycles();
#endif
    (void)MPDeleteQueue(queue);
    (void)MPDeleteQueue(requests);
    (void)MPDeleteQueue(replies);
    return finish();
}
