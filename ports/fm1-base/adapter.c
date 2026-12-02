/* CHIPTRACK services implemented against Felucca; callable from host contract tests. */
#include "chip.h"
#include "storage_layout.h"
#include "plat.h"
#include <string.h>
#include "controller_midi.h"
static CtControllerMidi controller_midi;
void fm1_controller_input(const CtInput *input,int octave){ct_tx_input(&controller_midi,input,octave);}
static int controller_emit(uint32_t packet){if(!plat_midi_out_room(TO_USB))return 0;plat_midi_send(packet,TO_USB);return 1;}
#define CT_FLASH_BASE 0x69000U
_Static_assert(CT_FLASH_BASE+CT_STORE_REQUIRED==0xDE000U,"Keep panel calibration outside app storage");
static const uint8_t button_map[14]={B_OCTDN,B_OCTUP,B_FX,B_SEL,B_ENV,B_LFO,B_EDIT,B_GLO,B_HOME,B_SAVE,B_ARP,B_SEQ,B_PLAY,B_REC};
/* CHIPTRACK order differs from the platform's printed-role enum. */
static const uint8_t encoder_map[7]={EN_SELECT,EN_ALGO,EN_K1,EN_K2,EN_K3,EN_K4,EN_PRESET};
static volatile unsigned audio_hold;
static uint32_t lit_buttons,lit_keys,dim_keys;
static unsigned output_gain;
static unsigned stereo_mix; /* 0 speaker mono, 1024 headphones stereo; audio-owned. */
static int flash_access; /* 0 foreign/unavailable, 1 erased, 2 owned. Never format foreign data. */
static volatile unsigned control_requested;
uint32_t fm1_millis(void){return plat_ms();}
uint32_t fm1_device_irq_save(void){return plat_lock();}
void fm1_device_irq_restore(uint32_t token){plat_unlock(token);}
void fm1_audio_suspend(void){uint32_t token=plat_lock();++audio_hold;plat_unlock(token);}
void fm1_audio_resume(void){uint32_t token=plat_lock();if(audio_hold)--audio_hold;plat_unlock(token);}
void fm1_control_request(void){control_requested=1;}
void fm1_controls_init(void){lit_buttons=lit_keys=dim_keys=0;}
void fm1_controls_read(struct fm1_controls *p){
    memset(p,0,sizeof *p);p->keys=plat_keys()&0x7ffffffU;
    uint32_t buttons=plat_buttons();
    for(unsigned i=0;i<14;++i)if(buttons&(1U<<button_map[i]))p->buttons|=1U<<i;
    for(unsigned i=0;i<7;++i){int32_t n=plat_enc(encoder_map[i]);if(n>32767)n=32767;if(n<-32768)n=-32768;p->encoders[i]=(int16_t)n;}
    unsigned master=plat_master();if(master>4096)master=4096;p->knob=(uint16_t)((master*1023+2048)/4096);
    int32_t battery=plat_battery_raw();p->battery=(uint16_t)(battery<0?0:battery>1023?1023:battery);
}
void fm1_led_set(unsigned key,int on){
    if(key<14){uint32_t bit=1U<<button_map[key];if(on)lit_buttons|=bit;else lit_buttons&=~bit;}
    else if(key<41){uint32_t bit=1U<<(key-14);if(on==1)lit_keys|=bit;else lit_keys&=~bit;
        if(on==2)dim_keys|=bit;else dim_keys&=~bit;}
}
static void ct_port_leds(void){
    /* Hardware handles the dim baseline. No visible control-rate PWM. */
    plat_lights(lit_buttons,lit_keys,0x3fffU&~lit_buttons,dim_keys,2);
}
unsigned fm1_midi_input_source(void){return FM1_MIDI_USB;}
int fm1_midi_send_port(unsigned port,const uint8_t *message,size_t bytes){
    if(port!=FM1_MIDI_USB||!message||!bytes||bytes>128)return -1;
    return plat_sysex_send(message,(uint32_t)bytes);
}
int app_sysex(const uint8_t *p,uint32_t n){
    if(n<4||n>126||p[0]!=0x7d||p[1]!=0x43||p[2]!=0x54||p[3]!=1)return 0;
    uint8_t frame[128];frame[0]=0xf0;memcpy(frame+1,p,n);frame[n+1]=0xf7;
    chip_sysex_received(frame,n+2);return 1;
}
static uint32_t port_crc(const uint8_t *p,unsigned n){
    uint32_t c=~0U;while(n--){c^=*p++;for(unsigned i=0;i<8;++i)c=(c>>1)^(0xedb88320U&(0U-(c&1U)));}return ~c;
}
static void port_put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(n>>(i*8));}
static void port_owner(uint8_t p[32]){
    memset(p,255,32);memcpy(p,"CTOW",4);port_put32(p+4,1);port_put32(p+8,port_crc(p,8));
    memset(p+12,0,4);memcpy(p+16,"CTB1",4);port_put32(p+20,CT_FLASH_BASE);port_put32(p+24,CT_STORE_REQUIRED);port_put32(p+28,port_crc(p+16,12));
}
static void ct_port_flash_init(void){
    flash_access=0;const uint8_t *p=plat_data(CT_FLASH_BASE),*owner=plat_data(CT_FLASH_BASE+CT_STORE_OWNER);
    if(!p||!owner)return;
    uint8_t expected[32];port_owner(expected);
    if(!memcmp(owner,expected,32)){flash_access=2;return;}
    /* No write at boot, including when another firmware's data occupies this map. */
    for(unsigned i=0;i<CT_STORE_REQUIRED;++i)if(p[i]!=255)return;
    flash_access=1;
}
int fm1_flash_claim(void){
    if(flash_access==2)return 0;if(flash_access!=1)return FM1_FLASH_UNAVAILABLE;
    uint8_t owner[32];port_owner(owner);memset(owner+12,255,4);
    uint32_t address=CT_FLASH_BASE+CT_STORE_OWNER;flash_access=0;
    if(plat_data_write(address,owner,32)||memcmp(plat_data(address),owner,32))return FM1_FLASH_IO;
    uint8_t commit[4]={0};if(plat_data_write(address+12,commit,4))return FM1_FLASH_IO;
    port_owner(owner);if(memcmp(plat_data(address),owner,32))return FM1_FLASH_IO;
    flash_access=2;return 0;
}
int fm1_flash_prepare(void){
    /* This entry is never called at boot, by a normal save or by the updater.
     * It is reachable only after the dedicated destructive setup confirmation. */
    if(flash_access)return fm1_flash_claim();
    for(uint32_t off=0;off<CT_STORE_REQUIRED;off+=4096){
        if(plat_data_erase(CT_FLASH_BASE+off))return FM1_FLASH_IO;
        const uint8_t *p=plat_data(CT_FLASH_BASE+off);if(!p)return FM1_FLASH_IO;
        for(unsigned i=0;i<4096;++i)if(p[i]!=255)return FM1_FLASH_IO;
    }
    flash_access=1;return fm1_flash_claim();
}
uint32_t fm1_flash_size(void){return flash_access?CT_STORE_REQUIRED:0;}
static int port_range(uint32_t off,size_t n){return off<=CT_STORE_REQUIRED&&n<=CT_STORE_REQUIRED-off;}
int fm1_flash_read(uint32_t off,void *dst,size_t n){
    if(!dst||!port_range(off,n))return FM1_FLASH_INVALID;
    if(!flash_access)return FM1_FLASH_UNAVAILABLE;
    const uint8_t *p=plat_data(CT_FLASH_BASE+off);if(!p)return FM1_FLASH_UNAVAILABLE;
    memcpy(dst,p,n);return 0;
}
int fm1_flash_write(uint32_t off,const void *src,size_t n){
    if(!src||!port_range(off,n)||off+n>CT_STORE_OWNER)return FM1_FLASH_INVALID;
    if(!flash_access)return FM1_FLASH_UNAVAILABLE;
    const uint8_t *old=plat_data(CT_FLASH_BASE+off),*p=src;if(!old)return FM1_FLASH_UNAVAILABLE;
    for(size_t i=0;i<n;++i)if((old[i]&p[i])!=p[i])return FM1_FLASH_NEEDS_ERASE;
    int r=fm1_flash_claim();if(r)return r;
    if(plat_data_write(CT_FLASH_BASE+off,src,(uint32_t)n))return FM1_FLASH_IO;
    return memcmp(plat_data(CT_FLASH_BASE+off),src,n)?FM1_FLASH_IO:0;
}
int fm1_flash_erase(uint32_t off){
    if(off%4096||off>=CT_STORE_OWNER)return FM1_FLASH_INVALID;
    int r=fm1_flash_claim();if(r)return r;
    if(plat_data_erase(CT_FLASH_BASE+off))return FM1_FLASH_IO;
    const uint8_t *p=plat_data(CT_FLASH_BASE+off);for(unsigned i=0;i<4096;++i)if(p[i]!=255)return FM1_FLASH_IO;
    return 0;
}
void app_init(void){memset(&controller_midi,0,sizeof controller_midi);audio_hold=0;output_gain=0;stereo_mix=0;chip_transfer_reset();ct_port_flash_init();chip_panel_init();}
void app_panic(void){chip_panel_panic();}
void app_render(int32_t *out,uint32_t n,uint32_t master_q12){
    (void)master_q12; /* Preserve CHIPTRACK's MASTER curve and per-block smoothing. */
    if(audio_hold){memset(out,0,n*2*sizeof *out);return;}
    uint32_t packet;int port;
    for(unsigned i=0;i<64&&plat_midi_in(&packet,&port);++i)
        if(port==PORT_TRS||port==PORT_USB)chip_midi_received(port==PORT_USB,packet,plat_midi_in_t24());
    chip_audio(out,n);
    ct_tx_flush(&controller_midi,plat_midi_out_link(),controller_emit);
    for(unsigned i=0;i<32&&chip_midi_output(&packet);++i)if(plat_midi_out_room(TO_USB))plat_midi_send(packet,TO_USB);
    unsigned target=chip_output_level();if(target>127)target=127;
    if(output_gain<target)output_gain+=target-output_gain>8?8:target-output_gain;
    else if(output_gain>target)output_gain-=output_gain-target>8?8:output_gain-target;
    for(unsigned i=0;i<n*2;++i){int64_t v=((int64_t)out[i]*output_gain)>>7;
        out[i]=(int32_t)(v>8388607?8388607:v<-8388608?-8388608:v);}
}
void app_local_output(int32_t *out,uint32_t n){
    /* plat_headphones is a cached, debounced GPIO result; no hardware reads here.
     * Unknown at boot uses mono until a jack state is available. USB has already
     * captured the original stereo. Mean(L,R) keeps unity centre and Q23 bounds. */
    unsigned target=plat_headphones()==1?1024:0;
    if(stereo_mix==target){
        if(target)return;
        for(unsigned i=0;i<n;++i){int32_t m=(int32_t)(((int64_t)out[2*i]+out[2*i+1])/2);out[2*i]=out[2*i+1]=m;}
        return;
    }
    for(unsigned i=0;i<n;++i){
        if(stereo_mix<target)++stereo_mix;else if(stereo_mix>target)--stereo_mix;
        int32_t l=out[2*i],r=out[2*i+1];
        int32_t m=(int32_t)(((int64_t)l+r)/2);
        out[2*i]=m+(int32_t)(((int64_t)l-m)*stereo_mix/1024);
        out[2*i+1]=m+(int32_t)(((int64_t)r-m)*stereo_mix/1024);
    }
}
static void ct_port_control(void){plat_usb_host((int)chip_usb_host_mode());if(plat_usb_lost())chip_midi_disconnect(1);control_requested=0;chip_panel_control();ct_port_leds();}
void app_input_only(void){ct_port_control();}
void app_frame(void){ct_port_control();}
