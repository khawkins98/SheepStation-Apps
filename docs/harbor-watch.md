# Keep both lights burning in Harbor Watch

Defend two lighthouses for seven rounds. You start with four units of fuel.
Each lighthouse with an open wall costs one unit at the end of the round.
The ships wait for you to finish your turn.

## Repel the first fleet

1. **Close the gaps.** Click the rubble **+** slot on the left of each ring.
   Stones can overlap. Warm sunlit flagstones mean the lighthouse is protected.
2. **Choose Fire cannons.** After you place both pieces, the button glows
   gold. Press Return to proceed or **Z** to undo. You get one shot plus one
   cannonball per lit tower. Aim between nearby ships and click the sea.
   Each ship in the three-by-three square takes one hit. Match the numbers
   on the sails to the red targets on your walls to decide which ship to sink.
3. **Choose End turn.** Each surviving ship fires at its numbered target.
   If you sank them all, choose **Secure harbor** instead. Check the battle
   report and choose **Next round** to repair the damage.

From round four, a red-sailed ship joins each fleet and you get an extra
shot. A red sail takes two hits. Smoke means one more hit will sink it.
A damaged ship can still fire.

Use **R** to rotate a piece, **M** to toggle sound and **Z** to undo a
placement or shot. You can undo **Fire cannons** until you end the turn.
Aim with the arrows, press Space to act and Return to advance. Press **?**
for the guide and Escape to close it.

Diagonal stone joints hold. Try building a smaller ring inside a damaged
one. Unused shots earn 25 points each.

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

Run `make test` and rebuild. At 640 by 480 in Platinum and Onyx, confirm the
HarborWatch Finder icon appears after ejecting the disc, open the guide,
return to the map, seal one ring and undo. Check that the tower goes
dark again. Seal both and check for three shots. Fire once, undo and check
the score and shot count. Choose **End turn**. Check that the surviving ships
fire at their numbered targets, the walls break on impact and Undo is
unavailable. Sink every ship in another round and check that **Secure
harbor** skips the volley.
Start a new voyage and advance without acting for two rounds to see Lights
out. Play again, then quit and shut down the guest. Record the results
using the [guest checklist](regression.md).
