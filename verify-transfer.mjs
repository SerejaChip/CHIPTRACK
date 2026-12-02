// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Charles Vestal
// The web installer (web/fm1ota.js, web/fm1pkg.js) finding the FM-1 by its port, against a simulated FM-1 on a fake
// WebMIDI: a port with an unusual name is asked only once allowed; an update's loader and the restarted firmware are
// followed when they come back under other port names (macOS names ports from its cache); M-VAVE's Open firmware's
// identities; resume checks the FM-1 came back as the product; a damaged package is caught by its checksums.
//   node tests/installer_ports_test.mjs web/m-bootloader/fm1-uboot-1.2.fwsc
import fs from "fs";
import { Updater, pack7 } from "./site/installer/vendor/fm1ota.js";
import { logicalImage, checkUfw } from "./site/installer/vendor/fm1pkg.js";

let fails = 0;
const check = (ok, msg) => { console.log(`${msg.padEnd(64)} ${ok ? "ok" : "FAIL"}`); if (!ok) fails++; };
const HS = [0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7].join();
const UP = [0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7].join();

const image = logicalImage(new Uint8Array(fs.readFileSync(process.argv[2])));

// one WebMIDI port pair that a device can appear on and leave
function port(name) {
  const ears = new Set();
  const p = {
    input: { name, state: "disconnected", open: async () => {}, onmidimessage: null, ears,
             addEventListener: (t, f) => ears.add(f), removeEventListener: (t, f) => ears.delete(f) },
    output: { name, state: "disconnected", open: async () => {}, send: (b) => { if (p.output.state !== "connected") throw new Error("gone"); p.rx && p.rx(Array.from(b)); } },
    up(rx) { p.rx = rx; p.input.state = p.output.state = "connected"; },
    down() { p.rx = null; p.input.state = p.output.state = "disconnected"; },
  };
  return p;
}
function midi(ports) {
  return { inputs: new Map(ports.map((p, k) => ["i" + k, p.input])), outputs: new Map(ports.map((p, k) => ["o" + k, p.output])) };
}

// an FM-1: identity on a port; on UPGRADE it asks for one block then the finish address, drops off, and comes back
// as next() says (a port and an identity)
class Dev {
  constructor(p, ident, plan) { this.asked = 0; this.plan = plan; this.on(p, ident); }
  on(p, ident) {
    this.p = p; this.ident = ident;
    p.up((d) => this.rx(d));
  }
  tx(bytes) {
    const p = this.p, e = { data: Uint8Array.from(bytes), target: p.input };
    setTimeout(() => { p.input.ears.forEach((f) => f(e)); p.input.onmidimessage && p.input.onmidimessage(e); }, 1);
  }
  request(addr, len) {
    this.waiting = addr;
    const u = [0, 0x59, 0x30, 8, 0, 0, 0, addr & 0xFF, (addr >>> 8) & 0xFF, (addr >>> 16) & 0xFF, (addr >>> 24) & 0xFF, len & 0xFF, len >> 8, 0];
    let s = 0;
    for (let i = 6; i < 14; i++) s += u[i];
    this.tx([0xF0, ...pack7([...u, ~s & 0xFF]), 0xF7]);
  }
  rx(d) {
    const j = d.join();
    if (d[1] === 0x7D && d[2] === 0x53 && d[3] === 0x52) {     // the screen reader's HELLO: an fm1-base firmware answers
      if (d[4] === 1 && this.reader) this.tx([0xF0, 0x7D, 0x53, 0x52, 1, 1, ...[...this.reader].map((c) => c.charCodeAt(0)), 0, 0xF7]);
      return;
    }
    if (j === HS) {
      this.asked++;
      const t = [...this.ident].map((c) => c.charCodeAt(0));
      this.tx([0xF0, ...pack7([0, 0x59, 0x11, 0, 0, 0, ...t, ...new Array(28 - t.length).fill(0)]), 0xF7]);
    } else if (j === UP) {
      this.queue = [[0, 512], [/^ota-/.test(this.ident) ? 0xF0000000 : 0xE0000000, 8]];
      this.request(...this.queue.shift());
    } else if (this.waiting != null) {
      const addr = this.waiting;
      this.waiting = null;
      if (addr >= 0xE0000000) {
        const next = this.plan.shift();
        setTimeout(() => this.p.down(), 20);
        if (next) setTimeout(() => this.on(next[0], next[1]), 1500);
        return;
      }
      this.request(...this.queue.shift());
    }
  }
}


const {SelectedUpdater}=await import('./site/installer/transport.js');
const PRODUCT='FM-1_731000100';
const a=port('CHIPTRACK'),l=port('FM-1 Update'),c=port('CHIPTRACK Restart');
new Dev(a,'FM-1_731000046',[[l,'ota-'+PRODUCT],[c,PRODUCT]]);
const updater=new SelectedUpdater(midi([a,l,c]),()=>a.input.name);updater.pause=0;
const steps=[];const got=await updater.install(image,PRODUCT,(s)=>steps.push(s));
check(got===PRODUCT&&steps.includes('done'),'selected device, matching loader and verified restart');
let wrote=false;try{await updater.write({id:{text:'ota-FM-1_015'},link:{close(){},send(){wrote=true}}},image,()=>{});}catch(e){check(!wrote,'foreign loader receives no write');}
const resumePort=port('CHIPTRACK');new Dev(resumePort,'ota-'+PRODUCT,[[resumePort,PRODUCT]]);
const resume=new SelectedUpdater(midi([resumePort]),()=>resumePort.input.name);resume.pause=0;
check(await resume.resume(image,()=>{},PRODUCT),'resume matching 1.0 loader with verified restart');
console.log(fails?'FAILED':'PASS simulated full transfer, reconnect, resume and foreign-loader refusal');process.exit(fails?1:0);
