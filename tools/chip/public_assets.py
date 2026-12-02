#!/usr/bin/env python3
"""Build CHIP CLASSIC / SOLID and two public KITs without ROM/LSDFonts input.

808: Michael Fischer recordings, distributed by TidalCycles under CC0.
909: JGB/altemark analog recordings, CC BY 4.0, adapted by MMLisp;
     four original synthesized metal sounds, CC0. See assets/kits/public/.
Uses only Python's standard library. No downloads occur during generation.
"""
from pathlib import Path
import hashlib
import json
import math
import random
import struct
import wave
from solid_font import generate as font, NAME as FONT_NAME, FONT_NAMES

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / 'assets/kits/public'
OUT = ROOT / 'build/publishing/r46'
RATE = 11468
NAMES = [
    ['BD-', 'SD-', 'CHH', 'OHH', 'HT-', 'MT-', 'LT-', 'CYM', 'HCO', 'LCO', 'MAL', 'RIM', 'CLA', 'COW', 'CLP'],
    ['BD-', 'SD-', 'CHH', 'OHH', 'HT-', 'MT-', 'LT-', 'CCY', 'RCY', 'RIM', 'CLP'],
]
FISCHER = ['bd8/BD0000.WAV', 'sd8/SD5050.WAV', 'ch8/CH.WAV', 'oh8/OH50.WAV',
           'ht8/HT50.WAV', 'mt8/MT50.WAV', 'lt8/LT50.WAV', 'cy8/CY5050.WAV',
           'hc8/HC50.WAV', 'lc8/LC50.WAV', 'ma8/MA.WAV', 'rs8/RS.WAV',
           'cl8/CL.WAV', 'cb8/CB.WAV', 'cp8/CP.WAV']
JGB = ['036-bass-drum-1.wav', '038-acoustic-snare.wav', None, None,
       '050-high-tom.wav', '047-low-mid-tom.wav', '045-low-tom.wav', None, None,
       '037-side-stick.wav', '039-hand-clap.wav']


def verify_sources():
    sources = json.loads((ASSETS / 'downloads.json').read_text())
    for item in sources:
        data = (ASSETS / item['path']).read_bytes()
        if len(data) != item['bytes'] or hashlib.sha256(data).hexdigest() != item['sha256']:
            raise ValueError('Source mismatch: ' + item['path'])
    return {item['path']: item for item in sources}


def read_wav(path):
    with wave.open(str(ASSETS / path), 'rb') as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2
        rate = w.getframerate()
        data = struct.unpack('<%dh' % w.getnframes(), w.readframes(w.getnframes()))
    return [v / 32768 for v in data], rate


def metal(name):
    """Original noise/modal synthesis, no recorded or ROM waveforms.

    Four-times oversampling allows the shared low-pass converter to suppress
    foldover. Hats use inharmonic square partials; cymbals use decaying modes.
    This is a free substitute, not a claim of bit-exact TR-909 PCM emulation.
    """
    rate = RATE * 4
    duration = {'CHH': .14, 'OHH': .65, 'CCY': 1.35, 'RCY': 1.1}[name]
    rng = random.Random(909000 + sum(map(ord, name)))
    phases = [rng.random() * 2 * math.pi for _ in range(24)]
    modes = [630 * (1 + i * .41 + (i % 3) * .137) for i in range(24)]
    signal = []
    low = 0.0
    for i in range(round(duration * rate)):
        t = i / rate
        noise = rng.uniform(-1, 1)
        low += .17 * (noise - low)
        high = noise - low
        if name in ('CHH', 'OHH'):
            partials = sum(1 if math.sin(2 * math.pi * f * t + phases[j]) > 0 else -1
                           for j, f in enumerate((1823, 2371, 2917, 3463, 4111, 4937))) / 6
            decay = .024 if name == 'CHH' else .13
            a = (.72 * partials + .42 * high) * math.exp(-t / decay)
        else:
            a = sum(math.sin(2 * math.pi * f * t + phases[j]) *
                    math.exp(-t / (.24 + .3 / (1 + j * .17))) / (1 + j * .12)
                    for j, f in enumerate(modes)) / 7
            a += .45 * high * math.exp(-t / .23)
            if name == 'RCY':
                a = .55 * a + .45 * (math.sin(2 * math.pi * 2321 * t) +
                                     .5 * math.sin(2 * math.pi * 3761 * t)) * math.exp(-t / .31)
        signal.append(a)
    return signal, rate


