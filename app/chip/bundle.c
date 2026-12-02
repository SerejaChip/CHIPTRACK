/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "chip.h"
#include <string.h>
_Static_assert(sizeof(CtPreset)<16384,"Preset fits bounded transfer size; Flash uses checked compression");
void ct_preset_name(const CtPreset *b,char out[33]){
    memcpy(out,b->name,12);memcpy(out+12,b->name_tail,20);out[32]=0;
}
void ct_preset_set_name(CtPreset *b,const char text[32]){
    memcpy(b->name,text,12);memcpy(b->name_tail,text+12,20);
}
CT_AUDIO unsigned ct_preset_root(const CtPreset *b,unsigned key){
    (void)b;return key;
}
static void blank_sample(CtSample *s) {memset(s,0,sizeof *s);s->rate_lo=0x40;s->rate_hi=0x1f;s->root=60;}
void ct_bundle_upgrade(CtPreset *b){
    /* Old OFF means no attached table. Preserve the pool but expose TICK/--. */
    for(unsigned i=0;i<b->instrument_count&&i<8;++i)if(b->lsdj_instrument[i].profile&&!b->lsdj_instrument[i].table_mode){b->lsdj_instrument[i].table_mode=1;b->table_ref[i]=CT_EMPTY;}
    if(!b->event_format){for(unsigned f=0;f<16;++f)for(unsigned r=0;r<16;++r)
        if(b->phrase[f][r].note>=CT_OFF)b->phrase[f][r].instrument=CT_EMPTY;
        b->event_format=1;}
    for(unsigned f=0;f<16;++f)for(unsigned r=0;r<16;++r)if(b->phrase[f][r].fx=='G')b->phrase[f][r].fx=b->phrase[f][r].value=0;
    for(unsigned i=0;i<8;++i)for(unsigned r=0;r<16;++r){
        CtMotifStep *m=&b->instrument[i].motif[r];if(m->fx=='G')m->fx=m->value=0;
        for(unsigned c=0;c<2;++c){CtLsdjTableRow *t=&b->lsdj_table[i].row[r];
            if(t->command[c]=='G'){if(!t->value[c])b->instrument[i].table_speed=6;t->command[c]=t->value[c]=0;}}
    }
}
int ct_bundle_valid(const CtPreset *b) {
    if(!b||b->event_format>1||!b->components||b->components>31||b->root>127||!b->instrument_count||
       b->instrument_count>CT_BUNDLE_INSTRUMENTS||b->phrase_count>16||b->chain_length>16||
       b->sample_count>CT_SAMPLES||b->table_count>8||b->source_phrase>=CT_PHRASES||b->source_chain>=CT_CHAINS)return 0;
    if((b->components&CT_KEEP_CHAIN)&&(!(b->components&CT_KEEP_PHRASE)||!b->chain_length))return 0;
    if(((b->components&CT_KEEP_PHRASE)!=0)!=(b->phrase_count!=0))return 0;
    for(unsigned n=0;n<12;++n)if(b->name[n]&&(b->name[n]<32||b->name[n]>126))return 0;
    for(unsigned n=0;n<20;++n)if(b->name_tail[n]&&(b->name_tail[n]<32||b->name_tail[n]>126))return 0;
    for(unsigned i=0;i<b->instrument_count;++i) {
        if(!ct_instrument_valid(&b->instrument[i])||(b->table_ref[i]>=ct_lsdj_table_count(b)&&b->table_ref[i]!=CT_EMPTY))return 0;
        if(ct_kit_sample_mask(&b->instrument[i],&b->lsdj_instrument[i])&~((1U<<b->sample_count)-1))return 0;
    }
    for(unsigned i=0;i<8;++i){if(!ct_lsdj_valid(&b->lsdj_instrument[i],&b->lsdj_table[i],&b->lsdj_synth[i]))return 0;
        if(b->lsdj_table[i].enabled)for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)
            if(b->lsdj_table[i].row[r].command[c]=='A'&&b->lsdj_table[i].row[r].value[c]>=ct_lsdj_table_count(b))return 0;
    }
    for(unsigned p=0;p<b->phrase_count;++p)for(unsigned r=0;r<16;++r) {
        const CtStep *s=&b->phrase[p][r];
        if((s->instrument>=b->instrument_count&&s->instrument!=CT_EMPTY)||(s->note>127&&s->note<CT_OFF&&(s->instrument==CT_EMPTY||!b->lsdj_instrument[s->instrument].profile))||!ct_command_valid(s->fx)||s->gate>16)return 0;
        if(s->fx=='A'&&s->value>=ct_lsdj_table_count(b))return 0;
    }
    for(unsigned r=0;r<b->chain_length;++r)if(b->chain[r].phrase>=b->phrase_count||
        b->chain[r].transpose< -48||b->chain[r].transpose>48)return 0;
    for(unsigned i=0;i<b->sample_count;++i)if(!ct_sample_valid(&b->sample[i]))return 0;
    return 1;
}
int ct_bundle_capture(const CtProject *p,unsigned selected,unsigned phrase,unsigned chain,
                      unsigned flags,unsigned root,CtPreset *b) {
    if(!p||!b||selected>=32||phrase>=64||chain>=CT_CHAINS||!flags||flags>31||root>127)return -1;
    memset(b,0,sizeof *b);b->event_format=1;b->root=(uint8_t)root;b->components=(uint8_t)flags;
    b->source_phrase=(uint8_t)phrase;b->source_chain=(uint8_t)chain;
    uint8_t sources[16],instruments[32],samples[4];memset(instruments,255,32);memset(samples,255,4);
    if(flags&CT_KEEP_CHAIN) {
        b->components|=CT_KEEP_PHRASE;
        for(unsigned r=0;r<16;++r) {
            CtLink link=CT_CHAIN_AT(p,chain)[r];if(link.phrase==CT_EMPTY)break;
            unsigned local=0;while(local<b->phrase_count&&sources[local]!=link.phrase)++local;
            if(local==b->phrase_count)sources[b->phrase_count++]=link.phrase;
            b->chain[b->chain_length++]=(CtLink){(uint8_t)local,link.transpose};
        }
        if(!b->chain_length)return 1;
    } else if(flags&CT_KEEP_PHRASE) {sources[0]=(uint8_t)phrase;b->phrase_count=1;b->chain_length=1;b->chain[0].phrase=0;}
    for(unsigned f=0;f<b->phrase_count;++f)for(unsigned r=0;r<16;++r) {
        CtStep step=p->phrase[sources[f]][r];
        if(step.note<CT_OFF&&step.instrument==CT_EMPTY&&!b->instrument_count)step.instrument=(uint8_t)selected;
        if(step.instrument==CT_EMPTY){b->phrase[f][r]=step;continue;}
        if(instruments[step.instrument]==255) {
            if(b->instrument_count==CT_BUNDLE_INSTRUMENTS)return 2;
            unsigned local=b->instrument_count++;instruments[step.instrument]=(uint8_t)local;
            b->instrument[local]=p->instrument[step.instrument];
            if(p->table_ref[step.instrument]<32)ct_table_copy(&b->instrument[local],&p->instrument[p->table_ref[step.instrument]]);
            b->table_ref[local]=(uint8_t)local;
            for(unsigned j=0;j<32;++j)if(instruments[j]<local&&p->table_ref[j]==p->table_ref[step.instrument])b->table_ref[local]=b->table_ref[instruments[j]];
        }
        step.instrument=instruments[step.instrument];
        b->phrase[f][r]=step;
    }
    if(!b->instrument_count){instruments[selected]=0;b->instrument_count=1;b->instrument[0]=p->instrument[selected];if(p->table_ref[selected]<32)ct_table_copy(&b->instrument[0],&p->instrument[p->table_ref[selected]]);}
    memcpy(b->name,p->instrument[selected].name,12);
    for(unsigned i=0;i<b->instrument_count;++i) {
        CtInstrument *in=&b->instrument[i];
        if(!(flags&CT_KEEP_OSC)) {
            in->type=CT_PULSE;in->duty=2;in->volume=11;in->attack=1;in->decay=14;
            in->sustain=9;in->release=8;in->pan=7;in->noise_nr42=0xf2;in->noise_nr43=0x32;
        }
        if(!(flags&CT_KEEP_TABLE)) {
            memset(in->table,0,sizeof in->table);in->table_length=1;in->table_speed=1;in->table_loop=0;
            for(unsigned r=0;r<16;++r)in->table[r].volume=15;
        }
        if(!(flags&CT_KEEP_WAVE))for(unsigned w=0;w<4;++w)for(unsigned n=0;n<32;++n)in->wave[w][n]=(uint8_t)(n<16?n:31-n);
        if(in->type==CT_SAMPLE){
            unsigned source_id=0;while(source_id<32&&instruments[source_id]!=i)++source_id;
            const CtLsdjInstrument *n=&p->lsdj_instrument[source_id<32?source_id:selected];
            unsigned mask=ct_kit_sample_mask(in,n);
            for(unsigned source=0;source<4;++source)if((mask&(1U<<source))&&samples[source]==255){
                samples[source]=b->sample_count++;
                if(flags&CT_KEEP_WAVE)b->sample[samples[source]]=p->sample[source];else blank_sample(&b->sample[samples[source]]);
            }
            in->sample_slot=samples[in->sample_slot]<4?samples[in->sample_slot]:0;
        }

    }
    uint8_t map[32];memset(map,255,sizeof map);
    for(unsigned source=0;source<32;++source)if(instruments[source]<8){unsigned local=instruments[source];
        if(flags&CT_KEEP_OSC){b->lsdj_instrument[local]=p->lsdj_instrument[source];ct_kit_remap(&b->lsdj_instrument[local],samples);}
        if(flags&CT_KEEP_WAVE)b->lsdj_synth[local]=p->lsdj_synth[p->lsdj_instrument[source].synth&15];
        unsigned table=p->table_ref[source];if(table==CT_EMPTY){b->table_ref[local]=CT_EMPTY;continue;}if(map[table]==CT_EMPTY){if(b->table_count==8)return 2;map[table]=b->table_count++;}
        b->table_ref[local]=map[table];}
    /* Include native Axx dependencies transitively; cycles are visited once. */
    if(flags&CT_KEEP_TABLE){
        for(unsigned f=0;f<b->phrase_count;++f)for(unsigned r=0;r<16;++r)if(b->phrase[f][r].fx=='A'){
            unsigned id=b->phrase[f][r].value;if(id>=32)return 1;if(map[id]==CT_EMPTY){if(b->table_count==8)return 2;map[id]=b->table_count++;}}
        for(unsigned pass=0;pass<8;++pass)for(unsigned t=0;t<32;++t)if(map[t]!=CT_EMPTY&&p->lsdj_table[t].enabled)
            for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)if(p->lsdj_table[t].row[r].command[c]=='A'){
                unsigned id=p->lsdj_table[t].row[r].value[c];if(id>=32)return 1;if(map[id]==CT_EMPTY){if(b->table_count==8)return 2;map[id]=b->table_count++;}}
        for(unsigned t=0;t<32;++t)if(map[t]!=CT_EMPTY){unsigned local=map[t];b->lsdj_table[local]=p->lsdj_table[t];ct_table_copy(&b->instrument[local],&p->instrument[t]);
            for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)if(b->lsdj_table[local].row[r].command[c]=='A')b->lsdj_table[local].row[r].value[c]=map[b->lsdj_table[local].row[r].value[c]];}
        for(unsigned f=0;f<b->phrase_count;++f)for(unsigned r=0;r<16;++r)if(b->phrase[f][r].fx=='A')b->phrase[f][r].value=map[b->phrase[f][r].value];
    }
    return ct_bundle_filter(b,flags);
}
int ct_bundle_filter(CtPreset *b,unsigned flags){
    if(!(flags&31))return 1;
    if(!(flags&CT_KEEP_PHRASE)){b->phrase_count=b->chain_length=0;flags&=~CT_KEEP_CHAIN;for(unsigned i=0;i<b->instrument_count;++i)b->instrument[i].motif_enabled=0;}
    if(!b->phrase_count)flags&=~(CT_KEEP_PHRASE|CT_KEEP_CHAIN);
    b->components=(uint8_t)flags;
    if(!(flags&CT_KEEP_OSC))for(unsigned i=0;i<b->instrument_count;++i){
        CtInstrument *p=&b->instrument[i];p->type=CT_PULSE;p->duty=2;p->volume=15;p->attack=0;p->decay=14;p->sustain=9;p->release=8;p->pan=7;p->motif_enabled=0;
        memset(&b->lsdj_instrument[i],0,sizeof b->lsdj_instrument[i]);ct_lsdj_defaults(&b->lsdj_instrument[i],p);
    }
    if(!(flags&CT_KEEP_WAVE)){b->sample_count=0;memset(b->sample,0,sizeof b->sample);memset(b->lsdj_synth,0,sizeof b->lsdj_synth);
        for(unsigned i=0;i<8;++i)for(unsigned w=0;w<4;++w)for(unsigned n=0;n<32;++n)b->instrument[i].wave[w][n]=(uint8_t)(n<16?n:31-n);}
    if(!(flags&CT_KEEP_TABLE)){
        b->table_count=1;memset(b->lsdj_table,0,sizeof b->lsdj_table);memset(b->table_ref,CT_EMPTY,sizeof b->table_ref);
        for(unsigned i=0;i<8;++i){CtInstrument *p=&b->instrument[i];memset(p->table,0,sizeof p->table);p->table_length=p->table_speed=1;p->table_loop=0;b->lsdj_instrument[i].table_mode=1;
            for(unsigned r=0;r<16;++r){p->table[r].volume=15;if(p->motif[r].fx=='A')p->motif[r].fx=p->motif[r].value=0;}}
        for(unsigned f=0;f<b->phrase_count;++f)for(unsigned r=0;r<16;++r)if(b->phrase[f][r].fx=='A')b->phrase[f][r].fx=b->phrase[f][r].value=0;
    }
    return ct_bundle_valid(b)?0:1;
}
static unsigned bundle_tables(const CtPreset *b){
    unsigned mask=0,count=ct_lsdj_table_count(b);
    for(unsigned i=0;i<b->instrument_count;++i){if(b->table_ref[i]<count)mask|=1U<<b->table_ref[i];
        for(unsigned r=0;r<16;++r){CtMotifStep v=b->instrument[i].motif[r];if(v.fx=='A'&&v.value<count)mask|=1U<<v.value;}}
    for(unsigned f=0;f<b->phrase_count;++f)for(unsigned r=0;r<16;++r){CtStep v=b->phrase[f][r];if(v.fx=='A'&&v.value<count)mask|=1U<<v.value;}
    for(unsigned pass=0;pass<count;++pass){unsigned before=mask;for(unsigned t=0;t<count;++t)if(mask&(1U<<t))for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){CtLsdjTableRow v=b->lsdj_table[t].row[r];if(v.command[c]=='A'&&v.value[c]<count)mask|=1U<<v.value[c];}if(before==mask)break;}
    return mask;
}
static uint32_t bundle_hash(const CtPreset *b){
    const uint8_t *bytes=(const uint8_t *)b;uint32_t h=2166136261U;
    for(unsigned i=0;i<sizeof *b;++i)h=(h^bytes[i])*16777619U;return h;
}
static int bundle_insert(CtProject *p,const CtPreset *b,unsigned root,unsigned *first_instrument,unsigned *first_phrase,unsigned *chain,CtBundleMap *map,unsigned patterns) {
    if(!ct_bundle_valid(b)||root>127||!p||!first_instrument||!first_phrase||!chain)return -1;
    uint8_t imap[8],pmap[16],smap[4]={0},tmap[8],ymap[8],yused[16]={0},tused[32]={0},used[32]={0};unsigned count=0,cslot=CT_EMPTY;
    for(unsigned i=0;i<32;++i)used[i]=(p->instrument_used[i/8]>>(i%8))&1;
    for(unsigned f=0;f<64;++f)for(unsigned r=0;r<16;++r)if(p->phrase[f][r].instrument<32)used[p->phrase[f][r].instrument]=1;
    for(unsigned i=0;i<3;++i)used[p->live_instrument[i]]=1;
    for(unsigned i=32;i-->0&&count<b->instrument_count;)if(!used[i])imap[count++]=(uint8_t)i;
    if(count!=b->instrument_count)return 2;
    count=0;
    for(unsigned f=64;patterns&&f-->0&&count<b->phrase_count;) {
        unsigned r=0;while(r<16&&p->phrase[f][r].note==CT_EMPTY&&p->phrase[f][r].instrument==CT_EMPTY&&p->phrase[f][r].fx==CT_FX_NONE)++r;
        /* A blank phrase already referenced by a chain still belongs to the song. */
        int referenced=(p->phrase_used[f/8]>>(f%8))&1;for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned j=0;j<16;++j)if(CT_CHAIN_AT(p,c)[j].phrase==f)referenced=1;
        if(r==16&&!referenced)pmap[count++]=(uint8_t)f;
    }
    if(patterns&&count!=b->phrase_count)return 2;
    if(patterns&&b->chain_length) {
        for(unsigned c=CT_CHAINS;c-->0;) {
            unsigned r=0;while(r<16&&CT_CHAIN_AT(p,c)[r].phrase==CT_EMPTY)++r;
            int referenced=(p->chain_used[c/8]>>(c%8))&1;for(unsigned row=0;row<CT_SONG;++row)for(unsigned t=0;t<CT_TRACKS;++t)if(CT_SONG_AT(p,row,t)==c)referenced=1;
            if(r==16&&!referenced){cslot=c;break;}
        }
        if(cslot==CT_EMPTY)return 2;
    }
    count=0;for(unsigned i=0;i<4&&count<b->sample_count;++i) {
        int referenced=0;for(unsigned j=0;j<32;++j)if(used[j]&&(ct_kit_sample_mask(&p->instrument[j],&p->lsdj_instrument[j])&(1U<<i)))referenced=1;
        if(!referenced&&!p->sample[i].frames_lo&&!p->sample[i].frames_hi)smap[count++]=(uint8_t)i;
    }
    if(count!=b->sample_count)return 2;
    /* TABLE IDs are independent of instrument IDs. Reserve every referenced table;
     * each distinct local table gets its own lowest free ID, preserving sharing. */
    for(unsigned i=0;i<32;++i){
        if(used[i]&&p->table_ref[i]<32)tused[p->table_ref[i]]=1;
        if(p->table_used[i/8]&(1U<<(i%8)))tused[i]=1;
        if(p->lsdj_table[i].enabled||p->instrument[i].table_length>1||(p->table_factory[i/8]&(1U<<(i%8))))tused[i]=1;
        /* An edited table is occupied even before an instrument links to it. */
        for(unsigned r=0;r<16;++r){const CtTableStep *old=&p->instrument[i].table[r];const CtLsdjTableRow *row=&p->lsdj_table[i].row[r];
            if(old->pitch||old->shape||old->noise_op||old->noise_value||(old->volume&&old->volume!=15)||
               row->vol||row->tsp||row->command[0]||row->command[1]||row->value[0]||row->value[1])tused[i]=1;}
    }
    for(unsigned f=0;f<64;++f)for(unsigned r=0;r<16;++r)if(p->phrase[f][r].fx=='A'&&p->phrase[f][r].value<32)tused[p->phrase[f][r].value]=1;
    for(unsigned pass=0;pass<32;++pass)for(unsigned t=0;t<32;++t)if(tused[t]&&p->lsdj_table[t].enabled)
        for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)if(p->lsdj_table[t].row[r].command[c]=='A'&&p->lsdj_table[t].row[r].value[c]<32)tused[p->lsdj_table[t].row[r].value[c]]=1;
    memset(tmap,255,sizeof tmap);
    unsigned needed_tables=bundle_tables(b);
    for(unsigned local=0;local<ct_lsdj_table_count(b);++local)if(needed_tables&(1U<<local)){
        unsigned id=32;while(id&&tused[id-1])--id;if(!id)return 2;--id;
        tused[id]=1;tmap[local]=(uint8_t)id;
    }
    memset(ymap,255,sizeof ymap);
    for(unsigned i=0;i<16;++i)if(p->lsdj_synth[i].enabled)yused[i]=1;
    for(unsigned i=0;i<32;++i)if(used[i]&&p->instrument[i].type==CT_WAVE&&p->lsdj_instrument[i].profile)yused[p->lsdj_instrument[i].synth&15]=1;
    for(unsigned i=0;i<b->instrument_count;++i)if(b->lsdj_synth[i].enabled){
        for(unsigned j=0;j<i;++j)if(b->lsdj_synth[j].enabled&&b->lsdj_instrument[i].synth==b->lsdj_instrument[j].synth&&!memcmp(&b->lsdj_synth[i],&b->lsdj_synth[j],sizeof(CtLsdjSynth)))ymap[i]=ymap[j];
        if(ymap[i]==CT_EMPTY){unsigned id=0;while(id<16&&yused[id])++id;if(id==16)return 2;yused[id]=1;ymap[i]=(uint8_t)id;}
    }
    /* All allocations checked before any mutation. No referenced slot is evicted. */
    for(unsigned i=0;i<b->sample_count;++i){p->sample[smap[i]]=b->sample[i];p->owned.sample|=(uint8_t)(1U<<smap[i]);}
    for(unsigned i=0;i<b->instrument_count;++i) {
        ct_patch_copy(p,imap[i],&b->instrument[i]);p->table_ref[imap[i]]=b->table_ref[i]==CT_EMPTY?CT_EMPTY:tmap[b->table_ref[i]];p->instrument_used[imap[i]/8]|=(uint8_t)(1U<<(imap[i]%8));
        p->lsdj_instrument[imap[i]]=b->lsdj_instrument[i];ct_kit_remap(&p->lsdj_instrument[imap[i]],smap);p->owned.instrument[imap[i]/8]|=(uint8_t)(1U<<(imap[i]%8));
        if(ymap[i]!=CT_EMPTY){p->lsdj_instrument[imap[i]].synth=ymap[i];p->lsdj_synth[ymap[i]]=b->lsdj_synth[i];p->owned.synth[ymap[i]/8]|=(uint8_t)(1U<<(ymap[i]%8));}
        if(p->instrument[imap[i]].type==CT_SAMPLE&&b->sample_count)p->instrument[imap[i]].sample_slot=smap[b->instrument[i].sample_slot];
    }
    for(unsigned i=0;i<ct_lsdj_table_count(b);++i)if(tmap[i]!=CT_EMPTY){p->owned.table[tmap[i]/8]|=(uint8_t)(1U<<(tmap[i]%8));p->table_factory[tmap[i]/8]&=(uint8_t)~(1U<<(tmap[i]%8));if(b->instrument[i].table_length)ct_table_copy(&p->instrument[tmap[i]],&b->instrument[i]);p->lsdj_table[tmap[i]]=b->lsdj_table[i];
        for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)if(p->lsdj_table[tmap[i]].row[r].command[c]=='A'){unsigned id=p->lsdj_table[tmap[i]].row[r].value[c];if(id<ct_lsdj_table_count(b))p->lsdj_table[tmap[i]].row[r].value[c]=tmap[id];}}
    for(unsigned f=0;patterns&&f<b->phrase_count;++f)for(unsigned r=0;r<16;++r) {
        CtStep step=b->phrase[f][r];unsigned local=step.instrument;step.instrument=local==CT_EMPTY?CT_EMPTY:imap[local];
        if(step.note<CT_OFF) {
            int n=(int)step.note+(int)root-b->root,max=local!=CT_EMPTY&&b->lsdj_instrument[local].profile?253:127;step.note=(uint8_t)(n<0?0:n>max?max:n);
        }
        if(step.fx=='A'&&step.value<ct_lsdj_table_count(b))step.value=tmap[step.value];
        p->phrase[pmap[f]][r]=step;p->owned.phrase[pmap[f]/8]|=(uint8_t)(1U<<(pmap[f]%8));
    }
    for(unsigned r=0;patterns&&r<b->chain_length;++r){CT_CHAIN_AT(p,cslot)[r]=b->chain[r];CT_CHAIN_AT(p,cslot)[r].phrase=pmap[b->chain[r].phrase];CT_CHAIN_OWNED(p,cslot/8)|=(uint8_t)(1U<<(cslot%8));}
    if(map){memset(map,255,sizeof *map);map->valid=1;map->source_hash=bundle_hash(b);
        memcpy(map->instrument,imap,b->instrument_count);memcpy(map->table,tmap,ct_lsdj_table_count(b));
        memcpy(map->sample,smap,b->sample_count);memcpy(map->synth,ymap,sizeof ymap);}
    *first_instrument=imap[0];*first_phrase=patterns&&b->phrase_count?pmap[0]:CT_EMPTY;*chain=cslot;return 0;
}

