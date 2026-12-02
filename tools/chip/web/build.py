#!/usr/bin/env python3
"""Compile the existing production C panel, audio and screens for a browser."""
from pathlib import Path
import argparse,subprocess,json,hashlib
root=Path(__file__).resolve().parents[3]
p=argparse.ArgumentParser();p.add_argument('--sdk',type=Path,required=True);p.add_argument('--public',action='store_true');a=p.parse_args()
rev=100 if a.public else 45
out=root/'site/play';out.mkdir(parents=True,exist_ok=True)
sources=sorted((root/'app/chip').glob('*.c'))+[root/'ports/web/browser.c']
exports=['web_init','web_control','web_midi','web_midi_disconnect','web_render','web_screen','web_lights','web_flash','web_flash_size','web_revision','web_frame_revision','web_page','web_panic','web_saved_projects','web_preset_name']
cmd=[str(a.sdk/'bin/clang'),'--target=wasm32-wasip1','--sysroot='+str(a.sdk/'share/wasi-sysroot'),'-mexec-model=reactor','-O2','-DFM1_HOST_TEST','-DCT_FELUCCA','-ffunction-sections','-fdata-sections','-I'+str(root/'ports/fm1-base/compat'),'-I'+str(root/'app/chip'),'-Wl,--gc-sections','-Wl,-z,stack-size=524288','-Wl,--initial-memory=8388608','-Wl,--max-memory=8388608']
cmd+=['-Wl,--export='+name for name in exports]
if a.public:cmd+=['-DCT_PUBLIC_ASSETS=1']
cmd += [str(f) for f in sources]+['-o',str(out/'chiptrack.wasm')]
subprocess.run(cmd,check=True)
manifest={'revision':rev,'version':'1.0' if a.public else 'r45','public_assets':a.public,'platform':'WebAssembly browser port of production C; not hardware emulation','sources':{str(f.relative_to(root)):hashlib.sha256(f.read_bytes()).hexdigest() for f in sources},'sha256':hashlib.sha256((out/'chiptrack.wasm').read_bytes()).hexdigest()}
(root/f'build/publishing/r{rev}').mkdir(parents=True,exist_ok=True)
(root/f'build/publishing/r{rev}/wasm-build.json').write_text(json.dumps(manifest,indent=2)+'\n');print('Built',out/'chiptrack.wasm',(out/'chiptrack.wasm').stat().st_size)
