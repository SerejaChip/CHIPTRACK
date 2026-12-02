/* Original LSDJ-shaped data editors and shared envelope model. */
#include "chip.h"
#include "format.h"
#include <string.h>
CT_AUDIO CtLsdjInstrument *ct_lsdj_instrument(CtState *s){return s->bundle_edit?&s->preview.lsdj_instrument[s->bundle_instrument]:&s->project.lsdj_instrument[s->instrument];}
CT_AUDIO unsigned ct_adsr_ms(unsigned value){return value*value;}
CT_AUDIO CtLsdjTable *ct_lsdj_table(CtState *s,unsigned local,unsigned id){return local?&s->preview.lsdj_table[id]:&s->project.lsdj_table[id];}
CT_AUDIO unsigned ct_lsdj_table_count(const CtPreset *b){return b->table_count?b->table_count:b->instrument_count;}
CT_AUDIO CtLsdjSynth *ct_lsdj_synth(CtState *s){return s->bundle_edit?&s->preview.lsdj_synth[s->bundle_instrument]:&s->project.lsdj_synth[ct_lsdj_instrument(s)->synth&15];}
CT_AUDIO void ct_lsdj_defaults(CtLsdjInstrument *n,const CtInstrument *in){
    if(n->profile)return;
    memset(n,0,sizeof *n);n->profile=in->type==CT_NOISE?1:2;n->env[0]=in->type==CT_NOISE?in->noise_nr42>>4:in->volume;
    n->env[1]=in->type==CT_NOISE?((in->noise_nr42&8)?8:0)|(in->noise_nr42&7):0;
    n->env[2]=n->env[3]=0;n->env[4]=n->env[5]=255;
    n->duty=in->type==CT_NOISE?(uint8_t)~in->noise_nr43:in->type==CT_WAVE?in->wave_index:in->duty;
    n->output=3;n->length=in->type==CT_WAVE?15:255;n->sweep=255;n->transpose=1;n->volume=3;n->speed=in->type==CT_SAMPLE?0:4;n->table_mode=1;
}
CT_AUDIO void ct_lsdj_table_defaults(CtLsdjTable *n,const CtInstrument *in){
    if(n->enabled)return;memset(n,0,sizeof *n);n->enabled=1;
    unsigned levels=0;for(unsigned r=0;r<in->table_length&&r<16;++r)levels|=in->table[r].volume!=15;
    for(unsigned r=0;r<16;++r){const CtTableStep *t=&in->table[r];n->row[r].vol=levels?(uint8_t)((t->volume<<4)|1):0;n->row[r].tsp=(uint8_t)t->pitch;
        if(in->type==CT_NOISE&&t->noise_op){n->row[r].command[0]=(uint8_t)(t->noise_op==1?'S':t->noise_op==2?'H':'E');n->row[r].value[0]=t->noise_value;}
        else if(t->shape){n->row[r].command[0]='W';n->row[r].value[0]=t->shape;}}
    unsigned content=levels;for(unsigned r=0;r<16;++r)content|=n->row[r].tsp||n->row[r].command[0]||n->row[r].command[1];
    if(content&&in->table_length<16){unsigned end=in->table_length;n->row[end].command[0]='H';n->row[end].value[0]=in->table_loop?0:(uint8_t)(end-1);n->row[end].vol=levels&&in->table_loop?15:0;}
}
static CT_AUDIO int bound(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static CT_AUDIO unsigned change(uint8_t *v,int d,unsigned max){int x=*v+d;if(x<0)x=0;if(x>(int)max)x=(int)max;unsigned changed=*v!=x;*v=(uint8_t)x;return changed;}
static CT_AUDIO void synth_default(CtLsdjSynth *y){if(y->enabled)return;memset(y,0,sizeof *y);y->enabled=1;for(unsigned i=0;i<2;++i){y->volume[i]=16;y->cutoff[i]=255;y->limit[i]=15;}}
static const uint8_t fields[4][14] CT_DATA={
 {0,1,26,2,3,5,6,7,10,11,14,25,25,25},
 {0,1,26,2,3,15,5,17,16,7,10,14,25,25},
 {0,1,26,2,3,5,7,11,14,25,25,25,25,25},
 {0,1,26,19,21,22,23,16,7,10,14,25,25,25}};
CT_AUDIO unsigned ct_lsdj_rows(unsigned type,unsigned profile){return type==CT_SAMPLE?12:type==CT_NOISE?((profile&CT_PROFILE_MASK)==1?10:9):type==CT_PULSE?12:13;}
CT_AUDIO unsigned ct_lsdj_row(unsigned type,unsigned profile,unsigned cursor){unsigned count=ct_lsdj_rows(type,profile);if(cursor>=count)cursor=count-1;
    if(type==CT_NOISE&&(profile&CT_PROFILE_MASK)!=1&&cursor>=4)++cursor;
    return fields[type&3][cursor];}
CT_AUDIO void ct_synth_move_row(CtState *s,int delta){
    if(!delta)return;unsigned row=s->scroll[CT_SYNTH_PAGE];int at=(int)(row>4?row-1:row==4?3:row)+delta;
    if(at<0)at=0;if(at>9)at=9;s->scroll[CT_SYNTH_PAGE]=(uint16_t)(at>=4?at+1:at);
}
CT_AUDIO unsigned ct_env_supported(const CtInstrument *in){
    if(in->type>CT_WAVE||in->category==CT_CAT_DRUMS||in->category==CT_CAT_FX)return 0;
    if(in->motif_enabled){
        if(!in->motif_length||in->motif[0].offset==CT_MOTIF_EMPTY||in->motif[0].offset==CT_MOTIF_OFF)return 0;
        for(unsigned r=1;r<in->motif_length;++r)if(in->motif[r].offset!=CT_MOTIF_EMPTY&&in->motif[r].offset!=CT_MOTIF_OFF)return 0;
    }
    return 1;
}
CT_AUDIO unsigned ct_env_targets(const CtState *s){
    /* ENV is a view of the selected melodic instrument, not a separate patch.
     * Drum/noise/kit envelopes remain local to INSTR. */
    const CtInstrument *in=s->bundle_edit?&s->preview.instrument[s->bundle_instrument]:&s->project.instrument[s->instrument];
    if(in->type>CT_WAVE||in->category==CT_CAT_DRUMS||in->category==CT_CAT_FX)return 0;
    return 1U<<(s->bundle_edit?s->bundle_instrument:0);
}
CT_AUDIO unsigned ct_adsr_curve(unsigned stage,unsigned t){
    if(t>32768)t=32768;
    (void)stage;return t;
}
static CT_AUDIO uint8_t adsr_time(unsigned ms){
    unsigned v=0;while(v<100&&ct_adsr_ms(v)<ms)++v;return (uint8_t)v;
}
CT_AUDIO void ct_adsr_values(const CtInstrument *in,const CtLsdjInstrument *n,uint8_t out[4]){
    out[0]=in->attack;out[1]=in->decay;out[2]=in->sustain;out[3]=in->release;
    if(!n->profile||(n->profile&CT_ENV_ADSR))return;
    /* Derive a starting ADSR from the native envelope only on first edit.
     * The original three-node/NR42 sound is untouched while merely viewing. */
    unsigned from=n->env[0]<16?n->env[0]:0,to=n->env[2]<16?n->env[2]:0;
    out[0]=0;out[2]=(uint8_t)from;
    if(in->type==CT_WAVE){out[1]=0;out[2]=15;return;}
    if((n->profile&CT_PROFILE_MASK)==1){unsigned rate=n->env[1]&7;
        out[2]=rate?(n->env[1]&8?15:0):(uint8_t)from;
        out[1]=adsr_time((from>out[2]?from-out[2]:out[2]-from)*rate*1000/64);return;}
    unsigned rate=n->env[1]<16?ct_env_interval(n->env[1]):0;
    out[1]=0;
    if(rate){unsigned duration=(from>to?from-to:to-from)*rate*1000/360;
        if(to>from)out[0]=adsr_time(duration);else out[1]=adsr_time(duration);
        out[2]=(uint8_t)to;
        if(n->env[3]<16&&n->env[3]){unsigned end=n->env[4]<16?n->env[4]:0;
            out[3]=adsr_time((to>end?to-end:end-to)*ct_env_interval(n->env[3])*1000/360);}}
}
static CT_AUDIO void prepare_native(CtState *s,CtInstrument *in,CtLsdjInstrument *n){
    if(n->profile){n->transpose=1;return;}
    unsigned id=s->bundle_edit?s->preview.table_ref[s->bundle_instrument]:s->project.table_ref[s->instrument];
    if(id>=32||(s->bundle_edit&&id>=8)){ct_lsdj_defaults(n,in);n->table_mode=1;return;}
    CtLsdjTable *table=s->bundle_edit?&s->preview.lsdj_table[id]:&s->project.lsdj_table[id];
    CtInstrument *carrier=s->bundle_edit?&s->preview.instrument[id]:&s->project.instrument[id];
    ct_lsdj_table_defaults(table,carrier);ct_lsdj_defaults(n,in);
}
CT_AUDIO unsigned ct_assign_table(CtState *s,int delta){
    uint8_t *ref=s->bundle_edit?&s->preview.table_ref[s->bundle_instrument]:&s->project.table_ref[s->instrument];
    unsigned max=s->bundle_edit?7:31;int next=(*ref==CT_EMPTY?-1:(int)*ref)+delta;
    if(next<0){*ref=CT_EMPTY;ct_lsdj_instrument(s)->table_mode=1;return CT_EMPTY;}
    if(next>(int)max)next=(int)max;
    if(s->bundle_edit){unsigned count=ct_lsdj_table_count(&s->preview);while(count<=(unsigned)next){CtInstrument *c=&s->preview.instrument[count];
            c->table_length=c->table_speed=1;c->table_loop=0;memset(c->table,0,sizeof c->table);for(unsigned r=0;r<16;++r)c->table[r].volume=15;
            memset(&s->preview.lsdj_table[count],0,sizeof(CtLsdjTable));s->preview.lsdj_table[count].enabled=1;++count;}s->preview.table_count=(uint8_t)count;
    }else {s->project.table_used[next/8]|=(uint8_t)(1U<<(next%8));s->project.owned.table[next/8]&=(uint8_t)~(1U<<(next%8));}
    *ref=(uint8_t)next;if(!ct_lsdj_instrument(s)->table_mode)ct_lsdj_instrument(s)->table_mode=1;
    return (unsigned)next;
}
static CT_AUDIO void edit_adsr(CtState *s,CtInstrument *in,CtLsdjInstrument *n,const int16_t *e){
    uint8_t values[4];ct_adsr_values(in,n,values);prepare_native(s,in,n);
    in->attack=values[0];in->decay=values[1];in->sustain=values[2];in->release=values[3];
    n->profile|=CT_ENV_MASTER|CT_ENV_ADSR;
    change(&in->attack,e[2],100);change(&in->decay,e[3],100);
    change(&in->sustain,e[4],15);change(&in->release,e[5],100);ct_env_changed(s,0);
}
CT_AUDIO void ct_lsdj_knobs(CtState *s,const CtInput *input){
    const int16_t *e=input->encoders;for(unsigned k=0;k<4;++k)if(e[k+2])s->parameter_focus=(uint8_t)k;CtInstrument *in=s->bundle_edit?&s->preview.instrument[s->bundle_instrument]:&s->project.instrument[s->instrument];
    if(s->page==CT_SYNTH_PAGE){
        if(!(e[4]||e[5])||s->scroll[CT_SYNTH_PAGE]==4)return;CtLsdjSynth *y=ct_lsdj_synth(s);synth_default(y);
        unsigned row=s->scroll[CT_SYNTH_PAGE];s->cursor_col=e[5]?1:0;
        if(row<4){uint8_t *v=row==0?&y->signal:row==1?&y->filter:row==2?&y->dist:&y->phase_mode;change(v,e[4]+e[5],row==0?2:row==1?3:row==2?2:4);}
        else if(row>=5&&row<=10){uint8_t *v=row==5?y->volume:row==6?y->cutoff:row==7?y->q:row==8?y->vshift:row==9?y->limit:y->phase;
            unsigned max=row==7?15:row==10?31:255;change(v,e[4],max);change(v+1,e[5],max);}
        s->synth_request=1;
    }else if(s->page==CT_INST_PAGE){
        unsigned field=ct_lsdj_row(in->type,ct_lsdj_instrument(s)->profile,s->inst_cursor);

        if(s->inst_page==1||field==2){
            if(!(e[2]||e[3]||e[4]||e[5])||(s->inst_page==1&&!ct_env_targets(s)))return;
            edit_adsr(s,in,ct_lsdj_instrument(s),e);
        }else {
            if(!(e[2]||e[3]||e[4]||e[5]))return;
            int single=e[2]+e[3]+e[4]+e[5],left=e[2]+e[3]+e[4],right=e[5];
            CtLsdjInstrument *n=ct_lsdj_instrument(s);unsigned r=ct_lsdj_row(in->type,n->profile,s->inst_cursor);
            if(!r||r==25)return;prepare_native(s,in,n);
            if(r==1){unsigned changed=change(&in->type,single,3);
                if(changed&&in->type==CT_WAVE){n->length=15;n->play=0;n->speed=4;synth_default(ct_lsdj_synth(s));s->synth_request=1;}
                if(changed&&in->type==CT_PULSE){n->duty=in->duty&3;n->length=255;n->speed=4;n->pitch=0;n->sweep=255;}
                if(changed&&in->type==CT_NOISE){n->duty=(uint8_t)~in->noise_nr43;n->length=255;n->pitch=0;}
                if(changed&&in->type==CT_SAMPLE){n->speed=0;n->length=255;
#ifdef CT_PUBLIC_ASSETS
                    n->kit[0]=0x82;
#else
                    n->kit[0]=0x80;
#endif
                    n->offset[0]=n->kit_length[0]=n->loop[0]=0;}
                if(s->bundle_edit&&in->type==CT_SAMPLE&&ct_kit_sample_mask(in,n))while(s->preview.sample_count<=in->sample_slot){
                    CtSample *sample=&s->preview.sample[s->preview.sample_count++];memset(sample,0,sizeof *sample);sample->rate_lo=0x40;sample->rate_hi=0x1f;sample->root=60;
                }
            }
            else if(r==26){if(in->type==CT_WAVE||in->type==CT_SAMPLE)change(&n->volume,single,3);else {if(!(n->profile&CT_INST_GAIN))in->volume=15;n->profile|=CT_INST_GAIN;change(&in->volume,single,15);}}
            else if(r==3){if(in->type==CT_WAVE&&n->play!=3)change(&n->synth,single,15);else change(&n->duty,single,in->type==CT_PULSE?3:255);}
            else if(r==4)change(&n->output,single,3);
            else if(r==5&&in->type==CT_WAVE)change(&n->length,single,15);
            else if(r==5){unsigned max=63;int current=n->length==255?(int)max+1:n->length;current+=single;if(current<0)current=0;if(current>(int)max+1)current=(int)max+1;n->length=current>(int)max?255:(uint8_t)current;}
            else if(r==6)change(&n->sweep,single,255);
            else if(r==7){change(&n->pitch,in->type==CT_NOISE?single:left,in->type==CT_NOISE?1:3);if(in->type!=CT_NOISE&&(n->profile&CT_PROFILE_MASK)==2)change(&n->vibrato,right,5);}
            else if(r==8)change(&n->transpose,single,1);
            else if(r==9)change(&n->pu2_tsp,single,255);
            else if(r==10)change(&n->finetune,single,255);
            else if(r==11)change(&n->cmd_rate,single,15);
            else if(r==12)change(&n->synth,single,15);
            else if(r==13){n->table_mode=(uint8_t)(1+bound((n->table_mode==2)+single,0,1));}
            else if(r==CT_INST_TABLE_ROW){n->table_mode=(uint8_t)(1+bound((n->table_mode==2)+left,0,1));if(right)ct_assign_table(s,right);}
            else if(r==15)change(&n->play,single,3);
            else if(r==16)change(&n->speed,single,in->type==CT_SAMPLE?1:255);
            else if(r==17)change(&n->repeat,single,15);
            else if(r==18){change(&n->volume,left,3);change(&n->output,right,3);}
            else if(r==19){unsigned k=r-19,tag=n->kit[k];
#ifdef CT_PUBLIC_ASSETS
                int at=(tag&0xfc)==0x80?1+(tag&1):(tag&0xfc)==0x40?3+(tag&3):0;
                at+=single;if(at<0)at=0;if(at>6)at=6;n->kit[k]=(uint8_t)(at<1?0:at<3?0x82+at-1:0x40+at-3);
#else
                int at=(tag&0xfc)==0x80?1+(tag&3):(tag&0xfc)==0x40?5+(tag&3):0;
                at+=single;if(at<0)at=0;if(at>8)at=8;n->kit[k]=(uint8_t)(at<1?0:at<5?0x80+at-1:0x40+at-5);
#endif
                if(s->bundle_edit&&!n->kit[k])while(s->preview.sample_count<=in->sample_slot){
                    CtSample *sample=&s->preview.sample[s->preview.sample_count++];memset(sample,0,sizeof *sample);sample->rate_lo=0x40;sample->rate_hi=0x1f;sample->root=60;}
                if(s->bundle_edit&&(n->kit[k]&0xfc)==0x40)while(s->preview.sample_count<=(n->kit[k]&3)){
                    CtSample *sample=&s->preview.sample[s->preview.sample_count++];memset(sample,0,sizeof *sample);sample->rate_lo=0x40;sample->rate_hi=0x1f;sample->root=60;}
            }
            else if(r==21){change(&n->offset[0],single,255);}
            else if(r==22){change(&n->kit_length[0],single,255);}
            else if(r==23){change(&n->loop[0],single,2);}
            else if(r==24)change(&n->clip,single,3);

        }
    }else return;
    if(s->inst_page!=1)ct_select_instrument(s);
    ct_refresh_selected_type(s);
    s->dirty=1;if(s->bundle_edit)s->preview_dirty=1;s->preset_dirty|=1U<<s->instrument;
}
void ct_lsdj_field(const CtView *v,unsigned r,char *key,char *value){
    const CtInstrument *in=&v->instrument_data;r=ct_lsdj_row(in->type,v->lsdj_instrument.profile,r);CtLsdjInstrument n=v->lsdj_instrument;ct_lsdj_defaults(&n,in);
    static const char *keys[]={"NAME","TYPE","ENV.","WAVE","OUTPUT","LENGTH","SWEEP","PITCH","TRANSP.","PU2 TSP.","FINETUNE","CMD/RATE","SYNTH","TABLE MODE","TABLE","PLAY","SPEED","REPEAT","VOLUME","KIT","KIT","OFFSET","LEN","LOOP","CLIP"};
    static const char *types[]={"PULSE","WAVE","NOISE","KIT"},*outputs[]={"--","L-","-R","LR"};
    strcpy(key,keys[r<25?r:0]);value[0]=0;
    if(r==26){strcpy(key,"VOLUME");ct_format(value,32,"%X",in->type==CT_WAVE||in->type==CT_SAMPLE?n.volume:(n.profile&CT_INST_GAIN)?in->volume:15);return;}
    if(r==25){strcpy(key,"TEST PHRASE");strcpy(value,"OPEN >");return;}
    if(!r)ct_format(value,32,"%.12s",in->name);
    else if(r==1)strcpy(value,types[in->type]);
    else if(r==2){static const char hex[]="0123456789ABCDEF";unsigned at=0;for(unsigned i=0;i<(n.profile==1?2U:6U);++i){if(i&&!(i&1))value[at++]='/';value[at++]=n.env[i]<16?hex[n.env[i]]:'-';}value[at]=0;}
    else if(r==3){if(in->type==CT_NOISE)strcpy(key,"SHAPE");if(in->type==CT_WAVE&&n.play!=3){strcpy(key,"SYNTH");ct_format(value,32,"%X",n.synth);}else if(in->type==CT_PULSE){value[0]=0;}else ct_format(value,32,"%02X",n.duty);}
    else if(r==4)strcpy(value,outputs[n.output&3]);
    else if(r==5){if(n.length==255&&in->type!=CT_WAVE)strcpy(value,"UNLIM");else if(in->type==CT_WAVE)ct_format(value,32,"%02X",n.length&15);else ct_format(value,32,"%02X",n.length);}
    else if(r==6)ct_format(value,32,"%02X",n.sweep);
    else if(r==7){static const char *p[]={"TICK","FAST","STEP","DRUM"};strcpy(value,in->type==CT_NOISE?(n.pitch?"SAFE":"FREE"):p[n.pitch%4]);}
    else if(r==8)strcpy(value,n.transpose?"ON":"OFF");
    else if(r==9)ct_format(value,32,"%02X",n.pu2_tsp);
    else if(r==10)ct_format(value,32,"%02X",n.finetune);
    else if(r==11)ct_format(value,32,"%X",n.cmd_rate);
    else if(r==12)ct_format(value,32,"%X",n.synth);
    else if(r==13){static const char *m[]={"TICK","TICK","STEP"};strcpy(value,m[n.table_mode%3]);}
    else if(r==14){static const char *m[]={"TICK","TICK","STEP"};if(v->table_id==CT_EMPTY)ct_format(value,32,"%s --",m[n.table_mode%3]);else ct_format(value,32,"%s %02X",m[n.table_mode%3],v->table_id);}
    else if(r==15){static const char *p[]={"ONCE","LOOP","PINGPONG","MANUAL"};strcpy(value,p[n.play&3]);}
    else if(r==16){if(in->type==CT_SAMPLE)strcpy(value,n.speed?"0.5X":"1X");else ct_format(value,32,"%02X",n.speed);}
    else if(r==17)ct_format(value,32,"%X",n.repeat);
    else if(r==18)ct_format(value,32,"%X / %s",n.volume,outputs[n.output&3]);
    else if(r==19){unsigned tag=n.kit[r-19];
#ifdef CT_PUBLIC_ASSETS
        static const char *banks[]={"TR-808","TR-909","TR-808","TR-909"};
#else
        static const char *banks[]={"TR-606","TR-707","TR-808","TR-909"};
#endif
        if((tag&0xfc)==0x80)strcpy(value,banks[tag&3]);
        else if((tag&0xfc)==0x40)ct_format(value,32,"SAMPLE %02X",tag&3);
        else if(r==20)strcpy(value,"OFF");else ct_format(value,32,"SAMPLE %02X",in->sample_slot);}
    else if(r==21)ct_format(value,32,"%02X",n.offset[0]);
    else if(r==22){if(n.kit_length[0])ct_format(value,32,"%02X",n.kit_length[0]);else strcpy(value,"ALL");}
    else if(r==23){static const char *m[]={"OFF","ON","ATK"};strcpy(value,m[n.loop[0]%3]);}
    else if(r==24){static const char *m[]={"HARD","WRAP","SOFT","FOLD"};strcpy(value,m[n.clip&3]);}

}
int ct_lsdj_valid(const CtLsdjInstrument *n,const CtLsdjTable *t,const CtLsdjSynth *y){
    if((n->profile&CT_PROFILE_MASK)>2||(n->profile&&!(n->profile&CT_PROFILE_MASK))||
       ((n->profile&CT_ENV_ADSR)&&!(n->profile&CT_ENV_MASTER))||t->enabled>1||y->enabled>1)return 0;
    if(n->profile){for(unsigned i=0;i<6;++i)if(n->env[i]>15&&n->env[i]!=255)return 0;
        if(n->clip>3||n->loop[0]>2||n->loop[1]>2||n->output>3||n->pitch>3||n->transpose>1||n->cmd_rate>15||n->table_mode>2||n->synth>15||n->play>3||n->volume>3)return 0;}
    if(t->enabled)for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){unsigned cmd=t->row[r].command[c];if((cmd&&cmd<'A')||!ct_command_valid(cmd))return 0;}
    return !y->enabled||(y->signal<3&&y->filter<4&&y->dist<3&&y->phase_mode<5&&y->phase[0]<=31&&y->phase[1]<=31);
}

