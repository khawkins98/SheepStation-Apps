# Recording SheepDisk commands

This experimental build targets PowerPC Mac OS 9.2.2. No host dependency,
System Folder installation or AppleBridge server is required. SheepDisk
continues to accept local high-level events only. An external controller
would need a local agent to dispatch the events.

## What to try

Start one copy of the standalone SheepDisk application and let the first map
finish. In Script Editor, start a new script and press Record. Bring SheepDisk
forward, cycle Fork once, toggle Sort and press Rescan. Return to Script Editor
and stop. The commands should name the requested views. Change the view again
before pressing Run to check that the recording restores a specific state.
Do this with a disposable folder. Scripts can disclose its path.

A folder scan starts asynchronously. Poll with a bound and check its result
before using a complete map. This example leaves a long scan running so the
user can decide whether to cancel it.

```applescript
set targetFolder to choose folder
tell application "SheepDisk"
    map folder targetFolder
    show resource fork
    order by name
    repeat 30 times
        set progressText to map status
        if progressText does not start with "Scanning" then exit repeat
        delay 1
    end repeat
    return progressText
end tell
```

## Command surface

All events use class `AtL1`. Every public command returns text. The new
commands return state, visible fork, sort order and entry count. Use
`map status` for current progress. A start reply does not certify completion.

| AppleScript | ID | UI or use |
| --- | --- | --- |
| map folder | mapf | Choose or drop a folder. The direct parameter is an alias. |
| rescan map | rscn | Rescan the current root |
| cancel map | halt | Stop or Escape. Preserve a partial result. Idle is a no-op. |
| show both forks | both | Both logical fork lengths |
| show data fork | data | Data only |
| show resource fork | rsrc | Resource only |
| order by name | name | Alphabetical order |
| order by size | size | Descending visible bytes |
| map status | stat | Read current state without changing the map |

The [existing commands](investigations.md) remain available. In particular
`scan tree` still blocks for one complete summary, so use `map folder`
for work that must be cancellable. The private Shell transfer (`show`)
remains outside the dictionary. A launch-time automatic scan yields to a
supplied folder or Shell transfer. Another explicit scan during an active
request is refused. Allow the first to finish or cancel it first.

## Design and limits

[Pit's recording experiment](https://td5.390er.de/macintosh-think-c-full-power-tutorial/lesson-14-recordable-splashdemo/)
suggested a semantic event addressed to the current process. SheepKit's
[send helper](../kit/SheepKit/Record.h) waits only for dispatch and reads
the application error. It never retries a failed send. SheepDisk's handler
calls the operation directly, so script replay cannot send the command to
itself again. If handler setup fails, the UI takes a direct path and warns
that recording is unavailable. The scan loop still yields after 32 catalog
calls. Cancelling a chooser emits no command.

[Pit's object model experiment](https://td5.390er.de/macintosh-think-c-full-power-tutorial/lesson-12-agent-drives-object-model/)
motivated explicit state readback and readiness checks. This spike models
one current map. It does not expose a full Apple Event Object Model. Tile
navigation, reports, snapshots, reveal, host operations and window gestures
are outside the recording surface. Folder aliases can break if a volume is
missing. A cancel command targets the active map at playback time and cannot
reproduce the exact number of entries seen before the original interruption.

Use `make doctor`, `make test` and `make suite`. After changing the dictionary
run `python3 tools/record_dictionary.py`. The host check decodes the Rez
bytes, checks arguments, matches event IDs and detects stale generated data.

## Local QEMU trial, 17 December 2026

A standalone PPC build ran from a read-only DiskTrial disc on an isolated
Mac OS 9.2.2 Platinum clone (QEMU mac99, G4, 256 MiB, networking off). Its
compiled 1,244-byte dictionary matched the generated resource. With the
view initially at Data and Name, Script Editor recorded three keyboard
commands exactly once each, along with its automatic activation line.

```applescript
tell application "SheepDisk"
    activate
    show resource fork
    order by size
    rescan map
end tell
```

Starting playback from Both and Name (131,847 bytes), clicking Run restored
Resource and Size. The map measured 4,217 bytes, exactly the application
resource fork length. Script Editor showed the start reply with zero entries
while the map had already completed with two. The wait cursor lingered after
playback but application switching worked. A second script sent `map folder`
with a startup-volume alias, `cancel map` and `map status`. Both displays
reported cancellation at 1,571 entries, with 186 guest ticks shown and Save
disabled. That count is timing-dependent. Do not use the wall clock on this
busy host as a responsiveness benchmark.

This run did not test chooser or drop alias recording, a second launch,
handler installation failure, ScriptDeck playback, AppleBridge, SheepStation,
Onyx or physical hardware. Check those before promoting the helper. Test
arrow restoration on activation separately and avoid overriding a busy
cursor while the application is working.

## Follow-up

[Recording SheepKit views](recordable-views.md) describes the shared
registration helper, the cursor fix and a subsequent SheepDisk replay
alongside SheepMonitor, SheepCommander and ScriptDeck.
