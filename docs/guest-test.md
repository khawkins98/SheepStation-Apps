# Offline acceptance run

Use an owned disposable Mac OS 9.2.2 installation. Keep guest disks and recordings outside the checkout. Run one guest per writable disk. Start with a clean installation for Platinum and a separate licensed or evaluation setup for the Onyx appearance.

1. Record the manifest digest and run the pinned verification from the README. Use the same candidate in both appearances. Disable guest networking and shared folders. Confirm there is no Unix volume.
2. Present CueSheet.dsk as a read-only optical disc. Copy Rehearsal onto another volume. Confirm Player and Cues copied, eject the disc and launch the installed application.
3. For an SDL disk stream of interleaved stereo PCM16 at 44,100 Hz, record the file size in bytes before playback. Press Return twice within one second. While Bell plays, press Command-E and type a wrapped note. Finish with Return. After at least 14 seconds check the recording with the command below. One onset and exactly 352,800 stereo frames must match. A second onset fails.
4. Record a new offset. Start Crossfade, then press Escape after a couple of seconds. Use Crossfade and --stopped below. The checker requires an exact prefix and at least 100 ms of silence. This cannot measure latency from the event to the audio output.
5. Select Crossfade, move it up with Command-U and save to a new name. Quit, relaunch and reopen the saved score. Check the first cue and the entire wrapped note.
6. Build a separate development disc with `python3 tests/media.py` after packaging. Present build/CueTests.dsk on a new boot of the same installed disk. Launch CueSheet from the writable disk and CueTest from the test disc. With the default score on cue one expect Bell, Crossfade, Crossfade and a Stopped status. The script addresses the running app by name.
7. Quit CueTest. In CueSheet open Missing from the test disc. Go must fail on Absent.wav. Relink it to Curtain.wav in the installed Cues folder. Check the note reads “Keep this direction”, play and stop, and save a new copy. Quit and shut down normally.

```sh
python3 tests/audio.py /path/to/capture.pcm Bell --offset "$bell_start"
python3 tests/audio.py /path/to/capture.pcm Crossfade --offset "$second_start" --stopped
```

Record failures and retries separately. Guest captures do not establish physical Mac compatibility. Never ship the test disc.
