#!/usr/bin/env python3
"""Prepare and inspect a review-only package. Never opens MIDI or USB.

Requires the three exact AC79 SDK assets pinned by fm1-base. The application
and RAM updater must first be built by build_felucca.py. Hardware installation
and preparation of foreign storage are deliberately separate operations.
"""
import argparse
import binascii
import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / 'third_party/fm1-base'
sys.path.insert(0, str(BASE / 'tools'))
import build as upstream
import fm1pkg_make as packer
import fm1_install as installer
import lz4blk

# Protocol prefix is the hardware model, not the UI/USB application name.
# This is CHIPTRACK's experimental version code, not a stock/Echofield identity.
PRODUCT = 'FM-1_731000045'
LOADER_PRODUCT = 'ota-' + PRODUCT


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def crc(data):
    return binascii.crc_hqx(data, 0)


def entry(data):
    require(len(data) == 32 and crc(data[2:]) == int.from_bytes(data[:2], 'little'),
            'JLFS header CRC mismatch')
    return struct.unpack('<HHIIBBH16s', data)


def check_loader(wrapped, raw):
    outer = entry(wrapped[:32])
    require(outer[2] == 32 and outer[3] == len(wrapped)-32 and outer[4] == 0x41,
            'Wrong outer loader header')
    require(outer[1] == crc(wrapped[32:]), 'Loader body CRC mismatch')
    inner = entry(wrapped[32:64])
    require(inner[2] == len(raw) and inner[3] == 0x01c0a800,
            'Loader length/load address mismatch')
    require(inner[7].rstrip(b'\0') == b'usb_hid_ota.bin', 'Wrong loader filename')
    restored, pos = bytearray(), 64
    while pos < len(wrapped):
        clen, dlen = struct.unpack_from('<II', wrapped, pos)
        pos += 8
        require(0 < clen <= 4096 and 0 < dlen <= 4096 and pos+clen <= len(wrapped),
                'Bad loader compressed block')
        block = lz4blk.decompress(wrapped[pos:pos+clen])
        require(len(block) == dlen, 'Wrong loader decompressed block size')
        restored.extend(block)
        pos += clen
    require(restored == raw and inner[1] == crc(restored), 'Loader round-trip mismatch')


def check_package(raw, flash, ota, app):
    require(installer.product_of(raw) == PRODUCT, 'Wrong package identity')
    require(installer.model_of(PRODUCT) == 'FM-1', 'Package targets the wrong hardware model')
    logical = installer.logical_image(raw)
    head = bytearray(logical[:64]); packer.enc(head, 0, 64)
    require(crc(head[2:]) == int.from_bytes(head[:2], 'little'), 'UFW header CRC mismatch')
    total, count = struct.unpack_from('<IH', head, 4)
    require(total == len(logical) and count == 2, 'Wrong UFW length/file count')
    table = logical[64:64+count*80]
    require(crc(table) == int.from_bytes(head[2:4], 'little'), 'UFW file table CRC mismatch')
    got = {}
    for index in range(count):
        record = bytearray(table[index*80:(index+1)*80]); packer.enc(record, 0, 80)
        typ, number, checksum, _, start, length, _ = struct.unpack_from('<HHHHIII', record)
        name = bytes(record[64:80]).split(b'\0')[0].decode('ascii')
        require(number == index and start >= 0x400 and start+length <= len(logical),
                'UFW file outside package')
        data = logical[start:start+length]
        require(crc(data) == checksum, 'UFW file CRC mismatch: '+name)
        got[name] = (typ, data)
    require(got == {'flash.bin': (0, flash), 'ota.bin': (100, ota)}, 'Wrong package contents')
    require(len(flash) == 0x69000, 'Wrong physical flash span')
    region = bytearray(flash[0x4000:]); packer.sfc(region, 0, len(region), 0, packer.KEY)
    area = entry(region[:32])
    require(area[2] == 0x02000120 and area[3] <= len(region), 'Wrong application area')
    require(area[1] == crc(region[32:area[3]]), 'Application area CRC mismatch')
    app_entry = entry(region[32:64])
    require(app_entry[2:4] == (0x120, 0x63fbc), 'Wrong application slot')
    content = region[0x120:0x120+0x63fbc]
    require(crc(content) == app_entry[1] and content[:len(app)] == app and
            all(b == 0xff for b in content[len(app):]), 'Application round-trip mismatch')
    # Versioned identities must parse for both the application and RAM updater.
    for name in (PRODUCT, LOADER_PRODUCT):
        body = name.encode().ljust(27, b'\0')
        msg = bytes([0, 0x59, 0x11, 27, 0, 0]) + body + bytes([~sum(body) & 255])
        parsed = installer.parse_identity(b'\xf0'+installer.pack7(msg)+b'\xf7')
        require(parsed and parsed.text == name, 'Identity handshake is not parseable')


