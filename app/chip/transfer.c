/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * CHIPTRACK file transport. Raw complete messages; seven-bit packed payload.
 * Stop-and-wait with tokens, idempotent retries, bounds checks and final validate.
 * Firmware-update SysEx continues to be consumed by the vendor SDK first. */
#include "chip.h"
#include <string.h>
#if defined(FM1_OPEN_WEB)
void fm1_web_pause(void);void fm1_web_resume(void);
#define pause_audio fm1_web_pause
#define resume_audio fm1_web_resume
#else
void fm1_audio_suspend(void);void fm1_audio_resume(void);
#define pause_audio fm1_audio_suspend
#define resume_audio fm1_audio_resume
#endif
static uint8_t incoming[128],last[128],reply[128],port,last_port;
static volatile unsigned incoming_size;
static unsigned last_size,reply_size,staged,stage_kind,stage_slot;
static uint8_t staging[sizeof(CtPreset)];
static CtInstrument resolved;
static inline void fence(void) {
#ifndef FM1_HOST_TEST
    __asm__ volatile("csync" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}
void chip_transfer_reset(void) {
    /* Startup/control context, before any input is dispatched. */
    incoming_size=last_size=reply_size=staged=stage_kind=stage_slot=0;
    port=last_port=0;
}
void chip_sysex_received(const uint8_t *m,size_t n) {
    if(!m||n<13||n>128||incoming_size||m[0]!=0xf0||m[n-1]!=0xf7||
       m[1]!=0x7d||m[2]!=0x43||m[3]!=0x54||m[4]!=1)return;
    memcpy(incoming,m,n);port=(uint8_t)fm1_midi_input_source();fence();incoming_size=(unsigned)n;
    fm1_control_request();
}
static void respond(const uint8_t *request,unsigned source,const uint8_t *data,unsigned n) {
    memcpy(reply,request,11);reply[5]|=64;reply[10]=(uint8_t)n;
    unsigned out=11;
    for(unsigned pos=0;pos<n;) {
        unsigned mask=out++;reply[mask]=0;
        for(unsigned bit=0;bit<7 && pos<n;++bit,++pos) {
            reply[mask]|=(uint8_t)((data[pos]>>7)<<bit);reply[out++]=data[pos]&127;
        }
    }
    unsigned sum=0;for(unsigned i=1;i<out;++i)sum+=reply[i];
    reply[out++]=(uint8_t)((0U-sum)&127);reply[out++]=0xf7;reply_size=out;
    (void)fm1_midi_send_port(source,reply,reply_size);
}
void chip_transfer_poll(CtState *s) {
    unsigned size=incoming_size;if(!size)return;fence();
    uint8_t request[128],data[64];memcpy(request,incoming,size);unsigned source=port;
    fence();incoming_size=0;
    if(size==last_size && source==last_port && !memcmp(last,request,size)) {
        (void)fm1_midi_send_port(source,reply,reply_size);return;
    }
    unsigned sum=0;for(unsigned i=1;i<size-1;++i){if(request[i]&128)return;sum+=request[i];}
    if(sum&127)return;
    unsigned count=request[10],expected=13+count+(count+6)/7;
    if(count>64||size!=expected)return;
    for(unsigned in=11,pos=0;pos<count;) {
        unsigned mask=request[in++];
        for(unsigned bit=0;bit<7&&pos<count;++bit,++pos)data[pos]=(uint8_t)(request[in++]|(((mask>>bit)&1)<<7));
    }
    unsigned command=request[5],slot=request[7],offset=request[8]|((unsigned)request[9]<<7);
    uint8_t status=0;unsigned type=command>=7?3:(command>=4&&command<=6)?2:1;
    unsigned bytes=type==3?sizeof(CtPreset):type==1?sizeof(CtInstrument):sizeof(CtSample);
    unsigned limit=type==3?1:type==1?CT_INSTRUMENTS:CT_SAMPLES;
    if(command<1||command>9||slot>=limit)status=1;
    else if(s->storage_dialog||s->playing||s->record_busy||s->record_read!=s->record_write||s->tonal_dialog||s->name_dialog||s->save_dialog||s->reset_dialog||s->table_dialog||s->factory_edit_dialog||s->capture_dialog||s->library_request||s->preferences_request||s->file_request||s->synth_request)status=2;
    else if((command==8||command==9)&&s->preview_dirty)status=2;
    else if(command==1||command==4||command==7) {
        /* GET requests carry no payload; reply contains up to 64 bytes. */
        if(count||offset>=bytes)status=1;
        else {
            unsigned n=bytes-offset;if(n>64)n=64;
            pause_audio();
            if(type==1){resolved=s->project.instrument[slot];if(s->project.table_ref[slot]<32)ct_table_copy(&resolved,&s->project.instrument[s->project.table_ref[slot]]);}
            const uint8_t *p=type==3?(const uint8_t *)&s->preview:type==1?(const uint8_t *)&resolved:(const uint8_t *)&s->project.sample[slot];
            memcpy(data,p+offset,n);resume_audio();
            memcpy(last,request,size);last_size=size;last_port=(uint8_t)source;
            respond(request,source,data,n);return;
        }
    } else if(command==2||command==5||command==8) {
        if(!count||offset>bytes||count>bytes-offset)status=1;
        else {
            if(!offset){staged=0;stage_kind=type;stage_slot=slot;memset(staging,0,sizeof staging);}
            if(type!=stage_kind||slot!=stage_slot||offset!=staged)status=3;
            else {memcpy(staging+offset,data,count);staged+=count;}
        }
    } else if(command==3||command==6||command==9) {
        if(type==3&&type==stage_kind&&slot==stage_slot&&(staged==bytes||(staged==9077||staged==9097)))
            ct_bundle_upgrade((CtPreset *)staging);
        if(count||offset||type!=stage_kind||slot!=stage_slot||(staged!=bytes&&!(type==3&&(staged==9077||staged==9097))))status=3;
        else if(type==3?!ct_bundle_valid((const CtPreset *)staging):type==1?!ct_instrument_valid((const CtInstrument *)staging):!ct_sample_valid((const CtSample *)staging))status=1;
        else {
            pause_audio();ct_panic(s);
            void *p=type==3?(void *)&s->preview:type==1?(void *)&s->project.instrument[slot]:(void *)&s->project.sample[slot];
            for(unsigned v=0;v<CT_VOICES;++v)if(s->voice[v].instrument&128)s->voice[v].active=0;
            if(type==1){ct_patch_copy(&s->project,slot,(const CtInstrument *)staging);if(s->project.table_ref[slot]<32){ct_table_copy(&s->project.instrument[s->project.table_ref[slot]],(const CtInstrument *)staging);ct_table_dirty(s,s->project.table_ref[slot]);}}
            else memcpy(p,staging,bytes);s->dirty=1;s->notice=11;
            s->grid_clipboard.valid=0;
            s->cell_edit=s->selection=0;
            if(type==3){s->record_map.valid=0;s->preview_valid=s->preview_dirty=1;s->bundle_edit=1;s->bundle_instrument=0;s->bundle_phrase=0;s->page=CT_INST_PAGE;
                s->quick_preset=s->preset_pending=s->preset_failed=s->browser_audition=0;s->library_slot=s->browser_loaded=s->browser_target=CT_EMPTY;}
            if(type==1){s->project.instrument_used[slot/8]|=(uint8_t)(1U<<(slot%8));s->preset_dirty|=1U<<slot;}
            resume_audio();staged=0;
        }
    }
    memcpy(last,request,size);last_size=size;last_port=(uint8_t)source;
    respond(request,source,&status,1);
}
