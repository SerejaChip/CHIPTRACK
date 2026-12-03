import assert from 'node:assert/strict';
import fs from 'node:fs';

const module = await WebAssembly.compile(fs.readFileSync('site/play/chiptrack.wasm'));
async function engine(level) {
  const {exports: e} = await WebAssembly.instantiate(module, {});
  e._initialize();
  e.web_init(0);
  e.web_control(3, 0, level);
  for (let i = 0; i < 4000; i++) e.web_render();
  return e;
}
function render(e, blocks) {
  const samples = new Float32Array(blocks * 256);
  for (let i = 0; i < blocks; i++) {
    samples.set(new Float32Array(e.memory.buffer, e.web_render(), 256), i * 256);
  }
  return samples;
}
const rms = samples => Math.sqrt(samples.reduce((sum, v) => sum + v * v, 0) / samples.length);

// Render the same held note at each master setting, after the gain settles.
const levels = [1023, 512, 128, 0];
const measured = [];
for (const level of levels) {
  const e = await engine(level);
  e.web_control(1, 7, 1);
  const samples = render(e, 100);
  assert(samples.every(v => Number.isFinite(v) && Math.abs(v) <= 1));
  measured.push({master: level, rms: rms(samples)});
}
assert(measured[0].rms > 0.001, 'held note must sound at full volume');
assert(measured[1].rms / measured[0].rms > 0.49 && measured[1].rms / measured[0].rms < 0.52);
assert(measured[2].rms / measured[0].rms > 0.12 && measured[2].rms / measured[0].rms < 0.14);
assert.equal(measured[3].rms, 0, 'zero before startup must remain silent');

// Muting a held note must silence both channels; raising master resumes it.
const e = await engine(1023);
e.web_control(1, 7, 1);
assert(rms(render(e, 30)) > 0.001);
e.web_control(3, 0, 0);
render(e, 20);
assert.equal(rms(render(e, 30)), 0);
e.web_control(3, 0, 1023);
render(e, 20);
assert(rms(render(e, 30)) > 0.001);
e.web_control(1, 7, 0);
render(e, 1600);
assert(rms(render(e, 20)) < 0.001);

console.log(JSON.stringify({volume_rms: measured, held_note_mute_and_resume: true, release: true}, null, 2));
