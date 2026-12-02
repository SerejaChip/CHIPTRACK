/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Original CHIPTRACK engine, 2026. Single owner: audio callback. */
#include "chip.h"
#include <string.h>

static const uint32_t increments[128] CT_DATA = {
#include "frequencies.inc"
};
#ifdef CT_PUBLIC_ASSETS
CT_AUDIO unsigned ct_font_id(unsigned index){return index==1?CT_LAYOUT_SOLID:CT_LAYOUT_CLASSIC;}
CT_AUDIO unsigned ct_font_index(unsigned id){return id==CT_LAYOUT_SOLID?1:0;}
CT_AUDIO unsigned ct_large_layout(unsigned id){return id==CT_LAYOUT_CLASSIC||id==CT_LAYOUT_SOLID;}
#else
CT_AUDIO unsigned ct_font_id(unsigned index){(void)index;return CT_LAYOUT_ZERO;}
CT_AUDIO unsigned ct_font_index(unsigned id){(void)id;return 0;}
CT_AUDIO unsigned ct_large_layout(unsigned id){return id==CT_LAYOUT_ZERO;}
#endif
/* Old 0..15 gains retain their exact linear meaning. 16..27 add +1..+12 dB. */
static const uint16_t ct_boost_q12[12] CT_DATA={4596,5157,5786,6492,7284,8173,9170,10289,11544,12953,14533,16306};
CT_AUDIO int ct_mixer_db10(unsigned gain){static const int16_t old[16] CT_DATA={-999,-235,-175,-140,-115,-95,-80,-66,-55,-44,-35,-27,-19,-12,-6,0};return gain<16?old[gain]:(int)(gain-15)*10;}
static const uint8_t ct_white_keys[16] CT_DATA={0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26};
static const char ct_characters[] CT_DATA=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._";
static CT_AUDIO int ct_bound(int n, int lo, int hi) { return n < lo ? lo : n > hi ? hi : n; }
#include "tonal.inc"
static CT_AUDIO const CtInstrument *ct_sound(const CtState *s,unsigned id) {
    return id&128?&s->preview.instrument[id&7]:&s->project.instrument[id&31];
}
static CT_AUDIO unsigned ct_lead_scale_applies(const CtState *s){
    if(!s->lead_scale_enabled||(s->arp_active&&s->arp_source!=CT_ARP_LIVE))return 0;
    unsigned id=s->audition_direct?(s->audition_local?128:0)+s->audition_instrument:
        s->preview_valid&&(s->quick_preset||s->bundle_edit)?128+s->bundle_instrument:s->project.live_instrument[CT_LEAD];
    unsigned cat=ct_sound(s,id)->category;return cat==CT_CAT_LEAD||cat==CT_CAT_PLUCK||cat==CT_CAT_BASS;
}
static CT_AUDIO unsigned ct_lead_scale_note(const CtState *s,unsigned note){
    if(!ct_lead_scale_applies(s))return 1;uint8_t scale[7];unsigned count=ct_tonal_scale(&s->lead_scale,scale);
    for(unsigned i=0;i<count;++i)if(scale[i]==note%12)return 1;return 0;
}
static CT_AUDIO const CtInstrument *ct_table_sound(const CtState *s,unsigned id){
    static const CtInstrument empty CT_DATA={.table_length=1,.table_speed=1,.table={{.volume=15}}};
    unsigned table=ct_table_id(s,id);if(table>=(id&128?8:32))return &empty;return id&128?&s->preview.instrument[table]:&s->project.instrument[table];
}
static CT_AUDIO unsigned ct_tempo(const CtState *s) {
    if(s->midi.locked&&s->midi.period)return (44100U*60U+12*s->midi.period)/(24*s->midi.period);
    return s->command_bpm?s->command_bpm:s->project.bpm_lo | ((unsigned)s->project.bpm_hi << 8);
}
static CT_AUDIO uint32_t ct_row_limit(const CtState *s) {
    unsigned amount=s->playing?s->swing_current:s->project.swing;
    unsigned swing = s->swing_phase ? 100 - amount : 100 + amount;
    return 44100U * 60U * swing;
}
static CT_AUDIO unsigned ct_active_phrase(const CtState *s, unsigned track) {
    if(!(s->play_mask&(1U<<track)))return CT_EMPTY;
    if(s->play_scope!=CT_SONG_PAGE){
        if(s->play_scope==CT_PHRASE_PAGE)return s->loop_phrases[track];
        if(!s->loop_bundle&&s->loop_chains[track]>=CT_CHAINS)return CT_EMPTY;
        unsigned link=s->chain_play[track];if(link>=CT_ROWS)return CT_EMPTY;
        if(s->loop_bundle&&link>=s->preview.chain_length)return CT_EMPTY;
        return s->loop_bundle?s->preview.chain[link].phrase:CT_CHAIN_AT(&s->project,s->loop_chains[track])[link].phrase;
    }
    unsigned c = CT_SONG_AT(&s->project,s->song_cursor[track],track);
    return c < CT_CHAINS && s->chain_play[track] < CT_ROWS ?
        CT_CHAIN_AT(&s->project,c)[s->chain_play[track]].phrase : CT_EMPTY;
}
static CT_AUDIO void ct_release_voice(CtVoice *v) { v->released = 1; }
static CT_AUDIO unsigned ct_arp_count(const CtState *s){return s->held_count[CT_ARP]?s->held_count[CT_ARP]:s->arp_tail;}
static CT_AUDIO const uint8_t *ct_arp_notes(const CtState *s){return s->held_count[CT_ARP]?s->held[CT_ARP]:s->arp_tail_notes;}
CT_AUDIO unsigned ct_track_accepts(unsigned track,unsigned type){
    return track<CT_VOICES&&type<=CT_SAMPLE;
}
#include "native.inc"
static CT_AUDIO void ct_trigger(CtState *s, unsigned v, unsigned note, unsigned instrument,
                             unsigned fx, unsigned value, uint32_t gate) {
    CtVoice *voice = &s->voice[v];
    unsigned inherit=instrument==CT_EMPTY;
    if(inherit){if(!voice->native.on&&!voice->active&&!voice->age)return;instrument=voice->instrument;}
    if(inherit&&voice->native.on){
        voice->note=(uint8_t)note;voice->gate_left=gate;
        ct_native_start(s,v,instrument,1);return;
    }
    unsigned preserve=s->arp_internal&&v==CT_TRACKS+CT_ARP&&voice->active&&(voice->native.patch.profile&CT_ENV_ADSR);
    CtAdsr gate_env=voice->native.adsr;unsigned released=voice->released;
    const CtLsdjInstrument *native=ct_native_patch(s,instrument);
    unsigned table=ct_table_id(s,instrument);
    unsigned native_on=native->profile||ct_native_table(s,instrument,table)->enabled;
    voice->note = (uint8_t)(native_on?note:ct_bound((int)note,0,127));
    voice->instrument = (uint8_t)instrument;
    voice->increment = increments[voice->note<128?voice->note:127];
    voice->age = 0; voice->gate_left = gate;
    voice->active = 1; voice->released = 0; voice->velocity = 100;
    voice->fx = (uint8_t)fx; voice->value = (uint8_t)value;
    /* Keep phase and the envelope on legato retrigger; slew removes hard jumps. */
    const CtInstrument *in=ct_sound(s,voice->instrument);
    if(native_on&&!ct_track_accepts(v,in->type)){voice->active=voice->native.on=0;s->notice=40;return;}
    voice->table_tick=0xffffffffU; voice->noise_fraction=0;
    if(in->type==CT_NOISE&&!inherit) {
        gbn_shape(&voice->noise,in->noise_nr43);
        gbn_trigger(&voice->noise,in->noise_nr42,in->noise_length);
        voice->envelope=32767;
    }
    voice->delay_ticks=voice->kill_pending=voice->duty_override=voice->output_override=0;
    memset(voice->command,0,sizeof voice->command);
    if(native_on){ct_native_start(s,v,instrument,inherit);
        if(v==CT_TRACKS+CT_ARP&&(voice->native.patch.profile&CT_ENV_ADSR)&&ct_arp_count(s))voice->gate_left=0;
        if(preserve){voice->native.adsr=gate_env;voice->released=(uint8_t)released;voice->gate_left=0;}return;}
    voice->native.on=0;
    voice->sample_phase=0;
    if(in->type==CT_SAMPLE) {
        const CtSample *sample=instrument&128?&s->preview.sample[in->sample_slot]:&s->project.sample[in->sample_slot];
        unsigned rate=sample->rate_lo|((unsigned)sample->rate_hi<<8);
        voice->sample_increment=(uint32_t)((uint64_t)rate*65536U*increments[voice->note]/(44100ULL*increments[sample->root]));
    }
}
/* ENV is a shared curve for the selected package. Preserve every generator,
 * table, pitch and oscillator state; only envelope settings are broadcast. */
