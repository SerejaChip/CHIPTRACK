/* Independent LSDJ-compatible control model. Kept in the audio translation unit
 * so all callback code uses the SDK's audio section. No ROM/code assets here. */
static CT_AUDIO const CtLsdjInstrument *ct_native_patch(const CtState *s,unsigned id){
    return id&128?&s->preview.lsdj_instrument[id&7]:&s->project.lsdj_instrument[id&31];
}
static CT_AUDIO const CtLsdjTable *ct_native_table(const CtState *s,unsigned id,unsigned table){
    static const CtLsdjTable empty CT_DATA={0};
    if(table>=(id&128?ct_lsdj_table_count(&s->preview):32))return &empty;
    return id&128?&s->preview.lsdj_table[table]:&s->project.lsdj_table[table];
}
static CT_AUDIO int ct_native_period_clock(unsigned note,unsigned clock){
    /* Quantise the pitch to the Game Boy's 11-bit oscillator frequency register. */
    uint32_t step=increments[note<128?note:127];
    uint64_t denominator=(uint64_t)44100*step;
    unsigned distance=(unsigned)((((uint64_t)clock<<32)+denominator/2)/denominator);
    return 2048-(int)(distance<1?1:distance>2048?2048:distance);
}
static CT_AUDIO int ct_native_period(unsigned note){return ct_native_period_clock(note,131072);}
static CT_AUDIO uint32_t ct_native_increment(int period){
    unsigned distance=2048-(unsigned)ct_bound(period,0,2047);
    return (uint32_t)((131072ULL<<32)/(44100ULL*distance));
}
/* DRUM is linear in the 11-bit register, not in semitones. Its 108 knots
 * span 0..2044. Inverting those rounded knots reproduces the fractional
 * initial pitch; keep the fraction when P/V/C later move in this domain. */
