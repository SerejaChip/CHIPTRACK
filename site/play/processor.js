class ChiptrackProcessor extends AudioWorkletProcessor {
 constructor(){super();this.e=null;this.block=null;this.at=128;this.phase=0;this.frames=0;this.rev=0;this.screenRev=-1;this.muted=false;this.port.onmessage=async({data:m})=>{try{
  if(m.type==='init'){const instance=await WebAssembly.instantiate(m.module,{});this.e=instance.exports;this.e._initialize();if(m.flash?.byteLength===this.e.web_flash_size())new Uint8Array(this.e.memory.buffer,this.e.web_flash(),m.flash.byteLength).set(new Uint8Array(m.flash));this.e.web_init(m.flash?.byteLength===this.e.web_flash_size()?1:0);this.port.postMessage({type:'ready'});}
  if(m.type==='control'&&this.e)this.e.web_control(m.kind,m.index,m.value);
  if(m.type==='midi'&&this.e)this.e.web_midi(m.data[0],m.data[1]||0,m.data[2]||0);
  if(m.type==='midi-disconnect'&&this.e)this.e.web_midi_disconnect();
  if(m.type==='panic'&&this.e)this.e.web_panic();
  if(m.type==='mute'){this.muted=m.value;if(m.value&&this.e)this.e.web_panic();}
  if(m.type==='export'&&this.e)this.sendFlash('export');
 }catch(err){this.port.postMessage({type:'error',message:String(err)});}};}
 sendFlash(type){const bytes=new Uint8Array(this.e.memory.buffer,this.e.web_flash(),this.e.web_flash_size()).slice();this.port.postMessage({type,bytes:bytes.buffer},[bytes.buffer]);}
 refill(){const p=this.e.web_render();this.block=new Float32Array(this.e.memory.buffer,p,256);this.at=0;this.frames++;
  if(this.frames%16===0){const fr=this.e.web_frame_revision();if(fr!==this.screenRev){this.screenRev=fr;const pixels=new Uint16Array(this.e.memory.buffer,this.e.web_screen(),57600).slice();const leds=new Uint8Array(this.e.memory.buffer,this.e.web_lights(),41).slice();this.port.postMessage({type:'screen',pixels:pixels.buffer,leds,page:this.e.web_page()},[pixels.buffer]);}}
  if(this.frames%172===0&&this.rev!==this.e.web_revision()){this.rev=this.e.web_revision();this.sendFlash('storage');}
 }
 process(_inputs,outputs){const o=outputs[0];if(!this.e){for(const c of o)c.fill(0);return true;}try{for(let i=0;i<o[0].length;i++){
  if(this.at>=128)this.refill();const l=this.block[this.at*2],r=this.block[this.at*2+1];o[0][i]=this.muted?0:l;if(o[1])o[1][i]=this.muted?0:r;
  this.phase+=44100/sampleRate;while(this.phase>=1){this.phase-=1;this.at++;if(this.at>=128)this.refill();}
 }}catch(err){this.port.postMessage({type:'error',message:String(err)});this.e=null;}return true;}
}
registerProcessor('chiptrack',ChiptrackProcessor);
