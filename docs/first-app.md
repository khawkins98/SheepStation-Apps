# Build a first SheepKit application

Make a sheep counter for PowerPC Mac OS 9.2.2. One button, one menu command
and one shortcut all add a sheep. Reset is unavailable at zero. The count
lives only until you quit.

## Get a working build

Start with an authorized clone of **SheepStation-Apps**. For a new clone use
the following commands. For an existing one, check the [source](start-here.md#1-identify-the-source)
and use your own branch.

```sh
git clone https://github.com/khawkins98/SheepStation-Apps.git
cd SheepStation-Apps
git switch -c learn/count origin/main
```

On macOS install the Xcode command line tools for Git, Make and host C/C++,
Python 3.10+, hfsutils (`brew install hfsutils` with Homebrew) and Docker
with linux/amd64 support. Start Docker. Run all commands from the Apps root.

```sh
make toolchain
make doctor
make test
make first-app
python3 -B tools/warm.py build/first-app/SheepCount.bin
python3 -B tests/first_app_forks.py
```

Expect **Verified out/first-app/SheepCount.dsk** and its SHA-256. The
inspection command prints `APPL`, creator `Sct1`, and nonzero lengths and
digests for both forks. The last test must reject a one-byte change in
each fork separately. Stop on any failure. A prior successful image may still exist.

For the opt-in native Rust PowerPC starter built on this baseline, see
[Native Rust PowerPC Applications](rust-ppc.md) (`make first-app-rust`).

## Write the app

Open [SheepCount.c](../examples/SheepCount/SheepCount.c) for the complete
source. To create your own from scratch, try **LambTally** in your practice
branch. Leave the checked-in sample intact.

1. Make `examples/LambTally/LambTally.c`. Include `LabKit.h` for the
   [event loop](../kit/SheepKit/LabKit.h) and `Platinum.h` for
   [QuickDraw helpers](../kit/SheepKit/Platinum.h). Declare the counter
   and a static `LabItem` array as in the sample. End it with `{0}`.
   Each positive command ID connects a File item to its keyboard equivalent
   and button. Reserve `LabQuit` for the kit.
2. Write `drawCount` to fill the surface and draw the label and number
   from current state. Try "Lambs" as your label. A covered window has
   to repaint even when the count hasn't changed. The kit draws native
   controls after the paint callback.
3. In `command`, increment or clear the counter, then use `LabEnable` to
   update both Reset routes and `LabRefresh` to request a repaint.
4. In `main`, call `LabBegin` with title "LambTally 1", the window size and
   menu. Check creation of both buttons. Call `command(Reset)` to initialize
   the controls before passing both callbacks to `LabRun`.
5. In the `BUILD_FIRST_APP` block in [CMakeLists.txt](../CMakeLists.txt),
   substitute `LambTally` for every `SheepCount` and `LmT1` for `Sct1`.
   Use a distinct four-byte creator for each project. Check for collisions
   with `git grep LmT1 -- CMakeLists.txt family.cmake apps tools` before
   editing. The uniquely named copy of
   [Standard.r](../kit/SheepKit/Standard.r) supplies the SIZE resource
   and avoids collisions between Rez outputs. Link `LabKit` for this
   utility. See [document callbacks](development.md#boundaries) for editors.
6. In the [Makefile](../Makefile) change the first-app target's
   `SheepCount_APPL` to `LambTally_APPL`. In [first_app.py](../tools/first_app.py)
   set `NAME = "LambTally"` and `CREATOR = b"LmT1"`.
   Run `make first-app` again, then inspect `build/first-app/LambTally.bin`
   with the command above. Look for `LmT1` and use the new LambTally disc.

## Follow the files

The [pinned compiler](../tools/retro68.lock) runs offline. The `_APPL`
target builds the PowerPC program and packages the executable data fork,
resource fork and Finder metadata together as MacBinary. A bare executable
can lose the resources or appear as a document. Keep the **.bin** intact.

The packaging script imports MacBinary with `hcopy -m` into a fresh HFS
file and adds the [optical partition map](../tools/disc.py). It reads the
final HFS catalog independently and compares the root filename, type,
creator, flags and both fork hashes against the build. Use **out/first-app**
for the guest. The raw Retro68 disc under build lacks this verification.
These local checks establish consistency. They cannot authenticate a download.

## Test in Finder

Use your own disposable Mac OS 9.2.2 guest with a private writable disk,
networking and host sharing off. No guest is needed for the preceding steps.
For LambTally, substitute its name throughout.

1. Attach `out/first-app/SheepCount.dsk` as read-only optical media.
   Copy **SheepCount** from **SheepCount Demo** to a new empty folder
   on the writable disk in Finder. Eject the disc. A generic app icon
   is expected because the example has no custom artwork.
2. Open the copy. Require **SheepCount 1**, count **0**, and disabled
   Reset in both the window and File menu. Click **Count**, press
   **Command-K**, then choose **File > Count**. Expect **1**, **2**, **3**.
   Cover and uncover the window. It should still show **3**.
3. Press **Command-R**. Require **0** and disabled Reset. Count once,
   quit with **Command-Q** and reopen. Expect **0**. Quit and shut down.
4. Change the title suffix to **2**, rebuild and repeat with a fresh copy.
   Check the data digest changed and verify the new title. A successful
   compile or a still-running old copy cannot demonstrate this edit.

Record the [run](regression.md#per-run-record), including the exact revision,
local edits, disc digest and any steps you couldn't test. For a real suite
proposal follow [application migration](regression.md#application-migration)
and [artwork registration](artwork.md#ownership-and-checks). Keep this
practice target out of the installer and update catalog.
