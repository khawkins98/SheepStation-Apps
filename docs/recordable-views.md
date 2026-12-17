# Recording SheepKit views

Use a private Mac OS 9.2.2 guest with one running copy each of SheepMonitor,
SheepCommander and Script Editor. For a first check, start SheepMonitor,
press Record in Script Editor, bring SheepMonitor forward and press Command-P,
Command-T and Command-R once each. Return to Script Editor and stop.
Run the resulting script while still paused. A single additional sample
should appear. The pause and sort state should stay the same.

## What records

The suites return text. The IDs are four ASCII bytes. All three applications
require a local Apple Event sender. A remote controller needs a guest agent.
The [SheepDisk guide](recordable-disk.md) covers the original twelve verbs.

| SheepMonitor (MnL1) | ID | Behavior |
| --- | --- | --- |
| pause sampling | paus | Freeze automatic sampling |
| resume sampling | live | Resume the periodic timer |
| sample processes | samp | Read one snapshot, including while paused |
| sort by application | name | Order by application name |
| sort by partition | part | Order by descending partition size |
| monitor status | stat | Read mode, order, sample, process count and coverage |

Automatic samples, scroll and export stay outside the recording. The status
describes the last sample, which can be old when paused. Process Manager can
skip disappearing processes. Treat capped or partial results accordingly.

| SheepCommander (CmD1) | ID | Behavior |
| --- | --- | --- |
| focus left pane | left | Activate the left pane |
| focus right pane | rght | Activate the right pane |
| browse left folder | lfol | Open a folder alias on the left |
| browse right folder | rfol | Open a folder alias on the right |
| refresh panes | rfsh | Reread both directories and clear verification marks |
| pane status | stat | Read transfer state, active pane, titles and item counts |

Tab and pane headers record the chosen side. Left and Right folder dialogs
record only committed choices. Row clicks, parent/child navigation, copying,
verification and transfer cancellation stay manual. During a transfer the
suite accepts only status. Pane titles are labels, insufficient to identify
a volume or authorize a write. Aliases disclose folder paths and may fail
when a volume is unavailable. Use disposable fixtures.

## Check both applications with ScriptDeck

With both applications running, select **Create Monitor and Commander check**
(Command-V) in ScriptDeck. It compiles and selects Documents:ScriptDeck:ViewCheck.scpt.
Press Run separately (Command-R). Existing files are preserved. Review any
existing script before choosing it. The generated script only reads status.

```applescript
tell application "SheepMonitor"
    set sampleText to monitor status
end tell
tell application "SheepCommander"
    set paneText to pane status
end tell
return sampleText & return & paneText
```

## Adding a suite

1. Use a single application translation unit for [Record.h](../kit/SheepKit/Record.h).
   Call `recordBegin` once with a static verb table and the handler. On
   failure, report that recording is unavailable. Partial installation triggers
   removal of the registered prefix. A failed removal leaves the callback
   allocated until the process exits. Call `recordEnd` after the event loop returns.
2. Keep the operation in a direct function. UI actions call `recordCommand`
   with the requested state, optional folder and direct function. A successful
   setup routes through the current process serial number. Direct fallback
   applies only when setup failed. A timeout may follow actual execution.
   Never resubmit the same action automatically.
3. Validate parameters in the handler. Use `recordFile` for direct file or
   folder specifiers and check the catalog type before changing state.
   Call the direct operation and return a bounded summary via `recordResult`.
   A handler must never ask the UI to send its own command again.
4. Call `recordIdle` from the ordinary event loop. After an external
   reply, the first idle turn at least three guest ticks later checks the
   foreground process and window before restoring the arrow once. Use this
   only in windows with an ordinary arrow and no app-owned busy cursor.
5. Update [the generator](../tools/record_dictionary.py) and
   [the contract test](../tests/record_dictionary.py). Run
   `python3 tools/record_dictionary.py` and `make test suite`. The host
   doubles cover setup rollback, recursion, failed sends, malformed error
   replies and cursor ownership.
   Script Editor must still exercise the actual system implementation.

## Offline QEMU results

On 17 December 2026 a mac99 G4 guest with 256 MiB ran Mac OS 9.2.2 Platinum
from a disposable clone. The application disc was read-only. No network,
SheepStation bridge or third-party code was needed.

- SheepMonitor 4 paused at sample 25. One manual sample yielded 26. The
  recorded pause, partition sort and sample replayed to 27 and stayed there.
  Timer activity produced no extra recorded lines.
- Commander recorded right focus, refresh and one selected left folder alias.
  A cancelled right chooser produced no command. Starting again from a child
  folder, the replayed view exactly matched the manually selected view in
  the two QEMU PNG captures. A script passing an application file as a
  folder returned an error. A subsequent status query retained both panes.
- ViewCheck ran twice in 16 and 18 guest ticks with one callback each and
  zero OSA and script error codes. Both reads reported paused sample 27 and
  the same Commander pane counts. A second creation attempt refused to
  replace the script.
- SheepDisk replayed Data and Name from Resource and Size, then rescanned
  the nine-entry fixture. Its data total was 387,444 bytes. All three
  application captures showed the arrow after replay. This checks the
  earlier lingering cursor symptom on one guest configuration.

The default suite build includes the original Monitor variant. The trial
used the live version 4 binary renamed SheepMonitor on diagnostic media.
The dictionary bytes matched across all three Monitor variants.
Transfer contention,
actual handler allocation failure, Onyx, SheepStation, physical hardware
and AppleBridge transport remain unmeasured in this pass.