CT_AUDIO void ct_env_changed(CtState *s,unsigned master){
    CtLsdjInstrument *source=ct_lsdj_instrument(s);uint8_t env[6];
    const CtInstrument *sound=ct_sound(s,s->bundle_edit?128+s->bundle_instrument:s->instrument);
    uint8_t adsr[4]={sound->attack,sound->decay,sound->sustain,sound->release};
    unsigned flags=source->profile&(CT_ENV_MASTER|CT_ENV_ADSR);
    memcpy(env,source->env,sizeof env);
    uint32_t project_mask=0;unsigned bundle_mask=0;
    unsigned first=s->bundle_edit?(master?0:s->bundle_instrument):s->instrument;
    unsigned end=s->bundle_edit&&master?s->preview.instrument_count:first+1;
    for(unsigned i=first;i<end;++i){
        if(master&&!(ct_env_targets(s)&(1U<<(s->bundle_edit?i:0))))continue;
        CtLsdjInstrument *n=s->bundle_edit?&s->preview.lsdj_instrument[i]:&s->project.lsdj_instrument[i];
        CtInstrument *in=s->bundle_edit?&s->preview.instrument[i]:&s->project.instrument[i];
        ct_lsdj_defaults(n,in);memcpy(n->env,env,sizeof env);
        n->profile=(n->profile&(CT_PROFILE_MASK|CT_INST_GAIN))|flags|(master?CT_ENV_MASTER:0);
        if(flags&CT_ENV_ADSR){in->attack=adsr[0];in->decay=adsr[1];in->sustain=adsr[2];in->release=adsr[3];}
        if(s->bundle_edit){bundle_mask|=1U<<i;
            unsigned id=s->record_map.instrument[i];
            if(s->record_map.valid&&id<32&&(s->project.instrument_used[id/8]&(1U<<(id%8)))){
                CtLsdjInstrument *copy=&s->project.lsdj_instrument[id];ct_lsdj_defaults(copy,&s->project.instrument[id]);
                memcpy(copy->env,env,sizeof env);copy->profile=(copy->profile&(CT_PROFILE_MASK|CT_INST_GAIN))|(n->profile&(CT_ENV_MASTER|CT_ENV_ADSR));
                if(flags&CT_ENV_ADSR){CtInstrument *out=&s->project.instrument[id];out->attack=adsr[0];out->decay=adsr[1];out->sustain=adsr[2];out->release=adsr[3];}
                project_mask|=1U<<id;
            }
        }else project_mask|=1U<<i;
    }
    for(unsigned i=0;i<CT_VOICES;++i){CtVoice *v=&s->voice[i];unsigned id=v->instrument;
        if(!v->active||(id&128?!(bundle_mask&(1U<<(id&7))):!(project_mask&(1U<<(id&31)))))continue;
        if(!v->native.on)ct_native_start(s,i,id,0);
        v->native.patch.profile=ct_native_patch(s,id)->profile;
        memcpy(v->native.patch.env,env,sizeof env);memcpy(v->native.adsr.value,adsr,4);
        if(flags&CT_ENV_ADSR){v->native.length_frames=0;unsigned stage=v->released?3:v->native.adsr.stage;
            if(stage>3)stage=2;v->native.adsr.level=v->envelope*65536;ct_adsr_stage(v,stage);}
        else ct_native_reset_env(v);
    }
    s->preset_dirty|=project_mask;
    if(s->bundle_edit)s->preview_dirty=1;
    if(project_mask)s->dirty=1;
}
static CT_AUDIO void ct_step_event(CtState *s,unsigned voice,unsigned note,unsigned instrument,unsigned fx,unsigned value,uint32_t gate){
    CtVoice *v=&s->voice[voice];
    if(fx>=65)ct_command_resolve(s,voice,&fx,&value);
    if(fx=='B'){
        unsigned high=ct_command_random(s)%15,low=ct_command_random(s)%15;
        if((value>>4)<=high&&(value&15)<=low)return;
    }
    if(note<CT_OFF&&fx=='L'&&v->active&&v->native.on&&v->native.type!=CT_SAMPLE&&v->native.type!=CT_NOISE&&
       (instrument==CT_EMPTY||ct_sound(s,instrument)->type==v->native.type)){
        if(instrument!=CT_EMPTY){
            unsigned preserve=s->arp_internal&&voice==CT_TRACKS+CT_ARP&&(v->native.patch.profile&CT_ENV_ADSR);
            ct_native_load(s,voice,instrument);v->native.pitch_rate=v->native.vibrato_rate=0;
            memset(v->command,0,sizeof v->command);
            if(!preserve)v->released=0;
            ct_native_reset_env(v);v->phase=0;
            if(!preserve&&(v->native.patch.profile&CT_ENV_ADSR)){v->native.adsr.level=0;ct_adsr_stage(v,0);v->envelope=0;}
        }
        v->note=(uint8_t)note;ct_command_dispatch(s,voice,fx,value);return;
    }
    if(note<CT_OFF&&fx=='D'&&value){v->delay_note=(uint8_t)note;v->delay_instrument=(uint8_t)instrument;v->delay_ticks=(uint8_t)value;v->delay_fresh=1;return;}
    if(note==CT_OFF){v->delay_ticks=0;ct_release_voice(v);}
    else if(note<CT_OFF){unsigned previous=v->native.base_note;unsigned current=v->native.pitch_current;unsigned existed=v->native.on;
        ct_trigger(s,voice,note,instrument,fx>=65?0:fx,value,fx>=65?0:gate);
        if(fx=='L'&&existed&&v->native.type==CT_SAMPLE){v->native.base_note=(uint8_t)previous;v->native.pitch_current=(uint16_t)current;}}
    else if(instrument!=CT_EMPTY)ct_native_load(s,voice,instrument);
    if(fx>=65)ct_command_dispatch(s,voice,fx,value);
    else if(note==CT_EMPTY&&fx==CT_FX_NOISE)gbn_shape(&v->noise,(uint8_t)value);
}
static const uint8_t ct_voice_order[CT_VOICES] CT_DATA={2,0,1,3,4,5,6,7};
#ifdef FM1_HOST_TEST
/* Harness entry points execute the production event and pitch paths. */
void ct_test_event(CtState *s,unsigned voice,unsigned note,unsigned instrument,unsigned fx,unsigned value){ct_step_event(s,voice,note,instrument,fx,value,0);}
void ct_test_native_tick(CtState *s,unsigned voice){ct_native_tick(s,voice);ct_native_wave_tick(&s->voice[voice]);}
void ct_test_wave_tick(CtState *s,unsigned voice){ct_native_wave_tick(&s->voice[voice]);}
unsigned ct_test_drum_curve(unsigned note){return ct_drum_pitch_clock(note,131072);}
unsigned ct_test_drum_period(unsigned pitch,unsigned *current){CtNativeVoice n={0};n.pitch_current=(uint16_t)*current;unsigned result=(unsigned)ct_drum_period(&n,(int)pitch);*current=n.pitch_current;return result;}
#endif
static CT_AUDIO void ct_command_slots_tick(CtState *s){
    for(unsigned context=0;context<CT_COMMAND_CONTEXTS;++context)for(unsigned i=0;i<CT_VOICES;++i){
        unsigned voice=ct_voice_order[i];CtVoice *v=&s->voice[voice];CtCommandSlot *slot=&v->command[context];
        if(!v->active)continue;
        if(slot->kill_on){
            if(!slot->kill_left){ct_voice_kill(v);continue;}
            --slot->kill_left;
        }
        if(slot->retrigger_on){
            if(!slot->retrigger_left)ct_command_retrigger(s,voice,context);else --slot->retrigger_left;
        }
    }
}
static CT_AUDIO void ct_command_tick(CtState *s){
    /* PHRASE -> delayed notes -> existing R/K slots -> TABLE -> WAVE clock.
     * A TABLE R/K is created after this tick's slot countdown, as in the ROM. */
    for(unsigned i=0;i<CT_VOICES;++i){unsigned n=ct_voice_order[i];CtVoice *v=&s->voice[n];
        if(v->delay_ticks){if(v->delay_fresh)v->delay_fresh=0;
            else if(!--v->delay_ticks)ct_trigger(s,n,v->delay_note,v->delay_instrument,0,0,0);}
    }
    ct_command_slots_tick(s);
    for(unsigned i=0;i<CT_VOICES;++i){unsigned n=ct_voice_order[i];CtVoice *v=&s->voice[n];
        if(v->active&&v->native.on)ct_native_tick(s,n);
    }
    for(unsigned i=0;i<CT_VOICES;++i)ct_native_wave_tick(&s->voice[ct_voice_order[i]]);
}
#ifdef FM1_HOST_TEST
void ct_test_command_tick(CtState *s){ct_command_tick(s);}
#endif
CT_AUDIO void ct_panic(CtState *s) {
    memset(s->midi.keys,0,sizeof s->midi.keys);memset(s->midi.sustain,0,sizeof s->midi.sustain);memset(s->midi.pedal,0,sizeof s->midi.pedal);
    for (unsigned i=0; i<CT_VOICES; ++i) {ct_release_voice(&s->voice[i]);s->voice[i].delay_ticks=s->voice[i].kill_pending=s->voice[i].last_command=0;memset(s->voice[i].command,0,sizeof s->voice[i].command);}
    for (unsigned p=0; p<3; ++p) s->held_count[p] = 0;
    for (unsigned k=0; k<27; ++k) s->key_note[k] = CT_EMPTY;
    s->ghost_key=CT_EMPTY;
    s->blocked_keys = s->previous_keys;
    for(unsigned i=0;i<16;++i)s->arp_pressed[i]=0;
    s->tonal_count=s->arp_tail=0;
}
CT_AUDIO unsigned ct_tonal_enable(CtState *s,unsigned open){
    if(s->library_request)return 0; /* The selected sound has not arrived yet. */
    unsigned target=s->preview_valid?128:s->project.live_instrument[CT_ARP];
    if(ct_tonal_conflict(s,target)){
        s->tonal_target=(uint8_t)target;s->tonal_open=(uint8_t)open;s->tonal_dialog=1;
        /* An edited table can conflict while TONAL was already selected. */
        if(s->arp_source==CT_ARP_TONAL)s->arp_source=CT_ARP_LIVE;
        s->recording=s->record_source=s->record_grow=0;
        s->preset_timer=s->map_timer=0;ct_panic(s);return 0;
    }
    ct_panic(s);s->tonal_dialog=0;s->arp_active=1;s->audition_direct=0;s->arp_source=CT_ARP_TONAL;s->live_mode=CT_ARP;s->bundle_edit=0;
    if(open){s->page=CT_LIVE_PAGE;s->instrument=s->project.live_instrument[CT_ARP];}
    return 1;
}
static CT_AUDIO void ct_stream_row(CtState *s);
static CT_AUDIO void ct_advance_chain(CtState *s,unsigned t);
static CT_AUDIO void ct_arp_row(CtState *s,unsigned row);
static CT_AUDIO void ct_play_row(CtState *s) {
    ++s->rows_played;
    ct_stream_row(s);s->defer_tables=1;
    for (unsigned index=0; index<CT_TRACKS; ++index) {
        unsigned t=ct_voice_order[index];
        if(s->recording&&s->record_source&&t==s->record_track){ct_release_voice(&s->voice[t]);continue;}
        unsigned phrase = ct_active_phrase(s,t);
        if (phrase >= (s->loop_bundle?s->preview.phrase_count:CT_PHRASES) || (s->muted & (1U<<t))) {
            ct_release_voice(&s->voice[t]); continue;
        }
        const CtStep *step=s->loop_bundle?&s->preview.phrase[phrase][s->phrase_row[t]]:&s->project.phrase[phrase][s->phrase_row[t]];
        if(step->fx=='H'){
            unsigned value=step->value;
            if(value==255){ct_transport(s,0);ct_panic(s);break;}
            unsigned count=value>>4;uint8_t *left=&s->phrase_loops[t][s->phrase_row[t]];
            unsigned hop=1;
            if(count){if(!*left)*left=(uint8_t)count;else if(!--*left)hop=0;}
            if(hop){
                if(!count&&s->play_scope!=CT_PHRASE_PAGE)ct_advance_chain(s,t);
                s->phrase_row[t]=(uint8_t)(value&15);phrase=ct_active_phrase(s,t);
                if(phrase>=(s->loop_bundle?s->preview.phrase_count:CT_PHRASES))continue;
                step=s->loop_bundle?&s->preview.phrase[phrase][s->phrase_row[t]]:&s->project.phrase[phrase][s->phrase_row[t]];
                /* One hop per engine step: an H-only cycle stays bounded. */
                if(step->fx=='H')continue;
            }
        }
        unsigned chain=CT_SONG_AT(&s->project,s->song_cursor[t],t);
        int transpose=s->play_scope==CT_PHRASE_PAGE?0:s->play_scope==CT_CHAIN_PAGE?(s->loop_bundle?s->preview.chain[s->chain_play[t]].transpose:CT_CHAIN_AT(&s->project,s->loop_chains[t])[s->chain_play[t]].transpose):CT_CHAIN_AT(&s->project,chain)[s->chain_play[t]].transpose;
        unsigned duration=ct_row_limit(s)/(ct_tempo(s)*400U);
        unsigned instrument=step->instrument==CT_EMPTY?CT_EMPTY:(s->loop_bundle?128:0)+step->instrument;
        unsigned native=ct_native_patch(s,instrument==CT_EMPTY?s->voice[t].instrument:instrument)->profile;
        unsigned note=step->note<CT_OFF?(unsigned)ct_bound(step->note+transpose,0,native?253:127):step->note;
        ct_step_event(s,t,note,instrument,step->fx,step->value,duration*step->gate/16U);
        if(!s->playing)break;
    }
    s->defer_tables=0;
}
static CT_AUDIO void ct_record_stop(CtState *s,unsigned notice){s->recording=s->record_grow=s->record_source=s->record_linear=0;s->collect_request=1;if(notice)s->notice=(uint8_t)notice;}
/* Reserve missing links before publishing references; bounded by 16 rows. */
static CT_AUDIO unsigned ct_record_prepare(CtState *s,unsigned song,unsigned link){
    if(s->record_busy||s->record_read!=s->record_write)return 0;
    CtProject *p=&s->project;unsigned chain=s->play_scope==CT_CHAIN_PAGE?s->loop_chains[s->record_track]:CT_SONG_AT(p,song,s->record_track),fresh=chain>=CT_CHAINS;
    if(!fresh&&link<16&&CT_CHAIN_AT(p,chain)[link].phrase<CT_PHRASES)return 1;
    if(link>=16){ct_record_stop(s,17);return 0;}
    if(fresh){chain=ct_free_block(p,0);if(chain==CT_EMPTY){ct_record_stop(s,16);return 0;}}
    uint8_t used[CT_PHRASES]={0},ids[16];unsigned need=0,count=0;
    for(unsigned r=0;r<=link;++r)if(CT_CHAIN_AT(p,chain)[r].phrase>=CT_PHRASES)++need;
    for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r)if(CT_CHAIN_AT(p,c)[r].phrase<CT_PHRASES)used[CT_CHAIN_AT(p,c)[r].phrase]=1;
    for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned r=0;r<16;++r){const CtStep *v=&p->phrase[f][r];if(v->note!=CT_EMPTY||v->instrument!=CT_EMPTY||v->fx||v->value)used[f]=1;}
    for(unsigned f=0;f<CT_PHRASES&&count<need;++f)if(!used[f])ids[count++]=(uint8_t)f;
    if(count<need){ct_record_stop(s,16);return 0;}
    count=0;for(unsigned r=0;r<=link;++r)if(CT_CHAIN_AT(p,chain)[r].phrase>=CT_PHRASES){unsigned f=ids[count++];CT_CHAIN_AT(p,chain)[r]=(CtLink){(uint8_t)f,0};p->owned.phrase[f/8]|=(uint8_t)(1U<<(f%8));}
    if(fresh){if(s->play_scope==CT_CHAIN_PAGE)s->loop_chains[s->record_track]=s->chain=(uint8_t)chain;else CT_SONG_AT(p,song,s->record_track)=(uint8_t)chain;CT_CHAIN_OWNED(p,chain/8)|=(uint8_t)(1U<<(chain%8));}
    s->dirty=1;ct_song_length(p);return 1;
}
static CT_AUDIO void ct_record_begin(CtState *s){
    s->record_track=s->track;s->record_grow=s->playing&&s->play_scope<=CT_CHAIN_PAGE&&!s->loop_bundle;
    if(!s->record_grow){
        if(s->playing){
            if(s->chain_play[s->record_track]>=16){ct_record_stop(s,26);return;}
            unsigned phrase=s->play_scope==CT_PHRASE_PAGE?s->loop_phrases[s->record_track]:
                s->loop_bundle?s->preview.chain[s->chain_play[s->record_track]].phrase:
                s->loop_chains[s->record_track]<CT_CHAINS?CT_CHAIN_AT(&s->project,s->loop_chains[s->record_track])[s->chain_play[s->record_track]].phrase:CT_EMPTY;
            if(phrase<(s->loop_bundle?s->preview.phrase_count:CT_PHRASES))s->play_mask|=(uint8_t)(1U<<s->record_track);
            else ct_record_stop(s,26);
        }
        return;
    }
    unsigned link=s->chain_play[s->record_track];if(link>=16)link=0;
    unsigned song=s->song_cursor[s->record_track];
    if(ct_record_prepare(s,song,link)){s->chain_play[s->record_track]=(uint8_t)link;s->play_mask|=(uint8_t)(1U<<s->record_track);}

}
CT_AUDIO void ct_transport(CtState *s, int play) {
    if(!s->midi.remote){
        if(s->midi.locked){if(!play)s->midi.running=s->midi.armed=0;}
        else if(play||s->playing){
            /* Never lose Stop behind a full queue of old clocks. Start's first
             * F8 coincides with row zero, so another device shares the downbeat. */
            if((uint8_t)(s->midi.out_write-s->midi.out_read)>30)s->midi.out_read=s->midi.out_write;
            s->midi.out[s->midi.out_write++&31]=(uint8_t)(play?0xfa:0xfc);
            if(play)s->midi.out[s->midi.out_write++&31]=0xf8;
        }
    }
    s->playing = play != 0;
    if (!play) {
        s->countin_left=s->click_frames=0;
        ct_record_stop(s,0);
        for (unsigned i=0; i<CT_TRACKS; ++i) {ct_release_voice(&s->voice[i]);s->voice[i].delay_ticks=s->voice[i].kill_pending=0;}
        if(s->arp_sustain){ct_release_voice(&s->voice[CT_TRACKS+CT_ARP]);s->held_count[CT_ARP]=0;for(unsigned i=0;i<16;++i)s->arp_pressed[i]=0;}
        return;
    }
    s->command_bpm=0;s->command_phase=0;s->command_master[0]=s->command_master[1]=7;
    s->song_start=s->song_edit;s->record_phase=0;if(s->recording||s->project.metronome)s->click_frames=220;
    s->song_play = s->song_edit; s->step_play = 0; s->row_phase = 0;
    s->swing_phase=0;s->swing_current=s->project.swing;
    memset(s->phrase_loops,0,sizeof s->phrase_loops);
    memset(s->phrase_hop,CT_EMPTY,sizeof s->phrase_hop);
    s->pending_scene = CT_SONG;
    for (unsigned i=0; i<CT_TRACKS; ++i){s->chain_play[i]=(uint8_t)(s->play_scope==CT_CHAIN_PAGE?s->chain_row:0);s->phrase_row[i]=0;s->song_cursor[i]=s->song_edit;}
    if(s->recording){ct_record_begin(s);
        if(s->held_count[CT_ARP]&&!s->bundle_edit&&(ct_tonal_active(s)||s->quick_preset||(s->arp_active&&s->live_mode==CT_ARP))){
            s->record_source=(uint8_t)ct_arp_record_kind(s);
            s->record_source_pos=65535;s->record_root=s->held[CT_ARP][s->held_count[CT_ARP]-1];}
    }
    ct_play_row(s);
    ct_command_tick(s);
}

static CT_AUDIO void ct_advance_chain(CtState *s,unsigned t){
        unsigned c=s->play_scope==CT_CHAIN_PAGE?s->loop_chains[t]:CT_SONG_AT(&s->project,s->song_cursor[t],t);
        unsigned next=s->chain_play[t]+1;
        if(s->record_grow&&t==s->record_track&&next<16)
            ct_record_prepare(s,s->song_cursor[t],next);
        unsigned valid=next<16&&(s->loop_bundle?next<s->preview.chain_length:c<CT_CHAINS&&CT_CHAIN_AT(&s->project,c)[next].phrase<CT_PHRASES);
        if(valid){s->chain_play[t]=(uint8_t)next;return;}
        s->chain_play[t]=0;
        if(s->play_scope==CT_CHAIN_PAGE){if(s->record_grow&&t==s->record_track){ct_transport(s,0);}return;}
        unsigned row=s->song_cursor[t]+1;
        if(s->record_grow&&t==s->record_track){
            if(row>=CT_SONG)ct_record_stop(s,16);
            else ct_record_prepare(s,row,0);
        }
        unsigned length=s->project.song_length?s->project.song_length:CT_SONG;
        if(length<=s->song_start)length=s->song_start+1;
        if(row>=length)row=s->song_start;
        /* A launch at row N never brings rows 0..N-1 back into the take. */
        for(unsigned scan=s->song_start;scan<length;++scan){
            if(CT_SONG_AT(&s->project,row,t)<CT_CHAINS)break;
            if(++row>=length)row=s->song_start;
        }
        s->song_cursor[t]=(uint8_t)row;
}
static CT_AUDIO void ct_advance(CtState *s) {
    s->step_play=(s->step_play+1)&15;
    s->swing_phase^=1;if(!s->swing_phase)s->swing_current=s->project.swing;
    for(unsigned t=0;t<CT_TRACKS;++t){
        if(!(s->play_mask&(1U<<t)))continue;
        if(++s->phrase_row[t]<16)continue;
        s->phrase_row[t]=0;
        if(s->play_scope==CT_PHRASE_PAGE)continue;
        ct_advance_chain(s,t);
    }
    if(s->pending_scene<CT_SONG&&!s->step_play){
        for(unsigned t=0;t<CT_TRACKS;++t){s->song_cursor[t]=(uint8_t)s->pending_scene;s->chain_play[t]=s->phrase_row[t]=0;}
        s->song_start=(uint8_t)s->pending_scene;s->pending_scene=CT_SONG;
    }
    s->song_play=s->song_cursor[s->recording?s->record_track:0];
    ct_play_row(s);
}
static CT_AUDIO void ct_motif_note(CtState *s,unsigned root,unsigned row) {
    unsigned instrument=s->project.live_instrument[CT_ARP];
    const CtInstrument *in=&s->project.instrument[instrument];
    const CtMotifStep *step=&in->motif[row];

    unsigned duration=44100U*60U*in->motif_ticks/(ct_tempo(s)*24U);
    ct_step_event(s,CT_TRACKS+CT_ARP,step->offset==CT_MOTIF_EMPTY?CT_EMPTY:step->offset==CT_MOTIF_OFF?CT_OFF:(unsigned)ct_bound((int)root+step->offset,0,127),step->offset==CT_MOTIF_EMPTY?CT_EMPTY:instrument,
        step->fx,step->value,step->gate?duration*step->gate/16U:0);
}
static CT_AUDIO unsigned ct_bundle_loops(const CtPreset *b){
    if(!b->phrase_count)return b->instrument[0].motif_enabled;unsigned notes=0;
    for(unsigned l=0;l<b->chain_length;++l)for(unsigned r=0;r<16;++r){const CtStep *v=&b->phrase[b->chain[l].phrase][r];
        if(v->note<CT_OFF&&++notes>1)return 1;if(v->note==CT_OFF||((l||r)&&v->fx))return 1;}
    return 0;
}
static CT_AUDIO void ct_bundle_note(CtState *s,unsigned root) {
    const CtPreset *b=&s->preview;root=ct_preset_root(b,root);
    if(b->phrase_count&&!b->chain_length)return;
    if(!b->phrase_count) {
        const CtInstrument *in=&b->instrument[s->bundle_instrument];
        if(!in->motif_enabled){ct_trigger(s,CT_TRACKS+CT_ARP,root,128+s->bundle_instrument,0,0,0);return;}
        const CtMotifStep *m=&in->motif[s->preview_row%in->motif_length];

        unsigned duration=44100U*60U*in->motif_ticks/(ct_tempo(s)*24U);
        ct_step_event(s,CT_TRACKS+CT_ARP,m->offset==CT_MOTIF_EMPTY?CT_EMPTY:m->offset==CT_MOTIF_OFF?CT_OFF:(unsigned)ct_bound((int)root+m->offset,0,127),m->offset==CT_MOTIF_EMPTY?CT_EMPTY:128+s->bundle_instrument,
            m->fx,m->value,m->gate?duration*m->gate/16U:0);return;
    }
    CtLink link=b->chain[s->preview_chain];
    const CtStep *step=&b->phrase[link.phrase][s->preview_row];

    const CtLsdjInstrument *native=&b->lsdj_instrument[step->instrument==CT_EMPTY?(s->voice[CT_TRACKS+CT_ARP].instrument&7):step->instrument];
    int note=(int)step->note+(int)root-b->root+link.transpose;
    unsigned duration=ct_row_limit(s)/(ct_tempo(s)*400U);
    ct_step_event(s,CT_TRACKS+CT_ARP,step->note>=CT_OFF?step->note:(unsigned)ct_bound(note,0,native->profile?253:127),step->instrument==CT_EMPTY?CT_EMPTY:128+step->instrument,
        step->fx,step->value,step->gate?duration*step->gate/16U:0);
}
/* LIVE ARP uses integer project rows, including project swing. Its sound and
 * the recorded rows are produced by the same step function. */
