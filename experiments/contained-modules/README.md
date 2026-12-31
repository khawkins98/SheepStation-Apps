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
purpose and must miss cases, which shows that the cases can fail.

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

The entry check needs a two-line change to the translator,
[w2c2-function-enter.patch](w2c2-function-enter.patch). It compares the stack
pointer with a limit. To stop a job, the app raises that limit so the next check
fails. The task then unwinds and ends itself, so nothing calls `MPTerminateTask`.
A check can fail only after its frame exists. `guest_build.sh` therefore measures
the largest frame and refuses a build that comes near the reserve.

## What the checks cost

PowerPC instructions executed by the translated module, from `cost_check.sh`.
`stock` is w2c2 with its own checks. Percentages compare with `stock`.
`entry` adds the stack check, `entry-loop` adds the stop check at loop heads, and
`depth` is the usual depth counter, shown for comparison.

| Work | unchecked | stock | entry | entry-loop | depth |
|---|---:|---:|---:|---:|---:|
| work: loops, one call | 342732 (-61.3%) | 885812 (+0.0%) | 885815 (+0.0%) | 936267 (+5.7%) | 885824 (+0.0%) |
| calls: 1973 tiny calls | 12602 (+0.0%) | 12602 (+0.0%) | 39393 (+212.6%) | 37463 (+197.3%) | 45694 (+262.6%) |
| recurse: 201 nested calls | 2128 (+0.0%) | 2128 (+0.0%) | 3035 (+42.6%) | 3035 (+42.6%) | 6038 (+183.7%) |
| edit: one short loop | 36905 (-37.9%) | 59449 (+0.0%) | 59452 (+0.0%) | 67648 (+13.8%) | 59460 (+0.0%) |

A module that does its work in loops pays almost nothing for the stack check. One
made of tiny calls can pay three times as much, because the check also stops the
compiler from merging calls. The counts say nothing about speed on real hardware.

A C or Rust module also keeps a second stack inside its own memory. Link with
`--stack-first` so that overflowing it traps. With `--no-stack-first` a test
overflow went unreported.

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