def resample(data, source_rate):
    """96-tap, 1024-phase Blackman-windowed sinc, cutoff 0.45*target rate."""
    if source_rate == RATE:
        return data[:]
    radius = 48
    cutoff = .45 * min(1, RATE / source_rate)
    kernels = []
    for phase in range(1024):
        kernel = []
        for k in range(-radius + 1, radius + 1):
            d = k - phase / 1024
            z = 2 * cutoff * d
            sinc = 1 if z == 0 else math.sin(math.pi * z) / (math.pi * z)
            window = .42 + .5 * math.cos(math.pi * d / radius) + .08 * math.cos(2 * math.pi * d / radius)
            kernel.append(2 * cutoff * sinc * window)
        total = sum(kernel)
        kernels.append([v / total for v in kernel])
    out = []
    for i in range(round(len(data) * RATE / source_rate)):
        pos = i * source_rate / RATE
        center = int(pos)
        kernel = kernels[min(1023, int((pos - center) * 1024))]
        start = center - radius + 1
        out.append(sum(data[start + j] * v for j, v in enumerate(kernel) if 0 <= start + j < len(data)))
    return out


def quantize(signal, source_rate):
    dc = sum(signal) / len(signal)
    values = resample([v - dc for v in signal], source_rate)
    # Remove clicks at the file boundaries; retain the source's natural decay.
    fade = min(round(RATE * .008), len(values) // 8)
    for i in range(fade):
        values[-1 - i] *= .5 - .5 * math.cos(math.pi * i / fade)
    for i in range(min(6, len(values))):
        values[i] *= i / 6
    peak = max(abs(v) for v in values)
    assert peak > 0
    q = [max(0, min(15, round(8 + v / peak * 7.5))) for v in values]
    # Lossless silence trimming AFTER quantization: no audible 4-bit tail is cut.
    end = len(q)
    while end and q[end - 1] == 8:
        end -= 1
    q = q[:end] + [8] * (32 + (end & 1))
    assert 32 < len(q) <= 65535 and len(q) % 2 == 0
    packed = bytes((q[i] << 4) | q[i + 1] for i in range(0, len(q), 2))
    return packed, q, dict(input_frames=len(signal), input_rate=source_rate,
                            dc_removed=dc, peak_gain=7.5 / (8 * peak),
                            resampled_frames=len(values), quantized_silence_trimmed=len(values) - end)


def wav(path, samples):
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(struct.pack('<%dh' % len(samples), *samples))


def drums():
    sources = verify_sources()
    OUT.mkdir(parents=True, exist_ok=True)
    evidence = OUT / 'public-kits'
    evidence.mkdir(exist_ok=True)
    data = bytearray()
    entries, audit = [], []
    for bank, names in enumerate(NAMES):
        preview = []
        for index, name in enumerate(names):
            filename = FISCHER[index] if bank == 0 else JGB[index]
            path = ('808-fischer/' + filename if bank == 0 else '909-jgb/presets/tr909/wav/' + filename) if filename else None
            signal, rate = read_wav(path) if path else metal(name)
            packed, q, conversion = quantize(signal, rate)
            entries.append((len(data), len(q), RATE))
            data.extend(packed)
            owner = 'Michael Fischer / Technopolis, via TidalCycles' if bank == 0 else 'Janne G:son Berg / altemark, adapted by MMLisp' if path else 'CHIPTRACK original procedural synthesis'
            item = dict(bank=bank + 2, bank_name='808' if bank == 0 else '909', index=index,
                        name=name, frames=len(q), rate=RATE, bits=4,
                        sha256=hashlib.sha256(packed).hexdigest(), source=path or 'tools/chip/public_assets.py:metal',
                        credit=owner, license='CC-BY-4.0' if bank == 1 and path else 'CC0-1.0', **conversion)
            if path:
                item.update(source_sha256=sources[path]['sha256'], source_url=sources[path]['url'])
            audit.append(item)
            pcm = [(v - 8) * 4096 for v in q]
            wav(evidence / ('%s-%02d-%s.wav' % (item['bank_name'], index, name.replace('-', ''))), pcm)
            preview.extend(pcm)
            preview.extend([0] * round(.14 * RATE))
        wav(evidence / ('KIT-%s-preview.wav' % ('808' if bank == 0 else '909')), preview)
    h = '/* Generated public 808/909 kits. Mixed CC0-1.0 / CC-BY-4.0.\n * Credits and modifications: assets/kits/public/README.txt and manifest.json. */\n'
    h += 'static const uint8_t rom_kit_data[] CT_DATA={\n' + ''.join(','.join(map(str, data[i:i+32])) + ',\n' for i in range(0, len(data), 32)) + '};\n'
    h += 'static const struct {uint32_t offset;uint16_t frames,rate;} rom_kit_samples[] CT_DATA={\n' + ''.join('{%d,%d,%d},\n' % e for e in entries) + '};\n'
    h += 'static const uint8_t rom_kit_counts[4] CT_DATA={0,0,15,11};\n'
    h += 'static const char public_kit_names[][4] CT_DATA={' + ','.join(json.dumps(n) for bank in NAMES for n in bank) + '};\n'
    (ROOT / 'app/chip/public_kit_bank.inc').write_text(h)
    # IDs 2/3 preserve existing 808/909 references. Legacy 0/1 alias to 2/3.
    h = '''/* Public two-bank recipes. Code GPL-3.0-only; PCM licenses in assets/kits/public. */
#include "public_kit_bank.inc"
static const struct {uint8_t source;const char *name;} kit_entries[] CT_DATA={
 {71,"TR-808"},{75,"TR-909"}
};
static int ct_public_kit_preset(unsigned source,CtPreset *out){
 if(source<62||source>80)return 1;
 unsigned bank=source<65?2:source<71?3:source<75?2:3;
 ct_preset_init(out);
 const char *name=bank==2?"TR-808":"TR-909";
 memset(out->name,0,12);strcpy(out->name,name);
 CtInstrument *in=&out->instrument[0];memcpy(in->name,out->name,12);
 in->type=CT_SAMPLE;in->category=CT_CAT_DRUMS;
 in->attack=in->decay=in->release=0;in->sustain=in->volume=15;
 memset(&out->lsdj_instrument[0],0,sizeof out->lsdj_instrument[0]);
 ct_lsdj_defaults(&out->lsdj_instrument[0],in);
 out->lsdj_instrument[0].kit[0]=(uint8_t)(0x80|bank);
 out->sample_count=0;
 return !ct_bundle_valid(out);
}
'''
    (ROOT / 'app/chip/public_kit_presets.inc').write_text(h)
    manifest = dict(format='unsigned 4-bit PCM, high nibble first, silence 8', rate=RATE,
                    banks=2, counts=[15, 11], packed_bytes=len(data), samples=audit)
    (ASSETS / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    (OUT / 'public-assets.json').write_text(json.dumps(dict(font=FONT_NAME + ', CC0-1.0', selectable_fonts=FONT_NAMES, **manifest), indent=2) + '\n')
    print('Generated 808 / 909:', len(entries), 'sounds;', len(data), 'packed PCM bytes')


if __name__ == '__main__':
    font()
    drums()
