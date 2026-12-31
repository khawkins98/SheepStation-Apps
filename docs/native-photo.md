# NativePhoto

Open, edit and save a JPEG, PNG or BMP entirely inside Mac OS 9.2.2. This standalone
PowerPC experiment uses QuickDraw and a C port of the
[PhotoCraft 0.24.6 CPU compositor](https://github.com/storytold/photocraft/blob/3d66f4ef4448acd3ff969884df052d4b8cacf2f7/crates/color/src/blend.rs#L649).
The application needs no helper, server or network. It has a 32 MiB
preferred memory partition (28 MiB minimum).

**Try it only on pictures you trust.** Files are decoded inside the application,
so a damaged or hostile picture can still hang or crash it and lose your
unsaved edits. A damaged JPEG can also open with wrong colors or with a flat
color where data is missing, so look at it before you save a copy. The
[stb image library](https://github.com/nothings/stb#readme) warns that its
security fixes can take a long time.

Keep the [PhotoCraft](../examples/NativePhoto/LICENSE-MIT) and
[stb](../examples/NativePhoto/LICENSE-STB) notices with copies of the code.
The built application carries both as `TEXT` resources 128 and 129.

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

The first NativePhoto build downloads two
[stb headers](https://github.com/nothings/stb/tree/21866938dc8288aec83f31bb02e655a0d3847cd7),
offered under MIT or as public domain. The build checks their SHA-256
digests, caches them under `build/native-photo/stb` and runs the host codec
tests before cross-compilation.

1. Choose **Open Photo** (Command-O). Use a JPEG, PNG, uncompressed Windows
   24-bit BMP or V5 BGRA bitmap. Keep each side within 4096 pixels, the
   image within 1,048,576 pixels and the file within 4,210,688 bytes.
2. Choose **Add Layer** (Command-D) to add a second image of the same
   dimensions. A layer with an alpha channel starts in Normal mode.
   Other layers start in Screen mode. Use **Previous** and **Next** to
   cycle 32 blend choices. Command-9 and Command-0 adjust opacity by 10%.
3. Use Command-1/2 for brightness, Command-3/4 for contrast, Command-5/6
   for saturation and Command-G for grayscale. Command-J rotates right,
   Command-F flips horizontally and Command-K cycles centered crops
   (square, 4:3, 3:2, 16:9 and off).
4. Compare with **Original** (Command-B). The 400 × 240 preview expands
   to 560 × 336 on larger desktops. The histogram shows the luminance
   of visible image samples, excluding padding. Command-Z and Command-Y
   undo and redo up to 32 changes. Reset restores the base. Replacing
   a removed layer clears history to free the previous layer's memory.
5. Save a new copy as PNG (Command-S), JPEG (Command-C) or BMP (Command-M).
   Even in Original view the app exports the edits at full resolution
   within the crop. Reopen the copy to verify it. Existing files are protected.

PNG preserves transparency and uses stored DEFLATE blocks to limit heap
use, so files can be large. JPEG and BMP flatten onto white. If your photo
has an alpha channel, the app still asks before it discards edits that you
saved only in a flattened copy. Keep originals for later edits. Export omits
profiles, metadata, layers and history. The editor uses 8-bit channels and
ignores EXIF orientation. It has no painting tools or project file.
