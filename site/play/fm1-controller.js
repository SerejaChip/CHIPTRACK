// Input-only Web MIDI. Works with any firmware that sends ordinary MIDI.
// No MIDI output, identity query, SysEx, firmware transfer or device writes.
export const requestInputAccess = navigator => navigator.requestMIDIAccess({sysex:false});

export function midiMessage(data) {
  if (!data?.length) return null;
  const status=data[0], type=status>>4;
  const length=status<0xf0?(type===12||type===13?2:3):status===0xf2?3:[0xf8,0xfa,0xfb,0xfc].includes(status)?1:0;
  if (status<0x80 || !length || data.length!==length) return null;
  if (Array.from(data).slice(1).some(n=>!Number.isInteger(n)||n<0||n>127)) return null;
  return Array.from(data);
}

export class MIDIInput {
  constructor({onMessage=()=>{},onReset=()=>{},onDisconnect=()=>{}}={}) {
    Object.assign(this,{onMessage,onReset,onDisconnect});
    this.input=null;this.connected=false;this.generation=0;
  }
  async connect(input) {
    await this.disconnect(false);
    const generation=++this.generation;
    if (!input || input.state==='disconnected') throw Error('Choose a MIDI input.');
    this.input=input;
    this.listener=event=>{const message=midiMessage(event.data);if(this.connected&&message)this.onMessage(message);};
    this.stateListener=()=>{if(input.state==='disconnected')this.disconnect();};
    input.addEventListener('midimessage',this.listener);
    input.addEventListener('statechange',this.stateListener);
    try {
      await input.open();
      if(generation!==this.generation)throw Error('Connection cancelled.');
      if(input.state==='disconnected')throw Error('MIDI device disconnected.');
      this.connected=true;
    } catch(error) {if(generation===this.generation)await this.disconnect(false);throw error;}
  }
  disconnect(notify=true) {
    const input=this.input, wasConnected=this.connected;
    ++this.generation;this.connected=false;this.input=null;
    if(input){input.removeEventListener('midimessage',this.listener);input.removeEventListener('statechange',this.stateListener);}
    this.onReset();
    if(notify&&wasConnected)this.onDisconnect();
    return input?Promise.resolve(input.close()).catch(()=>{}):Promise.resolve();
  }
}

export const targets=[
  {id:'master',label:'MASTER',kind:3,index:0},
  ...['SELECT','ALGORITHM','K1','K2','K3','K4','PRESETS'].map((label,index)=>({id:`encoder-${index}`,label,kind:2,index})),
  ...['OCT−','OCT+','FX','SEL','ENV','LFO','EDIT','GLO','HOME','SAVE','ARP','SEQ','PLAY','REC'].map((label,index)=>({id:`button-${index}`,label,kind:0,index})),
];
const modes=['absolute','relative','offset','button'];
const sourceKey=(type,channel,number)=>`${type}:${channel}:${number}`;
function validMapping(m) {
  const target=targets.find(t=>t.id===m?.target);
  return !!target&&['cc','note'].includes(m.type)&&Number.isInteger(m.channel)&&m.channel>=0&&m.channel<16
    &&Number.isInteger(m.number)&&m.number>=0&&m.number<128&&modes.includes(m.mode)
    &&(target.kind===0?m.mode==='button':m.type==='cc'&&m.mode!=='button')
    &&!(m.type==='cc'&&[64,120,123].includes(m.number));
}

