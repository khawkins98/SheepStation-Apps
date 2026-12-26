# Check that SheepMonitor lets go of a process

When a selected application quits, the live dashboard should clear both
palettes. A process that moves into the old row should never inherit the
departed process’s chart. Use SheepCount as the application you can quit
without losing work.

## Make the two-app disc

Start with the [host setup](../README.md#build-and-test) and the cached
compiler. Run these commands from the Apps root. Use a fresh checkout and
set `trial` to a new private directory outside Git. This builds the same
MonitorLive target used for the live dashboard. The standard suite’s
practice SheepMonitor lacks the two views.

```sh
make doctor
mkdir -m 700 "${trial:?Set a new private directory}"
mkdir -p build/live
docker run --rm --pull=never --platform linux/amd64 --network=none \
  -v "$PWD:/src:ro" -v "$PWD/build/live:/src/build" -w /src \
  "$(cat tools/retro68.lock)" sh -ec '
    cmake -S . -B build -DBUILD_FIRST_APP=ON \
      -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake \
      -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2 --target SheepCount_APPL MonitorLive_APPL'
python3 -B tests/live_fixture.py "$trial/Live.iso"
```

Record the two binary hashes and the image hash. The builder checks both
forks and Finder metadata after packaging. Keep this image for both runs.
Dates can change the digest of a rebuilt disc.

Use the [guest setup](regression.md#guest-checks) at 640 × 480 on separate
disposable Platinum and Onyx clones with fresh preferences, networking and
host sharing off. Attach Live.iso read-only. Copy the Applications folder
from Monitor Trial to an empty spot on the desktop and eject the disc.

## Follow SheepCount through a sort

1. Open SheepCount from the copy. Leave it running and open MonitorLive.
   Check the title says **SheepMonitor 7**. Leave Memory visible and
   press Command-H to show Activity History.
2. Click the SheepCount row once. Compare the selected name with both
   palette headings. Use an arrow key to select a neighbour, then click
   SheepCount again. Wait for a complete sample.
3. Click **Pause / Live**. Record the sample number and the selected name.
   Click **Sort**. The order should change and SheepCount should stay
   selected with the same sample number.
4. Click **Refresh** once. Expect the sample number to advance by one and
   stay there. Click **Pause / Live** again and wait for Live sampling
   to resume.

## Quit the selected application

Use the application menu to switch to SheepCount. Confirm the foreground
app before pressing Command-Q. Return to MonitorLive and wait for a
**Complete** sample. A partial sample cannot establish that the process
has exited.

Check that the highlight disappears, both palettes show **No selection**
and **Process no longer listed**, and the old bars are gone. Select
MonitorLive and check that its history starts fresh. Hide Activity History
and Memory with Command-H and Command-J. Select Finder and repeat the
pause, sort, refresh and resume steps using the main window alone.

Record the names, sample numbers and cleared views for each appearance
in the [run record](regression.md#per-run-record). Quit MonitorLive,
shut down the guest and recheck the disc hash. For the remaining
single-palette cases use the [floating window checks](regression.md#monitorlive-selection-and-floating-windows).
