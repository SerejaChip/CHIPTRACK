import fs from 'node:fs';
const rev=process.env.CT_PUBLIC?'r100':'r45';import assert from 'node:assert/strict';
fs.mkdirSync(`build/publishing/${rev}/screens`,{recursive:true});
const module=await WebAssembly.compile(fs.readFileSync('site/play/chiptrack.wasm'));assert.equal(WebAssembly.Module.imports(module).length,0);
const {exports:e}=await WebAssembly.instantiate(module,{});e._initialize();e.web_init(0);
function blocks(n){let energy=0;for(let i=0;i<n;i++){const p=e.web_render();for(const v of new Float32Array(e.memory.buffer,p,256)){assert(Number.isFinite(v)&&Math.abs(v)<=1);energy+=v*v;}}return energy;}
function input(k,i,v){e.web_control(k,i,v);blocks(4);}
function tap(i){input(0,i,1);input(0,i,0);blocks(140);}
function chord(a,b){input(0,a,1);input(0,b,1);input(0,b,0);input(0,a,0);blocks(140);}
function screen(name){blocks(400);const p=new Uint16Array(e.memory.buffer,e.web_screen(),57600),rgb=Buffer.alloc(172800);for(let i=0;i<p.length;i++){rgb[i*3]=((p[i]>>11)&31)*255/31;rgb[i*3+1]=((p[i]>>5)&63)*255/63;rgb[i*3+2]=(p[i]&31)*255/31;}fs.writeFileSync(`build/publishing/${rev}/screens/`+name+'.ppm',Buffer.concat([Buffer.from('P6\n240 240\n255\n'),rgb]));}
blocks(4000);assert.equal(e.web_page(),4);screen('live');
for(const [source,name]of [[81,'LEAD 9 ARPO'],[82,'LEAD 10 GALAXY'],[83,'LEAD 11 PWM']]){const p=e.web_preset_name(source),mem=new Uint8Array(e.memory.buffer,p,33);assert.equal(new TextDecoder().decode(mem.subarray(0,mem.indexOf(0))),name);}
input(1,7,1);assert(blocks(200)>0.01);input(1,7,0);blocks(1200);assert(blocks(20)<.001);tap(11);assert.equal(e.web_page(),10);screen('presets');tap(11);tap(8);assert.equal(e.web_page(),0);screen('song');
tap(7);chord(7,1);assert.equal(e.web_page(),1);screen('chain');tap(7);chord(7,1);assert.equal(e.web_page(),2);tap(7);screen('phrase');chord(7,1);assert.equal(e.web_page(),3);screen('instr');tap(4);screen('env');tap(8);tap(2);assert.equal(e.web_page(),6);screen('settings');
tap(8);chord(8,9);assert.equal(e.web_page(),7);tap(9);input(2,2,1);tap(9);assert.equal(e.web_saved_projects(),1);screen('files');const flash=new Uint8Array(e.memory.buffer,e.web_flash(),e.web_flash_size()).slice();e.web_init(1);blocks(800);assert.equal(e.web_saved_projects(),1);assert.deepEqual(new Uint8Array(e.memory.buffer,e.web_flash(),e.web_flash_size()),flash);
fs.writeFileSync(`build/publishing/${rev}/wasm-qa.json`,JSON.stringify({production_engine:true,imports:[],names:true,audio_finite:true,note_on_and_release:true,navigation:true,project_save_and_reboot:true,flash_bytes:flash.length,screens:fs.readdirSync(`build/publishing/${rev}/screens`)},null,2));console.log('PASS actual WASM: renamed factory presets, audio/note release, panel navigation, save and restart persistence');
