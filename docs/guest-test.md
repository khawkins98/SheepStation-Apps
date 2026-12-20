# Offline acceptance run

Use an owned disposable Mac OS 9.2.2 installation. Keep guest disks and recordings outside the checkout. Run one guest per writable disk. Start with a clean installation for Platinum and a separate licensed or evaluation setup for the Onyx appearance.

For a first visual check, [try CueSheet](start-here.md#try-a-cuesheet-edit)
without recording sound. The steps below test the standalone CueSheet
disc. For a suite installer, follow [setup](setup.md#in-mac-os-9).

## Capture playback

For an SDL3 development launch, set `SDL_AUDIODRIVER=disk` and
`SDL_AUDIO_DISK_OUTPUT_FILE=/absolute/private/path/capture.pcm` in the
emulator process environment before boot. Use a fresh path without spaces
and enable guest sound. The [SheepStation audio harness](https://github.com/khawkins98/SheepStation/blob/main/SheepShaver/e2e/run_audio_922.py)
shows how to pass these options. The disk driver writes to a file instead
of the speakers. Confirm the file grows and check the output format before
using the checker. If capture is unavailable, mark exact audio unmeasured.

1. Record the manifest digest and run the [pinned check for your build](../README.md#verify-and-develop). Use the same candidate in both appearances. Disable guest networking and shared folders. Confirm there is no Unix volume.
2. [Insert CueSheet.dsk](../README.md#insert-a-disc-in-sheepstation) as a read-only optical disc. Copy Rehearsal onto another volume. Confirm Player and Cues copied, eject the disc and launch the installed application.
3. For an SDL disk stream of interleaved stereo PCM16 at 44,100 Hz, run `bell_start=$(wc -c < "$capture")` just before playback, with `capture` set to the absolute PCM path. Press Return twice within one second. While Bell plays, press Command-E and type a wrapped note. Finish with Return. After at least 14 seconds check the recording with the command below. One onset and exactly 352,800 stereo frames must match. A second onset fails.
4. Record `second_start=$(wc -c < "$capture")`. Start Crossfade, then press Escape after a couple of seconds. Use Crossfade and --stopped below. The checker requires an exact prefix and at least 100 ms of silence. This cannot measure latency from the event to the audio output.
5. Select Crossfade, move it up with Command-U and save to a new name. Quit, relaunch and reopen the saved score. Check the first cue and the entire wrapped note.
6. Build a separate development disc with `python3 tests/media.py` after packaging. Present build/CueTests.dsk on a new boot of the same installed disk. Launch CueSheet from the writable disk and CueTest from the test disc. With the default score on cue one expect Bell, Crossfade, Crossfade and a Stopped status. The script addresses the running app by name.
7. Quit CueTest. In CueSheet open Missing from the test disc. Go must fail on Absent.wav. Relink it to Curtain.wav in the installed Cues folder. Check the note reads “Keep this direction”, play and stop, and save a new copy. Quit and shut down normally.

Wait at least 14 seconds from each offset. From the Apps checkout with the matching `out/Cues` clips, run

```sh
python3 tests/audio.py "$capture" Bell --offset "$bell_start"
python3 tests/audio.py "$capture" Crossfade --offset "$second_start" --stopped
```

Record failures and retries separately. Guest captures do not establish physical Mac compatibility. Never ship the test disc.

## Stage Monitor and running order

Use two distinct notes and leave the third clip missing on a private
copy. Check that the first cue stays armed at launch. Open Stage Monitor
with Command-M if hidden. At 640 by 480 it can overlap the list. At
1024 by 768 try it alongside the score.

Play cue 1. Edit the armed cue 2 and finish with Return. The monitor
should keep showing cue 1 and its note. Command-Y arms the live cue
without restarting playback. Change rows again and watch the countdown
continue. The estimate uses elapsed guest ticks and the file's frame
count. Sound Manager buffers can still be draining at zero.

Try Hold, Escape and a missing link. Repair it with Command-L. Save a
copy, reopen it and check the note and order. Repeat playback with a
[streamed file](stream.md), showing and hiding the monitor. Compare the
captured sound with the monitor open and closed. Matching two captures
does not establish an exact match to the source WAV.
