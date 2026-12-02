# CHIPTRACK 1.0

A five-track chiptune tracker for **M-VAVE FM-1**, by **Serëja**.

[Play in your browser](https://sereja-petrov.ru/chiptrack/) · [English guide](site/downloads/CHIPTRACK-Guide-EN.pdf) · [Русский гайд](site/downloads/CHIPTRACK-Guide-RU.pdf) · [Download firmware](site/downloads/CHIPTRACK-1.0.fwsc)

Five tracks. Notes, phrases and chains. Shape your sound with ADSR, scales,
tables and LIVE ARP. Includes original LEAD, ARP and NOISE presets by Serëja,
two licensed 808/909 drum kits, and CHIP CLASSIC / SOLID fonts.

## Version 1.0

Based on the latest r49 release and website. Adds a small battery outline with
an unsegmented fill beside SONG, CHAIN, PHRASE, all ARP tabs and SCALE LEAD
(the LFO button). Uses the FM-1's averaged battery ADC, stock thresholds and
hysteresis. Charge is approximate; this is not a percentage or charging sensor.
The browser hides the icon when no physical battery measurement is available.

On an empty PHRASE note cell, the first turn of K1, K2 or K3 inserts the last
entered note. In SONG and CHAIN, the first turn of K3 inserts the last selected
chain or phrase number. Further turns adjust that value with the usual controls.

The sound engine, presets, fonts and their scaling, storage format and USB MIDI
mapping are unchanged. Existing project storage is preserved by
the updater; this package does not initialize or erase saved projects.

## Play and install

Open the website and press **SWITCH ON**. The production C engine and renderer
run locally through WebAssembly. The page has English and Russian interfaces,
a guide carousel, downloadable PDFs and a separate FM-1 installer.

Connect an FM-1 or another MIDI controller with **Connect your FM1**. For ordinary
MIDI notes, CHIPTRACK need not be installed on the controller. Full CHIPTRACK
panel control uses the physical keyboard, knobs and buttons transmitted by
CHIPTRACK r49 or 1.0. Power on normally, without REC, and close M-Flasher.
The browser receives MIDI only; device and browser projects remain separate.

For browser installation, use desktop Chrome or Edge and follow the installer.
For M-Flasher, use `site/downloads/CHIPTRACK-1.0.fwsc` and its normal firmware
installation procedure. Firmware identity: `FM-1_21000100`.

## Build

Use Python 3.9+, Pillow, pi32v2-llvm 23.1.5-5 and the pinned JieLi AC79 SDK
resources documented in `third_party/fm1-base/tools/build.py`.

```sh
python3 tools/chip/build_felucca.py --public --toolchain /path/to/pi32v2-llvm
python3 tools/chip/package_felucca.py --public --sdk /path/to/AC79-SDK
```

Only public assets are included. To regenerate fonts and kits, install numpy
and run `tools/chip/public_assets.py`. Exact sound sources, modifications and
hashes are retained in `assets/kits/public/`.

For the browser, use wasi-sdk 34.0:

```sh
python3 tools/chip/web/build.py --public --sdk /path/to/wasi-sdk
python3 -m http.server 8766 --directory site
```

Open `http://localhost:8766`. Browser saves are local to the current origin and
browser profile. Clearing site data removes them. The public website uses only
relative asset paths and can also be hosted under a subdirectory.

## Checks and limitations

Native app and matching loader pass flash/RAM bounds, required-symbol checks,
CRC checks, package round-trip and installer parsing. The battery test covers
thresholds, hysteresis, missing readings and 576 screen variants; pixels outside
the icon are unchanged. Sanitizer checks cover public fonts, row highlights,
kit playback and saves. MIDI tests cover native controller queues, reconnection,
all controls, generic controllers and the actual production WebAssembly engine.

This exact 1.0 package was installed on an FM-1 and verified by full flash
readback. Project data, bootloader and calibration were preserved; normal boot
and USB MIDI replies with the new identity were checked. Visual battery accuracy
still requires on-device testing. Grid-entry regression tests cover K1/K2/K3, both directions,
SONG/CHAIN references, GLO and command entry with address/undefined sanitizers.

See `RELEASE-NOTES.md`, `qa/release-1.0.json`, `ports/fm1-base/USB-MIDI.md`,
`SOURCE-NOTICES.txt` and the retained component licenses.
