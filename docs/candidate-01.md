# CueSheet offline candidate 01

15 December 2026 · Private test build 2411b16728dd9eeaa634f1b7c2b19ef34c326414

## What worked

Two clean local clones independently built the same source with the pinned compiler. The MacBinary data fork, resource fork, APPL/CuSh identity, Finder flags and three generated WAV files agreed. A deliberately modified image failed verification in each checkout. We reverified the tested image after both guest installs.

- Tested disc SHA-256 `aeb79ff96e37fe744dbab1cb3bbdd0fcca5a2a93849f8c6ab3bd4d7d8ae6829b`
- Manifest SHA-256 `8e068e857ccad9218228afbd6e25589f35ef72e479b2d0c74e801f8d542e2354`

On SheepStation Mac OS 9.2.2, ROM v02.28, 256 MiB, the test used a clean post-install disk clone for Platinum and a separate themed disk clone for Onyx. Guest networking was disabled and no Unix volume was available. Both installed the full Rehearsal tree onto the guest desktop, ejected CueSheet Media and launched from the writable disk. No emulator-specific application integration was required.

| Check | Platinum | Onyx |
|---|---|---|
| Two Go commands, Bell | One onset, 352,800 exact stereo frames | One onset, 352,800 exact stereo frames |
| Stop during Crossfade | 67,716 exact frames then silence | 74,884 exact frames then silence |
| Edit the next note during playback, reorder, save and reopen after quit | Passed | Passed |
| Separate AppleScript client by app name | Bell, Crossfade, Crossfade and Stopped | Unmeasured |
| Missing sound detection, relink, play, save | Preserved note and saved new path | Unmeasured |

The stop counts describe prefixes heard before silence. They depend on when Escape was sent. No key-to-silence metric was collected.

## Failures and interpretation

The first launcher dropped optical options. A subsequent bare HFS volume passed host checks but Mac OS 9 offered to initialize it. We ejected it untouched and added a driver-free partition map. The final candidate used that layout. The first Onyx Finder sequence did not leave a visible copy and opened Sherlock. A repeat with a confirmed desktop copy succeeded. All six sessions shut down normally.

Payloads were reproducible. Outer files differ. Four MacBinary bytes changed at date and header CRC positions. The 42 differing HFS bytes corresponded to 22 timestamp values separated by 16 seconds between builds. Verify each delivered image against its own trusted digest. Neither the unpinned manifest nor this test establishes publisher authenticity.

## Remaining scope

No physical Mac test. Clips are loaded into memory, up to 524,288 frames and 3 MiB. The UI supports 24 cues, notes of up to 255 MacRoman bytes and relative paths based on the Player folder. Relinked sounds use absolute paths. The current score format has no embedded audio. See [development notes](development.md) for priorities. No release has been published.
