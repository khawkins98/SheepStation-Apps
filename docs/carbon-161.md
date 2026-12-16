# CarbonLib 1.6.1 on Mac OS 9.2.2

15 December 2026. Keep 1.5 as the stock test, 1.6 as the standalone update and 1.6.1 as an optional compatibility test. There is no demonstrated reason to require 1.6.1.

## Provenance

The English CarbonLib_161.sit from [Macintosh Garden](https://macintoshgarden.org/apps/carbonlib) matched that index's MD5 and [Macintosh Repository](https://www.macintoshrepository.org/17069-carbonlib)'s SHA-1. These identify archived copies, without authenticating an Apple signature.

- MD5 `a1257f1fe1c1c1ab0333147b033932a3`
- SHA-1 `8a80248cb9acd2b26a3c7cf7af5dbde56b96fa3e`
- SHA-256 `7fa43763ef6d52e327473c5d935623f20118f3a50e6d0db0da2493ef05831848`

The archive contains a system extension, with an extracted modification date of 8 September 2003. The version resources identify 1.6.1 and Mac OS 9.2.2 Extras 3.0. The trial MacBinary envelope preserved the forks but did not encode original dates. Finder lists 1904 for the staged copy. The archive describes this as the highest version. This test establishes native-style OS 9 boot compatibility in SheepStation. It does not settle release history or test physical hardware.

## Binary comparison

The reference was the local English 1.6 extension, with MacBinary SHA-256 `4a3a2997fda505badc8a46607b74c184631133e4921d1f5f5760c1c4af7dfc05`. The two files have type INIT and creator cbon.

| Measure | 1.6 | 1.6.1 |
|---|---:|---:|
| Data fork bytes | 3,521,150 | 3,521,726 |
| Resource fork bytes | 602,351 | 602,358 |
| Resource entries | 774 | 774 |
| CarbonLib main fragment exports | 5,781 | 5,781 |
| CarbonLib main fragment imports | 2,460 | 2,460 |
| Main code section bytes | 769,784 | 770,188 |

All 19 data-fork PowerPC containers matched by fragment in exported symbol names and classes, imported symbols and library requirements. Only the main CarbonLib fragment had different section payloads. The 15 embedded resource-fork PEFs matched after ignoring their four-byte creation timestamps. There are real implementation changes. Changes in entry point spacing around window dragging and resizing are leads for testing, not evidence of a particular fix. Neither performance nor a feature addition was demonstrated.

## Guest testing

Use a disposable writable copy of the isolated 1.6 system. Keep the old extension outside Extensions, copy the new one in Finder with both forks, shut down and cold boot. The guests used Mac OS 9.2.2, ROM v02.28, 256 MiB, AppleScript 1.6, no network and no shared folder. Six owned sessions powered down normally. No updater or guest image goes in Git.

Build via `bash buildcarbon`. The two new test targets rebuilt with identical fork payloads to the tested binaries.

- CarbonProbe launched on both versions, enumerated 164 Extensions entries and found the same six APIs. HIViewFindByID remained absent. RuntimeLab's dynamic load in a classic client still returned -2821 in both. See the [SIZE investigation](runtime-comparison.md). The independent AltiVec Fractal Carbon demo rendered on 1.6.1.
- ViewCheck opens a document window and creates an empty Data Browser. Press Space to switch from list to columns, again to return, and once more to quit. Both versions returned zero and the expected style at each step. No populated rows, sorting or theme comparison was tested.
- Identity reported Carbon API 0x0160 in both guests. It resolved five public function entry points relative to DragWindow. Each matched the corresponding file's unpacked PowerPC transition vectors. Use this as a test of these two specific binaries only. Production applications should check capabilities directly.

| Relative bytes | 1.6 | 1.6.1 |
|---|---:|---:|
| ResizeWindow | 836 | 956 |
| GrowWindow | 1,372 | 1,608 |
| CreateNewWindow | 11,668 | 12,020 |
| CreateDataBrowserControl | 657,712 | 658,640 |
| InstallEventHandler | 251,396 | 252,324 |
