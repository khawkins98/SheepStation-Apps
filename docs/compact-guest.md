# Check a task with the palettes closed

Pick one task. You should be able to confirm the outcome in the main
window on a 640 × 480 desktop.

| Task | What to look for |
| --- | --- |
| [Run Rehearsal](#run-rehearsal) | The last cue stays available on page three. |
| [Play Bell](#play-bell) | You can tell which cue is live and which comes next. |
| [Resume Counterpoint](#resume-counterpoint) | The counter advances again, then returns to your cue. |
| [Follow Dispatch.txt](#follow-dispatchtxt) | SheepEdit keeps the edit. PressCheck finds the added file. |

These are short visual checks. Include the separate open-palette pass
and the other fixtures in the [full regression procedure](regression.md#compact-desktop-checks)
when qualifying an app. For SheepDisk and SheepFetch use their
[rounded tie](disk-guest.md) and [palette](fetch-guest.md) exercises.

## Prepare one run

Use the [guest setup](regression.md#guest-checks) with the same verified
suite on Platinum and Onyx. Start each task on a fresh disposable clone
with default preferences, 32-bit colour, networking and host sharing off.
Copy Applications to the desktop in Finder and eject the read-only disc.
Launch from the copy. Leave the windows in their default positions.

Save each named frame as a native RGB PNG of the entire guest screen.
Use a new private directory per task and appearance, outside Git. Keep
the pointer clear of the controls, text and waveform. Wait for repaints.
For timed steps, have the capture shortcut ready before starting playback.

## Run Rehearsal

Open ScriptDeck with Dictionary closed. Start with an empty library and
no Rehearsal.scpt in Documents → ScriptDeck. Do not select a
library row.

| Save as | Action and visible result |
| --- | --- |
| `empty.png` | Check the suggestion to create a sample. |
| `target.png` | Press Command-N. Confirm Rehearsal.scpt is the target. |
| `page1.png` | Press Command-R once. Check run 1, OK and 573 retained bytes. |
| `page2.png` | Press Command-]. Check page 2 of 3 in the same report. |
| `page3.png` | Press Command-] again. Read cue 24 at 690 seconds on page 3 of 3. |

The checker compares the target, run, page indicators and repeated
character shapes against the schedule. Read the actual numbers yourself.
A consistent substitution of one character for another can pass.

## Play Bell

Keep Player beside Cues. Open CueSheet inside Player with sound enabled,
Bell armed and Hold off. Press Command-M to show Stage Monitor.

| Save as | Action and visible result |
| --- | --- |
| `open-armed.png` | Check Bell is cue 01 and the monitor follows the armed cue. |
| `open-playing.png` | Press Command-G. Capture about one second in, with the cursor inside the waveform. The right display and monitor show Bell live. The left shows Crossfade armed. |
| `open-stopped.png` | Press Escape before Bell ends. The monitor returns to Crossfade. |
| `armed.png` | Hide the monitor with Command-M. Press Command-B to rearm Bell. |
| `playing.png` | Press Command-G. Confirm the same live and armed names in the document during playback. |
| `stopped.png` | Press Escape. Check for Stopped with Crossfade still armed. |

The checker compares name and heading shapes, monitor visibility and
waveform progress. Confirm the names and listen separately for audio faults.

## Resume Counterpoint

Open WaveDeck with the four-second Counterpoint demo. Leave Stereo Levels
closed. Capture play, pause and resume before the track ends.

| Save as | Action and visible result |
| --- | --- |
| `playlist.png` | Check Playlist is visible and the counter reads 00.00. |
| `ready.png` | Press Command-J to hide Playlist. |
| `cue.png` | Click the upper waveform at the one-second mark. Check for Selection ready and 0.90 to 1.10 seconds. |
| `play.png` | Press Space. Capture once the counter advances. |
| `pause.png` | Let the counter advance again. Press Command-H and check that it pauses. |
| `resume.png` | Press Space. Capture a later reading. |
| `stop.png` | Press Escape. Check for Stopped and the original cue time. |

The checker reads the counter segments and compares the playhead, lanes,
status and indicator light. A later reading alone cannot establish the
exact resume point or what you heard.

## Follow Dispatch.txt

Use only the disposable text file you create here. In SheepEdit hide
Find & Line with Command-I and leave AppleScript closed. Type `draft`
without a line break. Press Command-S, create an empty desktop folder
called `proof` and save inside it as `Dispatch.txt`.

| Save as | Action and visible result |
| --- | --- |
| `original.png` | Reopen Dispatch.txt with Command-O. Check for five bytes and No changes. |
| `suggest.png` | Append `ed` to make `drafted`. Press Command-S. Leave the suggestion **Dispatch copy.txt** selected. |
| `cancel.png` | Press Escape. Check Dispatch.txt still contains drafted and shows Modified. |
| `refused.png` | Press Command-S again. Choose the original in proof by entering its exact name. Confirm Replace for this fixture. Check that SheepEdit refuses and retains your edit. |

Quit and choose **Don't Save**. Open PressCheck and leave File Info closed.

| Save as | Action and visible result |
| --- | --- |
| `before.png` | Check for dashes under both fork totals and alias risks. |
| `baseline.png` | Press Command-O and choose proof. Expect one file, five data bytes, zero resource bytes and zero risks. |
| `rescan.png` | In Finder duplicate Dispatch.txt with Command-D. Return to PressCheck and press Command-R. Expect ten data bytes and one Added row. |
| `jump.png` | Press Command-J. Check the selection and footer both say **Dispatch.txt copy**. |

The checker compares text shapes, badge colours, totals and row selection.
Read the suggested name and refusal message. The byte counts cannot
establish that the original file contents are identical.

## Check the captures

From the repository root, set `frames` to your capture directory and run
the matching command with Python and Pillow. Use one command per task.

```sh
python3 tests/script_guest.py "$frames"
python3 tests/cue_guest.py "$frames"
python3 tests/wave_guest.py "$frames"
python3 tests/dispatch_guest.py "$frames"
```

Save the JSON with your [run record](regression.md#per-run-record).
It includes a SHA-256 for each PNG. Record the appearance, commands and
observations yourself. If a check fails, inspect the named step, window
positions, pointer and timing before repeating on a clean clone. Keep
failed attempts separate. A successful replay only checks visible states.
