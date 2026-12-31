# Contained modules: recovery from mistakes (experiment)

A Mac OS 9 app hands a calculation to a small module. If the calculation goes
wrong, the app gets an error code, throws away the module's copy of the data and
keeps the document open. This directory tests that idea. No app uses it, and no
ordinary build or `make test` depends on it.

The module is written in C, compiled to WebAssembly, translated back to C by
[w2c2](https://github.com/turbolent/w2c2) with runtime checks, compiled to
PowerPC by the pinned Retro68 image, and run as a preemptive Multiprocessing
Services task.

This recovers from mistakes in code you already trust. The module is native code
in the app's own address space. It gives no protection against hostile code.

## Run it

You need Homebrew LLVM with `wasm-ld` (or set `WASM_CLANG`), Docker with the
pinned Retro68 image, and at least one of Node, Bun or Deno.

```sh
cd experiments/contained-modules
./module_build.sh ../../build/contained-modules
./host_check.sh ../../build/contained-modules
```

`host_check.sh` runs [cases.txt](cases.txt) in each engine it finds, then runs the
same translated C natively in three builds. Two of them leave checks out on
purpose. Each must miss certain named cases, which shows that those cases can
fail.

The guest run also needs a built SheepStation checkout, a Python environment with
its `SheepShaver/e2e/requirements.txt`, hfsutils and your own installed 9.2.2
disk. The disk is cloned first and never written.

```sh
./guest_build.sh ../../build/contained-modules /path/to/SheepStation
/path/to/python run_guest.py /path/to/SheepStation \
    ../../build/contained-modules/guest/ContainedChecked.bin OUT_DIR --system DISK
```

`cost_check.sh` counts PowerPC instructions with the `unicorn` Python package.

## What w2c2 checks, and what it leaves to you

Read from source and tested at the commit in [w2c2.lock](w2c2.lock).

| Mistake | w2c2 | Here |
|---|---|---|
| Load, store, copy or fill outside memory, including offset overflow | With `W2C2_RUNTIME_CHECKS=1` | Used as is |
| Indirect call to a null, wrong-type or out-of-range entry | With `W2C2_RUNTIME_CHECKS=1` | Used as is |
| Divide by zero, `INT_MIN / -1`, invalid float to integer, `unreachable` | Always, in software | Used as is |
| `memory.grow` past the limit | Returns -1, as the specification requires | Used as is |
| **Runaway recursion** | **No check.** The task runs off its stack | One compare at each function entry |
| **Endless loop** | No way to stop it | The same compare at each loop head |
| **Growing memory inside a task** | **Calls `realloc` in the worker**, where the Memory Manager is off limits | Memory is reserved in full by the app, so growth allocates nothing |
| **Failing to create an instance** | Calls `abort`, or uses a null table | The app gets an error code |
| **Knowing which job trapped** | `trap()` receives only the reason | Looked up by task ID |

Two small changes to the translator make this practical.

- [w2c2-function-enter.patch](w2c2-function-enter.patch) adds a macro at the start
  of each generated function. Here it compares the stack pointer with a limit. To
  stop a job, the app raises that limit so the next check fails. The task then
  unwinds and ends itself, so nothing calls `MPTerminateTask`. The check runs after
  the function's frame exists, so `guest_build.sh` measures the largest frame and
  refuses a build that comes near the reserve.
- [w2c2-narrow-bounds.patch](w2c2-narrow-bounds.patch) compares memory bounds in 32
  bits instead of 64. It is only for memories smaller than 4 GiB. The offset carry
  is still checked.

A C or Rust module also keeps a second stack inside its own memory, and nothing
checks that one directly. Link with `--stack-first`, which puts it at the bottom
of memory. Recursion that overflows it then usually reaches an address below zero
and traps. One large frame can skip past those addresses. With an 8 KB stack and
a 12,000-byte array, writes to the first 3,808 bytes trapped. Writes from index
3,808 up landed on valid addresses in the module's own memory and were not
noticed. The app's memory is not affected, but the module's answer may be wrong.
With `--no-stack-first` a test overflow went unreported.

## Rules for a module and its app

- **No start function.** Creating an instance runs it on the app's own thread,
  without a stack limit and with no way to stop it. Runaway recursion there
  crashed the test program, and an endless loop never returned.
  `module_build.sh` refuses such a module.
- **An import must not call `cm_run` for the job it is serving.** The call returns
  `CM_BUSY` and changes nothing. Before this was refused, it restarted the stack
  budget each time and crashed.

## What the evidence means

The trap code is the evidence that a mistake was caught. The guard bytes are a
second, weaker check. They sit in the 64 KB on each side of the module's memory,
so they miss a write that lands further away and one that wraps to a valid
address inside the module. Unchanged guard bytes alone do not show that nothing
else was written.

## What the checks cost

PowerPC instructions executed by the translated module, from `cost_check.sh`.
`stock` is w2c2 with its own checks and the percentages compare with it. `narrow`
uses 32-bit bounds. `entry` adds the stack check to that, and `all` adds the stop
check at loop heads, which is what the guest runs. `depth` replaces the stack
check with a depth counter, for comparison.

| Work | unchecked | stock | narrow | entry | all | depth |
|---|---:|---:|---:|---:|---:|---:|
| work: loops, one call | 342732 (-61%) | 885812 (+0%) | 502529 (-43%) | 502532 (-43%) | 575213 (-35%) | 502541 (-43%) |
| calls: 987 tiny calls | 12602 (+0%) | 12602 (+0%) | 12602 (+0%) | 39393 (+213%) | 37463 (+197%) | 45694 (+263%) |
| recurse: 201 nested calls | 2128 (+0%) | 2128 (+0%) | 2128 (+0%) | 3035 (+43%) | 3035 (+43%) | 6038 (+184%) |
| edit: one short loop | 36905 (-38%) | 59449 (+0%) | 47149 (-21%) | 47152 (-21%) | 53303 (-10%) | 47160 (-21%) |

Work done in loops pays almost nothing for the stack check. A module made of tiny
calls can pay three times as much, because every call must set up a stack frame
before it can check. Checking only functions that can recurse would avoid most of
that, and is not done here. The counts say nothing about speed on real hardware.

## Limits

- Tested on one emulated G4 in SheepStation. Real hardware, interpreter runs and
  two processors are untested. Real processors may handle unaligned
  floating-point accesses differently.
- The largest memory tested is 256 KB. AltiVec, large modules and imports that
  wait on files or networks are untested.
- The app reserves `CM_MAX_PAGES` for every job, whether or not the module grows.
- An import must always be answered, or the task waits for ever. An app that never
  hears back must keep the job's memory rather than reuse it.
- A wrong answer is still a wrong answer. These checks notice invalid operations,
  not bad arithmetic.

## Licence

w2c2 is MIT licensed, copyright 2021 Bastian Mueller. The translator is fetched
at build time. Compiled modules contain parts of its runtime header, so anything
you distribute must carry [its notice](W2C2-LICENSE). The rest of this directory
follows the repository licence.