// Each mapping belongs to one input/channel/message. Persist only assignments,
// never MIDI notes, held states, control values or device data.
export class MIDILearn {
  constructor({onControl=()=>{},onMIDI=()=>{},onChange=()=>{}}={}) {
    Object.assign(this,{onControl,onMIDI,onChange});this.mappings=[];this.values=new Map();this.held=new Set();this.learning=null;
  }
  load(mappings) {
    this.reset();this.learning=null;this.mappings=[];
    for(const m of Array.isArray(mappings)?mappings.slice(0,128):[])if(validMapping(m)){
      if(this.mappings.some(x=>x.target===m.target||sourceKey(x.type,x.channel,x.number)===sourceKey(m.type,m.channel,m.number)))continue;
      this.mappings.push({target:m.target,type:m.type,channel:m.channel,number:m.number,mode:m.mode});
    }
  }
  learn(target,mode) {
    const t=targets.find(t=>t.id===target);
    if(!t||!modes.includes(mode))return;
    this.reset();this.learning={target,mode:t.kind===0?'button':mode==='button'?'absolute':mode};
  }
  cancel(){this.learning=null;}
  forget(target){this.reset();this.mappings=this.mappings.filter(m=>m.target!==target);this.onChange(null);}
  reset(){for(const id of this.held){const t=targets.find(t=>t.id===id);this.onControl(t.kind,t.index,0);}this.held.clear();this.values.clear();}
  receive(data) {
    const status=data[0],channel=status&15,type=status>>4,number=data[1],value=data[2]||0;
    const source=type===11?'cc':type===8||type===9?'note':null;
    if(!source||source==='cc'&&[64,120,123].includes(number)){this.onMIDI(data);return;}
    if(this.learning && (source==='cc'||this.learning.mode==='button') && (source!=='note'||type===9&&value>0)){
      const mapping={...this.learning,type:source,channel,number};this.learning=null;
      this.mappings=this.mappings.filter(m=>m.target!==mapping.target).filter(m=>sourceKey(m.type,m.channel,m.number)!==sourceKey(source,channel,number));
      this.mappings.push(mapping);this.values.set(mapping.target,value);this.onChange(mapping);return;
    }
    const mapping=this.mappings.find(m=>m.type===source&&m.channel===channel&&m.number===number);
    if(!mapping){this.onMIDI(data);return;}
    const target=targets.find(t=>t.id===mapping.target);
    if(target.kind===0){
      const down=source==='note'?type===9&&value>0:value>=64;
      if(down!==this.held.has(target.id)){down?this.held.add(target.id):this.held.delete(target.id);this.onControl(0,target.index,down?1:0);}
      return;
    }
    if(target.kind===3&&mapping.mode==='absolute'){this.onControl(3,0,Math.round(value*1023/127));return;}
    let delta;
    if(mapping.mode==='relative')delta=value<64?value:value-128;
    else if(mapping.mode==='offset')delta=value-64;
    else {const previous=this.values.get(target.id);this.values.set(target.id,value);if(previous===undefined)return;delta=value-previous;}
    if(delta)this.onControl(target.kind,target.index,Math.max(-127,Math.min(127,delta)),mapping.mode);
  }
}

// CHIPTRACK v1 sends ordinary channel-1 notes for DAWs and channel-16 panel
// CCs for this instrument. Consume the latter instead of playing notes twice.
// A profile marker precedes controls, so detection needs no identity request.
export class CHIPTRACKInput {
  constructor({onControl=()=>{},onMIDI=()=>{},onReset=()=>{}}={}) {
    Object.assign(this,{onControl,onMIDI,onReset});this.native=false;this.held=new Map();
  }
  reset(){for(const [id,control] of this.held)this.onControl(...control,0);this.held.clear();}
  configure(name=''){this.reset();this.native=/CHIPTRACK/i.test(name);}
  receive(data){
    const [status,cc,value]=data;
    if(status===0xbf&&cc===118&&value===49){if(!this.native){this.onReset();this.native=true;}return;}
    if(!this.native){this.onMIDI(data);return;}
    if(status===0xbf){
      if(cc===119&&value===0){this.reset();return;}
      let kind,index;
      if(cc>=20&&cc<34){kind=0;index=cc-20;}
      else if(cc>=80&&cc<107){kind=1;index=cc-80;}
      if(kind!==undefined){const id=`${kind}:${index}`,down=value>=64;
        if(down!==this.held.has(id)){down?this.held.set(id,[kind,index]):this.held.delete(id);this.onControl(kind,index,down?1:0);}return;}
      if(cc>=40&&cc<47){const delta=value<64?value:value-128;if(delta)this.onControl(2,cc-40,delta);return;}
      if(cc===7){this.onControl(3,0,Math.round(value*1023/127));return;}
    }
    // Native PLAY/REC buttons already control the browser transport. Its clock
    // and channel-1 note copy must not trigger a second action or second voice.
    if(status===0x90||status===0x80||status===0xb0&&cc===123||[0xf8,0xfa,0xfb,0xfc,0xf2].includes(status))return;
    this.onMIDI(data);
  }
}
