import {t,setMessage} from '../i18n.js?v=20261202grid1';
import {SelectedUpdater} from './transport.js?v=20261202grid1';
import {RELEASE,verifyPackage,checkIdentity} from './release.js?v=20261202grid1';
const $=s=>document.querySelector(s);let access,updater,packageData,selected='',identity=null,busy=false;
const status=(s,values)=>setMessage($('#status'),s,values);
function log(s){$('#log').textContent+=String(s)+'\n';}
function enable(){ $('#install').disabled=busy||!identity||!packageData||!$('#backup').checked;$('#ports').disabled=busy;$('#connect').disabled=busy; }
async function probe(){
 identity=null;selected=$('#ports').value;if(!selected){enable();return;}busy=true;enable();
 status('Checking the selected device…');
 try{const id=await updater.probe(selected);checkIdentity(id);identity=id;status('Connected: {device}. Ready to install {version}.',{device:id.text,version:RELEASE.version});log('Device: '+id.text);}catch(e){status(e.message);}finally{busy=false;enable();}
}
$('#connect').onclick=async()=>{
 busy=true;enable();identity=null;status('Requesting MIDI access…');
 try{
  if(!window.isSecureContext)throw Error('Open this page over HTTPS.');
  if(!navigator.requestMIDIAccess)throw Error('Use desktop Google Chrome or Microsoft Edge for USB-MIDI installation. Downloads work in any browser.');
  access=await navigator.requestMIDIAccess({sysex:true});updater=new SelectedUpdater(access,()=>selected,log);updater.setNames(['chiptrack']);
  const ports=updater.ports();$('#ports').replaceChildren();for(const name of ports){const o=new Option(name,name);$('#ports').add(o);}
  if(!ports.length)throw Error('No USB-MIDI device found. Connect one FM-1, start it normally and close M-Flasher or other MIDI apps.');
  $('#device-fields').hidden=false;
  const known=ports.filter(n=>updater.usual(n));$('#ports').value=known[0]||ports[0];
  if(known.length>1){status('More than one possible FM-1 found. Select the device to use.');}
  const response=await fetch(RELEASE.file,{cache:'no-store'});if(!response.ok)throw Error(t('Firmware download failed ({code}).',{code:response.status}));
  packageData=await verifyPackage(new Uint8Array(await response.arrayBuffer()));log('Package SHA-256 and all part checksums verified.');
  busy=false;await probe();
 }catch(e){status(e.name==='NotAllowedError'?'MIDI permission was not granted. Allow MIDI with system-exclusive messages, then reconnect.':e.message);}
 finally{busy=false;enable();}
};
$('#ports').onchange=probe;$('#backup').onchange=enable;
const phases={start:'Preparing the FM-1 update loader…',verify:'Transferring the matching update loader…',loader:'Waiting for the FM-1 to reconnect…',write:'Writing the application. Keep USB connected.',reboot:'Waiting for CHIPTRACK to restart…',done:'Installed and verified: CHIPTRACK 1.0.'};
function onStep(step,a,b,pct){
 if(phases[step])status(phases[step]);if(!['verify','write'].includes(step))log(step+': '+(a??''));
 const progress=$('#progress');if(step==='write'&&Number.isFinite(pct)){progress.value=pct;setMessage($('#progress-label'),pct+'%');}else if(step==='done'){progress.value=100;setMessage($('#progress-label'),'100%');}else{progress.removeAttribute('value');setMessage($('#progress-label'),step==='write'?'{size} KB transferred':'',{size:Math.round((b||0)/1024)});}
}
$('#install').onclick=async()=>{
 if(busy||!packageData||!identity||!$('#backup').checked)return;
 if(!confirm(t('Install CHIPTRACK 1.0 on the selected FM-1? Keep it connected until the page confirms the restart.')))return;
 busy=true;enable();$('#progress-area').hidden=false;$('#progress').removeAttribute('value');
 try{
  const fresh=await updater.probe(selected);const mode=checkIdentity(fresh);
  if(fresh.text!==identity.text)throw Error('Device identity changed. Reconnect and check the selected device before installing.');
  if(mode==='resume'){if(!await updater.resume(packageData.image,onStep,RELEASE.product))throw Error('The loader did not finish. Reconnect the same device to resume.');}
  else await updater.install(packageData.image,RELEASE.product,onStep,packageData.sha256);
  identity=null;$('#backup').checked=false;
 }catch(e){status(e.message);log('Stopped: '+e.message);identity=null;$('#progress').value=0;setMessage($('#progress-label'),'Not completed');}
 finally{busy=false;enable();}
};
window.addEventListener('beforeunload',e=>{if(busy){e.preventDefault();e.returnValue='';}});
$('#checksum').textContent=RELEASE.sha256;
if(!navigator.requestMIDIAccess)status('Browser installation requires desktop Chrome or Edge. You can still download the firmware and PDF guides.');
