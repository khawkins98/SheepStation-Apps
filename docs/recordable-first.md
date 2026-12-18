# A first recording test

Start with [SheepCount](first-app.md) in a private example target. Keep Count
and Reset, and add two step choices, one and five, as buttons and menu items.
Add a status query returning both the count and step. Keep the step beside
the count. Move the Control Strip above the bottom edge and change the
resolution. Check that the setting remains visible. A footer alone can
disappear behind the strip.

1. Follow [Monitor's handler](../apps/SheepMonitor/Events.h) and
   [Record.h](../kit/SheepKit/Record.h). Pick a unique four-byte creator
   and suite. Give each desired state a verb, plus a separate status query.
   Change state once in the handler. Route each committed UI command through
   the helper, including keyboard equivalents. Never resend from the handler
   or retry a failed self-send. Avoid emitting events for initial state,
   redraws, automatic work or cancelled choices.
2. Install after LabBegin. Keep the verb array alive. Call recordIdle from
   idle and recordEnd after LabRun. Preserve local behavior and disclose
   recording loss if setup fails.
3. Match [Monitor.r](../apps/SheepMonitor/Monitor.r), the creator and resource
   inputs in [family.cmake](../family.cmake) and the wire types in the
   [dictionary encoder](../tools/record_dictionary.py). Check the compiled
   aete and SIZE in the resource fork of the exact app to be tested.
4. Run `make test`. Follow [checkStatus](../tests/record.c) and the
   [Apple Event doubles](../tests/record/Multiverse.h). Use the same
   compiler flags as the [record test](../Makefile), since Toolbox macros
   discard some parameters and local variables. Exercise recordIdle and
   check that a lost reply causes no retry and setup failure still permits
   one local action.

## Check the reply a script receives

Clear `captured.writes`, send a status query to the handler with a fresh
reply and check `repliedOnce(&reply, expected)`. This tests the destination,
direct object key, text type, length and bytes passed to AEPutParamPtr.
Compare against an independently specified result. A correct local string
can hide a missing or misdirected reply. Verify the query leaves application
state unchanged. The doubles only support text replies up to 256 bytes.
They deliberately fail alias creation before accessing the handle.

## Guest acceptance

Run one copy on a disposable Mac. Quit and reopen Script Editor between builds
with the same identity. LaunchAPPL can name the target Retro68App. Verify
the displayed name and dictionary before giving it commands.

Start at zero. Record setting the step to five and pressing Count once.
Stop recording. Expect one explicit choice and one increment, allowing an
activate line. Choose one outside recording. Replay twice. The count should
go from 5 to 10 to 15 and the step should be five. An accidental toggle
can pass the first replay. Verify the step via status as well as visually.
A host dictionary test cannot establish this behavior.

For more examples see [recordable views](recordable-views.md) and
[asynchronous scan commands](recordable-disk.md).
