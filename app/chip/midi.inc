/* Audio-owned MIDI receiver. Input timestamps are the platform's wrapping
 * 24 MHz clock. One selected clock owner; USB and TRS notes remain independent.
 * No allocation, IO, device polling or unbounded replay in this module. */
CT_AUDIO unsigned ct_midi_holds(const CtState *s,unsigned note){
    return note<128&&(s->midi.keys[0][note]|s->midi.keys[1][note]|s->midi.sustain[0][note]|s->midi.sustain[1][note]);
}
static CT_AUDIO unsigned ct_midi_played_holds(const CtState *s,unsigned note){
    for(unsigned n=0;n<128;++n)if(s->midi.played[n]==note&&ct_midi_holds(s,n))return 1;return 0;
}
static CT_AUDIO void ct_midi_release(CtState *s,unsigned note){
    if(ct_midi_holds(s,note))return;
    unsigned played=s->midi.played[note];if(ct_midi_played_holds(s,played))return;
    for(unsigned k=0;k<27;++k)if(s->key_note[k]==played)return;
    ct_live(s,s->midi.part[note],played,0);
}
static CT_AUDIO void ct_midi_note(CtState *s,unsigned source,unsigned channel,unsigned note,unsigned velocity){
    CtMidi *m=&s->midi;unsigned bit=1U<<channel,held=ct_midi_holds(s,note);
    if(!velocity){if(!((m->keys[source][note]|m->sustain[source][note])&bit))return;m->keys[source][note]&=(uint16_t)~bit;
        if(m->pedal[source]&bit)m->sustain[source][note]|=(uint16_t)bit;
        else m->sustain[source][note]&=(uint16_t)~bit;
        ct_midi_release(s,note);return;}
    if(s->tonal_dialog||s->preset_pending||s->preset_failed||!ct_lead_scale_note(s,note))return;
    m->keys[source][note]|=(uint16_t)bit;m->sustain[source][note]&=(uint16_t)~bit;
    if(held)return;
    unsigned part=s->arp_active||s->page==CT_LIVE_PAGE?ct_live_part(s,note):CT_LEAD;
    if(((s->quick_preset||s->bundle_edit)&&s->preview_valid&&!s->arp_source)||ct_tonal_active(s))part=CT_ARP;
    if(s->audition_direct)part=CT_LEAD;
    m->part[note]=(uint8_t)part;m->played[note]=(uint8_t)ct_keyboard_note(s,note);note=m->played[note];ct_live(s,part,note,1);
    s->voice[CT_TRACKS+part].velocity=(uint8_t)velocity;
    if(!s->recording||s->countin_left)return;
    if(s->audition_direct&&s->audition_local&&!s->bundle_edit){ct_record_enqueue(s,CT_RECORD_DIRECT,note);return;}
    if(part==CT_ARP&&(s->preview_valid||s->arp_source)){
        s->record_source=(uint8_t)ct_arp_record_kind(s);s->record_source_pos=0;s->record_root=(uint8_t)note;
        if(s->held_count[CT_ARP])ct_record_enqueue(s,s->record_source,note);return;
    }
    unsigned track=s->playing?s->record_track:s->track;
    unsigned phrase=s->playing?ct_active_phrase(s,track):s->bundle_edit?s->bundle_phrase:s->phrase;
    unsigned row=s->playing?s->phrase_row[track]:s->row,local=s->playing?s->loop_bundle:s->bundle_edit;
    if(phrase>=(local?s->preview.phrase_count:CT_PHRASES))return;
    int transpose=0;
    if(s->playing&&s->play_scope!=CT_PHRASE_PAGE){
        unsigned chain=s->play_scope==CT_CHAIN_PAGE?s->loop_chains[track]:CT_SONG_AT(&s->project,s->song_cursor[track],track);
        if(local)transpose=s->preview.chain[s->chain_play[track]].transpose;
        else if(chain<CT_CHAINS)transpose=CT_CHAIN_AT(&s->project,chain)[s->chain_play[track]].transpose;
    }
    ct_grid_record(s,phrase,row,(unsigned)ct_bound((int)note-transpose,0,127),local?s->bundle_instrument:s->instrument,local);
}
static CT_AUDIO void ct_midi_rows(CtState *s){
    CtMidi *m=&s->midi;
    if(m->running&&s->playing&&(int32_t)(m->phase-m->next_row)>=0){
        ct_advance(s);
        unsigned amount=s->swing_phase?100-s->swing_current:100+s->swing_current;
        m->next_row+=(6U*65536U*amount)/100U;
    }
}
CT_AUDIO void ct_midi_sample(CtState *s){
    CtMidi *m=&s->midi;m->frame_step=0;if(!m->locked)return;
    unsigned timeout=m->period*4;if(timeout<22050)timeout=22050;
    if((uint32_t)(s->clock_frames-m->last_frame)>=timeout){
        m->remote=1;ct_transport(s,0);ct_panic(s);m->remote=0;
        m->running=m->armed=m->known=m->locked=0;return;
    }
    if(!m->running||!m->period)return;
    if(m->elapsed<m->period)++m->elapsed;
    unsigned fraction=(unsigned)((uint64_t)m->elapsed*65536/m->period);if(fraction>65535)fraction=65535;
    m->phase=((m->pulses-1)<<16)+fraction;
    uint64_t units=(uint64_t)(uint32_t)(m->phase-m->previous_phase)*110250U+m->clock_remainder;
    m->previous_phase=m->phase;m->frame_step=(uint32_t)(units>>16);m->clock_remainder=(uint32_t)units&65535;
    ct_midi_rows(s);
}
CT_AUDIO void ct_midi_receive(CtState *s,unsigned source,uint32_t packet,uint32_t timestamp){
    if(source>1)return;
    unsigned cin=packet&15,status=(packet>>8)&255,a=(packet>>16)&127,b=(packet>>24)&127;
    CtMidi *m=&s->midi;
    if(status>=0x80&&status<0xf0){
        unsigned channel=status&15,type=status>>4;
        if(cin!=type||(s->project.midi_channel&&s->project.midi_channel!=channel+1))return;
        if(type==8||type==9){ct_midi_note(s,source,channel,a,type==9?b:0);return;}
        if(type==11){unsigned bit=1U<<channel;
            if(a==64){if(b>=64)m->pedal[source]|=(uint16_t)bit;else {m->pedal[source]&=(uint16_t)~bit;
                for(unsigned note=0;note<128;++note){unsigned held=m->sustain[source][note]&bit;m->sustain[source][note]&=(uint16_t)~bit;if(held)ct_midi_release(s,note);}}}
            else if(a==120||a==123){m->pedal[source]&=(uint16_t)~bit;
                for(unsigned note=0;note<128;++note){unsigned held=(m->keys[source][note]|m->sustain[source][note])&bit;
                    m->keys[source][note]&=(uint16_t)~bit;m->sustain[source][note]&=(uint16_t)~bit;
                    if(held){ct_midi_release(s,note);CtVoice *v=&s->voice[CT_TRACKS+m->part[note]];if(a==120&&v->released&&v->note==m->played[note])ct_voice_kill(v);}}}
        }
        return;
    }
    if(!((cin==15&&(status==0xf8||status==0xfa||status==0xfb||status==0xfc))||(cin==3&&status==0xf2)))return;
    unsigned mode=s->project.sync_mode;if(mode==CT_SYNC_INTERNAL)return;
    if((mode==CT_SYNC_DIN&&source!=0)||(mode==CT_SYNC_USB&&source!=1))return;
    if(m->locked&&m->source!=source)return; /* Never double a beat from two masters. */
    if(!m->locked&&mode==CT_SYNC_AUTO&&(status==0xf8||status==0xfc))return;
    if(!m->locked){m->source=(uint8_t)source;m->locked=1;m->last_stamp=timestamp;m->last_frame=s->clock_frames;
        m->period=44100U*60U/(ct_tempo(s)*24U);m->elapsed=0;}
    if(status==0xf2){m->position=(uint16_t)(a|(b<<7));m->seek_pending=1;m->known=1;m->running=0;s->playing=0;ct_panic(s);return;}
    if(status==0xfa){m->armed=1;m->running=0;m->known=1;m->seek_pending=0;m->position=0;m->pulses=0;s->playing=0;return;}
    if(status==0xfb){m->armed=m->seek_pending==2?3:m->known?2:1;m->known=1;return;}
    if(status==0xfc){m->remote=1;ct_transport(s,0);m->remote=0;m->running=m->armed=0;return;}
    unsigned delta=timestamp-m->last_stamp;
    if(delta>=200000&&delta<=2000000){unsigned frames=(unsigned)((uint64_t)delta*44100/24000000);
        m->period=(m->period*3+frames+2)/4;}
    m->last_stamp=timestamp;m->last_frame=s->clock_frames;m->elapsed=0;
    if(m->seek_pending==1)return; /* SPP cursor walk runs in the control task. */
    if(m->armed&&s->countin_left){
        if(!(m->pulses%24)){if(m->pulses)--s->countin_left;if(s->countin_left)s->click_frames=220;}
        ++m->pulses;if(s->countin_left)return;
    }
    if(m->armed){unsigned how=m->armed;m->armed=0;m->running=1;m->remote=1;
        if(how==1){unsigned edit=s->song_edit;s->song_edit=0;ct_transport(s,1);s->song_edit=(uint8_t)edit;
            m->pulses=0;m->phase=0;m->next_row=6U*65536U*(100+s->swing_current)/100U;
            m->previous_phase=m->clock_remainder=0;
            s->arp_phase=s->preview_phase=0;s->arp_grid_row=0;}
        else {s->playing=1;if(how==3)ct_play_row(s);}
        m->remote=0;m->seek_pending=0;
    }
    if(!m->running){ct_command_tick(s);return;}
    m->phase=m->pulses++<<16;if((s->recording||s->project.metronome)&&s->playing&&!((m->pulses-1)%24))s->click_frames=220;
    unsigned beats=s->project.beats?s->project.beats:4;m->beat=(uint8_t)(((m->pulses-1)/24)%beats+1);
    ct_midi_rows(s);ct_command_tick(s);
}
/* Bounded cursor reconstruction, control task only. Respect each track's H
 * loops and independent CHAIN length. Sound/commands are started at destination;
 * earlier sustained voices are not synthesized during a locate. */
