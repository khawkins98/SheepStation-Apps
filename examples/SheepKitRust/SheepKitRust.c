/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Interactive SheepKit Rust ABI verification application (640x480 Platinum/Onyx).
 */
#include "LabKit.h"
#include "Platinum.h"
#include "sheep_abi_suite.h"

#include <stdio.h>

enum {
    CmdRunAll = 1,
    CmdPointAndCb = 2,
    CmdOomLive = 3
};

static const LabItem menu[] = {
    {"Run All Probes", 'R', CmdRunAll},
    {"Point & Callbacks", 'P', CmdPointAndCb},
    {"Test OOM Live", 'O', CmdOomLive},
    {"Quit", 'Q', LabQuit},
    {0}
};

static SheepAbiSuiteResult g_suite;
static uint32_t g_cycles = 0u;
static uint32_t g_oom_checks = 0u;
static uint32_t g_pt_cb_checks = 0u;

static void runAllProbes(void)
{
    ++g_cycles;
    abi_run_full_suite(g_cycles, &g_suite);
}

static void drawWindow(void)
{
    char line[160];
    unsigned long textColor = LabText();
    unsigned long okColor = grape;
    unsigned long errColor = 0x992222UL;

    boxFill(0, 0, 640, 480, LabSurface());
    font(16, bold, textColor);
    label(24, 34, "SheepKitRust ABI Lab");

    snprintf(line, sizeof(line), "Cycle %lu   Pass %u / 10   Fail %u",
             (unsigned long)g_cycles, g_suite.pass_count, g_suite.fail_count);
    font(12, bold, g_suite.fail_count == 0u ? okColor : errColor);
    label(360, 34, line);

    font(11, normal, textColor);
    snprintf(line, sizeof(line),
             "Classic mac68k ABI | OOM runs: %lu | Pt/CB runs: %lu | Live allocs: %lu",
             (unsigned long)g_oom_checks, (unsigned long)g_pt_cb_checks,
             sheep_rt_live_allocs());
    label(24, 60, line);

    for (unsigned i = 0u; i < 10u; ++i) {
        int y = 84 + (int)i * 28;
        const SheepAbiProbeEntry *e = &g_suite.entries[i];
        font(11, bold, e->passed ? okColor : errColor);
        snprintf(line, sizeof(line), "%s %-20s", e->passed ? "PASS" : "FAIL", e->tag);
        label(24, y, line);

        font(11, normal, textColor);
        label(236, y, e->detail);
    }

    font(11, normal, textColor);
    snprintf(line, sizeof(line), "Total alloc calls: %lu   Live bytes: %lu   Cmd-Q to Quit",
             sheep_rt_alloc_calls(), sheep_rt_live_bytes());
    label(24, 384, line);
}

static void command(int id)
{
    if (id == CmdRunAll) {
        runAllProbes();
    } else if (id == CmdPointAndCb) {
        ++g_cycles;
        ++g_pt_cb_checks;
        abi_run_point_shim(g_cycles, &g_suite.entries[2]);
        abi_run_cb_c_to_rust(g_cycles, &g_suite.entries[4]);
        abi_run_cb_rust_to_c(g_cycles, &g_suite.entries[5]);
        g_suite.pass_count = 0u;
        g_suite.fail_count = 0u;
        for (unsigned i = 0u; i < 10u; ++i) {
            if (g_suite.entries[i].passed) {
                ++g_suite.pass_count;
            } else {
                ++g_suite.fail_count;
            }
        }
    } else if (id == CmdOomLive) {
        ++g_cycles;
        ++g_oom_checks;
        abi_run_oom_live_buf(g_cycles, &g_suite.entries[9]);
        g_suite.pass_count = 0u;
        g_suite.fail_count = 0u;
        for (unsigned i = 0u; i < 10u; ++i) {
            if (g_suite.entries[i].passed) {
                ++g_suite.pass_count;
            } else {
                ++g_suite.fail_count;
            }
        }
    }
    LabRefresh();
}

int main(void)
{
    if (!LabBegin("SheepKitRust", 640, 480, menu)) {
        return 1;
    }
    if (!LabButton(CmdRunAll, "Run All", 24, 402, 180) ||
        !LabButton(CmdPointAndCb, "Pt & Callbacks", 230, 402, 180) ||
        !LabButton(CmdOomLive, "Test OOM Live", 436, 402, 180)) {
        return 1;
    }
    runAllProbes();
    g_pt_cb_checks = 1u;
    g_oom_checks = 1u;
    LabRefresh();
    LabRun((LabActions){.paint = drawWindow, .command = command});
    return 0;
}
