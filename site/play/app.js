import {setupMIDI} from './midi-ui.js?v=20261202grid1';
import {t,setMessage,translateAttributes} from '../i18n.js?v=20261202grid1';
import {pixelLabel} from '../pixel-font.js';
const $=s=>document.querySelector(s), canvas=$('#lcd'), ctx=canvas.getContext('2d'),image=ctx.createImageData(240,240);let ac,node,ready=false,locked=new Set(),pressed=new Set(),keyDown=new Set(),muted=false,masterValue=800;
const status=(s,values)=>{const el=$('#status');el.hidden=!s;setMessage(el,s||'',values);};
ctx.fillStyle='#F5A000';ctx.fillRect(0,0,240,240);ctx.fillStyle='#211800';ctx.font='bold 22px monospace';ctx.fillText('CHIPTRACK',20,104);ctx.font='12px monospace';ctx.fillText('PRESS SWITCH ON',20,132);
const names=['OCT−','OCT+','FX','SEL','ENV','LFO','EDIT','GLO','HOME','SAVE','ARP','SEQ','PLAY','REC'];
function send(kind,index,value){if(node&&ready)node.port.postMessage({type:'control',kind,index,value});}
const physicalButtons=new Set(),physicalKeys=new Set(),pointerKeys=new Set(),knobFeedback=new Map();
function buttonState(i){send(0,i,locked.has(i)||pressed.has(i)||physicalButtons.has(i)?1:0);}
function keyState(i){const held=pointerKeys.has(i)||physicalKeys.has(i)||keyDown.has(codes[i-7]);send(1,i,held?1:0);document.querySelector(`[data-key="${i}"]`)?.classList.toggle('held',held);}
for(let i=0;i<14;i++){const wrap=document.createElement('div');wrap.className='button-unit';wrap.innerHTML=`<button class="hw-button" data-button="${i}" aria-label="${names[i]}">${pixelLabel(names[i])}</button><button class="latch" aria-label="Latch ${names[i]}" data-i18n-aria-label="Latch {button}" data-i18n-values='${JSON.stringify({button:names[i]})}' aria-pressed="false" title="Latch for a shortcut" data-i18n-title="Latch for a shortcut">◇</button>`;$(i<2?'#octave-buttons':'#buttons').append(wrap);const b=wrap.firstChild,l=wrap.lastChild;
 b.addEventListener('pointerdown',e=>{e.preventDefault();b.setPointerCapture(e.pointerId);pressed.add(i);buttonState(i);});const up=()=>{pressed.delete(i);buttonState(i);};b.addEventListener('pointerup',up);b.addEventListener('pointercancel',up);b.addEventListener('keydown',e=>{if((e.code==='Space'||e.code==='Enter')&&!e.repeat){e.preventDefault();pressed.add(i);buttonState(i);}});b.addEventListener('keyup',e=>{if(e.code==='Space'||e.code==='Enter'){e.preventDefault();up();}});
 l.onclick=()=>{locked.has(i)?locked.delete(i):locked.add(i);l.setAttribute('aria-pressed',locked.has(i));l.textContent=locked.has(i)?'◆':'◇';buttonState(i);};}
