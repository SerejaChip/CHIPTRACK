import {MIDIInput,MIDILearn,CHIPTRACKInput,targets,requestInputAccess} from './fm1-controller.js';
import {t,setMessage,translateAttributes} from '../i18n.js?v=20261202grid1';

export function setupMIDI({ensureAudio,onControl,onMIDI,onReset}) {
  const $=s=>document.querySelector(s),button=$('#connect-fm1'),box=$('#fm1-connection');
  if(!button||!box)return ()=>{};
  const open=$('#fm1-open'),select=$('#fm1-input'),target=$('#midi-target'),mode=$('#midi-mode');
  const status=(s,v)=>setMessage($('#fm1-status'),s,v);
  const learnStatus=(s,v)=>setMessage($('#midi-learn-status'),s,v);
  let access=null,busy=false,profile='',lastActivity=0,eventCount=0,playedNote=false;
  const storageKey=()=>`chiptrack-midi-learn-v1:${profile}`;
  const mappingText=()=>{
    const m=router.mappings.find(m=>m.target===target.value);
    if(!m)learnStatus('No assignment. Choose Learn, then move a hardware control.');
    else learnStatus('Assigned: {type} {number}, channel {channel}.',{type:m.type==='cc'?'CC':'NOTE',number:m.number,channel:m.channel+1});
  };
  const router=new MIDILearn({onControl,onMIDI,onChange:m=>{
    try{localStorage.setItem(storageKey(),JSON.stringify(router.mappings));}catch{}
    setMessage($('#midi-learn'),'Learn');mappingText();
  }});
  const panel=new CHIPTRACKInput({onControl,onMIDI:data=>router.receive(data),onReset:()=>{router.reset();onReset();}});
  const reset=()=>{panel.reset();router.reset();onReset();};
  const disconnected=()=>{
    reset();router.cancel();setMessage($('#midi-learn'),'Learn');
    setMessage(button,'Connect your FM1');setMessage(open,'Connect');
    status('MIDI disconnected. You can still play with the mouse or keyboard.');refresh();
  };
  const connection=new MIDIInput({onReset:reset,onDisconnect:disconnected,onMessage:data=>{
    panel.receive(data);$('.midi-learn').hidden=panel.native;eventCount++;
    const note=(data[0]>>4)===9&&data[2]>0;
    if(note)playedNote=true;
    if(note||performance.now()-lastActivity>500){lastActivity=performance.now();
      status(playedNote?'Receiving MIDI from {device}. Play the browser instrument.':'MIDI is arriving from {device}. Play a note to try the sound.',{device:connection.input?.name||'MIDI'});
      const label=note?'NOTE':(data[0]>>4)===11?'CC':data[0]===0xf8?'CLOCK':'MIDI';
      $('#midi-activity').textContent=`${label} ${data.slice(1).join(' / ')} · ${eventCount}`;
    }
  }});
  function refresh() {
    const value=select.value;select.replaceChildren();
    for(const port of access?.inputs.values()||[]){if(port.state==='disconnected')continue;
      const option=document.createElement('option');option.value=port.id;option.textContent=port.name||'MIDI';select.append(option);}
    if([...select.options].some(o=>o.value===value))select.value=value;
    else {const preferred=[...select.options].find(o=>/FM.?1|CHIPTRACK/i.test(o.textContent));if(preferred)select.value=preferred.value;}
    select.disabled=busy;
    open.disabled=busy||!select.value;
    $('#midi-learn').disabled=!connection.connected;$('#midi-forget').disabled=!connection.connected;
    if(connection.connected&&connection.input.id!==select.value)connection.disconnect();
  }
  async function connectSelected() {
    const input=access?.inputs.get(select.value);if(!input){status('Choose a MIDI input.');return;}
    busy=true;refresh();button.disabled=true;
    try{
      await ensureAudio();await connection.connect(input);
      profile=`${input.manufacturer||''}/${input.name||input.id}`;
      let mappings=[];try{mappings=JSON.parse(localStorage.getItem(storageKey())||'[]');}catch{}
      router.load(mappings);panel.configure(input.name);$('.midi-learn').hidden=panel.native;mappingText();eventCount=0;playedNote=false;$('#midi-activity').textContent='';
      setMessage(button,'Disconnect MIDI');setMessage(open,'Disconnect MIDI');
      status('Connected to {device}. Play a note. No firmware installation is needed.',{device:input.name||'MIDI'});
    }catch(error){status('Error: {message}',{message:t(error.message)});}
    finally{busy=false;button.disabled=false;refresh();}
  }
  button.onclick=async()=>{
    box.hidden=false;
    if(connection.connected){await connection.disconnect();return;}
    if(!navigator.requestMIDIAccess){status('Use Chrome or Edge on a computer to connect a MIDI instrument.');open.disabled=true;return;}
    button.disabled=true;status('Allow MIDI access to connect your FM-1.');
    try{
      if(!access){access=await requestInputAccess(navigator);access.addEventListener('statechange',refresh);}
      refresh();
      if(select.value)await connectSelected();
      else status('No MIDI input found. Connect a USB data cable, start FM-1 normally and enable MIDI OUT in its current firmware.');
    }catch(error){status(error.name==='NotAllowedError'?'MIDI permission was denied. Allow MIDI in your browser site settings and try again.':'Error: {message}',{message:t(error.message)});}
    finally{button.disabled=false;}
  };
  open.onclick=()=>connection.connected?connection.disconnect():connectSelected();
  select.onchange=()=>{if(connection.connected)connectSelected();};
  for(const item of targets){const option=document.createElement('option');option.value=item.id;option.textContent=item.label;target.append(option);}
  const targetChanged=()=>{router.cancel();setMessage($('#midi-learn'),'Learn');mode.disabled=target.value.startsWith('button-');mappingText();};
  target.onchange=targetChanged;mode.onchange=()=>{router.cancel();setMessage($('#midi-learn'),'Learn');mappingText();};
  $('#midi-learn').onclick=()=>{
    if(router.learning){router.cancel();setMessage($('#midi-learn'),'Learn');mappingText();return;}
    reset();router.learn(target.value,mode.value);setMessage($('#midi-learn'),'Cancel');
    learnStatus('Move a knob or press a button on your hardware.');
  };
  $('#midi-forget').onclick=()=>{router.cancel();setMessage($('#midi-learn'),'Learn');router.forget(target.value);};
  document.addEventListener('chiptrack:language',()=>{if(!router.learning)mappingText();});
  window.addEventListener('pagehide',()=>connection.disconnect(false));
  targetChanged();refresh();translateAttributes(box);
  return reset;
}