def main():
    global PRODUCT, LOADER_PRODUCT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, required=True)
    parser.add_argument('--public', action='store_true')
    args = parser.parse_args()
    if args.public:
        PRODUCT='FM-1_731000100';LOADER_PRODUCT='ota-'+PRODUCT
    out = ROOT / ('build/fm1-base-public' if args.public else 'build/fm1-base')
    report = json.loads((out/'report.json').read_text())
    app = (out/'CHIPTRACK.app.bin').read_bytes()
    loader = (out/'loader/loader.bin').read_bytes()
    require(report['flash_fit'] and report['ram_fit'], 'Build exceeds memory budget')
    require(hashlib.sha256(app).hexdigest() == report['image_sha256'], 'Stale build report')
    require(PRODUCT.encode()+b'\0' in app and LOADER_PRODUCT.encode()+b'\0' in loader,
            'Rebuild the application and loader with versioned CHIPTRACK identities')
    packer.SDK = args.sdk
    for rel, expected in upstream.SDK_SHA256.items():
        require(hashlib.sha256(packer.sdk_file(rel)).hexdigest() == expected, 'Unpinned SDK asset: '+rel)
    ota = upstream.ldr_wrap(loader)
    check_loader(ota, loader)
    flash = packer.flash_image(app, packer.KEY)
    raw = packer.ufw(flash, ota, PRODUCT)
    check_package(raw, flash, ota, app)
    review = out/'review-only'; review.mkdir(exist_ok=True)
    path = review/('CHIPTRACK-1.0-REVIEW.fwsc' if args.public else 'CHIPTRACK-r45-REVIEW.fwsc')
    path.write_bytes(raw)
    product, _, digest = installer.load_package(str(path), force=False)
    require(product == PRODUCT and digest == hashlib.sha256(raw).digest(), 'Installer rejected package')
    sha = hashlib.sha256(raw).hexdigest()
    path.with_suffix('.fwsc.sha256').write_text(sha+'  '+path.name+'\n')
    result = {'package':str(path.relative_to(ROOT)), 'identity':PRODUCT, 'loader_identity':LOADER_PRODUCT,
              'hardware_model':'FM-1', 'usb_product':'CHIPTRACK',
              'bytes':len(raw), 'sha256':sha, 'image_sha256':report['image_sha256'],
              'sdk_sha256':upstream.SDK_SHA256, 'flash_image_bytes':len(flash),
              'app_write_begin':0x4000, 'app_write_end_exclusive':0x69000,
              'boot_area_preserved':True, 'data_initialization_included':False,
              'package_round_trip_verified':True, 'loader_round_trip_verified':True,
              'installer_parser_accepts':True, 'hardware_tested':False, 'device_written':False,
              'first_install':'M-Flasher after a verified independent recovery route; not the Echofield installer',
              'blocked_by':['Foreign SHRUB storage needs explicit initialization before project saves',
                            'First hardware boot, DSP load and stack tests are pending']}
    (review/'package-report.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result,indent=2))


if __name__ == '__main__':
    main()
