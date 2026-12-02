import assert from 'node:assert/strict';
import fs from 'node:fs';
import {CHIPTRACKInput} from './site/play/fm1-controller.js';
const events=[],forward=[];let resets=0;
const p=new CHIPTRACKInput({onControl:(...e)=>events.push(e),onMIDI:m=>forward.push(m),onReset:()=>resets++});
p.configure('Generic keyboard');p.receive([0x90,60,100]);assert.deepEqual(forward.pop(),[0x90,60,100]);
p.receive([0xbf,118,49]);assert.equal(resets,1);assert(p.native);
for(let i=0;i<14;i++){p.receive([0xbf,20+i,127]);assert.deepEqual(events.pop(),[0,i,1]);p.receive([0xbf,20+i,127]);assert.equal(events.length,0);p.receive([0xbf,20+i,0]);assert.deepEqual(events.pop(),[0,i,0]);}
for(let i=0;i<27;i++){p.receive([0xbf,80+i,127]);assert.deepEqual(events.pop(),[1,i,1]);p.receive([0x90,53+i,100]);assert.equal(forward.length,0);p.receive([0xbf,80+i,0]);assert.deepEqual(events.pop(),[1,i,0]);p.receive([0x80,53+i,0]);assert.equal(forward.length,0);}
for(let i=0;i<7;i++){p.receive([0xbf,40+i,1]);assert.deepEqual(events.pop(),[2,i,1]);p.receive([0xbf,40+i,127]);assert.deepEqual(events.pop(),[2,i,-1]);}
p.receive([0xbf,7,127]);assert.deepEqual(events.pop(),[3,0,1023]);
p.receive([0xbf,26,127]);p.receive([0xbf,87,127]);events.length=0;p.reset();assert.deepEqual(events,[[0,6,0],[1,7,0]]);events.length=0;
// Real sender output, including 10,000 stalled input snapshots and recovery.
const wire=JSON.parse(fs.readFileSync('qa/controller-wire.json'));const held=new Set();
const receiver=new CHIPTRACKInput({onControl:(kind,i,value)=>{if(kind<2){value?held.add(`${kind}:${i}`):held.delete(`${kind}:${i}`);}},onMIDI:()=>{}});
for(const packet of wire)receiver.receive([(packet>>>8)&255,(packet>>>16)&255,packet>>>24]);
assert.deepEqual([...held],['1:2']);receiver.reset();assert.equal(held.size,0);
// Full browser C input path: HOME, notes, octave button and release.
const {exports:e}=await WebAssembly.instantiate(await WebAssembly.compile(fs.readFileSync('site/play/chiptrack.wasm')),{});e._initialize();e.web_init(0);
function render(n){let energy=0;for(let i=0;i<n;i++){const ptr=e.web_render();for(const f of new Float32Array(e.memory.buffer,ptr,256))energy+=f*f;}return energy;}
render(4000);let forwarded=0;
const engine=new CHIPTRACKInput({onControl:(...a)=>e.web_control(...a),onMIDI:()=>forwarded++});engine.configure('CHIPTRACK');
engine.receive([0xbf,28,127]);engine.receive([0xbf,28,0]);assert.equal(e.web_page(),0);
engine.receive([0xbf,87,127]);engine.receive([0x90,60,100]);assert(render(80)>.01);assert.equal(forwarded,0);
engine.receive([0xbf,87,0]);engine.receive([0x80,60,0]);render(1600);assert(render(20)<.001);
engine.receive([0xbf,26,127]);engine.receive([0xbf,21,127]);engine.receive([0xbf,21,0]);engine.receive([0xbf,26,0]);
engine.receive([0xbf,87,127]);render(30);engine.reset();render(1600);assert(render(20)<.001);
fs.writeFileSync('qa/native-controller-qa.json',JSON.stringify({firmware:'1.0',native_packet_count:wire.length,all_buttons:14,all_keys:27,all_encoders:7,master:true,no_duplicate_notes:true,generic_midi_preserved:true,queue_stall_recovery:true,wasm_home_note_release:true,hardware_tested:false},null,2));
console.log('PASS native MIDI wire -> browser profile, all controls, no duplicate notes, production WASM');
