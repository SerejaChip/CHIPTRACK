/* CHIPTRACK USB controller v1. Audio-task-owned, bounded, no allocation/echo.
 * ch1: keyboard notes. ch16 CC: 7 master, 20..33 buttons, 40..46 signed
 * relative encoders, 80..106 physical keys, 118=49 profile, 119=0 reset.
 * Physical key CCs let CHIPTRACK's browser use its own octave and shortcuts;
 * ordinary MIDI instruments can simply listen to channel 1 notes. */
#ifndef CT_CONTROLLER_MIDI_H
#define CT_CONTROLLER_MIDI_H
#include <stdint.h>
#include <string.h>
#define CT_TX_CAP 512
/* emit returns 1 only after accepting the packet. */
typedef struct {
    uint32_t queue[CT_TX_CAP];
    unsigned read,write,link,initialized;
    uint32_t keys;uint16_t buttons,master;
    uint8_t notes[27];
    CtInput latest;int octave;
} CtControllerMidi;
static uint32_t ct_tx_packet(unsigned status,unsigned a,unsigned b){return (status>>4)|(status<<8)|(a<<16)|(b<<24);}
static void ct_tx_put(CtControllerMidi *t,unsigned status,unsigned a,unsigned b){t->queue[t->write++&(CT_TX_CAP-1)]=ct_tx_packet(status,a,b);}
static void ct_tx_snapshot(CtControllerMidi *t){
    t->read=t->write=0;t->keys=0;t->buttons=0;t->master=65535;
    ct_tx_put(t,0xbf,118,49);ct_tx_put(t,0xb0,123,0);ct_tx_put(t,0xbf,119,0);
}
static void ct_tx_changes(CtControllerMidi *t,const CtInput *in,int octave){
    /* A worst-case snapshot occupies <200 messages, including split deltas.
     * Under a long USB stall discard stale gestures and resync held states.
     * Releases never disappear while previously sent notes remain sounding. */
    if(t->write-t->read>CT_TX_CAP-200)ct_tx_snapshot(t);
    ct_tx_put(t,0xbf,118,49);
    uint16_t buttons=in->buttons&0x3fff;
    for(unsigned k=0;k<14;++k)if((buttons^t->buttons)&(1U<<k))ct_tx_put(t,0xbf,20+k,buttons&(1U<<k)?127:0);
    t->buttons=buttons;
    for(unsigned k=0;k<7;++k){int d=in->encoders[k];if(d>127)d=127;if(d<-127)d=-127;
        while(d){int n=d>63?63:d<-63?-63:d;ct_tx_put(t,0xbf,40+k,(unsigned)n&127);d-=n;}}
    unsigned master=(in->master*127U+511U)/1023U;if(master>127)master=127;
    if(master!=t->master){ct_tx_put(t,0xbf,7,master);t->master=(uint16_t)master;}
    uint32_t keys=in->keys&0x7ffffffU;
    for(unsigned k=0;k<27;++k)if((keys^t->keys)&(1U<<k)){
        unsigned down=!!(keys&(1U<<k));
        ct_tx_put(t,0xbf,80+k,down?127:0);
        if(down){int n=53+(int)k+12*octave;t->notes[k]=(uint8_t)(n<0?0:n>127?127:n);}
        unsigned other=0;
        if(!down)for(unsigned j=0;j<27;++j)if(j!=k&&(keys&t->keys&(1U<<j))&&t->notes[j]==t->notes[k])other=1;
        if(down||!other)ct_tx_put(t,down?0x90:0x80,t->notes[k],down?100:0);
    }
    t->keys=keys;
}
static void ct_tx_input(CtControllerMidi *t,const CtInput *in,int octave){
    t->latest=*in;t->octave=octave;
    if(!t->initialized){ct_tx_snapshot(t);t->initialized=1;}
    ct_tx_changes(t,in,octave);
    memset(t->latest.encoders,0,sizeof t->latest.encoders);
}
static void ct_tx_flush(CtControllerMidi *t,unsigned link,int (*emit)(uint32_t)){
    if(link!=t->link){t->link=link;ct_tx_snapshot(t);ct_tx_changes(t,&t->latest,t->octave);}
    for(unsigned i=0;i<64&&t->read!=t->write;++i){
        if(!emit(t->queue[t->read&(CT_TX_CAP-1)]))break;
        ++t->read;
    }
}
#endif
