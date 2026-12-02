# CHIPTRACK 1.0

Updated 2 December 2026 · Serëja

- On an empty PHRASE note cell, the first turn of K1, K2 or K3 inserts the last entered note. Further turns adjust it as usual.
- On an empty SONG cell, the first K3 turn inserts the last selected chain number.
- On an empty CHAIN phrase cell, the first turn inserts the last selected phrase number.
- The version remains CHIPTRACK 1.0, with native identity FM-1_21000100.
- The protocol identity now fits Firmware Hub's format and does not overlap a registered firmware range. The USB MIDI name remains CHIPTRACK; sound, display, controls and saved-data formats are unchanged.
- Includes the compact battery indicator on SONG, CHAIN, PHRASE, all ARP tabs and SCALE LEAD.

This release includes the grid-entry update and Firmware Hub protocol identity. Sound, presets, fonts/scaling, USB MIDI
mapping and project storage format are unchanged. Existing projects are preserved.
The controller profile marker remains 49 for compatibility.

Native image: 321908 bytes; flash spare: 87624 bytes;
static SRAM: 249808 bytes, unchanged by this update.

Firmware SHA-256:
`5f24d44259f3877fb63fbeccc7022fa85eebbcf1303f0c44717cfb1ffbccc2ed`

The input regression test passes with AddressSanitizer and UndefinedBehaviorSanitizer.
It covers all three note knobs, both directions, repeated edits, SONG track changes,
CHAIN references, GLO and unchanged command entry. The actual WebAssembly build
passes audio, navigation, preset and save/restart checks. Package CRC and corruption
checks pass.

This exact package was installed on an FM-1. Full readback matches the application;
bootloader, project storage and calibration were preserved. Normal boot and
read-only USB MIDI replies with the new protocol identity were verified.
All 16 CHIPTRACK application objects and the data/RAM-code sections remain
byte-identical to the previous 1.0 build. Visual battery accuracy and the feel
of the physical controls remain for on-device user testing.

Hardware update test: CHIPTRACK to stock V15 and back to CHIPTRACK completed.
The Python installer needed an explicit CHIPTRACK port to resume after V15;
its automatic port filter did not discover the loader. The full device backup
was restored and matched byte for byte, including projects and bootloader.