static CT_AUDIO void ct_arp_row(CtState *s,unsigned row){
    unsigned count=ct_arp_count(s);if(!count)return;
    unsigned tonal=s->arp_source==CT_ARP_TONAL;
    unsigned division=tonal?ct_tonal_grid_div(s->tonal_grid):s->project.arp_div;
    unsigned span=ct_arp_grid_rows(division),within=row%span;
    unsigned id=s->preview_valid?128:s->project.live_instrument[CT_ARP];
    if(!division){
        /* C is the actual command: one sustained envelope, pitch changes at the
         * command clock and the instrument CMD/RATE. Never retrigger per tone. */
        if(!row){uint8_t notes[3],command=0;if(tonal)ct_tonal_chord(&s->tonal,s->tonal_root,notes,&command);
            else {notes[0]=ct_arp_notes(s)[0];unsigned a=count>1?(ct_arp_notes(s)[1]+12-notes[0]%12)%12:0,b=count>2?(ct_arp_notes(s)[2]+12-notes[0]%12)%12:0;command=(uint8_t)((a<<4)|b);}
            ct_step_event(s,CT_TRACKS+CT_ARP,notes[0],id,'C',command,0);}
        return;
    }
    unsigned index=(row/span)%(count*(tonal?1:s->project.arp_octaves));
    if(!within){unsigned note=ct_arp_notes(s)[index%count]+12*(index/count);
        uint32_t gate=span==1?ct_row_limit(s)/(ct_tempo(s)*400U)*12/16:0;
        ct_trigger(s,CT_TRACKS+CT_ARP,note>127?127:note,id,0,0,gate);
    }else if(within==span*3/4&&!(ct_native_patch(s,id)->profile&CT_ENV_ADSR))ct_release_voice(&s->voice[CT_TRACKS+CT_ARP]);
}
static CT_AUDIO void ct_stream_row(CtState *s){
    if(s->record_source==CT_RECORD_NOTE)return; /* Discrete key presses, no range overwrite. */
    unsigned stream=s->recording&&s->record_source&&!s->loop_bundle;
    if(stream){
        if(!s->held_count[CT_ARP]){ct_record_enqueue(s,CT_RECORD_CLEAR,60);return;}
        ++s->record_source_pos;
        if(s->record_source==CT_RECORD_BUNDLE){
            if(s->preview.phrase_count){if(!s->preview.chain_length)return;s->preview_chain=(uint8_t)((s->record_source_pos/16)%s->preview.chain_length);s->preview_row=s->record_source_pos%16;}
            else {const CtInstrument *in=&s->preview.instrument[0];
                unsigned rows=in->motif_ticks/6; if(!rows)rows=1;
                s->preview_row=in->motif_enabled&&in->motif_length?(uint8_t)((s->record_source_pos/rows)%in->motif_length):0;}
            const CtInstrument *in=&s->preview.instrument[0];
            if(s->preview.phrase_count||(in->motif_enabled&&in->motif_ticks>=6&&!(s->record_source_pos%(in->motif_ticks/6))))ct_bundle_note(s,s->record_root);
        }else ct_arp_row(s,s->record_source_pos);
        if(s->playing&&s->recording&&s->record_source)ct_record_enqueue(s,s->record_source,s->record_root);
    }else if(s->arp_source&&ct_arp_count(s)){s->arp_internal=1;ct_arp_row(s,++s->arp_grid_row);s->arp_internal=0;}
}
CT_AUDIO unsigned ct_print_motif(CtState *s,unsigned root) {
    unsigned instrument=s->project.live_instrument[CT_ARP];
    const CtInstrument *in=&s->project.instrument[instrument];
    /* Printing is lossless only on the current six-tick phrase grid. */
    if(!in->motif_enabled || root>127 || in->motif_ticks!=6 || s->playing) return 0;
    unsigned count=in->motif_length;if(count>16U-s->row)return 0;
    
    for(unsigned i=0;i<count;++i) {
        const CtMotifStep *source=&in->motif[i];CtStep *dest=&s->project.phrase[s->phrase][s->row+i];
        dest->note=source->offset==CT_MOTIF_EMPTY?CT_EMPTY:source->offset==CT_MOTIF_OFF?CT_OFF:
            (uint8_t)ct_bound((int)root+source->offset,0,127);
        dest->instrument=(uint8_t)instrument;dest->gate=source->gate;
        dest->fx=source->fx;dest->value=source->value;
    }
    s->dirty=1;return count;
}
CT_AUDIO void ct_audition_step(CtState *s,const CtStep *step,unsigned local){
    unsigned id=step->instrument==CT_EMPTY?(local?128+s->bundle_instrument:s->instrument):step->instrument+(local?128:0);
    ct_trigger(s,CT_TRACKS+CT_LEAD,step->note,id,0,0,0);
    s->voice[CT_TRACKS+CT_LEAD].gate_left=11025;
}
CT_AUDIO void ct_refresh_selected_type(CtState *s){unsigned id=(s->bundle_edit?128:0)+(s->bundle_edit?s->bundle_instrument:s->instrument);
    for(unsigned voice=0;voice<CT_VOICES;++voice){CtVoice *v=&s->voice[voice];if(v->active&&v->instrument==id&&v->native.type!=ct_sound(s,id)->type)ct_trigger(s,voice,v->note,id,0,0,0);}}
static CT_AUDIO unsigned ct_keyboard_note(const CtState *s,unsigned note){
    unsigned id=s->audition_direct?(s->audition_local?128:0)+s->audition_instrument:s->bundle_edit?128+s->bundle_instrument:(s->quick_preset&&s->preview_valid?128:s->instrument);
    const CtLsdjInstrument *n=ct_native_patch(s,id);
    if(ct_sound(s,id)->type==CT_SAMPLE&&(n->kit[0]&0xfc)==0x80){unsigned count=ct_kit_count(n->kit[0]&3);return (note+count*53-53)%count;}
    return note;
}
CT_AUDIO void ct_live(CtState *s, unsigned part, unsigned note, int on) {
    if (part>=3 || note>127) return;
    if(part==CT_ARP){
        if(on){s->arp_tail=0;s->arp_internal=0;}
        else if(s->held_count[CT_ARP]>s->arp_tail){s->arp_tail=s->held_count[CT_ARP];memcpy(s->arp_tail_notes,s->held[CT_ARP],s->arp_tail);}
    }
    if(on&&s->tonal_dialog)return;
    if(on&&part==CT_ARP&&ct_tonal_active(s)&&ct_tonal_conflict(s,s->preview_valid?128:s->project.live_instrument[CT_ARP])){
        ct_tonal_enable(s,0);return;
    }
    if(part==CT_ARP&&ct_tonal_active(s)){
        unsigned at=0,count=s->tonal_count;
        while(at<count&&s->tonal_keys[at]!=note)++at;
        if(on){if(at<count||count==32)return;s->tonal_keys[count++]=(uint8_t)note;}
        else {if(at==count)return;for(unsigned i=at+1;i<count;++i)s->tonal_keys[i-1]=s->tonal_keys[i];--count;}
        s->tonal_count=(uint8_t)count;
        if(!count){if(!s->arp_sustain){s->held_count[CT_ARP]=0;ct_release_voice(&s->voice[CT_TRACKS+CT_ARP]);}return;}
        /* Last pressed key wins; octave duplicates remain independently held. */
        unsigned root=s->tonal_keys[count-1]%12;
        if(!on&&root==s->tonal_root)return;
        s->tonal_root=(uint8_t)root;
        s->held_count[CT_ARP]=(uint8_t)ct_tonal_chord(&s->tonal,root,s->held[CT_ARP],0);
        s->arp_grid_row=0;s->arp_phase=0;
        if(s->held_count[CT_ARP])ct_arp_row(s,0);else {s->voice[CT_TRACKS+CT_ARP].active=0;}
        if(!on&&s->recording&&s->playing&&s->record_source){
            s->record_source_pos=0;s->record_root=s->held[CT_ARP][0];
            ct_record_enqueue(s,s->held_count[CT_ARP]?CT_RECORD_TONAL:CT_RECORD_CLEAR,s->record_root);
        }
        return;
    }
    if(part==CT_ARP){
        unsigned bit=1U<<(note&7),was=s->arp_pressed[note>>3]&bit;
        if(on){
            unsigned any=0;for(unsigned i=0;i<16;++i)any|=s->arp_pressed[i];
            if(s->arp_sustain&&!any&&!was){s->held_count[CT_ARP]=0;ct_release_voice(&s->voice[CT_TRACKS+CT_ARP]);}
            s->arp_pressed[note>>3]|=(uint8_t)bit;
            unsigned cap=s->arp_source?s->arp_limit:1;
            if(s->arp_sustain&&!was&&s->held_count[CT_ARP]>=cap){
                for(unsigned i=1;i<s->held_count[CT_ARP];++i)s->held[CT_ARP][i-1]=s->held[CT_ARP][i];
                --s->held_count[CT_ARP];
            }
        } else {s->arp_pressed[note>>3]&=(uint8_t)~bit;if(s->arp_sustain)return;}
    }
    unsigned count=s->held_count[part], at=0;
    while (at<count && s->held[part][at]!=note) ++at;
    if (on) {
        if (at<count || count==32) return;
        s->held[part][count]=(uint8_t)note; s->held_count[part]=(uint8_t)(count+1);
        if(part==CT_ARP && s->preview_valid && !s->arp_source) {
            s->preview_done=0;s->preview_phase=0;s->preview_row=0;s->preview_chain=0;ct_bundle_note(s,note);
        } else if(part==CT_ARP && !s->arp_source && s->project.instrument[s->project.live_instrument[CT_ARP]].motif_enabled) {
            ct_release_voice(&s->voice[CT_TRACKS+CT_ARP]);s->arp_phase=0;s->arp_index=0;ct_motif_note(s,note,0);
        } else if(part==CT_ARP&&s->arp_source){
            if(!count||!s->project.arp_div){s->arp_grid_row=0;s->arp_phase=0;ct_arp_row(s,0);}
        } else if (part!=CT_ARP || count==0) {
            ct_trigger(s,CT_TRACKS+part,note,s->audition_direct?(s->audition_local?128:0)+s->audition_instrument:s->bundle_edit?128+s->bundle_instrument:
                s->page==CT_LIVE_PAGE ? s->project.live_instrument[part] : s->instrument,0,0,0);
            if (part==CT_ARP) { s->arp_phase=0; s->arp_index=0; }
        }
    } else if (at<count) {
        for (unsigned i=at+1;i<count;++i) s->held[part][i-1]=s->held[part][i];
        s->held_count[part]=(uint8_t)(--count);
        if (!count) {
            if(part==CT_ARP&&s->arp_source==CT_ARP_LIVE&&!s->project.arp_div){
                s->arp_internal=1;ct_arp_row(s,0);s->arp_internal=0;
            }
            ct_release_voice(&s->voice[CT_TRACKS+part]);
        }
        else if(part==CT_ARP&&s->arp_source==CT_ARP_LIVE&&!s->project.arp_div)ct_arp_row(s,0);
        else if (part!=CT_ARP && s->voice[CT_TRACKS+part].note==note)
            ct_trigger(s,CT_TRACKS+part,s->held[part][count-1],s->audition_direct?(s->audition_local?128:0)+s->audition_instrument:s->bundle_edit?128+s->bundle_instrument:
                s->page==CT_LIVE_PAGE?s->project.live_instrument[part]:s->instrument,0,0,0);
    }
}
static CT_AUDIO int32_t ct_voice_sample(CtState *s, CtVoice *v) {
    if (!v->active) return 0;
    const CtInstrument *in=ct_sound(s,v->instrument);
    if (v->gate_left && --v->gate_left==0) ct_release_voice(v);
    if(v->native.on)return ct_native_sample(s,v);
    unsigned tick_frames=44100U*60U/(ct_tempo(s)*24U);
    const CtInstrument *table=ct_table_sound(s,v->instrument);
    unsigned table_tick=v->age/(tick_frames*table->table_speed);
    unsigned table_row=table_tick;
    if (table_row>=table->table_length) table_row=table->table_loop ? table_row%table->table_length : table->table_length-1;
    const CtTableStep *entry=&table->table[table_row];
    int note=v->note+entry->pitch;
    if (v->fx==CT_FX_ARP||v->fx=='C') {
        unsigned pos=((v->fx=='C'?v->chord_age++:v->age)/tick_frames)%((v->fx=='C'&&!(v->value&15))?2:3);
        note+=pos==1 ? v->value>>4 : pos==2 ? v->value&15 : 0;
    }
    uint32_t increment=increments[ct_bound(note,0,127)];
    if (v->fx==CT_FX_SLIDE) {
        uint32_t target=increments[ct_bound(note+(int8_t)v->value,0,127)];
        int64_t diff=(int64_t)target-v->increment;
        v->increment=(uint32_t)((int64_t)v->increment+diff/2048);
        increment=v->increment;
    }
    if (v->fx==CT_FX_VIB) {
        unsigned phase=(v->age/86U)&255U;
        int tri=phase<128 ? (int)phase-64 : 191-(int)phase;
        increment=(uint32_t)((int64_t)increment+((int64_t)increment*tri*(v->value&15))/32768);
    }
    v->phase+=increment;
    int32_t raw;
    unsigned shape=entry->shape;
    if (in->type==CT_PULSE) {
        unsigned duty=v->duty_override?v->command_duty:v->fx==CT_FX_DUTY ? v->value&3 : (in->duty+shape)&3;
        unsigned threshold=duty==0 ? 32 : duty==1 ? 64 : duty==2 ? 128 : 192;
        raw=(v->phase>>24)<threshold ? 32767 : -32767;
    } else if (in->type==CT_WAVE) {
        unsigned wave=(in->wave_index+shape)&3, p=v->phase>>27, fraction=(v->phase>>19)&255;
        int a=in->wave[wave][p], b=in->wave[wave][(p+1)&31];
        raw=((a*256+(b-a)*(int)fraction)-1920)*17;
    } else if(in->type==CT_NOISE) {
        if(table_tick!=v->table_tick && (table->table_loop || table_tick<table->table_length)) {
            v->table_tick=table_tick;
            if(entry->noise_op==1) gbn_shape(&v->noise,entry->noise_value);
            if(entry->noise_op==2) {
                /* LSDJ 3.x SHAPE is the bitwise complement of NR43. Each
                 * nibble wraps independently; no continuous pitch glide. */
                unsigned sh=(unsigned)(v->noise.nr43^255U),add=entry->noise_value;
                sh=((((sh&0xf0U)+(add&0xf0U))&0xf0U)|(((sh&15U)+(add&15U))&15U));
                gbn_shape(&v->noise,(uint8_t)(sh^255U));
            }
            if(entry->noise_op==3) ct_release_voice(v);
        }
        if(v->fx==CT_FX_NOISE) gbn_shape(&v->noise,v->value);
        v->noise_fraction+=4194304U;
        unsigned cycles=v->noise_fraction/44100U;v->noise_fraction%=44100U;
        raw=gbn_advance(&v->noise,cycles);
    } else {
        const CtSample *sample=v->instrument&128?&s->preview.sample[in->sample_slot]:&s->project.sample[in->sample_slot];
        unsigned length=sample->frames_lo|((unsigned)sample->frames_hi<<8);
        unsigned position=v->sample_phase>>16;
        if(!length) { raw=0;ct_release_voice(v); }
        else {
            if(position>=length) {
                if(sample->loop) { position%=length;v->sample_phase=position<<16; }
                else { position=length-1;ct_release_voice(v); }
            }
            uint8_t pair=sample->data[position/2];
            unsigned value=position&1 ? pair&15 : pair>>4;
            raw=(int32_t)value*4369-32768;
            if(!v->released) v->sample_phase+=v->sample_increment;
        }
    }
    int32_t target=32767;
    unsigned attack=44U*(in->attack*4U+1U);
    if (v->released) target=0;
    else if (in->type==CT_NOISE) target=32767;
    else if (v->age<attack) target=(int32_t)(v->age*32767U/attack);
    else {
        unsigned decay=441U*(in->decay+1U), elapsed=v->age-attack;
        int sustain=in->sustain*2184;
        target=elapsed<decay ? 32767-(int32_t)((uint32_t)(32767-sustain)*elapsed/decay) : sustain;
    }
    if (v->released) {
        int32_t amount=32767/(44*(in->release*4+1))+1;
        v->envelope=v->envelope>amount ? v->envelope-amount : 0;
    } else v->envelope+=(target-v->envelope)/16;
    /* A short per-voice lowpass and envelope ramps soften brittle transitions. */
    int32_t sample=(int32_t)(((int64_t)raw*v->envelope*in->volume*entry->volume)/(32768*225));
    if(in->type==CT_NOISE) v->last_sample=sample;
    else v->last_sample+=(sample-v->last_sample)/2;
    if (v->released && !v->envelope && v->last_sample>=-2 && v->last_sample<=2) {
        v->active=0; v->last_sample=0;
    }
    if (v->age<0x7fffffffU) ++v->age;
    unsigned coefficient=in->type==CT_NOISE ? (in->noise_filter==1 ? 29633U : 32637U) : 32600U;
    int32_t highpass=v->last_sample-v->hp_input+(int32_t)(((int64_t)v->hp_output*coefficient)/32768);
    if(in->type==CT_NOISE && in->noise_filter==2) highpass=v->last_sample;
    v->hp_input=v->last_sample; v->hp_output=highpass;
    return highpass;
}
CT_AUDIO void ct_render(CtState *s, int32_t *out, unsigned frames) {
    if (!out) return;
    if(s->arp_tap_pending&&(uint32_t)(s->clock_frames-s->arp_tap_clock)>=13230U&&!s->library_request&&!s->name_dialog&&!s->capture_dialog&&!s->save_dialog){s->arp_tap_pending=0;ct_arp_button(s,0);}
    unsigned focused=CT_VOICES;
    if(s->page==CT_LIVE_PAGE)focused=s->live_mode==CT_SPLIT?CT_VOICES+1:CT_TRACKS+((s->quick_preset&&s->preview_valid&&!s->arp_source)?CT_ARP:s->live_mode);
    if(s->page==CT_PHRASE_PAGE){
        if(s->ghost_key<27&&s->key_note[s->ghost_key]!=CT_EMPTY)focused=CT_TRACKS+s->key_voice[s->ghost_key];
        else if(s->playing&&s->bundle_edit==s->loop_bundle&&(s->play_mask&(1U<<s->track))&&
            ct_active_phrase(s,s->track)==(s->bundle_edit?s->bundle_phrase:s->phrase))focused=s->track;
    }
    if(s->scope_voice!=focused){s->scope_voice=(uint8_t)focused;
        for(unsigned i=0;i<CT_SCOPE_FRAMES;++i)s->phrase_scope_samples[i]=0;}
    if(s->scope_enabled!=s->scope_active){
        s->scope_active=s->scope_enabled;s->scope_head=0;
        for(unsigned i=0;i<CT_SCOPE_FRAMES;++i)s->scope_samples[i]=s->phrase_scope_samples[i]=s->pulse_scope[0][i]=s->pulse_scope[1][i]=0;
    }
    for (unsigned f=0;f<frames;++f) {
        if(s->countin_left&&!s->midi.locked){
            s->countin_phase+=ct_tempo(s);
            if(s->countin_phase>=44100U*60U){s->countin_phase-=44100U*60U;
                if(!--s->countin_left)ct_transport(s,1);else s->click_frames=220;
            }
        }
        if(s->playing&&!s->midi.locked){s->record_phase+=ct_tempo(s);
            if(s->record_phase>=44100U*60U){s->record_phase-=44100U*60U;if(s->recording||s->project.metronome)s->click_frames=220;}}
        if(!s->voice[CT_TRACKS+CT_ARP].active)s->arp_tail=0;
        ct_midi_sample(s);
        unsigned live_clock=s->midi.locked?s->midi.frame_step:ct_tempo(s);
        if (s->playing&&!s->midi.locked) {
            s->row_phase+=ct_tempo(s)*400U;
            uint32_t limit=ct_row_limit(s);
            if (s->row_phase>=limit) { s->row_phase-=limit; ct_advance(s); }
        }
        if(!s->midi.locked)s->command_phase+=ct_tempo(s)*24U;
        if(s->command_phase>=44100U*60U){s->command_phase-=44100U*60U;ct_command_tick(s);if(s->playing&&(uint8_t)(s->midi.out_write-s->midi.out_read)<32)s->midi.out[s->midi.out_write++&31]=0xf8;}
        /* Swing row boundaries may fall between straight command ticks. */
        for(unsigned i=0;i<CT_VOICES;++i){unsigned voice=ct_voice_order[i];CtNativeVoice *n=&s->voice[voice].native;
            if(n->table_fresh){n->table_fresh=0;ct_native_table_step(s,voice);}}
        s->arp_internal=1;
        if(s->playing&&s->recording&&s->record_source) {
            /* The project row clock drives both audition and expanded REC. */
        } else if(ct_arp_count(s) && s->preview_valid && !s->arp_source) {
            const CtInstrument *in=&s->preview.instrument[s->bundle_instrument];
            if(!s->preview_done&&((s->preview.phrase_count&&s->preview.chain_length) || (!s->preview.phrase_count&&in->motif_enabled))) {
                unsigned ticks=s->preview.phrase_count?6:in->motif_ticks;
                unsigned swing=(s->preview_row&1)?100-s->project.swing:100+s->project.swing;
                unsigned limit=s->preview.phrase_count?44100U*60U*swing:44100U*60U*ticks;
                s->preview_phase+=live_clock*(s->preview.phrase_count?400U:24U);
                if(s->preview_phase>=limit) {
                    s->preview_phase-=limit;
                    if(++s->preview_row==(s->preview.phrase_count?16:in->motif_length)) {s->preview_row=0;
                        if(s->preview.phrase_count)
                        s->preview_chain=(uint8_t)((s->preview_chain+1)%s->preview.chain_length);
                        if(!s->preview_chain&&!ct_bundle_loops(&s->preview))s->preview_done=1;}
                    if(!s->preview_done)ct_bundle_note(s,ct_arp_notes(s)[ct_arp_count(s)-1]);
                }
            }
        } else if(ct_arp_count(s)&&s->arp_source){
            if(!s->playing){unsigned swing=(s->arp_grid_row&1)?100-s->project.swing:100+s->project.swing;
                s->arp_phase+=live_clock*400U;
                if(s->arp_phase>=44100U*60U*swing){s->arp_phase-=44100U*60U*swing;ct_arp_row(s,++s->arp_grid_row);}
            }
        } else if (ct_arp_count(s) && s->project.instrument[s->project.live_instrument[CT_ARP]].motif_enabled) {
            const CtInstrument *arp=&s->project.instrument[s->project.live_instrument[CT_ARP]];
            unsigned count=ct_arp_count(s);
            unsigned motif=arp->motif_enabled&&!s->arp_source;
            unsigned threshold=44100U*60U*(motif?arp->motif_ticks:1U);
            s->arp_phase+=live_clock*(motif?24U:s->project.arp_div);
            if(s->arp_phase>=threshold) {
                s->arp_phase-=threshold;
                if(motif) {
                    s->arp_index=(uint8_t)((s->arp_index+1)%arp->motif_length);
                    ct_motif_note(s,ct_arp_notes(s)[count-1],s->arp_index);
                } else {
                    unsigned index=(++s->arp_index)%(count*s->project.arp_octaves);
                    unsigned note=ct_arp_notes(s)[index%count]+12U*(index/count);
                    ct_trigger(s,CT_TRACKS+CT_ARP,(unsigned)ct_bound((int)note,0,127),s->bundle_edit?128+s->bundle_instrument:s->project.live_instrument[1],0,0,0);
                }
            }
        }
        s->arp_internal=0;
        int32_t left=0,right=0,focus_sample=0;
        for (unsigned v=0;v<CT_VOICES;++v) {
            int32_t sample=ct_voice_sample(s,&s->voice[v]);
            sample=(int32_t)((int64_t)sample*s->voice[v].velocity/100);
            unsigned gain=v<CT_TRACKS ? CT_GAIN_AT(&s->project,v) : CT_MIX_UNITY;
            if(gain>15){sample=(int32_t)((int64_t)sample*ct_boost_q12[gain-16]/4096);gain=15;}
            if(v<2&&s->scope_enabled)s->pulse_scope[v][s->scope_head]=(int16_t)ct_bound(sample*(int32_t)gain/128,-32768,32767);
            if(v==focused||(focused==CT_VOICES+1&&v>=CT_TRACKS))focus_sample+=sample*(int32_t)gain;
            if(s->voice[v].native.on||s->voice[v].output_override){
                unsigned output=s->voice[v].native.on?s->voice[v].native.output:s->voice[v].command_output;
                if(output&1)left+=sample*(int32_t)gain;
                if(output&2)right+=sample*(int32_t)gain;
            }else {
                unsigned pan=ct_sound(s,s->voice[v].instrument)->pan;
                left+=sample*(int32_t)gain*(int32_t)(15-pan)/15;
                right+=sample*(int32_t)gain*(int32_t)pan/15;
            }
        }
        if(s->click_frames){int32_t click=((s->click_frames/8)&1?1:-1)*(int32_t)s->click_frames*640;left+=click;right+=click;--s->click_frames;}
        /* Headroom for eight voices; signed Q23. Master is applied by FM1 APP. */
        if(s->command_master[0]!=7)left=left*s->command_master[0]/7;
        if(s->command_master[1]!=7)right=right*s->command_master[1]/7;
        out[f*2]=ct_bound(left*2,-8388608,8388607); out[f*2+1]=ct_bound(right*2,-8388608,8388607);
        /* Preserve every frame of the clipped pre-MASTER stereo mean in Q15.
         * No temporal smoothing or screen-coordinate quantization in audio. */
        if(s->scope_enabled){
            s->scope_samples[s->scope_head]=(int16_t)((out[f*2]+out[f*2+1])/512);
            s->phrase_scope_samples[s->scope_head]=(int16_t)ct_bound(focus_sample/128,-32768,32767);
            if(++s->scope_head==CT_SCOPE_FRAMES)s->scope_head=0;
        }
        ++s->clock_frames;
        if(s->volume_timer)--s->volume_timer;
        if(s->map_timer)--s->map_timer;
        if(s->copy_timer)--s->copy_timer;
        if(s->preset_timer&&!--s->preset_timer)ct_browser_expire(s);
    }
}