const encoders=[['MASTER',7,'left'],['SELECT',0,'left'],['PRESETS',6,'left'],['ALGORITHM',1,'left'],['K1',2,'top'],['K2',3,'top'],['K3',4,'top'],['K4',5,'top']];
for(const [name,id,side]of encoders){
 const el=document.createElement('div');el.className='encoder';el.innerHTML=`<span>${pixelLabel(name)}</span><div class="knob" role="spinbutton" aria-label="${name}" title="Drag to turn. Scroll for a fine adjustment." data-i18n-title="Drag to turn. Scroll for a fine adjustment." tabindex="0" aria-valuenow="0"><i></i></div>`;
 $('#'+side+'-knobs').append(el);const knob=el.querySelector('.knob'),marker=el.querySelector('i');let turn=0,angle=0,remainder=0,drag=null;
 const paint=()=>{marker.style.transform=`rotate(${angle}deg)`;knob.setAttribute('aria-valuenow',id===7?masterValue:turn);};
 const step=(n,visual=true)=>{if(id===7){masterValue=Math.max(0,Math.min(1023,masterValue+n*8));$('#volume').value=masterValue;send(3,0,masterValue);angle=masterValue/1023*270-135;}else{send(2,id,n);turn+=n;if(visual)angle+=n*9;}paint();};
 if(id===7){knob.setAttribute('aria-valuemin','0');knob.setAttribute('aria-valuemax','1023');angle=masterValue/1023*270-135;}
 knobFeedback.set(id,n=>{if(id===7){masterValue=n;$('#volume').value=n;angle=n/1023*270-135;}else{turn+=n;angle+=n*9;}paint();});
 paint();
 knob.addEventListener('wheel',e=>{e.preventDefault();step(e.deltaY>0?1:-1);},{passive:false});
 knob.onkeydown=e=>{if(['ArrowUp','ArrowRight','ArrowDown','ArrowLeft'].includes(e.key)){e.preventDefault();step(['ArrowUp','ArrowRight'].includes(e.key)?1:-1);}};
 knob.onpointerdown=e=>{e.preventDefault();knob.focus();knob.setPointerCapture(e.pointerId);const r=knob.getBoundingClientRect(),cx=r.left+r.width/2,cy=r.top+r.height/2;drag={id:e.pointerId,cx,cy,a:Math.atan2(e.clientY-cy,e.clientX-cx)*180/Math.PI,y:e.clientY,vertical:Math.hypot(e.clientX-cx,e.clientY-cy)<r.width*.22};remainder=0;knob.classList.add('turning');};
 knob.onpointermove=e=>{if(!drag||drag.id!==e.pointerId)return;let delta;if(drag.vertical){delta=(drag.y-e.clientY)*2;drag.y=e.clientY;}else{const a=Math.atan2(e.clientY-drag.cy,e.clientX-drag.cx)*180/Math.PI;delta=((a-drag.a+540)%360)-180;drag.a=a;}
  if(id===7){masterValue=Math.max(0,Math.min(1023,Math.round(masterValue+delta*1023/270)));$('#volume').value=masterValue;send(3,0,masterValue);angle=masterValue/1023*270-135;paint();}
  else{angle+=delta;remainder+=delta;const n=Math.trunc(remainder/9);if(n){remainder-=n*9;step(n,false);}else paint();}
 };
 const release=()=>{drag=null;remainder=0;knob.classList.remove('turning');};knob.onpointerup=release;knob.onpointercancel=release;knob.onlostpointercapture=release;
 if(id===7)$('#volume').addEventListener('input',e=>{masterValue=+e.target.value;angle=masterValue/1023*270-135;paint();});
}
const labels=['F','F♯','G','G♯','A','A♯','B','C','C♯','D','D♯','E'];let whiteColumn=0;for(let i=0;i<27;i++){const note=(53+i)%12;const black=[1,3,6,8,10].includes(note);const b=document.createElement('button');b.className='music-key'+(black?' black':'');if(!black)whiteColumn++;b.style.gridColumn=whiteColumn;b.style.gridRow=1;b.dataset.key=i;b.textContent=labels[i%12]+(Math.floor((53+i)/12)-1);b.setAttribute('data-i18n-aria-label','Note {note}');b.setAttribute('data-i18n-values',JSON.stringify({note:b.textContent}));b.setAttribute('aria-label',t('Note {note}',{note:b.textContent}));$('#keys').append(b);b.onpointerdown=e=>{e.preventDefault();b.setPointerCapture(e.pointerId);pointerKeys.add(i);keyState(i);};const up=()=>{pointerKeys.delete(i);keyState(i);};b.onpointerup=up;b.onpointercancel=up;}
const codes=['KeyA','KeyW','KeyS','KeyE','KeyD','KeyF','KeyT','KeyG','KeyY','KeyH','KeyU','KeyJ','KeyK'];
window.addEventListener('keydown',e=>{if(['INPUT','TEXTAREA','SELECT'].includes(document.activeElement.tagName)||document.activeElement.closest('[data-no-instrument-keys]')||e.repeat)return;const k=codes.indexOf(e.code);if(k>=0){e.preventDefault();keyDown.add(e.code);keyState(k+7);}if(e.code==='Space'&&document.activeElement.tagName!=='BUTTON'){e.preventDefault();send(0,12,1);}if(e.code==='Escape')panic();});window.addEventListener('keyup',e=>{const k=codes.indexOf(e.code);if(k>=0){keyDown.delete(e.code);keyState(k+7);}if(e.code==='Space'&&document.activeElement.tagName!=='BUTTON'){e.preventDefault();send(0,12,0);}});
function panic(){resetMIDI?.();if(node)node.port.postMessage({type:'panic'});pressed.clear();keyDown.clear();locked.clear();pointerKeys.clear();physicalButtons.clear();physicalKeys.clear();document.querySelectorAll('.remote-held').forEach(b=>b.classList.remove('remote-held'));document.querySelectorAll('.latch').forEach(b=>{b.setAttribute('aria-pressed','false');b.textContent='◇';});document.querySelectorAll('.held').forEach(b=>b.classList.remove('held'));}
window.addEventListener('blur',panic);$('#panic').onclick=panic;$('#volume').oninput=e=>{masterValue=+e.target.value;send(3,0,masterValue);};
function database(){return new Promise((resolve,reject)=>{const r=indexedDB.open('chiptrack-r47',1);r.onupgradeneeded=()=>r.result.createObjectStore('flash');r.onsuccess=()=>resolve(r.result);r.onerror=()=>reject(r.error);});}
async function readFlash(){const db=await database();return new Promise((resolve,reject)=>{const r=db.transaction('flash').objectStore('flash').get('current');r.onsuccess=()=>{resolve(r.result);db.close();};r.onerror=()=>{reject(r.error);db.close();};});}
async function storeFlash(bytes){const db=await database();await new Promise((resolve,reject)=>{const tx=db.transaction('flash','readwrite');tx.objectStore('flash').put(bytes,'current');tx.oncomplete=resolve;tx.onerror=()=>reject(tx.error);});db.close();}
function draw(bytes,leds){const pixels=new Uint16Array(bytes);for(let i=0;i<pixels.length;i++){const p=pixels[i];image.data[i*4]=((p>>11)&31)*255/31;image.data[i*4+1]=((p>>5)&63)*255/63;image.data[i*4+2]=(p&31)*255/31;image.data[i*4+3]=255;}ctx.putImageData(image,0,0);for(let i=0;i<14;i++)$(`[data-button="${i}"]`).classList.toggle('lit',!!leds[i]);for(let i=0;i<27;i++){const b=$(`[data-key="${i}"]`);b.classList.toggle('lit',leds[i+14]===1);b.classList.toggle('scale',leds[i+14]===2);}}
$('#start').onclick=async()=>{if(ready){await ac.resume();muted=!muted;node.port.postMessage({type:'mute',value:muted});setMessage($('#audio-toggle'),muted?'Unmute sound':'Mute sound');status();return;}$('#start').disabled=true;status('Loading the instrument…');try{const flash=await readFlash().catch(()=>null);ac=new AudioContext({sampleRate:44100,latencyHint:'interactive'});await ac.resume();const response=await fetch(new URL('chiptrack.wasm?v=20261203volume1',import.meta.url));if(!response.ok)throw Error('Unable to load the engine');const module=await WebAssembly.compile(await response.arrayBuffer());await ac.audioWorklet.addModule(new URL('processor.js',import.meta.url));node=new AudioWorkletNode(ac,'chiptrack',{numberOfInputs:0,numberOfOutputs:1,outputChannelCount:[2]});node.port.onmessage=async({data:m})=>{if(m.type==='ready'){ready=true;send(3,0,masterValue);document.dispatchEvent(new Event('chiptrack:ready'));$('#start').disabled=false;$('#power-overlay').hidden=true;$('#device-surface').inert=false;$('#audio-toggle').hidden=false;setMessage($('#audio-toggle'),'Mute sound');$('#audio-toggle').focus();status();}if(m.type==='screen')draw(m.pixels,m.leds);if(m.type==='storage')storeFlash(m.bytes).catch(()=>status('Browser storage is unavailable. Project changes cannot be saved in this browser.'));if(m.type==='error'){status('Error: {message}',{message:t(m.message)});ready=false;$('#power-overlay').hidden=false;$('#device-surface').inert=true;$('#audio-toggle').hidden=true;$('#start').disabled=false;node.disconnect();ac.close();}};node.connect(ac.destination);node.port.postMessage({type:'init',module,flash});}catch(e){status(String(e));$('#start').disabled=false;}};

