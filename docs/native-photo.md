# NativePhoto

Open, edit and save a bitmap entirely inside Mac OS 9.2.2. This standalone
PowerPC experiment uses QuickDraw and a C port of the
[PhotoCraft 0.24.6 CPU compositor](https://github.com/storytold/photocraft/blob/3d66f4ef4448acd3ff969884df052d4b8cacf2f7/crates/color/src/blend.rs#L649).
The application needs no helper, server or network. It has a 16 MiB
preferred memory partition. Keep the [MIT notice](../examples/NativePhoto/LICENSE-MIT)
with copies of the compositor.

## Build and try it

Follow the [build prerequisites](start-here.md), then run

```sh
make doctor
make test
make native-photo
python3 -B tools/warm.py build/native-photo/NativePhoto.bin
```

The build verifies the two forks and Finder metadata on
`out/native-photo/NativePhoto.dsk`. Use a disposable guest with a private
writable disk. Present the demo disk as read-only media, copy NativePhoto
to the guest desktop, eject the disk and launch the copy.

1. Choose **Open BMP** (Command-O). Use an uncompressed Windows 24-bit BMP
   with a 40-byte DIB header. Keep each side within 4096 pixels and the
   image within 1,048,576 pixels. Both top-down and bottom-up rows work.
2. Optionally choose **Add Layer** (Command-D) and select a second BMP
   with the same dimensions. A 24-bit layer starts in Screen mode.
   A 32-bit Windows V5 layer with standard BGRA bit masks starts in Normal
   mode and preserves alpha during blending.
3. Use **Previous** and **Next** to cycle 32 blend choices. Command-9 and
   Command-0 change opacity by ten percentage points. Command-1 and
   Command-2 change brightness by ten channel values. Command-G toggles
   grayscale. Brightness and grayscale apply after compositing.
4. Toggle **Original** and **Edited** with Command-B. The preview fits
   within 400 × 240 pixels. Use Command-Z and Command-Y to undo and redo
   up to 32 changes. Reset restores the base. Adding a replacement after
   removing a layer starts a fresh history to free its old image data.
5. Choose **Save Copy** (Command-S) and give the file a new name ending
   in `.bmp`. The app saves the full-size edited pixels even when Original
   is visible. Reopen the copy to verify it. Existing files are protected.

The output is a flat 24-bit bitmap. Keep the originals for later edits.
Layer controls, profiles, source metadata and history are omitted.
This experiment has no JPEG or PNG codec, painting tools or project file.
The generic compositor includes group and dissolve fallbacks. Those two
entries are excluded from the user interface.
