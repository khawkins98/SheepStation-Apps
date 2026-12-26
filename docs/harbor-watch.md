# Keep both lights burning in Harbor Watch

Survive seven tides with fuel left. You start with four units. Each lighthouse
that floods costs one unit per tide. Take your time. The sea waits for you.

## Play your first tide

1. **Close the gaps.** Click the brown **+** on the left side of each stone
   ring. New stones drop into place with a clunk. You can overlap old stone.
   When a ring closes, its land turns gold and the lighthouse lights up.
2. **Choose Launch flares.** You get one flare plus one for each lit tower.
   Aim between two nearby clouds and click the sea. One flare clears every
   cloud in the highlighted three-by-three square. Each cloud's number shows
   which red mark it will hit if you leave it alone. Watch the flare arc
   from the nearest signal cannon. Press **M** or click **Sound on** to
   mute all effects. Press **M** again to restore sound.
3. **Choose Take tide.** The remaining clouds break their marked stones.
   Watch the wave cross the chart. Gold ground stays dry. Red crosses mark
   strikes. Check the report for lost fuel. Choose **Next tide** to repair
   the damage.

Use **R** to rotate a piece and **Z** to undo a placement or shot. You can
even undo **Launch flares** until you take the tide. To play by keyboard,
aim with the arrows, press Space to act and Return to advance. Press **?**
for the guide and Escape to close it.

Water enters from all four edges and cannot cross a diagonal stone joint.
Try building a smaller ring inside a damaged one. If both lights are safe,
save any spare flares for 25 points each.

## Build and run

- **Browser.** With Clang's WebAssembly backend and `wasm-ld` on your path,
  run `make harbor-browser`. Set `WASM_CC` to your LLVM clang path if needed.
  Open `out/harbor-watch/HarborWatch.html` locally. It works offline.
- **Mac OS 9.** Follow the [build setup](start-here.md), then run
  `make harbor-watch`. Attach `out/harbor-watch/HarborWatch.dsk` as read-only
  optical media in your disposable guest. Copy HarborWatch in Finder to the
  guest's private disk, eject the disc and open the copy.

The game builds separately from the suite. Both versions use the same C
rules and chart. Your best score lasts until you quit or reload.

## Check a change

Run `make test` and rebuild. At 640 by 480 in Platinum and Onyx, open the
guide, return to the map, seal one ring and undo. Check that the tower goes
dark again. Seal both and check for three flares. Fire once, undo and check
the score and flares. Take the tide and check that Undo is unavailable.
Start a new voyage and advance without acting for two tides to see Lights
out. Play again, then quit and shut down the guest. Record the results
using the [guest checklist](regression.md).