void ct_midi_control(CtState *s){
    CtMidi *m=&s->midi;if(m->seek_pending!=1)return;
    memset(s->phrase_loops,0,sizeof s->phrase_loops);
    for(unsigned t=0;t<CT_TRACKS;++t){s->song_cursor[t]=0;s->chain_play[t]=s->phrase_row[t]=0;}
    for(unsigned step=0;step<m->position;++step)for(unsigned t=0;t<CT_TRACKS;++t){
        unsigned phrase=ct_active_phrase(s,t);
        if(phrase<(s->loop_bundle?s->preview.phrase_count:CT_PHRASES)){
            const CtStep *v=s->loop_bundle?&s->preview.phrase[phrase][s->phrase_row[t]]:&s->project.phrase[phrase][s->phrase_row[t]];
            if(v->fx=='H'&&v->value!=255){unsigned count=v->value>>4,hop=1;uint8_t *left=&s->phrase_loops[t][s->phrase_row[t]];
                if(count){if(!*left)*left=(uint8_t)count;else if(!--*left)hop=0;}
                if(hop){if(!count&&s->play_scope!=CT_PHRASE_PAGE)ct_advance_chain(s,t);s->phrase_row[t]=v->value&15;}
            }
        }
        if(++s->phrase_row[t]==16){s->phrase_row[t]=0;if(s->play_scope!=CT_PHRASE_PAGE)ct_advance_chain(s,t);}
    }
    s->swing_phase=m->position&1;s->swing_current=s->project.swing;s->step_play=s->phrase_row[s->track];s->song_play=s->song_cursor[s->track];
    m->pulses=(uint32_t)m->position*6;m->phase=m->pulses<<16;
    m->previous_phase=m->phase;m->clock_remainder=0;
    m->next_row=m->phase+6U*65536U*(s->swing_phase?100-s->swing_current:100+s->swing_current)/100U;
    m->seek_pending=2;if(m->armed==2)m->armed=3;
}
CT_AUDIO int ct_midi_output(CtState *s,uint32_t *packet){
    if(s->midi.out_read==s->midi.out_write)return 0;
    *packet=15U|((uint32_t)s->midi.out[s->midi.out_read++&31]<<8);return 1;
}