static CT_AUDIO unsigned ct_drum_knot(unsigned i){return (i*2044+53)/107;}
static CT_AUDIO unsigned ct_drum_pitch_clock(unsigned note,unsigned clock){
    unsigned period=(unsigned)ct_native_period_clock(note,clock),i=period*107/2044;
    if(i<107&&ct_drum_knot(i+1)<=period)++i;
    if(i==107)return i*256;
    return i*256+(period-ct_drum_knot(i))*256/(ct_drum_knot(i+1)-ct_drum_knot(i));
}
static CT_AUDIO int ct_drum_period(CtNativeVoice *n,int pitch){
    unsigned index=((unsigned)pitch>>8)&255,fraction=pitch&255;
    /* The original pitch accumulator wraps by 108 positions. Keep its
     * correction, so a long P slide does not stick against a clamp. */
    if(index>=248)return 0;
    if(index>=108){int delta=index<182?-108:108;index=(index+delta)&255;
        n->pitch_current=(uint16_t)(n->pitch_current+delta*256);}
    unsigned lo=ct_drum_knot(index);
    /* At the last valid knot hold the endpoint instead of reading past the
     * table into ROM instructions, as the original interpolation can do. */
    return (int)(lo+(index<107?((ct_drum_knot(index+1)-lo)*fraction+128)/256:0));
}
static CT_AUDIO void ct_native_note_pitch(CtVoice *v){
    CtNativeVoice *n=&v->native;n->base_note=v->note;
    n->pitch_current=0x8000;n->period=ct_native_period(v->note);
    if(n->patch.pitch==3&&n->type!=CT_SAMPLE&&n->type!=CT_NOISE){
        unsigned pitch=ct_drum_pitch_clock(v->note,n->type==CT_WAVE?65536:131072);n->drum_base=(uint8_t)(pitch>>8);
        n->pitch_current|=(uint16_t)(pitch&255);
        n->period=ct_native_period_clock(v->note,n->type==CT_WAVE?65536:131072);
    }
}
static CT_AUDIO void ct_native_noise(CtVoice *v,unsigned shape){
    gbn_shape(&v->noise,(uint8_t)(shape^255));
    if(v->native.patch.pitch)gbn_trigger(&v->noise,0xf0,0);
}
static CT_AUDIO void ct_adsr_stage(CtVoice *v,unsigned stage){
    CtNativeVoice *n=&v->native;n->adsr.stage=(uint8_t)stage;
    unsigned frames=stage==2||stage==4?0:ct_adsr_ms(n->adsr.value[stage])*441U/10U;
    n->adsr.target=stage==0?32767*65536:stage==1||stage==2?(int32_t)n->adsr.value[2]*2184*65536:0;
    n->adsr.remaining=frames;n->adsr.phase=0;n->adsr.step=frames?(1U<<24)/frames:0;
    n->adsr.start=n->adsr.level;
    if(!frames)n->adsr.level=n->adsr.target;
}
static CT_AUDIO void ct_native_reset_env(CtVoice *v){
    CtNativeVoice *n=&v->native;
    n->env_override=0;n->env_phase=0;ct_env_start(&n->env,&n->patch);
    if((n->patch.profile&CT_PROFILE_MASK)==1){
        unsigned release=n->patch.env[1]&15;
        n->env_override=1;n->env_rate=(uint8_t)(release&7);n->env_count=n->env_rate;
        n->env_target=release&8?15:0;
    }
    if(n->patch.profile&CT_ENV_ADSR){n->env.level=15;n->env_override=2;n->env_rate=0;}
    else if(!v->released)v->envelope=n->env.level*2184;
}
static CT_AUDIO void ct_adsr_sample(CtVoice *v){
    CtNativeVoice *n=&v->native;
    if(v->released&&n->adsr.stage<3)ct_adsr_stage(v,3);
    /* Zero-time stages are bounded; sustain is held until note-off. */
    for(unsigned i=0;i<3&&!n->adsr.remaining&&(n->adsr.stage<2||n->adsr.stage==3);++i)
        ct_adsr_stage(v,n->adsr.stage+1);
    if(n->adsr.remaining){
        --n->adsr.remaining;n->adsr.phase+=n->adsr.step;
        unsigned curve=ct_adsr_curve(n->adsr.stage,n->adsr.remaining?n->adsr.phase>>9:32768);
        n->adsr.level=n->adsr.start+(int32_t)(((int64_t)n->adsr.target-n->adsr.start)*curve/32768);
    }
    v->envelope=(n->adsr.level/65536/2184)*2184;
    if(n->adsr.stage==4)v->active=0;
}
static CT_AUDIO void ct_native_table_start(CtState *s,unsigned voice,unsigned id){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;
    n->table_id=(uint8_t)id;n->table_active=ct_native_table(s,v->instrument,id)->enabled;
    n->table_row[0]=n->table_row[1]=0;n->vol_row=n->vol_count=0;n->vol_active=1;
    n->table_period=ct_table_sound(s,v->instrument)->table_speed;n->table_wait=0;
    memset(n->table_loops,0,sizeof n->table_loops);
}
static CT_AUDIO void ct_native_volume_step(CtState *s,CtVoice *v){
    CtNativeVoice *n=&v->native;if(!n->vol_active)return;
    if(n->vol_count){--n->vol_count;return;}
    const CtLsdjTable *t=ct_native_table(s,v->instrument,n->table_id);
    unsigned value=t->row[n->vol_row].vol;
    /* xH (encoded xF) jumps this independent reader to row x. Only one
     * immediate jump per tick; a second xH is treated as a 15-tick level. */
    if((value&15)==15){n->vol_row=(uint8_t)(value>>4);value=t->row[n->vol_row].vol;}
    if(!(value&15)){n->vol_active=0;return;}
    n->vol_row=(n->vol_row+1)&15;n->vol_count=(uint8_t)((value&15)-1);
    if(n->type==CT_WAVE||n->type==CT_SAMPLE)n->patch.volume=(uint8_t)((value>>4)&3);
    else {n->env.level=(uint8_t)(value>>4);n->env_override=2;n->env_rate=0;}

}
static CT_AUDIO unsigned ct_native_noise_pitch(unsigned note){
    /* Unique GB noise periods sorted slow to fast. Constructed from the divider
     * formula by tools/chip/synth_tables.py; second half selects 7-bit LFSR. */
    static const uint8_t notes[60] CT_DATA={
#include "noise_notes.inc"
    };
    return notes[note%60]|(note>=60?8:0);
}
static CT_AUDIO void ct_native_update_pitch(CtVoice *v,unsigned voice);
static CT_AUDIO void ct_native_table_step(CtState *s,unsigned voice){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;if(!n->table_active||!v->active)return;
    if(n->patch.table_mode!=2&&n->table_wait){--n->table_wait;return;}
    n->table_wait=n->table_period?n->table_period-1:0;
    ct_native_volume_step(s,v);
    unsigned id=n->table_id;
    /* Cache both readers before A can select a new table. Their loop state and
     * Z history are independent, while writes to the generator are ordered. */
    CtLsdjTableRow rows[2];
    const CtLsdjTable *table=ct_native_table(s,v->instrument,id);
    for(unsigned col=0;col<2;++col){
        unsigned row=n->table_row[col],hopped=0;
        for(unsigned hops=0;hops<16;++hops){
            unsigned cmd=table->row[row].command[col],value=table->row[row].value[col];
            n->table_context=(uint8_t)(col+1);n->command_table=(uint8_t)id;
            ct_command_resolve(s,voice,&cmd,&value);n->table_context=0;
            rows[col]=table->row[row];rows[col].command[col]=(uint8_t)cmd;rows[col].value[col]=(uint8_t)value;
            if(cmd=='B'){
                if((value&240)>ct_command_random(s)){row=value&15;continue;}break;
            }
            if(cmd!='H')break;
            if(hopped++)break;
            unsigned count=value>>4;uint8_t *left=&n->table_loops[col][row];
            if(!count||*left<count){if(count)++*left;row=value&15;}
            else {*left=0;row=(row+1)&15;}
        }
        n->table_row[col]=(uint8_t)((row+1)&15);
    }
    for(unsigned col=0;col<2&&v->active;++col){
        unsigned command=rows[col].command[col],value=rows[col].value[col];
        unsigned history=(v->instrument&128?32:0)+id;
        unsigned slide=command=='L';
        n->command_transpose=(int8_t)rows[0].tsp;
        if(!col&&!slide)n->transpose=(int8_t)rows[0].tsp;
        if(command&&command!='H'&&command!='B'){
            n->table_context=(uint8_t)(col+1);n->command_table=(uint8_t)id;
            ct_command_dispatch(s,voice,command,value);n->table_context=0;
            if(history<40){n->table_last_command[col]=s->table_history[history][col][0];n->table_last_value[col]=s->table_history[history][col][1];}
        }
        ct_native_update_pitch(v,voice);
    }
}
static CT_AUDIO void ct_native_update_pitch(CtVoice *v,unsigned voice){
    CtNativeVoice *n=&v->native;
    if(n->type==CT_SAMPLE){
        unsigned distance=2048-(unsigned)ct_bound(n->period+n->vibrato_offset/2,0,2047);
        if(n->sample_pitch)n->kit_stream[0].increment=(uint32_t)((uint64_t)n->kit_stream[0].base*n->sample_pitch/distance);
        return;
    }
        int offset=n->transpose+(voice==1?n->patch.pu2_tsp:0);
        if(n->chord_pos)offset+=n->chord_pos==1?n->chord>>4:n->chord&15;
        unsigned drum=n->patch.pitch==3&&n->type!=CT_NOISE;
        int pitch=(int)(drum?n->drum_base:n->base_note)*256+(int)n->pitch_current-32768+offset*256+n->vibrato_offset;
        pitch+=drum?(n->type==CT_WAVE?(int8_t)n->patch.finetune:(voice==1?1:-1)*(int)n->patch.finetune):
            (voice==1?1:-1)*(int)n->patch.finetune*8;
        int period;
        if(drum)period=ct_drum_period(n,pitch);
        else {pitch=ct_bound(pitch,0,127*256);unsigned note=(unsigned)pitch>>8,fraction=pitch&255;
            int lo=ct_native_period(note),hi=ct_native_period(note<127?note+1:127);
            period=lo+((hi-lo)*(int)fraction+128)/256;}
        /* Hardware sweep acts on the register, independently of semitone L/P. */
        period+=n->period-(drum&&n->type==CT_WAVE?ct_native_period_clock(n->base_note,65536):ct_native_period(n->base_note));
        if(n->type==CT_NOISE){
            if((n->patch.profile&CT_PROFILE_MASK)==2){unsigned shape=ct_native_noise_pitch((unsigned)ct_bound((int)v->note+offset,0,119))^255;
                shape=((shape+(n->noise_delta&240))&240)|((shape+n->noise_delta)&15);
                if((v->noise.nr43^255U)!=shape)ct_native_noise(v,shape);}
        }else if(n->type==CT_WAVE){
            unsigned distance=2048-(unsigned)ct_bound(period,0,2047);if(!drum)distance=(distance+1)/2;
            v->increment=(uint32_t)((65536ULL<<32)/(44100ULL*distance));
        }else v->increment=ct_native_increment(period);
}
static CT_AUDIO void ct_kit_window(CtNativeVoice *n,unsigned k,unsigned restart){
    CtKitStream *a=&n->kit_stream[k];
    unsigned start=(unsigned)n->patch.offset[k]*32;
    unsigned end=n->patch.kit_length[k]?start+(unsigned)n->patch.kit_length[k]*32:a->frames;
    if(start>a->frames)start=a->frames;if(end>a->frames)end=a->frames;
    a->start=(uint16_t)start;a->end=(uint16_t)end;a->loop=n->patch.loop[k];
    a->active=a->data&&end>start;
    if(restart)a->phase=(uint32_t)(a->loop==2?0:start)<<16;
}
static CT_AUDIO void ct_kit_start(CtState *s,CtVoice *v){
    CtNativeVoice *n=&v->native;const CtInstrument *in=ct_sound(s,v->instrument);
    for(unsigned k=0;k<1;++k){
        CtKitStream *a=&n->kit_stream[k];unsigned source=n->patch.kit[k],length=0,rate=0;
        if((source&0xfc)==0x80){a->data=ct_rom_kit(source&3,(v->note<16?v->note:(v->note+4)&15)+1,&length,&rate);}
        else if(!k||(source&0xfc)==0x40){
            unsigned slot=(source&0xfc)==0x40?source&3:in->sample_slot;
            const CtSample *sample=v->instrument&128?&s->preview.sample[slot]:&s->project.sample[slot];
            a->data=sample->data;length=sample->frames_lo|((unsigned)sample->frames_hi<<8);rate=sample->rate_lo|((unsigned)sample->rate_hi<<8);
            rate=(unsigned)((uint64_t)rate*increments[v->note<128?v->note:127]/increments[sample->root]);
            a->loop=sample->loop;
        }
        a->frames=(uint16_t)length;a->rate=(uint16_t)rate;
        a->base=(uint32_t)((uint64_t)rate*65536/44100);if(n->patch.speed)a->base/=2;
        a->increment=a->base;ct_kit_window(n,k,1);
    }
}
static CT_AUDIO unsigned ct_kit_nibble(CtKitStream *a){
    if(!a->active)return 8;
    unsigned pos=a->phase>>16;
    if(pos>=a->end){
        if(!a->loop||a->end<=a->start){a->active=0;return 8;}
        /* Preserve fractional phase and overshoot even at high playback rates. */
        a->phase=((uint32_t)a->start<<16)+(a->phase-((uint32_t)a->start<<16))%((uint32_t)(a->end-a->start)<<16);pos=a->phase>>16;
    }
    unsigned value=a->data[pos/2];value=pos&1?value&15:value>>4;a->phase+=a->increment;return value;
}
/* Loading an instrument is independent of triggering a note. A pending KIT
 * leaves the current waveform running until a sample note arrives. Leaving
 * KIT clears its reader immediately; no stale PCM pointer reaches WAVE. */
