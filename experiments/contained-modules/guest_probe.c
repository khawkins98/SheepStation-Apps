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
extern void *MPCurrentTaskID(void);
extern uint32_t MPProcessors(void);

enum { STACK = 65536, STACK_HEADROOM = 4096, COUNT = sizeof cm_cases / sizeof cm_cases[0] };

void *cm_port_self(void) { return MPCurrentTaskID(); }

static TbLog journal;
static uint8_t *block;
static void *queue;
static cm_job job;
static unsigned long turns, longest_gap, failures, jobs_run;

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
    };
    long free_before = FreeMem(), free_after, bad = 0, slowest = 0, i;
    for (i = 0; i < 1000; i++) {
        Call c = {mix[i % 4].function, mix[i % 4].a, mix[i % 4].b, 0, 0};
        long delay;
        if (cm_open(&job, block) != CM_OK) { bad++; break; }
        delay = run(&c, mix[i % 4].stop);
        if (delay < 0) lost("cycles");
        if (delay > slowest) slowest = delay;
        bad += c.reason != mix[i % 4].reason || cm_guard_damage(&job) != 0;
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
    block = (uint8_t *)NewPtr(CM_BLOCK);
    if (!block || MPCreateQueue(&queue) != noErr) {
        check("setup", 0, "no memory or no queue");
        return finish();
    }
#ifdef CM_NO_ENTRY_CHECK
    { /* Control: w2c2 as shipped, with recursion 16 times deeper than the stack. */
        char detail[96];
        Call c = {m5_casesExport7_recurse, 16384, 1, 0, 0};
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
    document();
    guard_control();
    cycles();
#endif
    (void)MPDeleteQueue(queue);
    return finish();
}
