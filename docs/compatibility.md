# Running without SheepStation

The classic apps target PowerPC Mac OS 9.2.2. Test the same release on another
Mac before introducing a host dependency. Never require Guest Tools simply to
launch a local application.

## Decide at the point of use

| What still works | Behavior |
| --- | --- |
| The whole local workflow | Open normally. No startup prompt. Explain an unavailable host command only when someone uses it. |
| A useful subset, with a meaningful change to the task | Offer **Continue Locally** and **Cancel** before starting. Name the omitted operation and where the result will go. |
| Nothing useful without a host service | Explain the exact requirement before opening files or making changes. Offer **Quit** and help. |

SheepShell and SheepDisk use the first policy. For example, when a user
chooses Send Rows to Host on another Mac, explain that host export requires
SheepStation and offer Command-S for a local report. Never silently redirect
an export. No current suite app needs the third policy.

For a future host-only utility, use wording such as “This utility needs
SheepStation to control the host. Open it inside SheepStation to continue.”
If the emulator is present but access is off, direct the user to the
relevant Guest Services setting instead. A busy service merits a retry.

## Developer checks

Use [the existing guard](../kit/SheepKit/Station.h) before attempting the
[private disk protocol](../kit/SheepKit/StationNative.h). Both signatures
are necessary for discovery. A reply with the expected protocol and the
permission for this operation is required before use. Repeat on each action.
A missing signature is a reason to use the portable path. It cannot identify
the other emulator or establish that a machine is physical.

Run make test for missing and partial signatures, withdrawal, interrupted
calls, permissions, busy service and recovery. The host doubles check that
absent signatures cause zero native calls. In a separate guest, exercise
local work before and after each optional operation and check saved files
after shutdown. Keep this trial separate from the positive SheepStation
[service tests](native-station.md).

## QEMU trial, 16 December 2026

QEMU 11.0.2, mac99, G4, 256 MiB, 640 by 480, Onyx. Booted a private
writable clone of an installed Mac OS 9.2.2 guest with no network or
shared folder. Used the installed Apps PR 2 builds at 9851f83 first,
then ran the two revised binaries directly from a read-only HFS CD.
No SheepStation bridge was available. The managed catalog was local.

| Workflow | Observed result |
| --- | --- |
| SheepShell | The station command fell back locally. ls and du still worked. |
| SheepDisk | The map command handed over a two-entry scan. Cycling fork views and saving a report worked. The folder totaled 142,399 data and 3,771 resource bytes including its receipt. |
| SheepMonitor | Displayed five processes and paused sampling. |
| SheepEdit | Found the second line and saved a 10-byte text copy with a classic carriage return. |
| Sheep Update and SheepPkg | The launcher opened the manager. A check reported no updates for the current installation. |
| Revised SheepShell and SheepDisk | Both explained which action required SheepStation. On the compact display, moving feedback above the scan summary kept it visible above a Kaleidoscope reminder. A local report still saved after the host commands. Its three rows totaled 269,570 data and 7,162 resource bytes. |

After guest shutdown, a read-only comparison matched both forks of 182
existing files under Desktop Folder, Documents/ScriptDeck and
Documents/SheepFetch. Both reports matched their row sums. The second
report's filename had an extra letter during automated entry. The test
did not isolate the cause. The text document contents matched exactly.

This tests an existing installation under another emulator. It does not
test installing the suite from scratch, all applications, physical
hardware, audio, guest networking or every Kaleidoscope theme. For release,
repeat on a clean Platinum guest and recheck the positive host path.

See the [QEMU acceptance run](qemu.md) for a fresh suite installation and offline verification.