int ct_bundle_insert(CtProject *p,const CtPreset *b,unsigned root,unsigned *i,unsigned *f,unsigned *c){
    return bundle_insert(p,b,ct_preset_root(b,root),i,f,c,0,1);
}
int ct_bundle_import(CtProject *p,const CtPreset *b,CtBundleMap *map){
    unsigned i,f,c;return bundle_insert(p,b,b->root,&i,&f,&c,map,0);
}
/* Reuse only an unchanged import. Editing project sounds never changes the bank,
 * and a subsequent take must not overwrite those independent edits. */
int ct_bundle_map_matches(const CtProject *p,const CtPreset *b,const CtBundleMap *m){
    if(!m->valid)return 0;
    for(unsigned i=0;i<b->sample_count;++i)if(m->sample[i]>=4||memcmp(&p->sample[m->sample[i]],&b->sample[i],sizeof(CtSample)))return 0;
    for(unsigned i=0;i<b->instrument_count;++i){unsigned id=m->instrument[i];if(id>=32||(b->table_ref[i]!=CT_EMPTY&&m->table[b->table_ref[i]]>=32))return 0;
        if(!(p->instrument_used[id/8]&(1U<<(id%8))))return 0;
        CtInstrument expected=b->instrument[i];ct_table_copy(&expected,&p->instrument[id]);
        if(expected.type==CT_SAMPLE&&b->sample_count)expected.sample_slot=m->sample[expected.sample_slot];
        if(memcmp(&expected,&p->instrument[id],sizeof expected)||p->table_ref[id]!=(b->table_ref[i]==CT_EMPTY?CT_EMPTY:m->table[b->table_ref[i]]))return 0;
        CtLsdjInstrument native=b->lsdj_instrument[i];ct_kit_remap(&native,m->sample);
        if(b->lsdj_synth[i].enabled){unsigned y=m->synth[i];if(y>=16||memcmp(&p->lsdj_synth[y],&b->lsdj_synth[i],sizeof(CtLsdjSynth)))return 0;native.synth=(uint8_t)y;}
        if(memcmp(&native,&p->lsdj_instrument[id],sizeof native))return 0;
    }
    for(unsigned i=0;i<ct_lsdj_table_count(b);++i)if(bundle_tables(b)&(1U<<i)){unsigned id=m->table[i];if(id>=32)return 0;
        CtLsdjTable expected=b->lsdj_table[i];
        for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)if(expected.row[r].command[c]=='A')expected.row[r].value[c]=m->table[expected.row[r].value[c]];
        if(memcmp(&expected,&p->lsdj_table[id],sizeof expected))return 0;
        if(b->instrument[i].table_length){CtInstrument table=p->instrument[id];ct_table_copy(&table,&b->instrument[i]);if(memcmp(&table,&p->instrument[id],sizeof table))return 0;}
    }
    return 1;
}

