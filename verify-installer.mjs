import fs from 'node:fs';import assert from 'node:assert/strict';import {webcrypto} from 'node:crypto';globalThis.crypto??=webcrypto;
import {RELEASE,verifyPackage,checkIdentity} from './site/installer/release.js';
import {logicalImage,checkUfw} from './site/installer/vendor/fm1pkg.js';
const raw=new Uint8Array(fs.readFileSync(RELEASE.file));const p=await verifyPackage(raw);assert(p.image.length===raw.length-20);assert.match(p.sha256,/^[0-9a-f]{64}$/);
await assert.rejects(()=>verifyPackage(raw.slice(0,-1)),/incomplete/);const bad=raw.slice();bad[10000]^=1;await assert.rejects(()=>verifyPackage(bad),/checksum mismatch/);assert.throws(()=>checkUfw(logicalImage(bad)),/checksum/);
assert.equal(checkIdentity({text:RELEASE.product,model:'FM-1'}),'install');assert.equal(checkIdentity({text:RELEASE.loader,model:'ota-FM-1'}),'resume');assert.equal(checkIdentity({text:'FM-1_015',model:'FM-1'}),'install');
for(const id of [null,{text:'ota-FM-1_015',model:'ota-FM-1'},{text:'ota-FM-1_731000046',model:'ota-FM-1'},{text:'PERF-1_100',model:'PERF-1'},{text:'FM-1_8000014',model:'FM-1',open:true}])assert.throws(()=>checkIdentity(id));
fs.writeFileSync('qa/installer-preflight.json',JSON.stringify({valid_package:true,sha256:RELEASE.sha256,corruption_rejected:true,truncation_rejected:true,parts_crc_verified:true,wrong_model_rejected:true,foreign_loader_rejected:true,matching_resume_only:true,hardware_browser_flash_performed:false},null,2));console.log('PASS package, corruption, truncation, model and loader guards');