/* The forward schedule spans fifteen frame addresses in 1..15 balanced steps.
 * A mask selects the long steps; LOOP/PINGPONG repeat a suffix of that schedule.
 * This is a bounded, independent implementation of the measured ROM contract. */
static CT_AUDIO void ct_native_wave_build(CtNativeVoice *n){
    static const uint16_t long_steps[16] CT_DATA={0,0,2,0,14,0,26,8,254,238,362,340,584,272,128,0};
    CtWaveSequence *w=&n->wave;n->wave_frame=w->start;n->wave_done=0;
    if(!w->mode)return; /* MANUAL/KIT still reset the frame, but retain the sequence. */
    unsigned count=w->steps,end=w->suffix<count?w->suffix:count;
    w->loop=(uint8_t)(count-end);
    for(unsigned i=0;i<count;++i)w->delta[i]=(int8_t)(15/count+((long_steps[count]>>i)&1));
    w->delta[count]=0;
    if(w->mode==2){int back=0;for(unsigned i=count-end;i<count;++i)back-=w->delta[i];
        w->delta[count]=(int8_t)back;w->delta[count+1]=0;
    }else if(w->mode==3){for(unsigned i=0;i<end;++i)w->delta[count+i]=(int8_t)-w->delta[count-1-i];w->delta[count+end]=0;}
    w->cursor=0;w->running=1;n->wave_timer=(uint8_t)(w->speed+1);
}
static CT_AUDIO void ct_native_wave_load(CtNativeVoice *n){
    const CtLsdjInstrument *p=&n->patch;CtWaveSequence *w=&n->wave;
    w->mode=p->play==3?0:(uint8_t)(p->play+1);w->start=p->play==3?p->duty:(uint8_t)(p->synth*16);
    w->steps=p->length&15;w->suffix=(uint8_t)(p->repeat<w->steps?w->steps-p->repeat:0);
    /* UI SPEED is a tick count. Legacy zero safely aliases the fastest speed. */
    w->speed=(uint8_t)(p->speed?p->speed-1:0);ct_native_wave_build(n);
}
static CT_AUDIO void ct_native_wave_tick(CtVoice *v){
    CtNativeVoice *n=&v->native;CtWaveSequence *w=&n->wave;
    if(!v->active||!n->on||n->type!=CT_WAVE||!w->mode||!w->running)return;
    if(n->wave_timer){--n->wave_timer;return;}
    if(!w->delta[w->cursor]){
        if(w->mode==1){w->running=0;n->wave_done=1;n->pitch_rate=n->vibrato_rate=n->vibrato_offset=0;
            n->resync_rate=0;return;}
        w->cursor=w->loop;
    }
    int delta=w->delta[w->cursor];if(!delta)return;
    n->wave_frame=(uint8_t)(n->wave_frame+delta);++w->cursor;n->wave_timer=w->speed;
}
static CT_AUDIO void ct_native_load(CtState *s,unsigned voice,unsigned instrument){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;
    unsigned old=n->type,old_pitch=n->patch.pitch,type=ct_sound(s,instrument)->type;
    CtLsdjInstrument patch=*ct_native_patch(s,instrument);ct_lsdj_defaults(&patch,ct_sound(s,instrument));
    unsigned same=n->on&&n->instrument==instrument&&patch.table_mode==2&&n->patch.table_mode==2;
    n->on=1;v->instrument=n->instrument=(uint8_t)instrument;n->type=(uint8_t)type;n->patch=patch;
    n->output=patch.output;n->chord=n->chord_pos=n->chord_count=n->resync_rate=n->resync_timer=0;
    n->transpose=n->clock_count=0;v->duty_override=v->output_override=0;
    if(type!=CT_SAMPLE){memset(n->kit_stream,0,sizeof n->kit_stream);n->generator=(uint8_t)type;n->generator_owner=(uint8_t)instrument;}
    if(type==CT_WAVE)ct_native_wave_load(n);
    if(type==CT_SAMPLE)n->wave.mode=0;
    n->table_active=patch.table_mode?ct_native_table(s,instrument,ct_table_id(s,instrument))->enabled:0;
    if(n->table_active&&!same){ct_native_table_start(s,voice,ct_table_id(s,instrument));n->table_fresh=1;}
    const CtInstrument *in=ct_sound(s,instrument);
    n->adsr.value[0]=in->attack;n->adsr.value[1]=in->decay;n->adsr.value[2]=in->sustain;n->adsr.value[3]=in->release;
    /* A mode/type change cannot keep a pitch origin from the other domain. */
    if(type!=CT_SAMPLE){if(old!=type||((old_pitch==3)!=(patch.pitch==3)))ct_native_note_pitch(v);ct_native_update_pitch(v,voice);}
}
static CT_AUDIO void ct_native_start(CtState *s,unsigned voice,unsigned instrument,unsigned inherit){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;
    CtLsdjInstrument patch=*ct_native_patch(s,instrument);ct_lsdj_defaults(&patch,ct_sound(s,instrument));
    unsigned noise_inherit=inherit&&n->on&&n->type==CT_NOISE&&(n->patch.profile&CT_PROFILE_MASK)==1;
    if(inherit&&n->on&&!noise_inherit){
        ct_native_note_pitch(v);
        if(n->type==CT_SAMPLE){n->generator=CT_SAMPLE;n->generator_owner=(uint8_t)instrument;ct_native_wave_build(n);ct_kit_start(s,v);n->sample_pitch=n->patch.speed?366:183;
            n->period=2048-(int)n->sample_pitch+(int8_t)n->patch.finetune;v->active=1;}
        ct_native_update_pitch(v,voice);return;
    }
    unsigned inherited_shape=v->noise.nr43^255;
    if(noise_inherit)patch=n->patch;
    unsigned same=n->on&&n->instrument==instrument&&n->patch.table_mode==2&&patch.table_mode==2;
    uint8_t rows[2]={n->table_row[0],n->table_row[1]},vol=n->vol_row;
    CtWaveSequence old_wave=n->wave;uint8_t old_frame=n->wave_frame,old_timer=n->wave_timer;
    if(!noise_inherit)memset(n,0,sizeof *n);n->on=1;n->instrument=(uint8_t)instrument;n->patch=patch;n->output=patch.output;n->table_level=15;
    unsigned type=ct_sound(s,instrument)->type;n->type=(uint8_t)type;
    n->generator=(uint8_t)type;n->generator_owner=(uint8_t)instrument;
    ct_native_note_pitch(v);n->sweep=patch.sweep;
    n->length_frames=(patch.profile&CT_ENV_ADSR)||type==CT_WAVE||type==CT_SAMPLE||patch.length==255?0:((unsigned)patch.length+1)*44100/256;
    const CtInstrument *sound=ct_sound(s,instrument);
    n->adsr.value[0]=sound->attack;n->adsr.value[1]=sound->decay;
    n->adsr.value[2]=sound->sustain;n->adsr.value[3]=sound->release;
    ct_native_reset_env(v);
    if(patch.profile&CT_ENV_ADSR){n->adsr.level=0;ct_adsr_stage(v,0);v->envelope=0;}
    ct_native_update_pitch(v,voice);v->phase=0;v->noise_fraction=0;
    if(type==CT_WAVE||type==CT_SAMPLE){if(!(patch.profile&CT_ENV_MASTER)){n->env.level=15;n->env_override=2;n->env_rate=0;}if(type==CT_WAVE)ct_native_wave_load(n);
        else {n->wave=old_wave;n->wave.mode=0;n->wave_frame=old_frame;n->wave_timer=old_timer;ct_native_wave_build(n);}}
    if(type==CT_NOISE){
        unsigned shape=noise_inherit?inherited_shape:patch.duty;
        ct_native_noise(v,(patch.profile&CT_PROFILE_MASK)==2?ct_native_noise_pitch(v->note<120?v->note:119)^255:((unsigned)ct_bound((shape>>4)+(int)(v->note/12)-3,0,15)<<4)|(shape&15));gbn_trigger(&v->noise,0xf0,0);
    }
    if(type==CT_NOISE)n->noise_latch=(uint8_t)(v->noise.nr43^255);
    if(type==CT_SAMPLE){ct_kit_start(s,v);n->sample_pitch=patch.speed?366:183;n->period=2048-(int)n->sample_pitch+(int8_t)patch.finetune;ct_native_update_pitch(v,voice);}
    if(patch.table_mode&&!noise_inherit){
        ct_native_table_start(s,voice,ct_table_id(s,instrument));
        if(same){n->table_row[0]=rows[0];n->table_row[1]=rows[1];n->vol_row=vol;}
        if(s->defer_tables)n->table_fresh=1;else ct_native_table_step(s,voice);
    }
}
static CT_AUDIO void ct_native_pitch_tick(CtState *s,unsigned voice){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;
    if(n->type==CT_SAMPLE)n->period=ct_bound(n->period+n->pitch_rate,0,2047);
    else if(n->pitch_rate){
        int next=(uint16_t)(n->pitch_current+n->pitch_rate);
        if(n->pitch_target&&((n->pitch_rate>0&&next>=n->pitch_target)||(n->pitch_rate<0&&next<=n->pitch_target))){
            next=n->pitch_target;n->pitch_rate=0;
        }
        n->pitch_current=(uint16_t)next;
    }
    n->vibrato_offset=0;
    if(n->vibrato_rate){
        static const uint8_t depth[16] CT_DATA={1,2,3,4,6,8,12,16,20,24,28,32,40,48,56,64};
        unsigned at=n->vibrato_phase>>10,shape=n->patch.vibrato/2;
        int wave=shape==1?(int)at-32:shape==2?(at<32?32:-32):at<16?(int)at*2:at<48?64-(int)at*2:(int)at*2-128;
        n->vibrato_offset=(int16_t)(wave*depth[n->vibrato&15]);
        n->vibrato_phase=(uint16_t)(n->vibrato_phase+n->vibrato_rate);
    }

    ct_native_update_pitch(v,voice);
}
static CT_AUDIO void ct_native_retrigger(CtVoice *v,int delta){
    CtNativeVoice *n=&v->native;unsigned level=n->env.level;ct_native_reset_env(v);
    n->env.level=(uint8_t)ct_bound((int)level+delta,0,15);
    if(n->type==CT_NOISE){ct_native_noise(v,n->noise_latch);gbn_trigger(&v->noise,0xf0,0);}
    else if(n->type==CT_WAVE){v->phase=0;ct_native_wave_build(n);}
    else if(n->type==CT_SAMPLE){for(unsigned k=0;k<1;++k)ct_kit_window(n,k,1);ct_native_wave_build(n);}
}
CT_AUDIO void ct_command_retrigger(CtState *s,unsigned voice,unsigned context){
    CtVoice *v=&s->voice[voice];CtCommandSlot *slot=&v->command[context];
    if(!v->active)return;
    int delta=slot->retrigger_value>>4;if(delta>=8)delta=delta==8?0:delta-16;
    if(v->native.on){
        ct_native_retrigger(v,delta);
        if(!context&&v->native.table_active)ct_native_table_start(s,voice,ct_table_id(s,v->instrument));
    }else {v->phase=v->sample_phase=0;if(ct_sound(s,v->instrument)->type==CT_NOISE)gbn_trigger(&v->noise,v->noise.nr42,0);}
    slot->retrigger_left=slot->retrigger_period;
    if(slot->retrigger_once)slot->retrigger_on=0;
}
static CT_AUDIO void ct_native_tick(CtState *s,unsigned voice){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;
    if(n->table_fresh){n->table_fresh=0;ct_native_table_step(s,voice);}
    else if(n->patch.table_mode!=2)ct_native_table_step(s,voice);
    if(++n->clock_count<=n->patch.cmd_rate)return;n->clock_count=0;
    if(n->patch.pitch!=1)ct_native_pitch_tick(s,voice);
    if(n->chord){unsigned length=(n->chord&15)?3:2;n->chord_pos=n->chord_count;n->chord_count=(uint8_t)((n->chord_count+1)%length);ct_native_update_pitch(v,voice);}
    if(n->bend&&ct_sound(s,v->instrument)->type==CT_NOISE)ct_native_command(s,voice,'S',(uint8_t)n->bend);

}
CT_AUDIO unsigned ct_native_command(CtState *s,unsigned voice,unsigned command,unsigned value){
    CtVoice *v=&s->voice[voice];CtNativeVoice *n=&v->native;if(!n->on)return 0;
    unsigned type=n->type;
    if(type==CT_NOISE&&(n->patch.profile&CT_PROFILE_MASK)==1&&(command=='P'||command=='V'||command=='F'||command=='C'))return 1;
    if(command=='A'){if(value>=32)n->table_active=0;else ct_native_table_start(s,voice,value);}
    else if(command=='C'&&(type==CT_PULSE||type==CT_WAVE||type==CT_NOISE)){n->chord=(uint8_t)value;if(!value)n->chord_pos=n->chord_count=0;}
    else if(command=='E'&&(type==CT_WAVE||type==CT_SAMPLE))n->patch.volume=(uint8_t)(value&3);
    else if(command=='E'&&type==CT_NOISE&&(n->patch.profile&CT_PROFILE_MASK)==1){
        n->env.level=(uint8_t)(value>>4);n->env_override=1;n->env_rate=(uint8_t)(value&7);n->env_count=n->env_rate;
        n->env_target=value&8?15:0;n->env_phase=0;n->noise_latch=(uint8_t)(v->noise.nr43^255);n->patch.env[0]=(uint8_t)(value>>4);n->patch.env[1]=(uint8_t)(value&15);gbn_trigger(&v->noise,0xf0,0);
    }else if(command=='E'){
        static const uint8_t pace[8] CT_DATA={0,6,11,17,22,28,34,39};
        n->env_override=2;n->env.level=(uint8_t)(value>>4);n->env_target=value&8?15:0;
        n->env_rate=pace[value&7];n->env_count=n->env_rate;n->env_phase=0;
    }else if(command=='O')n->output=(uint8_t)ct_output_bits(value);
    else if(command=='W'&&type==CT_PULSE){
        v->duty_override=1;v->command_duty=(uint8_t)(value&3);
        if(n->patch.length!=255)n->length_frames=((unsigned)n->patch.length+1)*44100/256;
     }else if(command=='W'&&(type==CT_WAVE||type==CT_SAMPLE)){
        if(value>>4){n->wave.speed=(uint8_t)((value>>4)-1);n->wave_timer=n->wave.speed;}
        if(value&15){n->wave.steps=(uint8_t)(value&15);ct_native_wave_build(n);}
    }else if(command=='F'&&type==CT_WAVE){if(value){n->wave_frame=(uint8_t)(n->wave_frame+value);n->wave_done=0;}}
    else if(command=='F'&&type==CT_SAMPLE){
        int delta=(int8_t)value;if(delta>=16)delta=delta*2-16;else if(delta< -16)delta=delta*2+16;
        for(unsigned k=0;k<1;++k){n->patch.offset[k]=(uint8_t)ct_bound((int)n->patch.offset[k]+delta,0,255);ct_kit_window(n,k,1);}
        memset(v->command,0,sizeof v->command);
    }
    else if(command=='P'){
        int delta=(int8_t)value;n->pitch_target=0;n->slide_total=0;
        if(type==CT_SAMPLE){if(n->patch.pitch==2){n->period=ct_bound(n->period+delta*3,0,2047);n->pitch_rate=0;}else n->pitch_rate=(int16_t)delta;}
        else if(n->patch.pitch==2){n->pitch_current=(uint16_t)(n->pitch_current+delta*8);n->pitch_rate=0;}
        else {unsigned mag=(unsigned)(delta<0?-delta:delta),q=mag/4,r=mag%4;
            int rate=(int)(2*q*(q+1)+r*(q+1));if(delta<0)rate=-rate;
            n->pitch_rate=(int16_t)(rate*(n->patch.pitch==1?4:1));}
    }else if(command=='L'){
        if(type==CT_NOISE)return 1;
        int target=(int)v->note-n->base_note;
        if(n->table_context){n->pitch_current=(uint16_t)(n->pitch_current+n->transpose*256);n->transpose=0;target=n->command_transpose;}
        uint16_t end=(uint16_t)(0x8000+target*256);
        if(n->patch.pitch==3&&type!=CT_SAMPLE){unsigned note=(unsigned)ct_bound((int)n->base_note+target,0,127);
            end=(uint16_t)(0x8000+ct_drum_pitch_clock(note,type==CT_WAVE?65536:131072)-n->drum_base*256);}
        n->slide_total=(uint16_t)value;n->slide_pos=0;
        if(!value){n->pitch_current=end;if(n->pitch_target)n->pitch_rate=0;n->pitch_target=0;}
        else {n->pitch_target=end;n->pitch_rate=(int16_t)(((int)end-n->pitch_current)/(value<255?value+1:255));}
    }else if(command=='V'){
        static const uint16_t fast[16] CT_DATA={0x02ab,0x038e,0x0400,0x0555,0x071c,0x0800,0x0aab,0x0e39,0x1000,0x1555,0x1c72,0x2000,0x2aab,0x38e4,0x4000,0x5555};
        if(!value&&n->vibrato_rate){n->vibrato=n->vibrato_rate=0;n->vibrato_offset=0;}
        else {unsigned shape=n->patch.vibrato/2,phase=n->patch.vibrato&1;
            if(!n->vibrato_rate)n->vibrato_phase=phase?0:shape==1?0xfc00:0x8000;
            n->vibrato=(uint8_t)value;unsigned rate=n->patch.pitch==1?fast[value>>4]:((value>>4)+1)*0x400;
            n->vibrato_rate=(uint16_t)(shape==1&&!phase?((~rate)&0xff00)|((0-rate)&255):rate);}
    }
    else if(command=='F'&&type==CT_PULSE){n->patch.pu2_tsp=(uint8_t)(value>>4);n->patch.finetune=(uint8_t)(value&15);}
    else if(command=='S'&&type==CT_PULSE){
        if(voice!=1){unsigned old=n->sweep;n->sweep=(uint8_t)(((old+(value&240))&240)|((old+value)&15));n->sweep_count=0;}
    }else if(command=='S'&&type==CT_NOISE){
        if((n->patch.profile&CT_PROFILE_MASK)==2)n->noise_delta=(uint8_t)(((n->noise_delta+(value&240))&240)|((n->noise_delta+value)&15));
        unsigned old=v->noise.nr43^255;ct_native_noise(v,(((old+(value&240))&240)|((old+value)&15)));
    }else if(command=='S'&&type==CT_SAMPLE){
        int offset=value>>4,length=value&15;if(offset==8)offset=0;else if(offset>8)offset-=16;if(length==8)length=0;else if(length>8)length-=16;
        for(unsigned k=0;k<1;++k){
            n->patch.offset[k]=(uint8_t)ct_bound(n->patch.offset[k]+offset,0,255);
            n->patch.kit_length[k]=(uint8_t)ct_bound(n->patch.kit_length[k]+length,0,255);ct_kit_window(n,k,1);
        }
    }else return 0;
    ct_native_update_pitch(v,voice);return 1;
}
static CT_AUDIO int32_t ct_native_sample(CtState *s,CtVoice *v){
    CtNativeVoice *n=&v->native;unsigned voice=(unsigned)(v-s->voice),type=n->generator;
    /* gate_left is advanced once by ct_voice_sample, never twice for native voices. */
    if(n->length_frames&&!--n->length_frames){v->active=0;return 0;}
    n->fast_phase+=360;
    if(n->fast_phase>=44100){
        n->fast_phase-=44100;
        if(n->resync_rate&&n->resync_timer&&!--n->resync_timer){
            n->resync_timer=n->resync_rate;
            if(type==CT_NOISE)gbn_trigger(&v->noise,0xf0,0);else if(type!=CT_SAMPLE)v->phase=0;
        }
        if(n->patch.pitch==1)ct_native_pitch_tick(s,voice);
        if(type==CT_PULSE&&voice!=1){
            n->sweep_phase+=128;
            if(n->sweep_phase>=360){
                n->sweep_phase-=360;unsigned hardware=n->sweep^255,time=(hardware>>4)&7,shift=hardware&7;
                if(++n->sweep_count>=(time?time:8)){
                    n->sweep_count=0;
                    if(time&&shift){int change=n->period>>shift;n->period+=hardware&8?-change:change;
                        if(n->period>2047){v->active=0;return 0;}if(n->period<0)n->period=0;ct_native_update_pitch(v,voice);}
                }
            }
        }
    }
    n->env_phase+=n->env_override==1?64:360;
    if(n->env_phase>=44100){
        n->env_phase-=44100;
        if(!n->env_override)ct_env_tick(&n->env,&n->patch);
        else if(n->env_rate&&n->env_count&&!--n->env_count){
            if(n->env.level<n->env_target)++n->env.level;else if(n->env.level>n->env_target)--n->env.level;
            n->env_count=n->env_rate;
        }
    }
    int32_t raw;
    if(type==CT_NOISE){v->noise_fraction+=4194304U;unsigned cycles=v->noise_fraction/44100U;v->noise_fraction%=44100U;raw=gbn_advance(&v->noise,cycles);}
    else if(type==CT_SAMPLE){
        unsigned value=ct_kit_nibble(&n->kit_stream[0]);
        if(!n->kit_stream[0].active){v->active=0;return 0;}
        unsigned level=n->patch.volume&3;
        value=level?value>>(3-level):0;raw=level?(int32_t)value*4369-32768:0;
    }else if(type==CT_WAVE){
        v->phase+=v->increment;unsigned cache=n->wave_frame>>4;
        if(n->generator_owner&128){
            unsigned local=n->generator_owner&7,target=cache;cache=24;
            if(s->preview.lsdj_instrument[local].synth==target)cache=16+local;
            else for(unsigned i=0;i<s->preview.instrument_count;++i)
                if(s->preview.instrument[i].type==CT_WAVE&&s->preview.lsdj_instrument[i].synth==target){cache=16+i;break;}
        }
        if(n->wave_done)raw=0;
        else {if(cache>=24){v->active=0;s->notice=38;return 0;}const CtSynthCache *c=&s->synth_cache[cache];
            if(!c->valid){v->active=0;s->notice=38;return 0;}
            unsigned value=c->wave[n->wave_frame&15][v->phase>>27];
            unsigned level=n->patch.volume&3;value=level?value>>(3-level):0;raw=level?(int)value*4369-32768:0;}
    }else {
        v->phase+=v->increment;
        unsigned duty=v->duty_override?v->command_duty:n->patch.duty&3;
        unsigned threshold=duty==0?32:duty==1?64:duty==2?128:192;
        raw=(v->phase>>24)<threshold?32767:-32767;
    }
    if(n->patch.profile&CT_ENV_ADSR)ct_adsr_sample(v);
    else if(v->released){v->envelope=v->envelope>512?v->envelope-512:0;if(!v->envelope)v->active=0;}
    else v->envelope=n->env.level*2184;
    int32_t gain=v->envelope;
    if(n->patch.profile&CT_ENV_ADSR)gain=gain*n->env.level/15;
    if(n->patch.profile&CT_INST_GAIN)gain=gain*ct_sound(s,n->generator_owner)->volume/15;
    int32_t sample=(int32_t)((int64_t)raw*gain/32768);
    int32_t highpass=sample-v->hp_input+(int32_t)((int64_t)v->hp_output*32600/32768);
    v->hp_input=sample;v->hp_output=highpass;v->last_sample=sample;++v->age;return highpass;
}