/* The selected preset owns one mapping across Stop and REC restarts.
 * Only changed source parameters refresh its copies; unchanged source must
 * preserve edits made directly to the independent project instruments. */
int ct_bundle_map_update(CtProject *p,const CtPreset *b,CtBundleMap *m){
    if(!m->valid||!ct_bundle_valid(b))return 1;
    for(unsigned i=0;i<b->sample_count;++i)if(m->sample[i]>=4)return 1;
    for(unsigned i=0;i<ct_lsdj_table_count(b);++i)if((bundle_tables(b)&(1U<<i))&&m->table[i]>=32)return 1;
    for(unsigned i=0;i<b->instrument_count;++i)if(m->instrument[i]>=32||!(p->instrument_used[m->instrument[i]/8]&(1U<<(m->instrument[i]%8)))||(b->lsdj_synth[i].enabled&&m->synth[i]>=16))return 1;
    uint32_t source_hash=bundle_hash(b);if(m->source_hash==source_hash)return 0;
    for(unsigned i=0;i<b->sample_count;++i)p->sample[m->sample[i]]=b->sample[i];
    for(unsigned i=0;i<b->instrument_count;++i){unsigned id=m->instrument[i];
        ct_patch_copy(p,id,&b->instrument[i]);p->table_ref[id]=b->table_ref[i]==CT_EMPTY?CT_EMPTY:m->table[b->table_ref[i]];
        p->lsdj_instrument[id]=b->lsdj_instrument[i];ct_kit_remap(&p->lsdj_instrument[id],m->sample);
        if(b->lsdj_synth[i].enabled){p->lsdj_instrument[id].synth=m->synth[i];p->lsdj_synth[m->synth[i]]=b->lsdj_synth[i];}
        if(p->instrument[id].type==CT_SAMPLE&&b->sample_count)p->instrument[id].sample_slot=m->sample[b->instrument[i].sample_slot];
    }
    for(unsigned i=0;i<ct_lsdj_table_count(b);++i)if(bundle_tables(b)&(1U<<i)){unsigned id=m->table[i];
        if(b->instrument[i].table_length)ct_table_copy(&p->instrument[id],&b->instrument[i]);
        p->lsdj_table[id]=b->lsdj_table[i];
        for(unsigned row=0;row<16;++row)for(unsigned c=0;c<2;++c){CtLsdjTableRow *v=&p->lsdj_table[id].row[row];
            if(v->command[c]=='A')v->value[c]=m->table[v->value[c]];}}
    m->source_hash=source_hash;return 0;
}