/* Three level/rate nodes, verified against the user's 9.4.0 ROM (00:300F).
 * Independent state machine; no ROM bytes or reconstructed routines linked.
 * A rate of zero holds forever. Equal neighbouring levels consume one interval.
 * The last node moves to zero. Engine time is separate from screen scaling. */
CT_AUDIO unsigned ct_env_interval(unsigned digit){
    static const uint8_t intervals[16] CT_DATA={0,1,2,3,4,6,8,11,15,20,27,36,48,64,86,115};
    return intervals[digit&15];
}
static CT_AUDIO unsigned env_digit(const CtLsdjInstrument *n,unsigned i){return n->env[i]<16?n->env[i]:0;}
CT_AUDIO void ct_env_start(CtEnvelope *e,const CtLsdjInstrument *n){
    e->level=(uint8_t)env_digit(n,0);e->stage=0;e->remaining=(uint8_t)ct_env_interval(env_digit(n,1));
}
CT_AUDIO void ct_env_tick(CtEnvelope *e,const CtLsdjInstrument *n){
    if(e->stage>=3||!e->remaining||--e->remaining)return;
    unsigned target=e->stage<2?env_digit(n,2+e->stage*2):0;
    if(e->level<target)++e->level;else if(e->level>target)--e->level;
    if(e->level==target)++e->stage;
    e->remaining=e->stage<3?(uint8_t)ct_env_interval(env_digit(n,1+e->stage*2)):0;
}
void ct_env_graph(const CtLsdjInstrument *n,uint8_t levels[64]){
    if(n->profile==1){unsigned level=env_digit(n,0),release=env_digit(n,1),rate=release&7;
        unsigned target=release&8?15:0,steps=level>target?level-target:target-level;
        unsigned duration=steps*rate,window=duration>64?duration:64;
        for(unsigned x=0;x<64;++x){unsigned delta=rate?x*window/(64*rate):0;
            levels[x]=(uint8_t)(release&8?(level+delta>15?15:level+delta):(delta>level?0:level-delta));}
        return;
    }
    unsigned duration=0;
    for(unsigned stage=0;stage<3;++stage){unsigned interval=ct_env_interval(env_digit(n,stage*2+1));if(!interval)break;
        unsigned from=env_digit(n,stage*2),to=stage<2?env_digit(n,stage*2+2):0;
        unsigned steps=from>to?from-to:to-from;if(!steps&&stage<2)steps=1;duration+=steps*interval;}
    unsigned scale=(duration<500?500:duration)/8,time=0,last=0;
    memset(levels,0,64);unsigned level=env_digit(n,0);levels[0]=(uint8_t)level;
    for(unsigned stage=0;stage<3;++stage){unsigned interval=ct_env_interval(env_digit(n,stage*2+1));if(!interval)break;
        unsigned target=stage<2?env_digit(n,stage*2+2):0;
        if(stage==2&&!level)break;
        do {time+=interval;unsigned x=time*8/scale;if(x>63)x=63;
            for(unsigned j=last+1;j<x;++j)levels[j]=(uint8_t)level;
            if(levels[x]<level)levels[x]=(uint8_t)level;last=x;
            if(level<target)++level;else if(level>target)--level;
        }while(level!=target);
    }
    unsigned x=time*8/scale;if(x>63)x=63;
    if(levels[x]<level)levels[x]=(uint8_t)level;
    for(unsigned j=x+1;j<64;++j)levels[j]=(uint8_t)level;
}
