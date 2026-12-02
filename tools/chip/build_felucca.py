#!/usr/bin/env python3
"""Build the separate no-radio PI32 port. Never connects to or writes an FM1.

Requires the native pi32v2-llvm toolchain and Pillow for the upstream font header
(its faces are discarded; system pages use CHIPTRACK's existing ZERO face).
"""
import argparse, concurrent.futures, hashlib, json, os, re, subprocess, sys
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--toolchain',required=True,type=Path)
    p.add_argument('--jobs',type=int,default=4)
    p.add_argument('--public',action='store_true',help='public build with original pixel font and licensed 808/909 banks')
    a=p.parse_args();tc=a.toolchain.resolve();base=ROOT/'third_party/fm1-base';port=ROOT/'ports/fm1-base'
    out=ROOT/('build/fm1-base-public' if a.public else 'build/fm1-base');gen=out/'generated';gen.mkdir(parents=True,exist_ok=True)
    def run(args):
        r=subprocess.run([str(x) for x in args],cwd=ROOT,capture_output=True,text=True)
        if r.returncode:raise RuntimeError(' '.join(map(str,args))+'\n'+r.stdout+r.stderr)
        return r.stdout
    print(run([tc/'bin/clang','--version']).splitlines()[0],flush=True)
    if not (gen/'felucca_font.h').exists():
        env=dict(os.environ,X0X_FONTSET='terminus')
        subprocess.run([sys.executable,str(base/'tools/gen_font.py'),str(gen/'felucca_font.h')],env=env,check=True)
    # Core, not an invented application vocabulary. This header belongs to the
    # base screen reader and is generated with its existing template dictionary.
    run([sys.executable,base/'tools/gen_words.py',base/'template/words.tsv',gen/'words',gen/'ann_words.h'])
    common=['-mcpu=ac791n','-ffreestanding','-fno-builtin','-ffunction-sections','-fdata-sections','-ffp-contract=off','-fstack-usage',
            '-DCT_FELUCCA=1','-DFM1B_HEADPHONES=1','-DFM1B_LCD_PANEL=1','-DFM1B_MIDI_STAMP=1','-DFM1B_USB_HOST=1','-DFM1B_BLE=0','-DFM1B_WIFI=0','-DFM1B_CPU2=0','-DFM1B_UAC=1','-DFM1B_UAC_OUT=1',
            '-DFELUCCA_ID="FM-1_731000045"','-DFELUCCA_USB_PRODUCT="CHIPTRACK"',
            '-Wno-unused-function','-Wno-incompatible-library-redeclaration']
    if a.public:
        common=[x.replace('731000045','731000100') for x in common]+['-DCT_PUBLIC_ASSETS=1','-DCT_USB_CONTROLLER=1']
    core_inc=[port/'compat',ROOT/'app/chip',base/'include']
    base_inc=[base/'bsp/chip',base/'bsp/boards/fm1',base/'device',base/'include',base/'lib',port,gen,port/'compat',ROOT/'app/chip']
    def inc(paths):return [x for path in paths for x in ['-I',str(path)]]
    jobs=[];objs=[]
    for name in ['crt0','fm1_vec','fm1_isr']:
        obj=out/(name+'.o');objs.append(obj);jobs.append([tc/'bin/clang','-mcpu=ac791n','-c',base/'bsp/chip'/(name+'.S'),'-o',obj])
    obj=out/'unity.o';objs.append(obj)
    jobs.append([tc/'bin/clang',*common,'-Oz',*inc(base_inc),'-c',base/'device/unity.c','-o',obj])
    for src in sorted((ROOT/'app/chip').glob('*.c')):
        obj=out/('chip_'+src.stem+'.o');objs.append(obj)
        jobs.append([tc/'bin/clang',*common,'-O2',*inc(core_inc),'-c',src,'-o',obj])
    with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
        for _ in pool.map(run,jobs):pass
    builtins=next(tc.glob('lib/clang/*/lib/pi32v2/libclang_rt.builtins.a'))
    elf=out/'CHIPTRACK.elf';mapfile=out/'CHIPTRACK.map'
    run([tc/'bin/ld.lld','--gc-sections','-e','_start','-T',base/'device/app_packed.ld',*objs,builtins,'-Map='+str(mapfile),'-o',elf])
    symbols=run([tc/'bin/llvm-nm','--defined-only',elf]);(out/'symbols.txt').write_text(symbols)
    syms={m[2]:int(m[0],16) for line in symbols.splitlines() if len(m:=line.split())==3}
    required=['_start','app_render','app_sysex','chip_audio','chip_panel_control',
              'ct_render','app_local_output','hp_st','LCD_SEQ','chip_store','chip_bundle_store','fm1_flash_write',('rom_kit_data' if a.public else 'kit_bytes'),'ct_native_tiles']
    if any(name not in syms for name in required):raise RuntimeError('Missing required runtime symbol')
    if syms['_start']!=0x02000120:raise RuntimeError('Wrong entry address')
    sized=run([tc/'bin/llvm-nm','-S','--defined-only',elf])
    lcd_size=next(int(v[1],16) for line in sized.splitlines() if len(v:=line.split())==4 and v[3]=='LCD_SEQ')
    if lcd_size!=84:raise RuntimeError('FM1 panel initialization missing or changed; review its registers')
    if run([tc/'bin/llvm-nm','--undefined-only',elf]).strip():raise RuntimeError('Unresolved runtime symbols')
    rt=run([tc/'bin/llvm-objdump','-d','--section=.ram_text',elf]);(out/'ramtext.dis').write_text(rt)
    if re.search(r'\bcall\b',rt):raise RuntimeError('Flash-off RAM driver contains a call')
    if any(n.startswith(('FONT_','ble_ll_','rf_init','btstack_')) for n in syms):raise RuntimeError('Unexpected font/radio bank')
    image=bytearray();sections={}
    for name,load in [('.text',0x02000120),('.ram_text',syms['_rt_load']),('.data',syms['_data_load'])]:
        path=out/(name[1:]+'.bin');run([tc/'bin/llvm-objcopy','-O','binary','-j',name,elf,path]);data=path.read_bytes()
        at=load-0x02000120
        if at<len(image):raise RuntimeError('Overlapping load sections')
        image.extend(b'\xff'*(at-len(image)));image.extend(data);sections[name]=len(data)
    (out/'CHIPTRACK.app.bin').write_bytes(image)
    if image[:4]!=bytes.fromhex('04818000'):raise RuntimeError('Wrong entry stub')
    # Compile the matching RAM updater, but do not package/flash a device image.
    ldr=out/'loader';ldr.mkdir(exist_ok=True)
    for name,source in [('crt0',base/'bsp/loader/crt0_ldr.S'),('loader',base/'bsp/loader/loader.c')]:
        run([tc/'bin/clang',*common,'-Os',*inc([base/'bsp/chip',base/'bsp/boards/fm1']),'-c',source,'-o',ldr/(name+'.o')])
    lelf=ldr/'loader.elf'
    run([tc/'bin/ld.lld','--gc-sections','-e','_start','-T',base/'bsp/loader/loader.ld',ldr/'crt0.o',ldr/'loader.o',builtins,'-o',lelf])
    run([tc/'bin/llvm-objcopy','-O','binary','-j','.text',lelf,ldr/'loader.bin'])
    ls=run([tc/'bin/llvm-nm','--defined-only',lelf]);loader_syms={m[2]:int(m[0],16) for line in ls.splitlines() if len(m:=line.split())==3}
    if loader_syms['_start']!=0x01c0a800 or loader_syms['_bss_end']>0x01c1e800:raise RuntimeError('Loader RAM bounds failed')
    capacity=0x63fbc;spare=syms['_sram_end']-syms['_pool_end']
    report={'target':'pi32v2/ac791n','compiler':run([tc/'bin/clang','--version']).splitlines()[0],
        'bluetooth':False,'wifi':False,'headphone_detection':True,'speaker_downmix':'(L+R)/2; headphones and USB stereo',
              'public_assets':a.public,'identity':'FM-1_731000100' if a.public else 'FM-1_731000045',
              'lcd_panel_sequence_bytes':lcd_size,'sections':sections,'image_bytes':len(image),'image_limit':capacity,
        'flash_spare_bytes':capacity-len(image),'sram_static_bytes':syms['_pool_end']-syms['_sram_start'],
        'sram_spare_bytes':spare,'sram_required_spare':8192,'project_blocks':191,'block_bytes':512,
        'project_arenas_bytes':204800,'preset_slots':16,'preset_arenas_bytes':262144,
        'data_start':0x69000,'data_end':0xde000,'image_sha256':hashlib.sha256(image).hexdigest(),
        'loader_bytes':(ldr/'loader.bin').stat().st_size,'entry_checked':True,'ram_driver_has_no_calls':True,
        'required_symbols_checked':True,'extra_font_bank_linked':False,
        'hardware_tested':False,'flash_fit':len(image)<=capacity,'ram_fit':spare>=8192,
        'package_created':False,'device_written':False}
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    if len(image)>capacity or spare<8192:raise SystemExit('Memory budget failed; no installation package made.')
if __name__=='__main__':main()