$('#audio-toggle').onclick=()=>$('#start').click();

translateAttributes();

// Ordinary MIDI goes directly to the existing C receiver. Panel mappings use
// the same UI controls as the mouse and keep their held states independent.
const midiNotes=new Set();
const resetMIDI=setupMIDI({
 ensureAudio:async()=>{
  if(!ready){
   await new Promise((resolve,reject)=>{
    const done=()=>{clearTimeout(timer);resolve();};
    const timer=setTimeout(()=>{document.removeEventListener('chiptrack:ready',done);reject(Error('Switch on the browser instrument first.'));},15000);
    document.addEventListener('chiptrack:ready',done,{once:true});
    if(!$('#start').disabled)$('#start').click();
   });
  }
  await ac.resume();
  if(muted){muted=false;node.port.postMessage({type:'mute',value:false});setMessage($('#audio-toggle'),'Mute sound');status();}
 },
 onControl:(kind,index,value,mode)=>{
  if(kind===0){value?physicalButtons.add(index):physicalButtons.delete(index);buttonState(index);$(`[data-button="${index}"]`)?.classList.toggle('remote-held',!!value);}
  else if(kind===1){value?physicalKeys.add(index):physicalKeys.delete(index);keyState(index);$(`[data-key="${index}"]`)?.classList.toggle('remote-held',!!value);}
  else {
   if(kind===3&&mode&&mode!=='absolute')value=Math.max(0,Math.min(1023,masterValue+value*8));
   send(kind,index,value);knobFeedback.get(kind===3?7:index)?.(value);
  }
 },
 onMIDI:data=>{
  if(!ready)return;
  node.port.postMessage({type:'midi',data});
  const type=data[0]>>4,channel=data[0]&15,note=data[1],key=`${channel}:${note}`;
  if(type===9&&data[2])midiNotes.add(key);
  if(type===8||type===9&&!data[2])midiNotes.delete(key);
  if(type===11&&[120,123].includes(note))for(const key of midiNotes)if(key.startsWith(`${channel}:`))midiNotes.delete(key);
  if(type===8||type===9||type===11&&[120,123].includes(note))for(let i=0;i<27;i++)$(`[data-key="${i}"]`).classList.toggle('remote-held',[...midiNotes].some(k=>Number(k.split(':')[1])===53+i));
 },
 onReset:()=>{
  if(ready)node.port.postMessage({type:'midi-disconnect'});
  midiNotes.clear();document.querySelectorAll('.remote-held').forEach(b=>b.classList.remove('remote-held'));
 }
});
