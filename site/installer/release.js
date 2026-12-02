// CHIPTRACK 1.0. Updated empty-cell knob entry, 2 December 2026.
import {productOf,logicalImage,checkUfw,ufwEntries,sha256hex} from './vendor/fm1pkg.js';
export const RELEASE=Object.freeze({version:'1.0',product:'FM-1_731000100',loader:'ota-FM-1_731000100',size:439136,sha256:'798b08661c4d1039ffe972b7ffcdb444aa5398d71dee35f0e266a39431ee2bf9',file:new URL('../downloads/CHIPTRACK-1.0.fwsc',import.meta.url)});
export async function verifyPackage(raw){
 if(raw.byteLength!==RELEASE.size)throw Error('The download is incomplete or is not the 1.0 package. Nothing was sent.');
 if(await sha256hex(raw)!==RELEASE.sha256)throw Error('Firmware checksum mismatch. Nothing was sent. Reload the page and try again.');
 if(productOf(raw)!==RELEASE.product)throw Error('Wrong firmware identity. Nothing was sent.');
 const image=logicalImage(raw);checkUfw(image);const entries=ufwEntries(image);
 if(entries[0]?.len!==0x69000||!entries[100]?.len||Object.keys(entries).length!==2)throw Error('Unexpected firmware layout. Nothing was sent.');
 return {image,sha256:await sha256hex(image)};
}
export function checkIdentity(id){
 if(!id)throw Error('No FM-1 response. Start it normally, close other MIDI apps and try again.');
 if(id.text===RELEASE.loader)return 'resume';
 if(/^ota-/i.test(id.model))throw Error('This is a different update loader. Reboot into normal firmware. Do not use REC mode for this browser installer.');
 if(id.model!=='FM-1'||id.open)throw Error('This firmware cannot be updated here. Use the download with M-Flasher and its documented installation procedure.');
 return 'install';
}