static CT_AUDIO int ct_change(uint8_t *p,int delta,int lo,int hi) {
    uint8_t value=(uint8_t)ct_bound((int)*p+delta,lo,hi);
    if (value==*p) return 0;
    *p=value; return 1;
}
static CT_AUDIO unsigned ct_live_part(const CtState *s,unsigned note) {
    (void)s;(void)note;return CT_ARP;
}
/* Display order is independent of stored mode IDs. */
static CT_AUDIO void ct_scale_mode_move(uint8_t *mode,int delta){
    static const uint8_t order[CT_TONAL_MODES]={CT_TONAL_NATURAL,CT_TONAL_HARMONIC,CT_TONAL_MELODIC,CT_TONAL_BLUES,CT_TONAL_PHRYGIAN};
    unsigned at=0;while(at+1<CT_TONAL_MODES&&order[at]!=*mode)++at;
    *mode=order[ct_bound((int)at+delta,0,CT_TONAL_MODES-1)];
}
static CT_AUDIO void ct_edit_knobs(CtState *s,const CtInput *input) {
    if(s->page==CT_SCALE_PAGE){const int16_t *e=input->encoders;
        if(e[2]){int key=ct_bound((s->lead_scale_enabled?(int)s->lead_scale.key+1:0)+e[2],0,12);s->lead_scale_enabled=key!=0;if(key)s->lead_scale.key=(uint8_t)(key-1);}
        ct_change(&s->lead_scale.minor,e[3],0,1);ct_scale_mode_move(&s->lead_scale.mode,e[0]+e[1]+e[4]+e[5]);return;
    }
    if(s->page==CT_GLOBAL_PAGE||s->page==CT_GUIDE_PAGE||(s->page==CT_LIVE_PAGE&&s->live_mode==CT_ARP&&!s->arp_source&&s->preview_valid))return;
    if(s->page==CT_INST_PAGE||s->page==CT_SYNTH_PAGE){ct_lsdj_knobs(s,input);return;}
    if(s->page==CT_SYNTH_PAGE){ct_change(&s->synth_shape,input->encoders[2],0,2);ct_change(&s->synth_width,input->encoders[3],1,31);ct_change(&s->synth_level,input->encoders[4],0,15);ct_change(&s->synth_phase,input->encoders[5],0,31);return;}
    if(s->page==CT_INST_PAGE&&input->encoders[1])s->cursor_col=(uint8_t)ct_bound(s->cursor_col+input->encoders[1],0,1);
    const int16_t *e=input->encoders;
    CtProject *p=&s->project;
    int dirty=0;
    if(s->page==CT_FILES_PAGE)return;
    if(ct_tracker_page(s->page))return;
    CtInstrument *in=s->bundle_edit?&s->preview.instrument[s->bundle_instrument]:&p->instrument[s->instrument];
    if(s->page==CT_INST_PAGE||(s->page==CT_LIVE_PAGE&&s->live_mode!=CT_ARP)||s->page==CT_MIX_PAGE) {
        for(unsigned k=0;k<4;++k)if(e[k+2])s->parameter_focus=(uint8_t)k;
    }
    if (s->page==CT_INST_PAGE) {
        if(s->inst_cursor==CT_INST_TABLE_ROW){
            uint8_t *ref=s->bundle_edit?&s->preview.table_ref[s->bundle_instrument]:&p->table_ref[s->instrument];
            dirty|=ct_change(ref,e[4],0,s->bundle_edit?s->preview.instrument_count-1:CT_INSTRUMENTS-1);

        } else if(!s->inst_page) {
            dirty|=ct_change(&in->type,e[2],0,3);
            if(in->type==CT_NOISE) dirty|=ct_change(&in->noise_nr43,e[3],0,255);
            else if(in->type==CT_SAMPLE) dirty|=ct_change(&in->sample_slot,e[3],0,CT_SAMPLES-1);
            else dirty|=ct_change(&in->duty,e[3],0,3);
            dirty|=ct_change(&in->volume,e[4],0,15); dirty|=ct_change(&in->pan,e[5],0,15);
        } else if(s->inst_page==2) {
            dirty|=ct_change(&in->category,e[2],0,CT_CATEGORIES-1);
            ct_change(&s->name_cursor,e[3],0,11);
            if(e[4]) { int ch=in->name[s->name_cursor];if(!ch)ch=32;
                in->name[s->name_cursor]=(char)ct_bound(ch+e[4],32,90);dirty=1; }
            dirty|=ct_change(&in->noise_filter,e[5],0,2);
        } else if(in->type==CT_NOISE) {
            int volume=ct_bound((in->noise_nr42>>4)+e[2],0,15);
            int pace=ct_bound((in->noise_nr42&7)+e[3],0,7);
            int up=ct_bound(((in->noise_nr42>>3)&1)+e[4],0,1);
            if(e[2]||e[3]||e[4]) { in->noise_nr42=(uint8_t)((volume<<4)|(up<<3)|pace);dirty=1; }
            dirty|=ct_change(&in->noise_length,e[5],0,64);
        } else {
            dirty|=ct_change(&in->attack,e[2],0,100); dirty|=ct_change(&in->decay,e[3],0,100);
            dirty|=ct_change(&in->sustain,e[4],0,15); dirty|=ct_change(&in->release,e[5],0,100);
        }
    } else if (s->page==CT_WAVE_PAGE) {
        ct_change(&s->wave_cursor,e[5],0,31);
        dirty|=ct_change(&in->wave_index,e[3],0,3);
        dirty|=ct_change(&in->wave[in->wave_index][s->wave_cursor],e[2],0,15);
        if(ct_table_id(s,s->bundle_edit?128+s->bundle_instrument:s->instrument)>=32)return;
        CtInstrument *table=s->bundle_edit?&s->preview.instrument[s->preview.table_ref[s->bundle_instrument]]:&p->instrument[p->table_ref[s->instrument]];
        if(ct_change(&table->table_loop,e[4],0,1)){dirty=1;ct_table_dirty(s,ct_table_id(s,s->bundle_edit?128+s->bundle_instrument:s->instrument));}
    } else if (s->page==CT_LIVE_PAGE) {
        if(s->live_mode==CT_ARP&&s->arp_source==CT_ARP_TONAL){
            for(unsigned i=0;i<6;++i)if(e[i])s->parameter_focus=(uint8_t)i;
            CtTonal before=s->tonal;int grid=s->tonal_grid;
            ct_change(&s->tonal.key,e[2],0,11);
            if(ct_change(&s->tonal.minor,e[3],0,1))s->tonal.mode=s->tonal.minor?CT_TONAL_HARMONIC:CT_TONAL_NATURAL;
            ct_scale_mode_move(&s->tonal.mode,e[0]);ct_change(&s->tonal.jazz,e[1],0,2);
            ct_change(&s->tonal.reg,e[5],0,7);
            s->tonal_grid=(int8_t)ct_bound(grid+e[4],-3,3);
            if(memcmp(&before,&s->tonal,sizeof before)||grid!=s->tonal_grid){
                unsigned held=s->held_count[CT_ARP];if(before.key!=s->tonal.key&&!s->tonal_count)s->tonal_root=s->tonal.key;
                if(held||s->tonal_count){s->held_count[CT_ARP]=(uint8_t)ct_tonal_chord(&s->tonal,s->tonal_root,s->held[CT_ARP],0);
                    if(!s->held_count[CT_ARP])s->voice[CT_TRACKS+CT_ARP].active=0;
                    else {s->arp_phase=0;s->arp_grid_row=0;ct_arp_row(s,0);}
                    if(s->playing&&s->recording&&s->record_source){s->record_source_pos=0;
                        ct_record_enqueue(s,s->held_count[CT_ARP]?CT_RECORD_TONAL:CT_RECORD_CLEAR,s->held[CT_ARP][0]);}}
            }
            return;
        }
        if(s->live_mode==CT_ARP && (input->buttons&(1U<<CT_SCL))) {
            if(e[3]){ct_change(&s->arp_limit,e[3],1,5);s->sustain_used=1;
                while(s->held_count[CT_ARP]>s->arp_limit){for(unsigned i=1;i<s->held_count[CT_ARP];++i)s->held[CT_ARP][i-1]=s->held[CT_ARP][i];--s->held_count[CT_ARP];}}
            return;
        }
        if(e[3]){static const uint8_t divisions[4] CT_DATA={1,2,4,0};unsigned at=p->arp_div==0?3:p->arp_div>=4?2:p->arp_div>=2?1:0;
            unsigned next=(unsigned)ct_bound((int)at+e[3],0,3);dirty|=p->arp_div!=divisions[next];p->arp_div=divisions[next];if(s->held_count[CT_ARP]){s->arp_grid_row=0;s->arp_phase=0;ct_arp_row(s,0);}}
        dirty|=ct_change(&p->arp_octaves,e[4],1,3);
    } else if (s->page==CT_MIX_PAGE) {
        ct_change(&s->cursor_col,e[0],0,CT_TRACKS-1);
        for(unsigned k=0;k<CT_TRACKS;++k)dirty|=ct_change(&CT_GAIN_AT(p,k),e[k+1],0,CT_MIX_MAX);
    }

    if(dirty) {
        if(s->bundle_edit)s->preview_dirty=1;
        
        if(s->page==CT_INST_PAGE&&s->grid_clipboard.page==CT_TABLE_PAGE)s->grid_clipboard.valid=0;
        if(s->bundle_edit && in->type==CT_SAMPLE) {
            while(s->preview.sample_count<=in->sample_slot) {
                CtSample *sample=&s->preview.sample[s->preview.sample_count++];
                sample->frames_lo=sample->frames_hi=0;sample->rate_lo=0x40;sample->rate_hi=0x1f;
                sample->root=60;sample->loop=0;
                for(unsigned n=0;n<CT_SAMPLE_FRAMES/2;++n)sample->data[n]=0;
            }
        }
        s->dirty=1;
        if(s->page==CT_INST_PAGE||s->page==CT_TABLE_PAGE||s->page==CT_WAVE_PAGE)
            {s->preset_dirty|=1U<<s->instrument;
             if(!s->bundle_edit)p->instrument_used[s->instrument/8]|=(uint8_t)(1U<<(s->instrument%8));}
    }
}
static const uint8_t setting_rows[] CT_DATA={CT_SET_NAME,CT_SET_TEMPO,CT_SET_METRONOME,CT_SET_SWING,CT_SET_TEXT,
#ifdef CT_PUBLIC_ASSETS
CT_SET_LAYOUT,
#endif
CT_SET_HELP,CT_SET_SCOPE,CT_SET_THEME,CT_SET_FILES,CT_SET_PREFS,CT_SET_PURGE_SEQ,CT_SET_PURGE_INST,CT_SET_MIXER,CT_SET_GUIDE,CT_SET_RESET_PRESETS,CT_SET_SYNC,CT_SET_MIDI_CH,CT_SET_BEATS,CT_SET_USB_HOST};
CT_AUDIO unsigned ct_settings_count(void){return sizeof setting_rows;}
CT_AUDIO unsigned ct_settings_row(unsigned index){return setting_rows[index<sizeof setting_rows?index:0];}
CT_AUDIO unsigned ct_settings_index(unsigned row){for(unsigned i=0;i<sizeof setting_rows;++i)if(setting_rows[i]==row)return i;return 0;}
CT_AUDIO int ct_setting_get(const CtState *s,unsigned n){
    const CtProject *p=&s->project;
    return n==CT_SET_METRONOME?p->metronome:n==CT_SET_SYNC?p->sync_mode:n==CT_SET_MIDI_CH?p->midi_channel:n==CT_SET_BEATS?(p->beats?p->beats:4):n==CT_SET_USB_HOST?s->midi.usb_host:n==CT_SET_TEMPO?(int)ct_tempo(s):n==CT_SET_SWING?p->swing:n==CT_SET_NAMES?p->instrument_names:
        n==CT_SET_TEXT?p->text_entry_mode:n==CT_SET_LAYOUT?(int)ct_font_index(s->layout):n==CT_SET_HELP?s->help_enabled:n==CT_SET_SCOPE?s->scope_enabled:n==CT_SET_AUTOSAVE?s->autosave:s->theme;
}
CT_AUDIO void ct_setting_set(CtState *s,unsigned n,int v){
    CtProject *p=&s->project;
    if(n==CT_SET_SYNC){ct_transport(s,0);ct_panic(s);s->midi.locked=s->midi.running=s->midi.known=s->midi.armed=0;p->sync_mode=(uint8_t)v;}
    else if(n==CT_SET_MIDI_CH){ct_panic(s);memset(s->midi.keys,0,sizeof s->midi.keys);memset(s->midi.sustain,0,sizeof s->midi.sustain);p->midi_channel=(uint8_t)v;}
    else if(n==CT_SET_BEATS)p->beats=(uint8_t)v;
    else if(n==CT_SET_USB_HOST)s->midi.usb_host=(uint8_t)v;
    else if(n==CT_SET_TEMPO){p->bpm_lo=(uint8_t)v;p->bpm_hi=(uint8_t)(v>>8);s->command_bpm=0;}
    else if(n==CT_SET_SWING)p->swing=(uint8_t)v;
    else if(n==CT_SET_NAMES)p->instrument_names=0;
    else if(n==CT_SET_METRONOME){p->metronome=v!=0;if(!v&&!s->recording&&!s->countin_left)s->click_frames=0;}
    else if(n==CT_SET_TEXT)p->text_entry_mode=(uint8_t)v;
    else if(n==CT_SET_LAYOUT){s->layout=(uint8_t)ct_font_id((unsigned)v);}
    else if(n==CT_SET_HELP)s->help_enabled=(uint8_t)v;
    else if(n==CT_SET_SCOPE){s->scope_enabled=(uint8_t)v;}
    else if(n==CT_SET_THEME)s->theme=(uint8_t)v;
    else if(n==CT_SET_AUTOSAVE)s->autosave=(uint8_t)v;
    if(n==CT_SET_METRONOME||n<=CT_SET_TEXT||(n>=CT_SET_SYNC&&n<=CT_SET_BEATS))s->dirty=1;
}
static CT_AUDIO void ct_setting_edit(CtState *s,unsigned row,int value){
    int previous=ct_setting_get(s,row);if(previous==value)return;
    ct_setting_set(s,row,value);
}
static CT_AUDIO void ct_open_files(CtState *s){
    s->page=CT_FILES_PAGE;s->settings_edit=0;
    if(s->project_slot_known)s->file_slot=s->project_slot;
    else {s->file_slot=0;for(unsigned i=0;i<s->file_count;++i)if(!s->files[i].status){s->file_slot=s->files[i].slot;break;}}
}
static CT_AUDIO uint32_t ct_settings_input(CtState *s,const CtInput *in,uint32_t pressed){
    if(in->buttons&(1U<<CT_SEQ))return 0;
    unsigned row=s->settings_cursor;s->settings_edit=0;
    if(pressed&(1U<<CT_GLO)){
        if(row==CT_SET_METRONOME||row==CT_SET_NAMES||row==CT_SET_TEXT||row==CT_SET_HELP||row==CT_SET_SCOPE){ct_setting_edit(s,row,!ct_setting_get(s,row));s->settings_edit=0;}
        else if(row==CT_SET_AUTOSAVE)ct_setting_edit(s,row,(s->autosave+1)%8);
        else if(row==CT_SET_LAYOUT)ct_setting_edit(s,row,(ct_font_index(s->layout)+1)%CT_FONT_COUNT);
        else if(row==CT_SET_RESET_PRESETS){s->reset_dialog=1;s->reset_choice=0;}
        else if(row==CT_SET_RESTORE){ct_transport(s,0);ct_panic(s);s->file_request=6;}
        else if(row==CT_SET_FILES){ct_open_files(s);}
        else if(row==CT_SET_GUIDE){s->page=CT_GUIDE_PAGE;s->settings_edit=0;}
        else if(row==CT_SET_PREFS){if(s->playing)s->notice=3;else s->preferences_request=1;}
        else if(row==CT_SET_PURGE_SEQ||row==CT_SET_PURGE_INST){ct_transport(s,0);ct_panic(s);s->file_request=row==CT_SET_PURGE_SEQ?3:4;}
        else if(row==CT_SET_CAPTURE){if(s->playing)s->notice=3;else {s->capture_mask=7;s->capture_cursor=0;s->capture_root=60;s->capture_dialog=1;}}
        else if(row==CT_SET_SAVE_PRESET){if(s->playing)s->notice=3;else if(s->preview_valid){s->bundle_edit=1;s->capture_mask=s->preview.components;s->library_request=5;}else s->notice=7;}
        else if(row==CT_SET_MIXER)s->page=CT_MIX_PAGE;
    }
    if((in->encoders[4]||in->encoders[5])&&((row>=CT_SET_TEMPO&&row<=CT_SET_THEME)||row==CT_SET_AUTOSAVE||row>=CT_SET_SYNC)){
        int lo=row==CT_SET_BEATS?1:row==CT_SET_TEMPO?30:0;
        int hi=row==CT_SET_SYNC?3:row==CT_SET_MIDI_CH?16:row==CT_SET_BEATS?12:row==CT_SET_AUTOSAVE?7:row==CT_SET_TEMPO?300:row==CT_SET_SWING?50:row==CT_SET_LAYOUT?CT_FONT_COUNT-1:row==CT_SET_THEME?CT_THEME_COUNT-1:1;
        ct_setting_edit(s,row,ct_bound(ct_setting_get(s,row)+in->encoders[4]+in->encoders[5],lo,hi));
    }
    unsigned pos=(unsigned)ct_bound((int)ct_settings_index(s->settings_cursor)+in->encoders[1],0,ct_settings_count()-1);s->settings_cursor=(uint8_t)ct_settings_row(pos);
    unsigned count=(240-16-(s->help_enabled?14:0))/14;uint16_t *first=&s->scroll[CT_GLOBAL_PAGE];if(pos<*first)*first=(uint16_t)pos;else if(pos>=*first+count)*first=(uint16_t)(pos-count+1);
    return pressed&((1U<<CT_GLO)|(1U<<CT_EDIT));
}
/* Resolve transport/navigation chords before standalone release actions. */
static CT_AUDIO uint32_t ct_transport_gestures(CtState *s,const CtInput *in,uint32_t pressed){
    const unsigned play=1U<<CT_PLAY,oct=(1U<<CT_OCT_UP)|(1U<<CT_OCT_DOWN),keys=play|oct;
    unsigned held=in->buttons;
    if(s->transport_page!=s->page){s->transport_pending=0;s->transport_consumed|=(uint16_t)(s->previous_buttons&keys);}
    s->transport_page=s->page;s->transport_consumed&=(uint16_t)held;
    s->transport_pending|=(uint16_t)(pressed&keys);pressed&=~keys;
    unsigned available=held&keys&~s->transport_consumed,consume=0;
    if(held&(1U<<CT_SEQ)){
        if(available&play){pressed|=play;consume|=play;}
        if(available&oct){pressed|=available&oct;consume|=available&oct;}
    }else if((held&(1U<<CT_GLO))&&(available&oct)){pressed|=available&oct;consume|=available&oct;}
    else if((held&(1U<<CT_EDIT))&&!(held&((1U<<CT_HOME)|play))&&
            (s->page==CT_CHAIN_PAGE||s->page==CT_PHRASE_PAGE)&&(available&oct)){
        pressed|=available&oct;consume|=available&oct;
    }else if((held&play)&&(held&oct)&&available==((held&keys))){
        pressed|=play;s->play_all_request=1;consume|=held&keys;
    }else if((held&(1U<<CT_HOME))&&(available&play)){pressed|=play;consume|=play;}
    s->transport_consumed|=(uint16_t)consume;s->transport_pending&=(uint16_t)~consume;
    unsigned released=s->transport_pending&~held;pressed|=released;
    s->transport_pending&=(uint16_t)held;return pressed;
}
static CT_AUDIO void ct_start_window(CtState *s,unsigned all){
    s->play_scope=s->page<=CT_PHRASE_PAGE?s->page:CT_SONG_PAGE;s->loop_track=s->track;
    if(s->page==CT_CHAIN_PAGE)s->chain_row=s->row;
    s->loop_chain=s->chain;s->loop_phrase=s->bundle_edit?s->bundle_phrase:s->phrase;
    s->loop_bundle=s->play_scope!=CT_SONG_PAGE&&s->bundle_edit;
    s->play_mask=(uint8_t)((all||s->play_scope==CT_SONG_PAGE)&&!s->loop_bundle?((1U<<CT_TRACKS)-1):1U<<s->track);
    for(unsigned t=0;t<CT_TRACKS;++t){
        unsigned c=CT_SONG_AT(&s->project,s->song_edit,t);s->loop_chains[t]=(uint8_t)c;
        s->loop_phrases[t]=c<CT_CHAINS?CT_CHAIN_AT(&s->project,c)[s->chain_row].phrase:CT_EMPTY;
    }
    s->loop_chains[s->track]=s->chain;s->loop_phrases[s->track]=s->loop_phrase;
    unsigned record=s->recording;ct_transport(s,0);s->recording=(uint8_t)record;
    if(s->midi.locked||s->project.sync_mode>=CT_SYNC_DIN){
        CtMidi *m=&s->midi;if(!m->locked)m->source=s->project.sync_mode==CT_SYNC_USB;
        m->locked=1;m->running=0;m->armed=1;m->known=1;m->pulses=0;m->last_frame=s->clock_frames;
        if(!m->period)m->period=44100U*60U/(ct_tempo(s)*24U);
        s->countin_left=record?4:0;s->click_frames=0;return;
    }
    if(record){s->countin_left=4;s->countin_phase=0;s->click_frames=220;}else ct_transport(s,1);
}
static CT_AUDIO void ct_track_sound_follow(CtState *s){
    /* Navigation never changes the keyboard audition instrument. */
    s->instrument_track=s->track;
}
static CT_AUDIO unsigned confirmation_input(CtState *s,const CtInput *in,unsigned pressed){
    ct_change(&s->confirmation_choice,in->encoders[0]+in->encoders[1]+in->encoders[5],0,1);
    unsigned choice=pressed&((1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP)|(1U<<CT_FX));
    if(!choice&&(pressed&((1U<<CT_GLO)|(1U<<CT_EDIT)|(1U<<CT_SAVE))))
        choice=1U<<(s->confirmation_choice?CT_OCT_UP:CT_OCT_DOWN);
    return choice;
}
#include "midi.inc"
CT_AUDIO void ct_input(CtState *s,const CtInput *input) {
    s->nav_restored=0;ct_track_sound_follow(s);
    uint32_t pressed=input->buttons & ~s->previous_buttons;
    /* Defer a bare OCT+ until release; OCT+SAVE never transposes the keyboard. */
    if((pressed&(1U<<CT_OCT_UP))&&input->buttons==(1U<<CT_OCT_UP)){s->oct_up_pending=1;s->oct_up_used=0;pressed&=~(1U<<CT_OCT_UP);}
    if(s->oct_up_pending){if(input->buttons&~(1U<<CT_OCT_UP))s->oct_up_used=1;
        if(!(input->buttons&(1U<<CT_OCT_UP))){if(!s->oct_up_used)pressed|=1U<<CT_OCT_UP;s->oct_up_pending=0;}}

    if(pressed&(1U<<CT_SAVE))s->paste_repeat=0;
    if((input->buttons&((1U<<CT_OCT_UP)|(1U<<CT_SAVE)))==((1U<<CT_OCT_UP)|(1U<<CT_SAVE))){s->paste_repeat=1;pressed&=~(1U<<CT_OCT_UP);}
    if(pressed&~(1U<<CT_ARP_BUTTON))s->arp_tap_pending=0;
    if(pressed&~(1U<<CT_GLO))s->tap_valid=0;
    if(pressed&~(1U<<CT_EDIT))s->delete_valid=0;
    for(unsigned e=0;e<7;++e)if(input->encoders[e])s->tap_valid=s->delete_valid=0;
    uint32_t down=input->keys & ~s->previous_keys;
    uint32_t up=s->previous_keys & ~input->keys;
    /* Releases must also work during a control-task load or a save dialog. */
    for(unsigned k=0;k<27;++k)if((up&(1U<<k))&&s->key_note[k]!=CT_EMPTY){
        unsigned note=s->key_note[k],other=ct_midi_played_holds(s,note);s->key_note[k]=CT_EMPTY;
        for(unsigned j=0;j<27;++j)if(s->key_note[j]==note)other=1;
        if(!other)ct_live(s,s->key_voice[k],note,0);
        if(s->ghost_key==k){s->ghost_key=CT_EMPTY;for(unsigned j=0;j<27;++j)if(s->key_note[j]!=CT_EMPTY)s->ghost_key=(uint8_t)j;}
    }
    s->blocked_keys &= input->keys;
    s->master=input->master<=1023 ? input->master : s->master;
    if(!s->volume_seen){s->volume_seen=1;s->volume_adc=s->master;s->volume_level=(uint8_t)((s->master*100U+511U)/1023U);}
    else {int delta=(int)s->master-s->volume_adc;unsigned level=(s->master*100U+511U)/1023U;
        if(level!=s->volume_level&&(delta>=8||delta<=-8||s->master==0||s->master==1023)){
            s->volume_adc=s->master;s->volume_level=(uint8_t)level;s->volume_timer=52920;}}
    /* Record transactions lock project editing, while note releases continue.
     * Further key presses are queued at their actual transport positions. */
    if(s->factory_edit_dialog){
        unsigned choice=confirmation_input(s,input,pressed);
        if(choice==(1U<<CT_OCT_DOWN)){
            CtInput replay=s->factory_pending_input;replay.keys&=input->keys;
            s->factory_edit_dialog=0;s->factory_edit_granted=1;
            s->previous_buttons=s->factory_previous_buttons;s->previous_keys=s->factory_previous_keys&input->keys;
            /* Replay the original navigation press, not the modal's consumed
             * OCT confirmation. Already-held buttons remain consumed. */
            s->transport_consumed&=(uint16_t)~(replay.buttons&~s->factory_previous_buttons);
            s->blocked_keys&=~replay.keys;ct_input(s,&replay);
        }else if(choice&((1U<<CT_OCT_UP)|(1U<<CT_FX))){
            s->factory_edit_dialog=0;s->glo_pending=s->edit_pending=s->delete_valid=0;
        }
        if(!s->factory_edit_dialog){s->chord_consumed|=(uint16_t)(s->factory_pending_input.buttons&((1U<<CT_ENV)|(1U<<CT_LFO)|(1U<<CT_SAVE)));s->sel_used=1;}
        s->transport_pending=s->chord_pending=0;
        s->transport_consumed|=(1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP);
        s->blocked_keys|=input->keys;s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->tonal_dialog){
        /* Consume OCT presses AND their releases. Opening the dialog while an
         * OCT key is already held never authorizes deletion. */
        s->transport_pending=s->chord_pending=0;s->glo_pending=s->edit_pending=s->sel_pending=0;
        s->transport_consumed|=(1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP);
        if(s->tonal_dialog==1||s->tonal_dialog==4){
            unsigned choices=pressed&((1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP));
            if(choices==(1U<<CT_OCT_UP)){s->tonal_dialog=0;s->notice=14;}
            else if(choices==(1U<<CT_OCT_DOWN)&&s->tonal_dialog==1)s->tonal_dialog=2;
        }
        s->blocked_keys|=input->keys;s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->clone_request){s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;}
    if(s->record_busy||s->record_read!=s->record_write){
        if(pressed&((1U<<CT_PLAY)|(1U<<CT_REC))){
            s->record_read=s->record_write;s->record_step_pending=0;ct_transport(s,0);ct_panic(s);
            s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
        }
        for(unsigned k=0;k<27;++k)if(down&(1U<<k)){
            if(s->page==CT_LIBRARY_PAGE&&s->browser_target==CT_BROWSER_CREATE)continue;
            unsigned raw=(unsigned)ct_bound(53+(int)k+s->octave*12,0,127);if(!ct_lead_scale_note(s,raw))continue;unsigned note=ct_keyboard_note(s,raw);
            if(s->audition_direct&&s->audition_local&&!s->bundle_edit){
                ct_live(s,CT_LEAD,note,1);s->key_note[k]=(uint8_t)note;s->key_voice[k]=CT_LEAD;s->ghost_key=(uint8_t)k;
                ct_record_enqueue(s,CT_RECORD_DIRECT,note);continue;
            }
            ct_live(s,CT_ARP,note,1);s->record_source_pos=0;s->record_root=(uint8_t)note;
            s->record_source=(uint8_t)ct_arp_record_kind(s);
            s->key_note[k]=(uint8_t)note;s->key_voice[k]=CT_ARP;s->ghost_key=(uint8_t)k;
            if(s->arp_source)ct_arp_row(s,0);
            if(s->held_count[CT_ARP])ct_record_enqueue(s,s->record_source,note);
            else if(s->playing)ct_record_enqueue(s,CT_RECORD_CLEAR,note);
        }
        s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->record_step_pending&&up&&!input->keys&&!s->playing){
        s->record_step_pending=0;
    }
    pressed=ct_grid_gestures(s,input,pressed);
    if(s->preset_pending&&(input->buttons&(1U<<CT_EDIT))&&!(s->previous_buttons&(1U<<CT_EDIT))){
        s->library_request=s->preset_pending;s->preset_pending=0;s->edit_pending=s->delete_valid=0;pressed&=~(1U<<CT_EDIT);
    }
    if(s->storage_dialog){
        ct_change(&s->storage_choice,input->encoders[0]+input->encoders[1]+input->encoders[5],0,1);
        if(pressed&((1U<<CT_FX)|(1U<<CT_HOME))){s->storage_dialog=0;s->notice=0;}
        else if(pressed&(1U<<CT_GLO)){if(s->storage_choice)s->file_request=8;s->storage_dialog=0;}
        s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->file_delete_dialog){
        unsigned choice=confirmation_input(s,input,pressed);
        if(choice){if(choice&(1U<<CT_OCT_UP))s->file_request=9;s->file_delete_dialog=0;}
        s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->name_dialog) {
        s->transport_pending=0;s->glo_pending=0;
        unsigned limit=(s->name_dialog==2||s->name_dialog==5)?32:12;
        unsigned compact=s->name_dialog<3||s->name_dialog==5;
        ct_change(&s->text_cursor,input->encoders[0]+input->encoders[1],0,limit);
        int delta=input->encoders[2]+input->encoders[3]+input->encoders[4]+input->encoders[5];
        if(delta&&s->text_cursor<limit){unsigned at=0;while(at<sizeof(ct_characters)-2&&ct_characters[at]!=s->text[s->text_cursor])++at;
            s->text[s->text_cursor]=ct_characters[ct_bound((int)at+delta,0,sizeof(ct_characters)-2)];}
        if((pressed&(1U<<CT_EDIT))&&s->text_cursor){--s->text_cursor;
            for(unsigned i=s->text_cursor;i+1<limit;++i)s->text[i]=s->text[i+1];s->text[limit-1]=' ';}
        if(pressed&((1U<<CT_HOME)|(1U<<CT_FX))){s->name_dialog=0;
            if(pressed&(1U<<CT_HOME)){s->home_used=1;s->page=CT_SONG_PAGE;s->bundle_edit=0;s->map_timer=26460;}}
        else if(pressed&((1U<<CT_SAVE)|(compact?(1U<<CT_GLO):0))){
            if(s->name_dialog==5){ct_preset_set_name(&s->preview,s->text);s->preview_dirty=1;s->library_request=s->save_target<CT_FACTORY_PRESETS?9:s->save_target==CT_EMPTY?3:1;}
            else if(s->name_dialog==6){memcpy(s->project.name,s->text,12);s->dirty=1;s->file_request=1;}
            else if(s->name_dialog==4)s->file_request=7;
            else if(s->name_dialog==2){ct_preset_set_name(&s->preview,s->text);s->preview_dirty=1;if(s->browser_loaded<s->library_count){s->browser_target=s->browser_loaded;s->library_request=14;}}
            else {char *target=s->name_dialog==3?s->project.name:s->bundle_edit?s->preview.instrument[s->bundle_instrument].name:s->project.instrument[s->instrument].name;
                memcpy(target,s->text,12);if(s->bundle_edit&&s->name_dialog!=3)s->preview_dirty=1;
                else {s->dirty=1;s->preset_dirty|=1U<<s->instrument;if(s->name_dialog==1)s->project.instrument_used[s->instrument/8]|=(uint8_t)(1U<<(s->instrument%8));}}
            s->name_dialog=0;
        }
        s->blocked_keys|=input->keys;s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->reset_dialog){
        s->transport_pending=s->glo_pending=0;unsigned count=1;for(unsigned i=0;i<s->library_count;++i)if(s->library[i].source<CT_FACTORY_PRESETS)++count;
        ct_change(&s->reset_choice,input->encoders[0]+input->encoders[1]+input->encoders[5],0,count-1);
        if(pressed&((1U<<CT_SAVE)|(1U<<CT_GLO))){s->save_target=CT_EMPTY;unsigned row=s->reset_choice;
            if(row)for(unsigned i=0;i<s->library_count;++i)if(s->library[i].source<CT_FACTORY_PRESETS&&!--row){s->save_target=s->library[i].source;break;}
            s->library_request=10;s->reset_dialog=0;
        }else if(pressed&((1U<<CT_FX)|(1U<<CT_HOME)))s->reset_dialog=0;
        s->blocked_keys|=input->keys;s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    /* The modal consumes all panel actions, including the release of SAVE.
     * A distinct second press is required; held SAVE never confirms itself. */
    if(s->capture_dialog || s->save_dialog || s->library_request || s->preferences_request || s->file_request || s->synth_request) {
        s->transport_pending=0;s->glo_pending=0;
        if(s->capture_dialog) {
            ct_change(&s->capture_cursor,input->encoders[0]+input->encoders[1]+input->encoders[5],0,3);
            if((pressed&((1U<<CT_EDIT)|(1U<<CT_GLO)))&&s->capture_cursor<3){static const uint8_t masks[]={CT_KEEP_OSC|CT_KEEP_WAVE,CT_KEEP_TABLE,CT_KEEP_PHRASE|CT_KEEP_CHAIN};s->capture_mask^=masks[s->capture_cursor];if(s->page!=CT_SONG_PAGE&&s->page!=CT_LIBRARY_PAGE)s->capture_mask&=(uint8_t)~CT_KEEP_CHAIN;if(s->page==CT_INST_PAGE)s->capture_mask&=(uint8_t)~CT_KEEP_PHRASE;}
            if(pressed&((1U<<CT_HOME)|(1U<<CT_FX))){s->capture_dialog=0;}
            else if((pressed&(1U<<CT_SAVE))||((pressed&(1U<<CT_GLO))&&s->capture_cursor==3)){if(s->capture_mask){s->capture_dialog=0;s->library_request=5;}else s->notice=7;}
        } else if(s->save_dialog)ct_save_input(s,input,pressed);
        s->blocked_keys|=input->keys;
        s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    pressed=ct_transport_gestures(s,input,pressed);
    if(pressed&(1U<<CT_GLO)){s->glo_pending=1;s->glo_used=0;s->glo_page=s->page;}
    if(ct_tracker_page(s->page)&&(input->buttons&((1U<<CT_SCL)|(1U<<CT_EDIT))))s->glo_used=1;
    pressed&=~(1U<<CT_GLO);
    if(!(input->buttons&(1U<<CT_SEQ))&&(input->buttons&(1U<<CT_GLO))&&(pressed&((1U<<CT_OCT_UP)|(1U<<CT_OCT_DOWN)))){
        s->glo_used=1;
        int direction=(pressed&(1U<<CT_OCT_UP))?1:-1;
        if(s->page==CT_LIBRARY_PAGE){if(direction>0||!s->nav_depth)ct_browser_open(s);else ct_nav_back(s);
        }else if(s->page==CT_LIVE_PAGE&&!s->arp_source){ct_browser_open(s);}
        else ct_grid_screen(s,direction);
        pressed&=~((1U<<CT_OCT_UP)|(1U<<CT_OCT_DOWN));
    }
    if(!(input->buttons&(1U<<CT_GLO))&&s->glo_pending){
        if(!s->glo_used&&s->glo_page==s->page)pressed|=1U<<CT_GLO;
        s->glo_pending=0;
    }
    if(!(input->buttons&((1U<<CT_HOME)|(1U<<CT_SEQ)))&&(pressed&(1U<<CT_GLO))&&s->page==CT_INST_PAGE&&!s->inst_page&&ct_lsdj_row((s->bundle_edit?s->preview.instrument[s->bundle_instrument]:s->project.instrument[s->instrument]).type,ct_lsdj_instrument(s)->profile,s->inst_cursor)==CT_INST_TABLE_ROW){
        unsigned id=s->bundle_edit?s->bundle_instrument:s->instrument;
        if(ct_table_id(s,s->bundle_edit?128+id:id)==CT_EMPTY){ct_assign_table(s,1);s->dirty=1;if(s->bundle_edit)s->preview_dirty=1;s->tap_valid=0;}
        else if(s->tap_valid&&s->tap_page==s->page&&s->tap_object==id&&s->tap_bundle==s->bundle_edit&&(uint32_t)(s->clock_frames-s->tap_clock)<=13230U){s->clone=(CtClone){.page=CT_INST_PAGE,.object=(uint8_t)id,.rows=1,.cols=1};s->clone_request=s->bundle_edit?3:1;s->tap_valid=0;}
        else {s->tap_valid=1;s->tap_page=s->page;s->tap_object=(uint8_t)id;s->tap_bundle=s->bundle_edit;s->tap_clock=s->clock_frames;}
        pressed&=~(1U<<CT_GLO);
    }
    unsigned text_target=s->page==CT_FILES_PAGE&&(pressed&(1U<<CT_ENV))?4:
        s->page==CT_GLOBAL_PAGE&&!s->settings_cursor&&(pressed&(1U<<CT_GLO))?3:
        s->page==CT_LIBRARY_PAGE&&s->preview_valid&&(pressed&(1U<<CT_SCL))?2:
        s->page==CT_INST_PAGE&&(s->inst_page==2||(!s->inst_page&&!s->inst_cursor))&&(pressed&((1U<<CT_EDIT)|(1U<<CT_GLO)))?1:0;
    if(input->buttons&(1U<<CT_HOME))text_target=0;
    if(text_target){
        const char *source=text_target==3?s->project.name:s->bundle_edit?s->preview.instrument[s->bundle_instrument].name:s->project.instrument[s->instrument].name;
        char full[33];unsigned length=text_target==2?32:12;
        if(text_target==2){ct_preset_name(&s->preview,full);source=full;}
        if(text_target==4){source=0;for(unsigned i=0;i<s->file_count;++i)if(s->files[i].slot==s->file_slot&&s->files[i].status==1)source=s->files[i].name;}
        if(source){memset(s->text,' ',32);if(strncmp(source,"NEW SOUND",9))for(unsigned i=0;i<length&&source[i];++i)s->text[i]=source[i];
            s->name_dialog=(uint8_t)text_target;s->text_cursor=0;ct_panic(s);}
        s->previous_keys=input->keys;s->previous_buttons=input->buttons;return;
    }
    if(s->arp_tap_pending&&(uint32_t)(s->clock_frames-s->arp_tap_clock)>=13230U){s->arp_tap_pending=0;ct_arp_button(s,0);}
    if(pressed) s->notice=0;
    unsigned prior_page=s->page;
    unsigned home=(input->buttons&(1U<<CT_HOME))!=0;
    if(pressed&(1U<<CT_HOME))s->home_used=0;
    if(home&&(input->buttons&~(1U<<CT_HOME)))s->home_used=1;
    if(home&&down)s->home_used=1;
    for(unsigned e=0;e<7;++e)if(home&&input->encoders[e])s->home_used=1;
    unsigned leaf=s->page==CT_FILES_PAGE||s->page==CT_GUIDE_PAGE||s->page==CT_MIX_PAGE;
    if(leaf&&!home&&(pressed&((1U<<CT_GLO)|(1U<<CT_FX)))){
        s->page=CT_GLOBAL_PAGE;s->settings_edit=0;s->settings_cursor=CT_SET_TEMPO;s->scroll[CT_GLOBAL_PAGE]=0;
        pressed&=~((1U<<CT_GLO)|(1U<<CT_FX));
    }
    if(!home&&!(input->buttons&(1U<<CT_SEQ))){ct_map_input(s,input);ct_browser_input(s,input,&pressed);}
    if(s->page==CT_GUIDE_PAGE){unsigned count=(240-16-(s->help_enabled?14:0))/24;
        s->guide_scroll=(uint16_t)ct_bound((int)s->guide_scroll,0,CT_GUIDE_LINES-count);
        /* Reading never edits cells or starts record/save; exits remain available. */
        pressed&=(1U<<CT_HOME)|(1U<<CT_FX)|(1U<<CT_PLAY)|(1U<<CT_OCT_UP)|(1U<<CT_OCT_DOWN);
    }
    if(s->page==CT_GLOBAL_PAGE&&!home&&!leaf)pressed&=~ct_settings_input(s,input,pressed);
    pressed&=~ct_tracker_input(s,input,pressed);
    if(!(input->buttons&(1U<<CT_SEQ))&&
       (s->previous_buttons&(1U<<CT_SEQ))&&!s->seq_used)pressed|=1U<<CT_SEQ;
    if(s->page==CT_LIVE_PAGE && s->live_mode==CT_ARP && !home && !(input->buttons&(1U<<CT_SEQ))) {
        if(pressed&(1U<<CT_SCL)){s->sustain_used=0;pressed&=~(1U<<CT_SCL);}
        if(!(input->buttons&(1U<<CT_SCL))&&(s->previous_buttons&(1U<<CT_SCL))&&!s->sustain_used){
            s->arp_sustain^=1;
            if(!s->arp_sustain){s->held_count[CT_ARP]=0;ct_release_voice(&s->voice[CT_TRACKS+CT_ARP]);
                if(ct_tonal_active(s)){if(s->tonal_count)s->held_count[CT_ARP]=(uint8_t)ct_tonal_chord(&s->tonal,s->tonal_root,s->held[CT_ARP],0);}
                else for(unsigned n=0;n<128&&s->held_count[CT_ARP]<32;++n)if(s->arp_pressed[n>>3]&(1U<<(n&7)))s->held[CT_ARP][s->held_count[CT_ARP]++]=(uint8_t)n;}
        }
    }
    if(home && (pressed&(1U<<CT_PLAY))) { ct_transport(s,0); ct_panic(s); }
    else if(pressed&(1U<<CT_PLAY)){
        if((s->playing||s->countin_left)&&!s->play_all_request)ct_transport(s,0);else ct_start_window(s,s->play_all_request);
    }
    s->play_all_request=0;
    if(pressed&(1U<<CT_REC)) {
        if(!home && s->preview_valid && !s->arp_source && s->page==CT_LIBRARY_PAGE) {
            unsigned count=s->held_count[CT_ARP];
            if(s->playing)s->notice=3;
            else if(!count)s->notice=13;
            else {s->insert_root=s->held[CT_ARP][count-1];s->library_request=4;}
        } else if(s->page==CT_LIVE_PAGE && s->live_mode==CT_ARP && !home && !s->arp_source && !s->preview_valid &&
           s->project.instrument[s->project.live_instrument[CT_ARP]].motif_enabled) {
            unsigned count=s->held_count[CT_ARP];
            if(count) s->notice=ct_print_motif(s,s->held[CT_ARP][count-1])?12:
                s->playing?3:17;
            else s->notice=13;
        } else {s->recording^=1;s->step_armed=0;s->record_source=s->record_linear=0;
            if(s->recording){ct_record_begin(s);
                if((ct_tonal_active(s)||(s->arp_active&&s->live_mode==CT_ARP))&&s->held_count[CT_ARP]&&(s->arp_source||s->preview_valid)){
                    s->record_source=(uint8_t)ct_arp_record_kind(s);s->record_source_pos=0;s->record_root=s->held[CT_ARP][0];
                    if(s->arp_source)ct_arp_row(s,0);else {s->preview_chain=s->preview_row=0;ct_bundle_note(s,s->record_root);}
                    ct_record_enqueue(s,s->record_source,s->record_root);}
            }else {s->record_grow=0;s->collect_request=1;}}
    }
    if(pressed&(1U<<CT_OCT_DOWN)) s->octave=(int8_t)ct_bound(s->octave-1,-3,3);
    if(pressed&(1U<<CT_OCT_UP)) s->octave=(int8_t)ct_bound(s->octave+1,-3,3);
    if(home && (pressed&(1U<<CT_ENV)))s->page=CT_LIBRARY_PAGE;
    else if(home && (pressed&(1U<<CT_SAVE))){ct_open_files(s);}
    else if(home && (pressed&(1U<<CT_GLO))){s->page=CT_GLOBAL_PAGE;s->settings_cursor=CT_SET_TEMPO;s->scroll[CT_GLOBAL_PAGE]=0;}
    else if(pressed&(1U<<CT_SAVE)){
        if(s->page==CT_LIBRARY_PAGE&&s->preview_valid){s->capture_ready=0;s->bundle_edit=1;s->capture_mask=31;s->capture_cursor=0;s->capture_root=s->preview.root;s->capture_dialog=1;}
        else if(s->page==CT_INST_PAGE)ct_capture_begin(s);
        else if(s->page==CT_FILES_PAGE){ct_transport(s,0);ct_panic(s);s->name_dialog=6;s->text_cursor=0;memset(s->text,' ',32);}
    } else if(s->page==CT_LIBRARY_PAGE && (pressed&(1U<<CT_EDIT))){
        if(s->preview_valid){s->browser_expanded^=1;s->browser_child=0;}
    } else if(s->page==CT_INST_PAGE&&(pressed&((1U<<CT_EDIT)|(1U<<CT_GLO)))&&
        ct_lsdj_row(ct_sound(s,s->bundle_edit?128+s->bundle_instrument:s->instrument)->type,ct_lsdj_instrument(s)->profile,s->inst_cursor)==25){
        ct_test_phrase(s);
    } else if(pressed&(1U<<CT_EDIT)) {
        if(s->page==CT_FILES_PAGE) { if(!s->playing) s->file_request=2; else s->notice=3; }
        else { s->page=CT_CHAIN_PAGE;
            unsigned c=CT_SONG_AT(&s->project,s->song_edit,s->track); if(c<CT_CHAINS) s->chain=(uint8_t)c; }
    } else if(pressed&(1U<<CT_SEQ)) {if(s->page==CT_LIBRARY_PAGE)ct_browser_close(s);else ct_browser_editor(s);}
    else if(pressed&(1U<<CT_ENV)) {
        if(s->page==CT_INST_PAGE&&s->inst_page==1){
            s->page=s->env_return_page;s->inst_page=0;s->inst_cursor=s->env_return_cursor;s->bundle_edit=s->env_return_bundle;
        }else {s->env_return_page=s->page;s->env_return_cursor=s->inst_cursor;s->env_return_bundle=s->bundle_edit;
            if(s->page!=CT_INST_PAGE&&s->preview_valid&&(s->quick_preset||s->browser_audition)){s->bundle_edit=1;s->bundle_instrument=0;}
            s->inst_cursor=0;s->page=CT_INST_PAGE;s->inst_page=1;}
    }
    else if(s->page==CT_FILES_PAGE&&(pressed&(1U<<CT_LFO))){
        for(unsigned i=0;i<s->file_count;++i)if(s->files[i].slot==s->file_slot&&s->files[i].status==1){s->file_delete_dialog=1;s->confirmation_choice=0;break;}
    }
    else if(pressed&(1U<<CT_LFO)) {
        if(s->lfo_tap_valid&&(uint32_t)(s->clock_frames-s->lfo_tap_clock)<17640U){
            s->lead_scale_enabled^=1;s->page=s->lfo_tap_page;s->lfo_tap_valid=0;
        }else {ct_env_dismiss(s);s->lfo_tap_page=s->page;s->lfo_tap_clock=s->clock_frames;s->lfo_tap_valid=1;
            if(s->page==CT_SCALE_PAGE)s->page=s->scale_return_page;
            else {s->scale_return_page=s->page;s->page=CT_SCALE_PAGE;}}
    }
    else if(pressed&(1U<<CT_SCL)) {}
    else if(pressed&(1U<<CT_GLO)){if(s->page==CT_SYNTH_PAGE)s->synth_request=1;else if(s->page!=CT_INST_PAGE){s->page=CT_GLOBAL_PAGE;s->settings_cursor=CT_SET_TEMPO;s->settings_edit=0;s->scroll[CT_GLOBAL_PAGE]=0;}}
    else if(pressed&(1U<<CT_ARP_BUTTON)) {
        if(s->page==CT_SONG_PAGE||s->page==CT_CHAIN_PAGE||s->page==CT_PHRASE_PAGE){
            if(s->arp_tap_pending&&(uint32_t)(s->clock_frames-s->arp_tap_clock)<13230U){s->arp_tap_pending=0;ct_arp_button(s,1);}
            else {s->arp_tap_pending=1;s->arp_tap_clock=s->clock_frames;}
        }else ct_arp_button(s,0);
    } else if(pressed&(1U<<CT_FX)){s->page=CT_GLOBAL_PAGE;s->settings_edit=0;s->settings_cursor=CT_SET_TEMPO;s->scroll[CT_GLOBAL_PAGE]=0;}
    /* A portal-opening turn belongs to the source page. Do not also move a
     * column or edit a value in the newly opened destination. */
    if(s->page==prior_page)ct_edit_knobs(s,input);
    for(unsigned k=0;k<27;++k) if((down&(1U<<k)) && !(s->blocked_keys&(1U<<k))) {
        if(home && k<CT_TRACKS) { s->muted^=(uint8_t)(1U<<k); if(s->muted&(1U<<k)) ct_release_voice(&s->voice[k]); continue; }
        if((input->buttons&(1U<<CT_SEQ)) && s->page==CT_PHRASE_PAGE) {
            /* White keys map directly to the sixteen rows. */
            for(unsigned i=0;i<16;++i) if(k==ct_white_keys[i]) s->row=(uint8_t)i;
            continue;
        }
        if(s->page==CT_LIBRARY_PAGE&&s->browser_target==CT_BROWSER_CREATE)continue;
        unsigned note=(unsigned)ct_bound(53+(int)k+s->octave*12,0,127);
        if((s->page==CT_LIBRARY_PAGE&&(!s->preview_valid||s->browser_target!=s->browser_loaded))||
           (s->quick_preset&&s->preset_failed)){s->notice=38;continue;}
        unsigned expanded=s->recording&&!s->audition_direct&&!s->bundle_edit&&!(s->playing&&s->loop_bundle)&&
            (ct_tonal_active(s)||(s->quick_preset&&s->preview_valid&&!s->arp_source)||(s->arp_active&&s->live_mode==CT_ARP&&(s->arp_source||s->preview_valid)));
        unsigned part=ct_live_part(s,note);
        if(s->page!=CT_LIVE_PAGE&&!s->arp_active) part=CT_LEAD;
        if((s->page==CT_LIBRARY_PAGE||s->quick_preset||s->bundle_edit)&&s->preview_valid&&!s->arp_source)part=CT_ARP;
        if(expanded||ct_tonal_active(s))part=CT_ARP;
        if(s->audition_direct)part=CT_LEAD;
        if(!ct_lead_scale_note(s,note))continue;
        note=ct_keyboard_note(s,note);
        ct_live(s,part,note,1);
        if(s->tonal_dialog){s->blocked_keys|=input->keys;break;}
        s->key_note[k]=(uint8_t)note; s->key_voice[k]=(uint8_t)part;
        s->ghost_key=(uint8_t)k;
        if(s->countin_left)continue;
        if(s->audition_direct&&s->audition_local&&s->recording&&!s->bundle_edit){ct_record_enqueue(s,CT_RECORD_DIRECT,note);continue;}
        if(expanded){if(s->playing)s->voice[s->record_track].active=0;s->record_source=(uint8_t)ct_arp_record_kind(s);s->record_source_pos=0;s->record_root=(uint8_t)note;
            if(s->arp_source)ct_arp_row(s,0);
            if(s->held_count[CT_ARP])ct_record_enqueue(s,s->record_source,note);else if(s->playing)ct_record_enqueue(s,CT_RECORD_CLEAR,note);continue;}
        if(s->cell_edit&&s->page==CT_PHRASE_PAGE&&!s->cursor_col)s->edit_value=(int16_t)note;
        if(s->recording && !s->cell_edit && (s->page==CT_PHRASE_PAGE || (s->playing &&
            (s->page==CT_SONG_PAGE||s->page==CT_CHAIN_PAGE)))) {
            unsigned track=s->playing?s->record_track:s->track;
            unsigned phrase=s->playing ? ct_active_phrase(s,track) : s->bundle_edit?s->bundle_phrase:s->phrase;
            if(phrase<CT_PHRASES) {
                unsigned row=s->playing ? s->phrase_row[track] : s->row;
                unsigned local=s->playing?s->loop_bundle:s->bundle_edit;
                if(local&&phrase>=s->preview.phrase_count)continue;
                int transpose=0;
                if(s->playing&&s->play_scope!=CT_PHRASE_PAGE) {
                    unsigned chain=s->play_scope==CT_CHAIN_PAGE?s->loop_chains[track]:CT_SONG_AT(&s->project,s->song_cursor[track],track);
                    if(local)transpose=s->preview.chain[s->chain_play[track]].transpose;
                    else if(chain<CT_CHAINS && s->chain_play[track]<16)transpose=CT_CHAIN_AT(&s->project,chain)[s->chain_play[track]].transpose;
                }
                ct_grid_record(s,local&&!s->playing?s->bundle_phrase:phrase,row,
                    (unsigned)ct_bound((int)(local?ct_preset_root(&s->preview,note):note)-transpose,0,127),local?s->bundle_instrument:s->instrument,local);
                if(!s->playing) s->step_armed=1;
            }
        }
    }
    if(s->step_armed && up && !input->keys) {
        s->step_armed=0;
    }
    if(home && s->page==CT_SONG_PAGE && input->encoders[0] && s->playing)
        s->pending_scene=s->song_edit;
    if(!home&&(s->previous_buttons&(1U<<CT_HOME))&&!s->home_used) {
        s->nav_depth=0;s->page=CT_SONG_PAGE;s->bundle_edit=0;s->browser_audition=0;s->settings_edit=0;
    }
    if(s->page==CT_SONG_PAGE||s->page==CT_CHAIN_PAGE)s->test_active=0;
    ct_tracker_follow(s);
    ct_track_sound_follow(s);
    if(s->page!=CT_INST_PAGE)s->inst_page=0;
    if(s->page!=CT_LIBRARY_PAGE&&s->browser_temporary){s->browser_temporary=0;s->preset_timer=0;}
    if(s->page!=prior_page){s->cell_edit=s->selection=0;if(!s->nav_restored)s->cursor_col=0;s->map_timer=26460;ct_tracker_follow(s);}
    s->previous_keys=input->keys; s->previous_buttons=input->buttons;
}

void ct_demo(CtProject *p) {
    static const char names[16][12]={"CHIP LEAD","ROUND BASS","TABLE ARP","NOISE HAT",
        "SOFT PLUCK","DUTY LEAD","WAVE BELL","CHIP KICK","8BIT BRASS","SUB BASS",
        "MINOR ARP","NOISE SNARE","GLASS KEYS","PWM PAD","ROBO WAVE","INIT PULSE"};
    memset(p,0,sizeof *p);
    for(unsigned i=0;i<CT_INSTRUMENTS;++i)p->table_ref[i]=(uint8_t)i; memset(p->song,CT_EMPTY,sizeof p->song);
    for(unsigned c=0;c<CT_CHAINS;++c) for(unsigned r=0;r<16;++r) CT_CHAIN_AT(p,c)[r].phrase=CT_EMPTY;
    for(unsigned f=0;f<CT_PHRASES;++f) for(unsigned r=0;r<16;++r) {
        p->phrase[f][r].note=p->phrase[f][r].instrument=CT_EMPTY; p->phrase[f][r].gate=12;
    }
    p->bpm_lo=132; p->song_length=2; p->arp_div=4; p->arp_octaves=2;
    memcpy(p->name,"UNTITLED",9);memset(p->flex_song,CT_EMPTY,sizeof p->flex_song);p->flex_volume=CT_MIX_UNITY;
    p->instrument_used[0]=255;p->instrument_used[1]=255;p->instrument_used[2]=3;
    p->live_instrument[0]=0; p->live_instrument[1]=2; p->live_instrument[2]=1;
    for(unsigned i=0;i<CT_INSTRUMENTS;++i) {
        CtInstrument *in=&p->instrument[i];
        memcpy(in->name,i<16 ? names[i] : "USER INIT   ",12);
        in->type=(i==6||i==9||i==12||i==14) ? CT_WAVE : (i==3||i==7||i==11) ? CT_NOISE : CT_PULSE;
        in->duty=2; in->volume=11; in->attack=1; in->decay=14;
        in->category=(i==1||i==9)?CT_CAT_BASS:(i==2||i==10)?CT_CAT_ARP:
            (i==3||i==7||i==11)?CT_CAT_DRUMS:(i==4||i==6||i==12)?CT_CAT_PLUCK:CT_CAT_LEAD;
        in->noise_nr43=i==3?0x09:0x32;in->noise_nr42=i==3?0xa1:0xf2;
        in->sustain=9; in->release=8; in->pan=7;
        in->table_length=1; in->table_speed=3; in->table_loop=1;
        in->motif_length=16;in->motif_ticks=6;
        for(unsigned r=0;r<16;++r){in->motif[r].offset=CT_MOTIF_EMPTY;in->motif[r].gate=12;}
        for(unsigned r=0;r<16;++r) { in->table[r].volume=15; }
        for(unsigned w=0;w<4;++w) for(unsigned n=0;n<32;++n) {
            unsigned triangle=n<16 ? n : 31-n;
            in->wave[w][n]=(uint8_t)(w==0 ? triangle : w==1 ? n/2 : w==2 ? (n<16?13:2) : ((n*7)&15));
        }
        if(i==2||i==10) {
            in->table_length=3; in->table_speed=2;
            in->table[1].pitch=i==2 ? 4 : 3; in->table[2].pitch=7;
            in->duty=1;
        }
        if(i==4||i==6||i==12) { in->sustain=0; in->decay=24; in->release=12; }
        if(i==3||i==11) { in->sustain=0; in->decay=i==3?3:12; in->release=1; in->noise7=i==3; }
        if(i==7) { in->type=CT_WAVE; in->decay=9; in->sustain=0; in->table_length=4; in->table_speed=1;
            in->table_loop=0; in->table[0].pitch=24; in->table[1].pitch=12; in->table[2].pitch=4; }
        if(i==5||i==13) { in->table_length=4; in->table_speed=6;
            for(unsigned r=0;r<4;++r) in->table[r].shape=(uint8_t)r; }
        if(i==13) { in->attack=20; in->release=35; }
    }
    for(unsigned i=0;i<CT_SAMPLES;++i) { p->sample[i].root=60;p->sample[i].rate_lo=0x40;p->sample[i].rate_hi=0x1f; }
    /* Reference: user's CGB-001 running LSDJ 3.8.7. Screens/available ROM: 3.7.5.
     * S70 then H00 in column one only. NR43 conversion checked in 3.7.5;
     * 3.8.7 command timing and recorded audio match are NOT verified yet. */
    CtInstrument *brick=&p->instrument[16];
    memcpy(brick->name,"KIRPI4I TEST",12);brick->type=CT_NOISE;brick->category=CT_CAT_FX;
    brick->noise_nr43=0x91;brick->noise_nr42=0xa5;brick->volume=15;brick->release=1;
    brick->noise_filter=1; /* Approximate CGB analog profile, not an exact CGB-001 model. */
    brick->table_length=2;brick->table_speed=1;brick->table_loop=1;
    brick->table[0].noise_op=2;brick->table[0].noise_value=0x70;
    CtInstrument *motif=&p->instrument[17];
    *motif=p->instrument[4];memcpy(motif->name,"PHRASE ARP",11);motif->category=CT_CAT_ARP;motif->motif_enabled=1;
    const int8_t pattern[8]={0,7,12,16,19,16,12,7};
    for(unsigned r=0;r<16;++r)motif->motif[r].offset=pattern[r%8];
    const uint8_t lead[8]={72,76,79,83,79,76,74,71};
    for(unsigned t=0;t<4;++t) {
        CT_GAIN_AT(p,t)=CT_MIX_UNITY; CT_SONG_AT(p,0,t)=(uint8_t)t; CT_SONG_AT(p,1,t)=(uint8_t)(t+4);
        CT_CHAIN_AT(p,t)[0].phrase=(uint8_t)t; CT_CHAIN_AT(p,t+4)[0].phrase=(uint8_t)t;
        CT_CHAIN_AT(p,t+4)[0].transpose=t==3 ? 0 : -2;
        for(unsigned r=0;r<16;++r) {
            CtStep *step=&p->phrase[t][r];
            if(t==0 && !(r&1)) { step->note=lead[r/2]; step->instrument=4; }
            if(t==1 && r%4==0) { step->note=36; step->instrument=1; step->gate=16; }
            if(t==2 && r%4==2) { step->note=60; step->instrument=6; }
            if(t==3) { step->note=r%4==0?36:96; step->instrument=r%4==0?11:3; step->gate=8; }
        }
    }
}
void ct_new_project(CtProject *p){
    ct_demo(p);
    for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned row=0;row<16;++row)p->phrase[f][row]=(CtStep){CT_EMPTY,CT_EMPTY,0,0,0};
    for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned row=0;row<16;++row)CT_CHAIN_AT(p,c)[row]=(CtLink){CT_EMPTY,0};
    memset(p->phrase_used,0,sizeof p->phrase_used);memset(p->chain_used,0,sizeof p->chain_used);
    memset(p->song,CT_EMPTY,sizeof p->song);memset(p->flex_song,CT_EMPTY,sizeof p->flex_song);p->song_length=1;
    memset(p->table_factory,0,sizeof p->table_factory);ct_factory_slots_migrate(p);
}
int ct_project_valid(const CtProject *p) {
    for(unsigned i=0;i<12;++i)if(p->name[i]&&(p->name[i]<32||p->name[i]>126))return 0;
    unsigned bpm=p->bpm_lo|((unsigned)p->bpm_hi<<8);
    if(p->sync_mode>3||p->midi_channel>16||p->beats>12||bpm<30||bpm>300||p->swing>50||
       p->arp_div>16||!p->arp_octaves||p->arp_octaves>3||p->metronome>1||p->instrument_names>1||p->text_entry_mode>1) return 0;
    for(unsigned t=0;t<CT_TRACKS;++t) if(CT_GAIN_AT(p,t)>CT_MIX_MAX) return 0;
    for(unsigned i=0;i<3;++i) if(p->live_instrument[i]>=CT_INSTRUMENTS) return 0;
    for(unsigned r=0;r<CT_SONG;++r) for(unsigned t=0;t<CT_TRACKS;++t) if(CT_SONG_AT(p,r,t)>=CT_CHAINS && CT_SONG_AT(p,r,t)!=CT_EMPTY) return 0;
    for(unsigned c=0;c<CT_CHAINS;++c) for(unsigned r=0;r<16;++r) {
        CtLink l=CT_CHAIN_AT(p,c)[r]; if((l.phrase>=64&&l.phrase!=CT_EMPTY)||l.transpose< -48||l.transpose>48) return 0;
    }
    for(unsigned f=0;f<64;++f) for(unsigned r=0;r<16;++r) {
        CtStep st=p->phrase[f][r]; if((st.instrument>=CT_INSTRUMENTS&&st.instrument!=CT_EMPTY)||(st.note>127&&st.note<CT_OFF&&(st.instrument==CT_EMPTY||!p->lsdj_instrument[st.instrument].profile))||
            !ct_command_valid(st.fx)||st.gate>16) return 0;
        if(st.fx=='A'&&st.value>=32)return 0;
    }
    for(unsigned i=0;i<CT_INSTRUMENTS;++i) if((p->table_ref[i]>=CT_INSTRUMENTS&&p->table_ref[i]!=CT_EMPTY)||!ct_instrument_valid(&p->instrument[i])) return 0;
    for(unsigned i=0;i<32;++i){if(!ct_lsdj_valid(&p->lsdj_instrument[i],&p->lsdj_table[i],&p->lsdj_synth[i&15]))return 0;
        if(p->lsdj_table[i].enabled)for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)
            if(p->lsdj_table[i].row[r].command[c]=='A'&&p->lsdj_table[i].row[r].value[c]>=32)return 0;
    }
    for(unsigned i=0;i<CT_SAMPLES;++i) if(!ct_sample_valid(&p->sample[i])) return 0;
    return 1;
}
int ct_instrument_valid(const CtInstrument *in) {
    if(!in || in->type>3||in->duty>3||in->volume>15||in->attack>100||in->decay>100||
       in->sustain>15||in->release>100||in->pan>15||in->noise7>1||
       !in->table_length||in->table_length>16||!in->table_speed||in->table_speed>24||
       in->table_loop>1||in->wave_index>3||in->category>=CT_CATEGORIES||
       in->noise_length>64||in->noise_filter>2||in->sample_slot>=CT_SAMPLES||
       in->motif_enabled>1||!in->motif_length||in->motif_length>16||!in->motif_ticks||in->motif_ticks>24) return 0;
    for(unsigned n=0;n<12;++n) if(in->name[n] && (in->name[n]<32||in->name[n]>126)) return 0;
    for(unsigned r=0;r<16;++r) if(in->table[r].pitch< -48||in->table[r].pitch>48||
        in->table[r].volume>15||in->table[r].shape>3||in->table[r].noise_op>3) return 0;
    for(unsigned w=0;w<4;++w) for(unsigned n=0;n<32;++n) if(in->wave[w][n]>15) return 0;
    for(unsigned r=0;r<16;++r) {const CtMotifStep *m=&in->motif[r];
        if((m->offset< -48 && m->offset!=CT_MOTIF_EMPTY && m->offset!=CT_MOTIF_OFF)||
           m->offset>48||m->gate>16||!ct_command_valid(m->fx))return 0;}
    return 1;
}
int ct_sample_valid(const CtSample *sample) {
    if(!sample) return 0;
    unsigned frames=sample->frames_lo|((unsigned)sample->frames_hi<<8);
    unsigned rate=sample->rate_lo|((unsigned)sample->rate_hi<<8);
    return frames<=CT_SAMPLE_FRAMES && rate>=4000 && rate<=22050 && sample->root<=127 && sample->loop<=1;
}
void ct_loaded(CtState *s) {
    s->project.instrument_names=0;
    for(unsigned i=0;i<32;++i)if(s->project.lsdj_instrument[i].profile&&!s->project.lsdj_instrument[i].table_mode){s->project.lsdj_instrument[i].table_mode=1;s->project.table_ref[i]=CT_EMPTY;}
    unsigned host=s->midi.usb_host,send_stop=s->playing&&!s->midi.locked;
    memset(&s->midi,0,sizeof s->midi);s->midi.usb_host=(uint8_t)host;
    if(send_stop)s->midi.out[s->midi.out_write++]=0xfc;
    s->nav_depth=s->nav_restored=s->audition_direct=s->clone_request=s->storage_dialog=0;
    s->table_browse=0;
    s->arp_tap_pending=0;s->arp_recall_source=CT_ARP_LIVE;s->arp_recall_target=s->last_lead=CT_EMPTY;
    s->test_active=s->arp_active=0;s->capture_instruments=s->capture_tables=0;memset(s->test_project,CT_EMPTY,sizeof s->test_project);memset(s->test_preview,CT_EMPTY,sizeof s->test_preview);
    s->record_read=s->record_write=s->record_busy=s->record_step_pending=0;s->record_map.valid=0;
    ct_synth_refresh(s);
    s->cell_edit=s->selection=s->cursor_col=s->sel_pending=0;s->grid_clipboard.valid=0;
    s->chord_pending=s->chord_consumed=0;
    s->midi.remote=1;ct_transport(s,0);s->midi.remote=0;
    ct_panic(s); s->dirty=0; s->recording=0;
    s->song_edit=0; s->song_first=0; s->song_play=0; s->row=0; s->pending_scene=CT_SONG;
    s->save_dialog=0;s->preset_dirty=0;s->table_dialog=0;s->table_grants=0;s->table_unlock=CT_EMPTY;s->factory_edit_dialog=0;
    /* The portable draft is independent of the project being loaded. */
    s->browser_temporary=0;s->preset_timer=0;
    s->capture_dialog=s->tonal_dialog=0;s->bundle_edit=0;s->quick_preset=s->browser_audition=s->preset_pending=s->preset_failed=0;
    s->play_scope=CT_SONG_PAGE;s->play_mask=(1U<<CT_TRACKS)-1;s->loop_bundle=0;s->transport_pending=s->transport_consumed=0;s->name_dialog=0;s->glo_pending=s->glo_used=0;memset(s->scroll,0,sizeof s->scroll);
    memset(s->last_valid,0,sizeof s->last_valid);s->tap_valid=s->delete_valid=s->edit_pending=0;
    memset(s->preset_origin,CT_EMPTY,sizeof s->preset_origin);
    memset(s->track_sound,CT_EMPTY,sizeof s->track_sound);
    s->instrument_track=s->track;s->instrument=s->project.live_instrument[CT_LEAD];

}
void ct_init(CtState *s) {
    memset(s,0,sizeof *s);
    memset(s->test_project,CT_EMPTY,sizeof s->test_project);memset(s->test_preview,CT_EMPTY,sizeof s->test_preview); ct_demo(&s->project);s->table_unlock=CT_EMPTY;
    s->layout=(uint8_t)ct_font_id(0);s->synth_width=16;s->synth_level=15;
    s->page=CT_PHRASE_PAGE; s->theme=CT_THEME_DEFAULT; s->instrument=0; s->master=640;s->help_enabled=1;s->scope_enabled=1;s->arp_limit=1;s->command_master[0]=s->command_master[1]=7;s->command_rng=0x43544c53;
    s->tonal.reg=4;
    ct_loaded(s);s->browser_loaded=CT_EMPTY;s->browser_open=(1U<<CT_CATEGORIES)-1;s->project_slot_known=1;
    s->file_count=1;s->file_blocks_total=254; /* Control task replaces the empty catalogue. */
    ct_user_library(s);
    s->ready=1;
}
void ct_view(const CtState *s,CtView *v) {
    v->arp_active=s->arp_active;v->lead_scale=s->lead_scale;v->lead_scale_enabled=s->lead_scale_enabled;v->lead_scale_keys=0;
    if(ct_lead_scale_applies(s))for(unsigned k=0;k<27;++k)if(ct_lead_scale_note(s,53+k))v->lead_scale_keys|=1U<<k;
    v->sync_mode=s->project.sync_mode;v->midi_channel=s->project.midi_channel;v->beats=s->project.beats?s->project.beats:4;v->midi_beat=s->midi.beat;v->midi_locked=s->midi.locked;v->usb_host=s->midi.usb_host;
    v->boot_frame=0; /* The panel alone opts into startup animation. */
    v->ghost_note=s->page==CT_PHRASE_PAGE&&!s->recording&&s->ghost_key<27?s->key_note[s->ghost_key]:CT_EMPTY;
    if(v->ghost_note!=CT_EMPTY&&ct_tonal_active(s))v->ghost_note=s->held_count[CT_ARP]?s->held[CT_ARP][0]:CT_EMPTY;
    memcpy(v->steps,s->bundle_edit?s->preview.phrase[s->bundle_phrase]:s->project.phrase[s->phrase],sizeof v->steps);
    memcpy(v->links,s->bundle_edit?s->preview.chain:CT_CHAIN_AT(&s->project,s->chain),sizeof v->links);
    if(s->bundle_edit)for(unsigned r=s->preview.chain_length;r<16;++r)v->links[r].phrase=CT_EMPTY;
    unsigned live_preview=s->page==CT_LIVE_PAGE&&s->preview_valid;
    v->instrument_data=live_preview?s->preview.instrument[0]:s->bundle_edit?s->preview.instrument[s->bundle_instrument]:s->project.instrument[s->instrument];
    v->table_id=(uint8_t)ct_editor_table(s);
    ct_table_copy(&v->instrument_data,s->page==CT_TABLE_PAGE?(s->bundle_edit?&s->preview.instrument[v->table_id]:&s->project.instrument[v->table_id]):ct_table_sound(s,s->bundle_edit?128+s->bundle_instrument:s->instrument));
    v->lsdj_instrument=s->bundle_edit?s->preview.lsdj_instrument[s->bundle_instrument]:s->project.lsdj_instrument[s->instrument];
    v->lsdj_table=*ct_native_table(s,s->bundle_edit?128+s->bundle_instrument:s->instrument,v->table_id);
    v->lsdj_synth=s->bundle_edit?s->preview.lsdj_synth[s->bundle_instrument]:s->project.lsdj_synth[v->lsdj_instrument.synth&15];
    ct_lsdj_table_defaults(&v->lsdj_table,&v->instrument_data);
    v->instrument_names=0;v->metronome=s->project.metronome;
    unsigned inherited=s->bundle_edit?s->bundle_instrument:s->instrument;
    for(unsigned r=0;r<16;++r) {
        if(v->steps[r].instrument!=CT_EMPTY)inherited=v->steps[r].instrument;
        const CtInstrument *in=s->bundle_edit?&s->preview.instrument[inherited]:&s->project.instrument[inherited];
        const CtLsdjInstrument *n=s->bundle_edit?&s->preview.lsdj_instrument[inherited]:&s->project.lsdj_instrument[inherited];
        v->step_kits[r]=(uint8_t)(in->type==CT_SAMPLE&&(n->kit[0]&0xfc)==0x80);
        memcpy(v->step_samples[r],"---",4);if(v->step_kits[r]&&v->steps[r].note<CT_OFF){unsigned note=v->steps[r].note;memcpy(v->step_samples[r],ct_kit_name(n->kit[0]&3,note<16?note:(note+4)&15),4);}
        v->step_types[r]=in->type;memcpy(v->step_names[r],in->name,7);v->step_names[r][7]=0;
    }
    for(unsigned t=0;t<CT_TRACKS;++t)v->volumes[t]=CT_GAIN_AT(&s->project,t);
#define VIEW(f) v->f=s->f
    VIEW(test_active);VIEW(page);VIEW(track);VIEW(row);VIEW(phrase);VIEW(chain);VIEW(song_edit);VIEW(instrument);
    VIEW(wave_cursor);VIEW(inst_page);VIEW(playing);VIEW(recording);VIEW(record_track);VIEW(record_grow);VIEW(song_play);VIEW(step_play);
    VIEW(library_slot);VIEW(category_filter);VIEW(name_cursor);
    VIEW(save_dialog);VIEW(save_choice);VIEW(save_row);VIEW(save_open);VIEW(save_target);VIEW(factory_confirm);VIEW(reset_dialog);VIEW(reset_choice);VIEW(portal_cursor);VIEW(browser_expanded);VIEW(browser_child);VIEW(arp_preset_row);VIEW(table_dialog);VIEW(table_unlock);
    VIEW(storage_dialog);VIEW(storage_choice);VIEW(capture_dialog);VIEW(capture_cursor);VIEW(capture_mask);VIEW(capture_root);VIEW(bundle_edit);VIEW(tonal_dialog);
    VIEW(parameter_focus);VIEW(library_count);VIEW(browser_row);VIEW(browser_open);
    v->preset_visible=s->preset_pending||(s->preset_timer&&s->page!=CT_LIBRARY_PAGE);
    v->preset_pending=s->preset_pending;v->preset_target=s->browser_target;v->preview_dirty=s->preview_dirty;
    VIEW(purge_chains);VIEW(purge_phrases);VIEW(purge_instruments);memcpy(v->library,s->library,sizeof v->library);
    VIEW(name_dialog);VIEW(text_cursor);VIEW(file_delete_dialog);
    VIEW(factory_edit_dialog);VIEW(confirmation_choice);
    VIEW(global_page);VIEW(autosave);VIEW(theme);VIEW(layout);VIEW(settings_cursor);VIEW(settings_edit);VIEW(guide_scroll);VIEW(inst_cursor);VIEW(synth_shape);VIEW(synth_width);VIEW(synth_level);VIEW(synth_phase);v->scroll=s->scroll[s->page];v->settings_value=s->edit_value;
    v->portal_count=s->preview_valid?(uint8_t)ct_preset_portals(&s->preview,v->portals):0;
    VIEW(arp_source);VIEW(arp_sustain);VIEW(arp_limit);v->arp_focus=s->parameter_focus&1;
    v->tonal=s->tonal;v->tonal_root=s->tonal_root;v->tonal_grid=s->tonal_grid;
    const CtVoice *arp_voice=&s->voice[CT_TRACKS+CT_ARP];
    const CtLsdjInstrument *arp_patch=ct_native_patch(s,s->preview_valid?128:s->project.live_instrument[CT_ARP]);
    v->tonal_rate=(uint8_t)(arp_patch->profile?arp_patch->cmd_rate+1:1);
    v->tonal_count=(uint8_t)ct_tonal_chord(&s->tonal,s->tonal_root,v->tonal_notes,&v->tonal_command);
    v->tonal_active=ct_tonal_active(s)&&s->held_count[CT_ARP];
    v->tonal_step=(uint8_t)(s->tonal_grid?((s->playing&&s->record_source?s->record_source_pos:s->arp_grid_row)/ct_arp_grid_rows(ct_tonal_grid_div(s->tonal_grid)))%3:arp_voice->native.on?arp_voice->native.chord_pos:(arp_voice->chord_age/(44100U*60U/(ct_tempo(s)*24U)))%3);
    if(v->tonal_active&&arp_voice->native.on)v->tonal_rate=(uint8_t)(arp_voice->native.patch.cmd_rate+1);
    v->copy_flash=(uint8_t)(s->copy_timer?1+(s->copy_timer/5512)%2:0);
    v->volume_level=s->volume_level;v->volume_visible=s->volume_timer!=0;v->battery_level=255;v->map_visible=s->map_timer!=0&&s->page!=CT_FILES_PAGE&&s->page!=CT_GUIDE_PAGE&&s->page!=CT_MIX_PAGE;
    v->scope_enabled=s->scope_enabled;
    v->play_row=CT_SONG;
    if(s->playing){
        unsigned track=s->track;
        unsigned chain=s->play_scope==CT_SONG_PAGE?CT_SONG_AT(&s->project,s->song_cursor[track],track):s->loop_chains[track];
        unsigned link=s->chain_play[track],phrase=ct_active_phrase(s,track);
        if((s->play_mask&(1U<<track))&&s->page==CT_SONG_PAGE&&s->play_scope==CT_SONG_PAGE)v->play_row=s->song_cursor[track];
        if((s->play_mask&(1U<<track))&&s->page==CT_CHAIN_PAGE&&s->play_scope!=CT_PHRASE_PAGE&&s->chain==chain&&s->bundle_edit==s->loop_bundle&&link<16)v->play_row=link;
        if(s->page==CT_PHRASE_PAGE&&(s->bundle_edit?s->bundle_phrase:s->phrase)==phrase&&s->bundle_edit==s->loop_bundle)v->play_row=s->phrase_row[track];
    }
    if(s->bundle_edit&&s->voice[CT_TRACKS+CT_ARP].active&&s->held_count[CT_ARP]){
        if(s->page==CT_CHAIN_PAGE)v->play_row=s->preview_chain;
        if(s->page==CT_PHRASE_PAGE&&s->preview.chain[s->preview_chain].phrase==s->bundle_phrase)v->play_row=s->preview_row;
    }
    if(s->page==CT_TABLE_PAGE){
        for(unsigned voice=0;voice<CT_VOICES;++voice)if(s->voice[voice].active&&!!(s->voice[voice].instrument&128)==s->bundle_edit&&ct_table_id(s,s->voice[voice].instrument)==v->table_id){
            unsigned tick_frames=44100U*60U/(ct_tempo(s)*24U);
            unsigned r=s->voice[voice].age/(tick_frames*v->instrument_data.table_speed);
            if(s->voice[voice].native.on){v->play_row=(s->voice[voice].native.table_row[0]+15)&15;break;}
            unsigned len=v->instrument_data.table_length;
            v->play_row=(uint8_t)(r<len?r:v->instrument_data.table_loop?r%len:len-1);break;
        }
    }
    for(unsigned i=0;i<CT_SCOPE_FRAMES;++i){unsigned at=s->scope_head+i;if(at>=CT_SCOPE_FRAMES)at-=CT_SCOPE_FRAMES;
        v->scope_samples[i]=(s->page==CT_PHRASE_PAGE||s->page==CT_LIVE_PAGE)?s->phrase_scope_samples[at]:s->scope_samples[at];
        for(unsigned t=0;t<2;++t)v->pulse_scope[t][i]=s->pulse_scope[t][at];}
    VIEW(muted);VIEW(live_mode);VIEW(file_slot);VIEW(dirty);VIEW(notice);VIEW(octave);
    VIEW(file_count);VIEW(file_blocks_used);VIEW(file_blocks_total);memcpy(v->files,s->files,sizeof v->files);
#undef VIEW
    v->bpm=(uint16_t)ct_tempo(s);v->swing=s->project.swing;v->song_length=s->project.song_length;
    v->arp_div=s->project.arp_div;v->arp_octaves=s->project.arp_octaves;
    v->preset_edited=(s->preset_dirty&(1U<<s->instrument))!=0;
    v->env_master_available=ct_env_targets(s)!=0;
    v->bundle_instruments=s->preview_valid?s->preview.instrument_count:0;
    v->bundle_phrases=s->preview_valid?s->preview.phrase_count:0;
    memcpy(v->text,s->text,32);memcpy(v->project_name,s->project.name,12);ct_preset_name(&s->preview,v->bundle_name);v->save_category=s->save_category;
    v->text_entry_mode=s->project.text_entry_mode;
    if(s->bundle_edit){v->instrument=s->bundle_instrument;v->phrase=s->bundle_phrase;v->chain=0;}
    ct_tracker_view(s,v);
}

