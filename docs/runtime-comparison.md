# AppleScript and Carbon follow-up

## AppleScript

Build ScriptDelta with `bash buildprobe`. Run the same MacBinary application on independent copies of the stock system and the AppleScript-only upgrade. Both were Mac OS 9.2.2, v02.28, 256 MiB in SheepStation with networking and host file sharing disabled. The common optical test image SHA-256 was 4f233b912ef61de63ae54aae20d1709179a6132de3e1bedcd6fa71e6da101895. The test compares whole installations, including scripting additions. It does not attribute every change to the language component alone.

| ScriptDelta test | AppleScript 1.6 | AppleScript 1.8.3 |
|---|---|---|
| Classic desktop path | untitled:Desktop Folder: | untitled:Desktop Folder: |
| POSIX path of desktop | Compile error | /untitled/Desktop Folder/ |
| POSIX file for slash coerced to string | Compile error | Single colon |
| CR, LF and CRLF arithmetic | 42 for all three | 42 for all three |
| Unicode Café to plain text, length and simple delimiter split | Café, 4, b | Café, 4, b |
| Syntax error at position 7 | 7 as two bytes | 7 as four bytes |
| Syntax error at position 34,007 | -31,529 as two bytes | -31,529 as four bytes |
| do shell script and the tested XML-RPC form | Compile errors | Compile errors |

The last row tests syntax only. No shell command or network request was executed. Classic POSIX paths are guest-side spellings. They do not identify a host file or confer access. Keep automation compatible with 1.6 using aliases and classic paths. Isolate newer syntax in separately compiled scripts because an unrecognized expression can prevent an entire script from compiling. A script editor should inspect descriptor widths and reject implausible offsets before selecting text.

[Apple's WWDC 2002 presentation](https://nonstrict.eu/wwdcindex/wwdc2002/106/) discusses Unicode fixes and performance issues introduced around 1.7. [Archived release notes](https://leopard-adc.pepas.com/releasenotes/ScriptingAutomation/RN-AppleScriptOlder/index.html) describe OS X behavior. The successful small Unicode cases do not measure rare crashes or complex text. No speed comparison was made.

## Carbon

A [third-party Carbon demo](https://daugerresearch.com/fractaldemos/altivecfractalcarbon.html) completed on the 1.6 guest alongside the failing probe. The probe inherited a classic SIZE resource. In a repeated controlled trial, switching only bit 0x0800 of SIZE -1 from 0x50c0 to 0x58c0 made it launch. The original failed between two successful runs. The dedicated CarbonSize.r selects doesActivateOnFGSwitch and retains high-level events. The source-built binary matched the successful test copy after excluding the MacBinary header. No emulator or toolchain change was required. [Retro68 issue 110](https://github.com/autc04/Retro68/issues/110) concerned a different flag in the same resource.

Use the dedicated Carbon probe for capability checks. A failed dynamic load inside a different classic application does not diagnose the whole guest. Symbol presence is weaker evidence than successful execution of an API. Physical hardware remains untested.

The source rebuild ran on stock CarbonLib 1.5. Both this run and the one-bit variant on 1.6 counted 164 catalog entries, found CreateDataBrowserControl, CreateNewWindow and InstallEventHandler, and did not find HIViewFindByID. None of those UI APIs was exercised beyond lookup.

See the [1.6.1 follow-up](carbon-161.md) for a binary comparison, loaded library checks and live Data Browser tests.
