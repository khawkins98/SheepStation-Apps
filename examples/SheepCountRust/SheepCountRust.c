#include "LabKit.h"
#include "Platinum.h"
#include "sheep_count_rust.h"

#include <stdio.h>

enum { Count = 1, Reset, TestOom };
enum { kCoreSalt = 0x13572468u, kOomRequestBytes = 64u * 1024u * 1024u };

static const LabItem menu[] = {
    {"Count", 'K', Count},
    {"Reset", 'R', Reset},
    {"Test OOM", 'T', TestOom},
    {"Quit", 'Q', LabQuit},
    {0}
};

static unsigned long sheep = 0UL;
static unsigned long oomRuns = 0UL;
static uint32_t rustCore = 0u;
static uint32_t cRefCore = 0u;
static int32_t allocRc = 0;
static uint32_t allocSum = 0u;
static uint32_t allocBytes = 0u;
static uint32_t cRefAllocSum = 0u;
static int32_t oomRc = 0;

static uint32_t rotl32(uint32_t x, unsigned n)
{
    return (x << n) | (x >> (32u - n));
}

static uint32_t cReferenceCoreTally(uint32_t count, uint32_t salt)
{
    uint32_t acc = 0x811c9dc5u ^ salt;
    uint32_t steps = count > 4096u ? 4096u : count;
    for (uint32_t i = 0u; i <= steps; ++i) {
        acc ^= i * 0x9e3779b1u + count;
        acc = rotl32(acc, 5u) * 0x01000193u;
    }
    return acc ^ (count << 16);
}

static uint32_t cReferenceAllocSum(uint32_t count)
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
    if (n < 0) {
        n = 0;
    }
    return sum ^ (uint32_t)n;
}

static void refreshModel(int runOom)
{
    uint32_t count = (uint32_t)sheep;
    rustCore = sheep_rust_core_tally(count, kCoreSalt);
    cRefCore = cReferenceCoreTally(count, kCoreSalt);
    allocRc = sheep_rust_alloc_tally(count, &allocSum, &allocBytes);
    cRefAllocSum = cReferenceAllocSum(count);
    if (runOom) {
        oomRc = sheep_rust_alloc_oom_check(kOomRequestBytes);
        ++oomRuns;
    }
}

static void drawCount(void)
{
    char line[96];
    int coreMatch = (rustCore == cRefCore);
    int allocMatch = (allocRc == SHEEP_RUST_OK && allocSum == cRefAllocSum);
    unsigned long textColor = LabText();

    boxFill(0, 0, 360, 196, LabSurface());
    font(16, bold, textColor);
    label(20, 30, "Sheep");
    number(340, 30, sheep);

    font(11, normal, textColor);
    snprintf(line, sizeof(line), "Core Rust: 0x%08lX   C Ref: 0x%08lX",
             (unsigned long)rustCore, (unsigned long)cRefCore);
    label(20, 56, line);

    font(11, bold, coreMatch ? grape : 0x992222UL);
    label(20, 74, coreMatch ? "Core Check: MATCH (no_std scalar)" : "Core Check: MISMATCH");

    font(11, normal, textColor);
    if (allocMatch) {
        snprintf(line, sizeof(line), "Alloc (main): OK  sum=0x%08lX  bytes=%lu",
                 (unsigned long)allocSum, (unsigned long)allocBytes);
    } else {
        snprintf(line, sizeof(line), "Alloc (main): rc=%ld  sum=0x%08lX  ref=0x%08lX",
                 (long)allocRc, (unsigned long)allocSum, (unsigned long)cRefAllocSum);
    }
    label(20, 96, line);

    snprintf(line, sizeof(line), "OOM Probe (64 MiB): rc=%ld %s (runs=%lu)",
             (long)oomRc,
             (oomRc == SHEEP_RUST_ERR_OOM) ? "caught" : "unexpected",
             oomRuns);
    label(20, 116, line);

    snprintf(line, sizeof(line), "Live Allocs: %lu   Total Calls: %lu",
             sheep_rt_live_allocs(), sheep_rt_alloc_calls());
    label(20, 136, line);
}

static void command(int id)
{
    if (id == Count) {
        ++sheep;
        refreshModel(0);
    } else if (id == Reset) {
        sheep = 0UL;
        refreshModel(0);
    } else if (id == TestOom) {
        refreshModel(1);
    }
    LabEnable(Reset, sheep != 0UL);
    LabRefresh();
}

int main(void)
{
    if (!LabBegin("SheepCountRust 1", 360, 196, menu)) {
        return 1;
    }
    if (!LabButton(Count, "Count", 20, 156, 96) ||
        !LabButton(Reset, "Reset", 132, 156, 96) ||
        !LabButton(TestOom, "Test OOM", 244, 156, 96)) {
        return 1;
    }
    refreshModel(1);
    LabEnable(Reset, 0);
    LabRefresh();
    LabRun((LabActions){.paint = drawCount, .command = command});
    return 0;
}