#include "synth.inc"
void ct_synth_apply(CtState *s){ct_synth_refresh(s);}

void ct_project_upgrade(CtProject *p,unsigned schema){
    if(schema<16)p->metronome=0;
    if(schema<15){memset(p->phrase_used,0,sizeof p->phrase_used);memset(p->chain_used,0,sizeof p->chain_used);}
    if(schema<14){memset(p->table_used,0,sizeof p->table_used);for(unsigned i=0;i<32;++i)if(p->lsdj_table[i].enabled)p->table_used[i/8]|=(uint8_t)(1U<<(i%8));}
    if(schema<13){for(unsigned c=32;c<CT_CHAINS;++c)for(unsigned row=0;row<16;++row)CT_CHAIN_AT(p,c)[row]=(CtLink){CT_EMPTY,0};memset(p->owned_chain_extra,0,sizeof p->owned_chain_extra);}
    if(schema<12)for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned r=0;r<16;++r)
        if(p->phrase[f][r].note>=CT_OFF)p->phrase[f][r].instrument=CT_EMPTY;
    if(schema<11)p->sync_mode=p->midi_channel=p->beats=0;
    if(schema<10){
        memset(&p->owned,0,sizeof p->owned);
        /* Retired G is ignored in old files; the fixed TABLE G00 period can
         * be retained without introducing a second project timing source. */
        for(unsigned f=0;f<64;++f)for(unsigned r=0;r<16;++r)if(p->phrase[f][r].fx=='G')p->phrase[f][r].fx=p->phrase[f][r].value=0;
        for(unsigned i=0;i<32;++i)for(unsigned r=0;r<16;++r){
            CtMotifStep *m=&p->instrument[i].motif[r];if(m->fx=='G')m->fx=m->value=0;
            for(unsigned c=0;c<2;++c){CtLsdjTableRow *t=&p->lsdj_table[i].row[r];
                if(t->command[c]=='G'){if(!t->value[c])p->instrument[i].table_speed=6;t->command[c]=t->value[c]=0;}}
        }
    }
    if(schema<9)ct_factory_tables_migrate(p);
    if(schema<8){memset(p->flex_song,CT_EMPTY,sizeof p->flex_song);p->flex_volume=CT_MIX_UNITY;
        for(unsigned t=0;t<4;++t)if(p->track_volume[t]>CT_MIX_MAX)p->track_volume[t]=CT_MIX_MAX;}
    if(schema<14)ct_factory_slots_migrate(p);
}