/* Preset-local uniqueness uses the same repeated-reference rule as project
 * cloning. The caller supplies a control-task copy and commits only on success. */
int ct_bundle_unique(CtPreset *b,const CtClone *request){
    CtClone area=*request;area.deep=0;const CtClone *a=&area;
    uint8_t pm[16],im[8],tm[8],pw[16]={0},iw[8]={0},tw[8]={0};memset(pm,255,16);memset(im,255,8);memset(tm,255,8);
    if(a->row+a->rows>16)return 1;
    unsigned np=b->phrase_count,ni=b->instrument_count,nt=ct_lsdj_table_count(b),ns=b->sample_count;uint8_t sm[4]={255,255,255,255};
    if(a->page==CT_CHAIN_PAGE){if(a->col)return 1;for(unsigned r=a->row;r<a->row+a->rows&&r<b->chain_length;++r)pw[b->chain[r].phrase]=1;}
    else if(a->page==CT_PHRASE_PAGE){if(a->object>=np)return 1;for(unsigned r=a->row;r<a->row+a->rows;++r){CtStep v=b->phrase[a->object][r];if(a->col<=1&&a->col+a->cols>1&&v.instrument<ni)iw[v.instrument]=1;if(a->col+a->cols>2&&v.fx=='A'&&v.value<nt)tw[v.value]=1;}}
    else if(a->page==CT_TABLE_PAGE){if(a->object>=nt)return 1;for(unsigned r=a->row;r<a->row+a->rows;++r)for(unsigned c=0;c<2;++c)if(c+2>=a->col&&c+2<a->col+a->cols){CtLsdjTableRow v=b->lsdj_table[a->object].row[r];if(v.command[c]=='A'&&v.value[c]<nt)tw[v.value[c]]=1;}}
    else if(a->page==CT_INST_PAGE){if(a->object>=ni||b->table_ref[a->object]>=nt)return 1;tw[b->table_ref[a->object]]=1;}else return 1;
    if(a->deep)for(unsigned f=0;f<b->phrase_count;++f)if(pw[f])for(unsigned r=0;r<16;++r){CtStep v=b->phrase[f][r];if(v.instrument<ni)iw[v.instrument]=1;if(v.fx=='A'&&v.value<nt)tw[v.value]=1;}
    for(unsigned i=0;i<b->instrument_count;++i)if(iw[i]){if(ni==8)return 2;im[i]=(uint8_t)ni++;if(a->deep)tw[b->table_ref[i]]=1;}
    for(unsigned t=0;t<ct_lsdj_table_count(b);++t)if(tw[t]){if(nt==8)return 2;tm[t]=(uint8_t)nt++;}
    for(unsigned f=0;f<b->phrase_count;++f)if(pw[f]){if(np==16)return 2;pm[f]=(uint8_t)np++;}
    if(a->deep)for(unsigned i=0;i<b->instrument_count;++i)if(iw[i]){unsigned mask=ct_kit_sample_mask(&b->instrument[i],&b->lsdj_instrument[i]);for(unsigned k=0;k<b->sample_count;++k)if((mask&(1U<<k))&&sm[k]==255){if(ns==4)return 2;sm[k]=(uint8_t)ns++;}}
    for(unsigned k=0;k<b->sample_count;++k)if(sm[k]!=255)b->sample[sm[k]]=b->sample[k];
    for(unsigned i=0;i<b->instrument_count;++i)if(iw[i]){unsigned d=im[i];CtInstrument old=b->instrument[d];
        /* Instrument and TABLE slots have independent ownership. Preserve an
         * existing destination table, but initialise an unused legacy carrier
         * before it becomes part of a validated instrument record. */
        if(!old.table_length)old.table_length=1;if(!old.table_speed)old.table_speed=1;
        b->instrument[d]=b->instrument[i];ct_table_copy(&b->instrument[d],&old);b->lsdj_instrument[d]=b->lsdj_instrument[i];b->lsdj_synth[d]=b->lsdj_synth[i];if(a->deep){if(b->instrument[d].type==CT_SAMPLE&&sm[b->instrument[d].sample_slot]!=255)b->instrument[d].sample_slot=sm[b->instrument[d].sample_slot];ct_kit_remap(&b->lsdj_instrument[d],sm);}b->table_ref[d]=a->deep?tm[b->table_ref[i]]:b->table_ref[i];}
    for(unsigned t=0;t<ct_lsdj_table_count(b);++t)if(tw[t]){unsigned d=tm[t];b->lsdj_table[d]=b->lsdj_table[t];ct_table_copy(&b->instrument[d],&b->instrument[t]);for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){CtLsdjTableRow *v=&b->lsdj_table[d].row[r];if(v->command[c]=='A'&&v->value[c]<8&&tm[v->value[c]]<8)v->value[c]=tm[v->value[c]];}}
    for(unsigned f=0;f<b->phrase_count;++f)if(pw[f]){unsigned d=pm[f];memcpy(b->phrase[d],b->phrase[f],sizeof b->phrase[d]);for(unsigned r=0;r<16;++r){CtStep *v=&b->phrase[d][r];if(v->instrument<8&&im[v->instrument]<8)v->instrument=im[v->instrument];if(v->fx=='A'&&v->value<8&&tm[v->value]<8)v->value=tm[v->value];}}
    for(unsigned r=a->row;r<a->row+a->rows;++r){if(a->page==CT_CHAIN_PAGE&&r<b->chain_length)b->chain[r].phrase=pm[b->chain[r].phrase];
        else if(a->page==CT_PHRASE_PAGE){CtStep *v=&b->phrase[a->object][r];if(v->instrument<8&&im[v->instrument]<8)v->instrument=im[v->instrument];if(v->fx=='A'&&v->value<8&&tm[v->value]<8)v->value=tm[v->value];}
        else if(a->page==CT_TABLE_PAGE)for(unsigned c=0;c<2;++c)if(c+2>=a->col&&c+2<a->col+a->cols){CtLsdjTableRow *v=&b->lsdj_table[a->object].row[r];if(v->command[c]=='A'&&v->value[c]<8&&tm[v->value[c]]<8)v->value[c]=tm[v->value[c]];}}
    if(a->page==CT_INST_PAGE)b->table_ref[a->object]=tm[b->table_ref[a->object]];
    b->sample_count=(uint8_t)ns;b->instrument_count=(uint8_t)ni;b->phrase_count=(uint8_t)np;b->table_count=(uint8_t)nt;return ct_bundle_valid(b)?0:1;
}
