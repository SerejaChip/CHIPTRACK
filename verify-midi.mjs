import assert from 'node:assert/strict';
import fs from 'node:fs';
import {MIDIInput,MIDILearn,midiMessage,requestInputAccess} from './site/play/fm1-controller.js';
let requested;await requestInputAccess({requestMIDIAccess:o=>{requested=o;return Promise.resolve();}});assert.deepEqual(requested,{sysex:false});
class Port extends EventTarget{
 constructor(name='Factory / other firmware'){super();this.id='arbitrary-input';this.name=name;this.state='connected';this.opened=0;this.closed=0;}
 async open(){this.opened++;}async close(){this.closed++;}
 message(data){const event=new Event('midimessage');event.data=Uint8Array.from(data);this.dispatchEvent(event);}
 unplug(){this.state='disconnected';this.dispatchEvent(new Event('statechange'));}
}
fs.mkdirSync('qa',{recursive:true});
const messages=[];let reset=0,disconnected=0;
const input=new MIDIInput({onMessage:m=>messages.push(m),onReset:()=>reset++,onDisconnect:()=>disconnected++});
const a=new Port();await input.connect(a);assert(input.connected);assert.equal(a.opened,1);
for(const m of [[0x90,60,100],[0x90,60,0],[0x8f,127,0],[0xb0,64,127],[0xbf,123,0],[0xf8],[0xfa],[0xf2,1,0]]){a.message(m);assert.deepEqual(messages.at(-1),m);}
const length=messages.length;for(const m of [[0xf0,1,0xf7],[0xfe],[0x70,3,2],[0x90,1],[0x90,128,1]])a.message(m);assert.equal(messages.length,length);
const b=new Port('Another vendor');await input.connect(b);a.message([0x90,60,100]);assert.equal(messages.length,length);b.message([0x90,60,100]);assert.equal(messages.length,length+1);assert.equal(a.closed,1);
b.unplug();assert(!input.connected);assert.equal(disconnected,1);assert(reset>=3);assert.equal(b.closed,1);
// No output port, MIDI send method, identity reply or firmware check exists.
const controls=[],notes=[];let changed;
const learn=new MIDILearn({onControl:(...x)=>controls.push(x),onMIDI:m=>notes.push(m),onChange:m=>changed=m});
learn.receive([0x95,12,90]);assert.deepEqual(notes.pop(),[0x95,12,90]);
learn.learn('encoder-2','absolute');learn.receive([0xb0,21,60]);assert.equal(changed.number,21);assert.equal(controls.length,0);
learn.receive([0xb0,21,62]);assert.deepEqual(controls.pop().slice(0,3),[2,2,2]);learn.receive([0xb0,21,61]);assert.equal(controls.pop()[2],-1);
learn.receive([0xb1,21,64]);assert.deepEqual(notes.pop(),[0xb1,21,64]);
learn.learn('encoder-3','relative');learn.receive([0xb0,22,1]);learn.receive([0xb0,22,127]);assert.equal(controls.pop()[2],-1);
learn.learn('encoder-4','offset');learn.receive([0xb0,23,65]);learn.receive([0xb0,23,65]);assert.equal(controls.pop()[2],1);learn.receive([0xb0,23,63]);assert.equal(controls.pop()[2],-1);
learn.learn('button-4','absolute');learn.receive([0xb2,24,127]);learn.receive([0xb2,24,0]);assert.equal(controls.length,0);learn.receive([0xb2,24,127]);assert.deepEqual(controls.pop(),[0,4,1]);learn.reset();assert.deepEqual(controls.pop(),[0,4,0]);
learn.learn('button-5','button');learn.receive([0x99,35,127]);learn.receive([0x99,35,0]);learn.receive([0x99,35,90]);assert.deepEqual(controls.pop(),[0,5,1]);learn.receive([0x89,35,0]);assert.deepEqual(controls.pop(),[0,5,0]);
learn.learn('master','absolute');learn.receive([0xb0,7,100]);learn.receive([0xb0,7,127]);assert.deepEqual(controls.pop(),[3,0,1023]);
const saved=JSON.parse(JSON.stringify(learn.mappings));learn.load([...saved,{target:'bad',type:'cc',number:10,channel:0,mode:'absolute'}]);assert.deepEqual(learn.mappings,saved);
learn.receive([0xb0,21,120]);assert.equal(controls.length,0); // Fresh absolute baseline, no jump after reconnect.
learn.learn('button-0','button');learn.receive([0xb0,64,127]);assert(learn.learning);assert.deepEqual(notes.pop(),[0xb0,64,127]);learn.cancel();learn.forget('button-5');assert(!learn.mappings.some(m=>m.target==='button-5'));
assert.equal(midiMessage([0x90,60,300]),null);

const mod=await WebAssembly.compile(fs.readFileSync('site/play/chiptrack.wasm'));
const {exports:e}=await WebAssembly.instantiate(mod,{});e._initialize();e.web_init(0);
function render(n){let energy=0,peak=0;for(let j=0;j<n;j++){const p=e.web_render();for(const v of new Float32Array(e.memory.buffer,p,256)){assert(Number.isFinite(v)&&Math.abs(v)<=1);energy+=v*v;peak=Math.max(peak,Math.abs(v));}}return energy;}
const midi=(s,a=0,b=0)=>e.web_midi(s,a,b);
render(4000);
for(const note of [24,60,96]){midi(0x90,note,110);assert(render(120)>0.01,`note ${note} sounds`);midi(0x90,note,0);render(1600);assert(render(30)<.001,`note ${note} released`);}
midi(0xb0,64,127);midi(0x90,60,110);render(40);midi(0x80,60,0);assert(render(160)>0.01);midi(0xb0,64,0);render(1600);assert(render(30)<.001);
midi(0x9f,70,127);assert(render(80)>.01);e.web_midi_disconnect();render(1600);assert(render(30)<.001);
// MIDI disconnect leaves a held mouse/physical-panel key alone.
e.web_control(1,7,1);render(30);e.web_midi_disconnect();assert(render(80)>.01);e.web_control(1,7,0);render(1600);assert(render(30)<.001);
fs.writeFileSync('qa/midi-qa.json',JSON.stringify({input_only:true,sysex:false,no_identity_or_version_gate:true,arbitrary_port_name:true,hotplug_and_switch:true,learn_cc_and_notes:true,learn_relative_modes:true,wasm_notes_24_60_96:true,sustain:true,all_channels:true,disconnect_releases:true,mouse_held_survives_disconnect:true},null,2));
console.log('PASS MIDI input without outputs/identity, MIDI Learn, real WASM notes/range, sustain and disconnect');
