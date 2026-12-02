/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Original implementation from publicly documented Game Boy CH4 behavior.
 * See docs/NOISE.md for scope, provenance and known accuracy limits. */
#include "gb_noise.h"
FM1_AUDIO_CODE uint32_t gbn_period(uint8_t nr43) {
    unsigned shift=nr43>>4,divisor=nr43&7;
    if(shift>=14) return 0;
    return (divisor ? divisor*16U : 8U)<<shift;
}
FM1_AUDIO_CODE void gbn_shape(GbNoise *n,uint8_t nr43) {
    /* A frequency/width write never retriggers or reseeds the LFSR. */
    n->nr43=nr43;
}
FM1_AUDIO_CODE void gbn_trigger(GbNoise *n,uint8_t nr42,unsigned length) {
    n->nr42=nr42;n->volume=nr42>>4;n->enabled=(nr42&0xf8)!=0;
    n->lfsr=0x7fff;n->timer=gbn_period(n->nr43);n->clocks=0;
    n->envelope_cycles=0;n->length_cycles=0;
    n->length_enabled=length!=0;n->length=(uint8_t)(length>64?64:length);
}
FM1_AUDIO_CODE int32_t gbn_advance(GbNoise *n,unsigned cycles) {
    if(!cycles) return 0;
    unsigned total=cycles;int64_t area=0;
    uint32_t period=gbn_period(n->nr43);
    unsigned pace=n->nr42&7;
    while(cycles) {
        unsigned span=cycles;
        if(period) {
            if(!n->timer) n->timer=period;
            if(span>n->timer) span=n->timer;
        }
        if(pace && span>65536U*pace-n->envelope_cycles)span=65536U*pace-n->envelope_cycles;
        if(span>16384U-n->length_cycles)span=16384U-n->length_cycles;
        /* Integrate every LFSR segment, including multiple clocks per PCM frame. */
        int level=n->enabled ? ((~n->lfsr)&1)*n->volume : 0;
        area+=level*(int)span;cycles-=span;
        n->envelope_cycles+=span;n->length_cycles+=span;
        if(pace && n->envelope_cycles>=65536U*pace) {
            n->envelope_cycles=0;
            if(n->nr42&8){if(n->volume<15)++n->volume;}else if(n->volume)--n->volume;
        }
        if(!pace)n->envelope_cycles&=65535U;
        if(n->length_cycles>=16384U) {
            n->length_cycles=0;
            if(n->length_enabled && n->length && --n->length==0)n->enabled=0;
        }
        if(period) {
            n->timer-=span;
            if(!n->timer) {
                unsigned feedback=(n->lfsr^(n->lfsr>>1))&1;
                n->lfsr=(uint16_t)((n->lfsr>>1)|(feedback<<14));
                if(n->nr43&8) n->lfsr=(uint16_t)((n->lfsr&~64U)|(feedback<<6));
                ++n->clocks;n->timer=period;
            }
        }
    }
    /* 64 Hz envelope, 256 Hz length. No continuous ADSR approximation. */
    return (int32_t)((area*4369)/total)-32768;
}
