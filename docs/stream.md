# CueSheet long WAV playback

[The stream implementation](../apps/CueSheet/CueStream.h) checks the RIFF extent, PCM format, block alignment and data length before playback. It seeks past ancillary chunks and their padding. Inputs are uncompressed mono or stereo, 8 or 16 bits, from 8 to 48 kHz. Files with at most 524,288 frames and 3 MiB retain the original one-buffer player. Larger inputs use the Sound Manager double-buffer path. A 14,000,000-frame limit keeps the waveform calculations within 32-bit unsigned arithmetic. The scanner visits up to 256 chunks.

Two 32,768-frame slots hold decoded stereo PCM. A third, separate 128 KiB scratch area stages reads. At 48 kHz each playback slot covers about 683 ms. The interrupt callback increments a release count. The ordinary event loop refills released slots in order and updates the peaks as the audio is read. It marks the last slot with the exact remaining frame count. A read failure or missed refill deadline interrupts playback. Stop disposes the channel before freeing the slots and closing the file. See [Inside Macintosh, Sound Manager, double buffering](https://developer.apple.com/library/archive/documentation/mac/pdf/Sound/Sound_Manager.pdf#page=65).

An event loop blocked by another application, slow disk or lengthy interaction can miss a refill. The application treats this as a playback error. Test the intended configuration before live use.

For a comparison, see [MP68K’s Sound Manager notes in Spanish](https://github.com/vgonzalezesca/MP68K/blob/4f74b3e64332953e917af5416e6fb6f39c44bd9a/.claude/skills/mac-sound-playback/SKILL.md).
Review when a buffer becomes ready and how long callback data must live.
Verify those assumptions on the target PowerPC guest.

## Host contract test

From the repository root, use a temporary working directory for the executable and generated audio.

```sh
work=$(mktemp -d)
cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function -Iapps/CueSheet tests/stream.c -o "$work/stream"
"$work/stream"
python3 tests/stream-sample.py "$work/Long.wav"
```

[The fake device](../tests/stream.c) exercises ordered releases, exact tail length, the short/long boundary, odd RIFF padding, file truncation and a missed deadline. It cannot verify the guest Sound Manager's timing or physical audio output.

## Guest acceptance

Generate Long.wav as above and stage it on disposable test media. It has 793,917 stereo frames at 44,100 Hz. That is 24 full slots and a 7,485-frame tail. Add the clip to the installed application, select it, record the raw SDL PCM file's byte count, then press Go. Wait for the stream to finish and capture at least 26 seconds after the recorded offset, without replaying in that window.

```sh
python3 tests/stream-sample.py "$work/Long.wav" --capture "$recording" --offset "$offset"
```

The checker finds one aligned onset and compares all interleaved stereo frames, including slot boundaries. On mismatch it reports the first divergent frame. Repeat with a fresh offset and Stop after several seconds, then add `--stopped` to check a continuous exact prefix followed by at least 100 ms of silence. This measures the recorded prefix only. Measuring Stop latency additionally requires a synchronized input timestamp.
