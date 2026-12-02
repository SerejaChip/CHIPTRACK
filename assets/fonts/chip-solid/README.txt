CHIP CLASSIC / SOLID
Hand-drawn tracker lettering for CHIPTRACK, revised 2026-11-26.
The directory and generator retain their historical chip-solid names.

The visual reference is stock Y2K from LSDj 9.4.0, font index 0. The reference
was checked tile-by-tile against the user's local ROM. Research captures and
provenance are in build/publishing/font-lsdj-reference-20261126. The original
Y2K atlas and reference renderer are comparison material, not public assets.

CHIP CLASSIC uses narrow six-column bodies for most glyphs, seven for wide
letters, full strokes and explicit corner-tone pixels. W keeps the requested
rectangular shape. All uppercase letters and digits have connected strokes.
54 glyphs, 8x8 cells with seven drawing rows and an empty final row/column.
The explicit drawings are authored in tools/chip/solid_font.py against the
visual reference. That generator does not read or import font/ROM data.

The palette is transparent / alpha112 corner tone / opaque ink. Corners are
specified individually, instead of shading a whole vertical edge. Public
scaled_char uses point sampling and preserves the authored tones on both
sides. It no longer turns right corner tones into solid ink. No interpolation,
blur or halo is added. The small UI font and private renderer are unchanged.

Regenerate the packed native/browser font:
  python3 tools/chip/solid_font.py
Output: app/chip/public_font.inc.
Two banks are packed: CHIP CLASSIC by default, then SOLID. The SOLID drawings
in tools/chip/solid_drawings.py preserve the original opaque comparison face.
Select FONT in settings with K3/K4 or GLO. SAVE SETTINGS retains the choice
after restarting. Old preferences select CHIP CLASSIC without a flash write.
All public assets: python3 tools/chip/public_assets.py.

Our font drawing/editing work is offered under CC0-1.0; see LICENSE.txt.
This does not relicense the original LSDj Y2K reference. Code and other
project assets retain their respective licenses.

font-sheet.png: full specimen, nearest-neighbor scaling.
font-atlas.png: source cells. Firmware uses the generated packed C data.
Evidence: build/publishing/font-lsdj-reference-20261126.

Both choices accepted by the user on 2026-11-26. Source and local preview
only. No FM1 installation, publication or rebuilt distribution archives.
