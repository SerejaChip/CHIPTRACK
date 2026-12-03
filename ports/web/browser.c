/* CHIPTRACK browser platform. Reuses the production panel, DSP and renderer.
 * Browser-local storage; input-only MIDI supplied by the browser host. */
#include "chip.h"
#include "storage_layout.h"
#include <string.h>
static struct fm1_controls controls;
static uint8_t flash[CT_STORE_REQUIRED],lights[41];
static uint16_t screen[240*240];
static int32_t q23[128*2];
static float audio[128*2];
static uint64_t samples;
static uint32_t revision,frame_revision;
static unsigned output_gain;
void chip_test_view(CtView *v);
uint32_t fm1_millis(void){return (uint32_t)(samples*1000/44100);}
void fm1_control_request(void){}
void fm1_controls_init(void){memset(&controls,0,sizeof controls);controls.knob=800;}
void fm1_controls_read(struct fm1_controls *p){*p=controls;memset(controls.encoders,0,sizeof controls.encoders);}
void fm1_led_set(unsigned key,int on){if(key<41)lights[key]=(uint8_t)on;}
void fm1_screen_init(void){}
int fm1_screen_pending(void){return 0;}
int fm1_screen_submit(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t *p,size_t n){
 if(x+w>240||y+h>240||n<w*h)return -1;
 for(unsigned row=0;row<h;++row)memcpy(screen+(y+row)*240+x,p+row*w,w*2);
 if(y+h==240)++frame_revision;return 0;
}
uint32_t fm1_device_irq_save(void){return 0;}
void fm1_device_irq_restore(uint32_t t){(void)t;}
void fm1_audio_suspend(void){}
void fm1_audio_resume(void){}
unsigned fm1_midi_input_source(void){return FM1_MIDI_USB;}
int fm1_midi_send_port(unsigned p,const uint8_t *m,size_t n){(void)p;(void)m;(void)n;return 0;}
uint32_t fm1_flash_size(void){return sizeof flash;}
int fm1_flash_claim(void){return 0;}
int fm1_flash_prepare(void){memset(flash,255,sizeof flash);++revision;return 0;}
int fm1_flash_read(uint32_t at,void *p,size_t n){if(at>sizeof flash||n>sizeof flash-at)return -1;memcpy(p,flash+at,n);return 0;}
int fm1_flash_write(uint32_t at,const void *p,size_t n){
 if(at>sizeof flash||n>sizeof flash-at)return -1;const uint8_t *s=p;
 for(size_t i=0;i<n;++i)if((flash[at+i]&s[i])!=s[i])return -4;
 memcpy(flash+at,p,n);++revision;return 0;
}
int fm1_flash_erase(uint32_t at){if(at%4096||at>=sizeof flash)return -1;memset(flash+at,255,4096);++revision;return 0;}
void web_init(unsigned keep){
 if(!keep)memset(flash,255,sizeof flash);samples=0;revision=frame_revision=0;output_gain=0;
 chip_transfer_reset();chip_panel_init();
 /* Establish the initial panel snapshot before accepting a pre-start mute. */
 chip_panel_control();chip_audio(q23,0);
}
void web_control(unsigned kind,unsigned index,int value){
 if(kind==0&&index<14){if(value)controls.buttons|=1U<<index;else controls.buttons&=~(1U<<index);}
 if(kind==1&&index<27){if(value)controls.keys|=1U<<index;else controls.keys&=~(1U<<index);}
 if(kind==2&&index<7){int v=controls.encoders[index]+value;controls.encoders[index]=(int16_t)(v<-127?-127:v>127?127:v);}
 if(kind==3)controls.knob=(uint16_t)(value<0?0:value>1023?1023:value);
 chip_panel_control();chip_audio(q23,0);
}
/* Web MIDI bytes -> USB-MIDI event packet for the existing audio-owned receiver.
 * Called on the AudioWorklet thread, never from a parallel UI thread. */
void web_midi(unsigned status,unsigned a,unsigned b){
 unsigned cin;
 if(status>=0x80&&status<0xf0)cin=status>>4;
 else if(status==0xf2)cin=3;
 else if(status==0xf8||status==0xfa||status==0xfb||status==0xfc)cin=15;
 else return;
 if(a>127||b>127)return;
 chip_midi_received(FM1_MIDI_USB,cin|(status<<8)|(a<<16)|(b<<24),(uint32_t)(samples*24000000ULL/44100));
}
void web_midi_disconnect(void){chip_midi_disconnect(FM1_MIDI_USB);}
float *web_render(void){
 chip_panel_control();chip_audio(q23,128);samples+=128;
 /* The shared DSP returns pre-MASTER audio. Match the FM-1 adapter's
  * output level and eight-step smoothing per block before conversion. */
 unsigned target=chip_output_level();if(target>127)target=127;
 if(output_gain<target)output_gain+=target-output_gain>8?8:target-output_gain;
 else if(output_gain>target)output_gain-=output_gain-target>8?8:output_gain-target;
 for(unsigned i=0;i<256;++i)audio[i]=(float)(((int64_t)q23[i]*output_gain)>>7)/8388608.0f;
 /* Finish the snapshot bands without advancing the audio clock. */
 for(unsigned i=0;i<15;++i)chip_panel_control();
 return audio;
}
uint16_t *web_screen(void){return screen;}
uint8_t *web_lights(void){return lights;}
uint8_t *web_flash(void){return flash;}
unsigned web_flash_size(void){return sizeof flash;}
unsigned web_revision(void){return revision;}
unsigned web_frame_revision(void){return frame_revision;}
unsigned web_page(void){CtView v;chip_test_view(&v);return v.page;}
void web_panic(void){controls.keys=controls.buttons=0;memset(controls.encoders,0,sizeof controls.encoders);chip_panel_panic();}
unsigned web_saved_projects(void){CtProject p;unsigned n=0;for(unsigned i=0;i<32;++i)if(!chip_load(i,&p))++n;return n;}
const char *web_preset_name(unsigned source){static CtPreset p;static char name[33];name[0]=0;if(!ct_user_preset(source,&p))ct_preset_name(&p,name);return name;}
