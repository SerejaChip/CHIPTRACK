#include "chip.h"
#include <string.h>
CT_AUDIO void ct_init_instrument(CtProject *p,unsigned id,unsigned type){
    CtInstrument blank={0};memcpy(blank.name,"INIT",4);blank.type=(uint8_t)type;
    blank.duty=2;blank.volume=15;blank.attack=1;blank.decay=14;blank.sustain=9;blank.release=8;blank.pan=7;
    blank.table_length=blank.table_speed=1;blank.motif_length=16;blank.motif_ticks=6;
    blank.noise_nr42=0xf2;blank.noise_nr43=0x32;
    for(unsigned r=0;r<16;++r){blank.table[r].volume=15;blank.motif[r].offset=CT_MOTIF_EMPTY;}
    for(unsigned w=0;w<4;++w)for(unsigned n=0;n<32;++n)blank.wave[w][n]=(uint8_t)(n<16?n:31-n);
    ct_patch_copy(p,id,&blank);p->table_ref[id]=CT_EMPTY;
    CtLsdjInstrument *native=&p->lsdj_instrument[id];ct_lsdj_defaults(native,&blank);
    native->profile|=CT_ENV_MASTER|CT_ENV_ADSR|CT_INST_GAIN;native->table_mode=1;native->env[0]=15;native->env[1]=0;
}
CT_AUDIO unsigned ct_free_instrument(const CtProject *p){
    uint8_t used[CT_INSTRUMENTS];for(unsigned i=0;i<CT_INSTRUMENTS;++i)used[i]=(p->instrument_used[i/8]>>(i%8))&1;
    for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned r=0;r<16;++r){const CtStep *v=&p->phrase[f][r];if(v->instrument<32)used[v->instrument]=1;}
    for(unsigned i=0;i<3;++i)used[p->live_instrument[i]]=1;
    for(unsigned i=0;i<CT_INSTRUMENTS;++i)if(!used[i])return i;return CT_EMPTY;
}
CT_AUDIO void ct_song_length(CtProject *p){
    unsigned length=1;for(unsigned r=0;r<CT_SONG;++r)for(unsigned t=0;t<CT_TRACKS;++t)if(CT_SONG_AT(p,r,t)<CT_CHAINS)length=r+1;
    p->song_length=(uint8_t)length;
}
CT_AUDIO unsigned ct_free_block(const CtProject *p,unsigned phrase){
    uint8_t used[CT_CHAINS]={0};
    for(unsigned i=0;i<(phrase?CT_PHRASES:CT_CHAINS);++i)used[i]=((phrase?p->phrase_used:p->chain_used)[i/8]>>(i%8))&1;
    if(phrase){
        for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r)if(CT_CHAIN_AT(p,c)[r].phrase<CT_PHRASES)used[CT_CHAIN_AT(p,c)[r].phrase]=1;
        for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned r=0;r<16;++r){const CtStep *v=&p->phrase[f][r];
            if(v->note!=CT_EMPTY||v->fx||v->value||v->instrument!=CT_EMPTY)used[f]=1;}
    }else{
        for(unsigned r=0;r<CT_SONG;++r)for(unsigned t=0;t<CT_TRACKS;++t)if(CT_SONG_AT(p,r,t)<CT_CHAINS)used[CT_SONG_AT(p,r,t)]=1;
        for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r)if(CT_CHAIN_AT(p,c)[r].phrase!=CT_EMPTY||CT_CHAIN_AT(p,c)[r].transpose)used[c]=1;
    }
    unsigned count=phrase?CT_PHRASES:CT_CHAINS;for(unsigned i=0;i<count;++i)if(!used[i])return i;return CT_EMPTY;
}
void ct_purge_project(CtProject *p,unsigned instruments,unsigned *chains,unsigned *phrases,unsigned *sounds){
    uint8_t cused[CT_CHAINS]={0},pused[CT_PHRASES]={0},iused[CT_INSTRUMENTS]={0};
    *chains=*phrases=*sounds=0;
    for(unsigned r=0;r<CT_SONG;++r)for(unsigned t=0;t<CT_TRACKS;++t)if(CT_SONG_AT(p,r,t)<CT_CHAINS)cused[CT_SONG_AT(p,r,t)]=1;
    for(unsigned c=0;c<CT_CHAINS;++c)if(cused[c])for(unsigned r=0;r<16;++r)if(CT_CHAIN_AT(p,c)[r].phrase<CT_PHRASES)pused[CT_CHAIN_AT(p,c)[r].phrase]=1;
    if(!instruments){
        for(unsigned c=0;c<CT_CHAINS;++c)if(!cused[c]){unsigned changed=(p->chain_used[c/8]>>(c%8))&1;p->chain_used[c/8]&=(uint8_t)~(1U<<(c%8));
            for(unsigned r=0;r<16;++r){changed|=CT_CHAIN_AT(p,c)[r].phrase!=CT_EMPTY||CT_CHAIN_AT(p,c)[r].transpose!=0;CT_CHAIN_AT(p,c)[r]=(CtLink){CT_EMPTY,0};}*chains+=changed;}
        for(unsigned f=0;f<CT_PHRASES;++f)if(!pused[f]){unsigned changed=(p->phrase_used[f/8]>>(f%8))&1;p->phrase_used[f/8]&=(uint8_t)~(1U<<(f%8));
            for(unsigned r=0;r<16;++r){CtStep *v=&p->phrase[f][r];changed|=v->note!=CT_EMPTY||v->fx||v->value||v->instrument!=CT_EMPTY;*v=(CtStep){CT_EMPTY,CT_EMPTY,0,0,0};}*phrases+=changed;}
    }else{
        /* Preserve sounds used by ANY remaining phrase, including unarranged work,
         * and by the three live parts. Purge sequencer first to reclaim more. */
        for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned r=0;r<16;++r){const CtStep *v=&p->phrase[f][r];
            if(v->instrument<32)iused[v->instrument]=1;}
        for(unsigned v=0;v<3;++v)iused[p->live_instrument[v]]=1;
        for(unsigned i=0;i<CT_INSTRUMENTS;++i)if(!iused[i]){
            *sounds+=(p->instrument_used[i/8]>>(i%8))&1;p->instrument_used[i/8]&=(uint8_t)~(1U<<(i%8));
            CtInstrument saved=p->instrument[i];CtInstrument *v=&p->instrument[i];memset(v,0,sizeof *v);memcpy(v->name,"INIT",4);
            v->duty=2;v->volume=11;v->decay=14;v->sustain=9;v->release=8;v->pan=7;
            v->table_length=v->table_speed=1;v->motif_length=16;v->motif_ticks=6;v->noise_nr42=0xf2;v->noise_nr43=0x32;
            for(unsigned r=0;r<16;++r){v->table[r].volume=15;v->motif[r].offset=CT_MOTIF_EMPTY;}
            for(unsigned w=0;w<4;++w)for(unsigned n=0;n<32;++n)v->wave[w][n]=(uint8_t)(n<16?n:31-n);
            memset(&p->lsdj_instrument[i],0,sizeof p->lsdj_instrument[i]);
            ct_table_copy(v,&saved); /* Other sounds may still use this TABLE. */
        }
    }ct_song_length(p);
}

void ct_table_copy(CtInstrument *to,const CtInstrument *from){
    to->table_length=from->table_length;to->table_speed=from->table_speed;to->table_loop=from->table_loop;
    memcpy(to->table,from->table,sizeof to->table);
}
void ct_patch_copy(CtProject *p,unsigned id,const CtInstrument *patch){
    memset(&p->lsdj_instrument[id],0,sizeof p->lsdj_instrument[id]);
    CtInstrument next=*patch;ct_table_copy(&next,&p->instrument[id]);p->instrument[id]=next;
}
CT_AUDIO unsigned ct_table_id(const CtState *s,unsigned instrument){
    return instrument&128?s->preview.table_ref[instrument&7]:s->project.table_ref[instrument&31];
}
CT_AUDIO unsigned ct_editor_table(const CtState *s){
    unsigned count=s->bundle_edit?ct_lsdj_table_count(&s->preview):32;
    if(s->page==CT_TABLE_PAGE&&s->table_browse&&s->table_cursor<count)return s->table_cursor;
    unsigned id=ct_table_id(s,s->bundle_edit?128+s->bundle_instrument:s->instrument);
    return s->page==CT_TABLE_PAGE&&id>=count?0:id;
}
CT_AUDIO void ct_table_dirty(CtState *s,unsigned table){
    if(s->bundle_edit){s->preset_dirty|=1U<<s->instrument;s->preview_dirty=1;}
    else {
        if(table<32)s->project.table_used[table/8]|=(uint8_t)(1U<<(table%8));
        s->project.instrument_used[s->instrument/8]|=(uint8_t)(1U<<(s->instrument%8));
        for(unsigned i=0;i<CT_INSTRUMENTS;++i)if(s->project.table_ref[i]==table)s->preset_dirty|=1U<<i;
    }
    s->dirty=1;
}

/* Follow both A columns once per table, including cycles. OFF tables still
 * count: enabling them later must not silently reintroduce a second C clock. */
static CT_AUDIO uint32_t tonal_tables(const CtLsdjTable *tables,unsigned count,uint32_t roots){
    uint32_t seen=0;
    for(unsigned pass=0;pass<count;++pass){
        unsigned t=0;while(t<count&&(!(roots&(1U<<t))||(seen&(1U<<t))))++t;
        if(t==count)break;seen|=1U<<t;
        for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){const CtLsdjTableRow *row=&tables[t].row[r];
            if(row->command[c]=='A'&&row->value[c]<count)roots|=1U<<row->value[c];}
    }return seen;
}
static CT_AUDIO uint32_t tonal_c_tables(const CtLsdjTable *tables,unsigned count,uint32_t reachable){
    uint32_t found=0;
    for(unsigned t=0;t<count;++t)if(reachable&(1U<<t))
        for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c)
            if(tables[t].row[r].command[c]=='C')found|=1U<<t;
    return found;
}
CT_AUDIO unsigned ct_tonal_conflict(const CtState *s,unsigned instrument){
    unsigned local=instrument&128,id=instrument&(local?7:31);
    unsigned count=local?ct_lsdj_table_count(&s->preview):32;
    const CtLsdjTable *tables=local?s->preview.lsdj_table:s->project.lsdj_table;
    unsigned root=local?s->preview.table_ref[id]:s->project.table_ref[id];
    return root<count&&tonal_c_tables(tables,count,tonal_tables(tables,count,1U<<root))!=0;
}
/* Control-task transaction. All destinations are reserved before any mutation.
 * Shared tables (including incoming A links/phrase references) get private
 * copies. Only C and its value are removed; VOL/TSP and all other commands stay. */
int ct_tonal_clean_tables(CtProject *p,CtPreset *b,unsigned instrument){
    unsigned count=b?ct_lsdj_table_count(b):32,capacity=b?8:32;
    unsigned instruments=b?b->instrument_count:32,phrases=b?b->phrase_count:64;
    if(instrument>=instruments)return 1;
    CtLsdjTable *tables=b?b->lsdj_table:p->lsdj_table;
    CtInstrument *patches=b?b->instrument:p->instrument;
    uint8_t *refs=b?b->table_ref:p->table_ref;
    const CtStep (*steps)[16]=b?b->phrase:p->phrase;
    if(refs[instrument]>=count)return 1;
    uint32_t reachable=tonal_tables(tables,count,1U<<refs[instrument]);
    uint32_t changed=tonal_c_tables(tables,count,reachable),others=0,used=reachable;
    if(!changed)return 0;
    uint32_t iused=0;
    for(unsigned i=0;i<instruments;++i)if(b||(p->instrument_used[i/8]&(1U<<(i%8))))iused|=1U<<i;
    if(p)for(unsigned i=0;i<3;++i)iused|=1U<<p->live_instrument[i];
    for(unsigned f=0;f<phrases;++f)for(unsigned r=0;r<16;++r){const CtStep *s=&steps[f][r];
        if(s->instrument<32)iused|=1U<<s->instrument;
        if(s->fx=='A'&&s->value<count)others|=1U<<s->value;}
    for(unsigned i=0;i<instruments;++i)if(i!=instrument&&(iused&(1U<<i))&&refs[i]<count)others|=1U<<refs[i];
    for(unsigned t=0;t<count;++t){
        /* Even an unassigned edited table belongs to the user. */
        if(tables[t].enabled||patches[t].table_length>1||(!b&&(p->table_used[t/8]&(1U<<(t%8))))||(!b&&(p->table_factory[t/8]&(1U<<(t%8)))))used|=1U<<t;
        for(unsigned r=0;r<16;++r){const CtTableStep *s=&patches[t].table[r];
            if(s->pitch||s->shape||s->noise_op||s->noise_value||(s->volume&&s->volume!=15))used|=1U<<t;
            for(unsigned c=0;c<2;++c){const CtLsdjTableRow *row=&tables[t].row[r];
                if(row->vol||row->tsp||row->command[c]||row->value[c])used|=1U<<t;
                if(!(reachable&(1U<<t))&&row->command[c]=='A'&&row->value[c]<count)others|=1U<<row->value[c];}}
    }
    others=tonal_tables(tables,count,others);used|=others;
    /* Ancestors need a private A link if a child is copied. */
    for(unsigned pass=0;pass<count;++pass){uint32_t before=changed;
        for(unsigned t=0;t<count;++t)if(reachable&(1U<<t))
            for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){const CtLsdjTableRow *row=&tables[t].row[r];
                if(row->command[c]=='A'&&row->value[c]<count&&(changed&(1U<<row->value[c])))changed|=1U<<t;}
        if(before==changed)break;
    }
    uint8_t map[32];for(unsigned t=0;t<capacity;++t)map[t]=(uint8_t)t;
    for(unsigned t=0;t<count;++t)if(changed&others&(1U<<t)){
        unsigned free=0;while(free<capacity&&(used&(1U<<free)))++free;
        if(free==capacity)return 2;used|=1U<<free;map[t]=(uint8_t)free;
    }
    unsigned next_count=count;
    for(unsigned t=0;t<count;++t)if(map[t]!=t){
        tables[map[t]]=tables[t];ct_table_copy(&patches[map[t]],&patches[t]);
        if(map[t]>=next_count)next_count=map[t]+1;
    }
    for(unsigned t=0;t<count;++t)if(changed&(1U<<t))
        for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){CtLsdjTableRow *row=&tables[map[t]].row[r];
            if(row->command[c]=='C')row->command[c]=row->value[c]=0;
            else if(row->command[c]=='A'&&row->value[c]<count)row->value[c]=map[row->value[c]];}
    refs[instrument]=map[refs[instrument]];if(b)b->table_count=(uint8_t)next_count;
    return 0;
}

/* Identify only untouched legacy demo tables, then permute TABLE payloads and
 * every incoming reference. Recorded/user copies are never marked factory. */
void ct_factory_tables_migrate(CtProject *p){
    static const char names[18][13]={"CHIP LEAD","ROUND BASS","TABLE ARP","NOISE HAT","SOFT PLUCK","DUTY LEAD","WAVE BELL","CHIP KICK","8BIT BRASS","SUB BASS","MINOR ARP","NOISE SNARE","GLASS KEYS","PWM PAD","ROBO WAVE","INIT PULSE","KIRPI4I TEST","PHRASE ARP"};
    uint8_t factory[32]={0},map[32],used[32]={0};unsigned count=0;
    memset(p->table_factory,0,sizeof p->table_factory);
    for(unsigned i=0;i<32;++i)if(p->table_ref[i]>=32)return;
    for(unsigned i=0;i<18;++i){CtInstrument expected={0};expected.table_length=1;expected.table_speed=3;expected.table_loop=1;
        for(unsigned row=0;row<16;++row)expected.table[row].volume=15;
        if(i==2||i==10){expected.table_length=3;expected.table_speed=2;expected.table[1].pitch=i==2?4:3;expected.table[2].pitch=7;}
        if(i==5||i==13){expected.table_length=4;expected.table_speed=6;for(unsigned row=0;row<4;++row)expected.table[row].shape=(uint8_t)row;}
        if(i==7){expected.table_length=4;expected.table_speed=1;expected.table_loop=0;expected.table[0].pitch=24;expected.table[1].pitch=12;expected.table[2].pitch=4;}
        if(i==16){expected.table_length=2;expected.table_speed=1;expected.table[0].noise_op=2;expected.table[0].noise_value=0x70;}
        const CtInstrument *v=&p->instrument[i];
        if(p->table_ref[i]==i&&!memcmp(v->name,names[i],12)&&!p->lsdj_table[i].enabled&&
           expected.table_length==v->table_length&&expected.table_speed==v->table_speed&&expected.table_loop==v->table_loop&&!memcmp(expected.table,v->table,sizeof expected.table))factory[i]=1,++count;
    }
    unsigned dest=32-count;
    for(unsigned i=0;i<32;++i)if(factory[i]){map[i]=(uint8_t)dest;used[dest]=1;p->table_factory[dest/8]|=(uint8_t)(1U<<(dest%8));++dest;}else map[i]=CT_EMPTY;
    for(unsigned i=0;i<32;++i)if(!factory[i]&&!used[i])map[i]=(uint8_t)i,used[i]=1;
    for(unsigned i=0;i<32;++i)if(map[i]==CT_EMPTY){unsigned free=0;while(used[free])++free;map[i]=(uint8_t)free;used[free]=1;}
    for(unsigned i=0;i<32;++i){p->table_ref[i]=map[p->table_ref[i]];
        for(unsigned row=0;row<16;++row){CtMotifStep *m=&p->instrument[i].motif[row];if(m->fx=='A'&&m->value<32)m->value=map[m->value];
            for(unsigned c=0;c<2;++c){CtLsdjTableRow *t=&p->lsdj_table[i].row[row];if(t->command[c]=='A'&&t->value[c]<32)t->value[c]=map[t->value[c]];}}}
    for(unsigned f=0;f<64;++f)for(unsigned row=0;row<16;++row){CtStep *v=&p->phrase[f][row];if(v->fx=='A'&&v->value<32)v->value=map[v->value];}
    for(unsigned i=0;i<32;++i)while(map[i]!=i){unsigned to=map[i];CtInstrument legacy=p->instrument[i];CtLsdjTable native=p->lsdj_table[i];
        ct_table_copy(&p->instrument[i],&p->instrument[to]);ct_table_copy(&p->instrument[to],&legacy);
        p->lsdj_table[i]=p->lsdj_table[to];p->lsdj_table[to]=native;map[i]=map[to];map[to]=(uint8_t)to;}
}

/* Control-task mark/sweep for imports only. Hand-created standalone objects and
 * all legacy objects are roots; active transport/editor roots are supplied by
 * the caller. Ownership is persisted so save/load cannot turn imports into leaks. */
static unsigned owned_bit(const uint8_t *bits,unsigned id){return (bits[id/8]>>(id%8))&1;}
static void owned_clear(uint8_t *bits,unsigned id){bits[id/8]&=(uint8_t)~(1U<<(id%8));}
unsigned ct_project_collect(CtProject *p,uint32_t instruments,uint32_t chains,uint64_t phrases){
    uint8_t roots[16]={0};for(unsigned i=0;i<4;++i)roots[i]=(uint8_t)(chains>>(i*8));
    return ct_project_collect_full(p,instruments,roots,phrases);
}
unsigned ct_project_collect_full(CtProject *p,uint32_t instruments,const uint8_t roots[16],uint64_t phrases){
    uint8_t chains[16];memcpy(chains,roots,16);
    uint32_t tables=0;unsigned synths=0,samples=0,freed=0;
    for(unsigned r=0;r<256;++r)for(unsigned t=0;t<CT_TRACKS;++t){unsigned c=CT_SONG_AT(p,r,t);if(c<CT_CHAINS)chains[c/8]|=(uint8_t)(1U<<(c%8));}
    for(unsigned c=0;c<CT_CHAINS;++c){
        unsigned owned=(CT_CHAIN_OWNED(p,c/8)>>(c%8))&1;
        if(!owned||owned_bit(p->chain_used,c))chains[c/8]|=(uint8_t)(1U<<(c%8));
        if((chains[c/8]>>(c%8))&1){for(unsigned r=0;r<16;++r)if(CT_CHAIN_AT(p,c)[r].phrase<64)phrases|=1ULL<<CT_CHAIN_AT(p,c)[r].phrase;}
        else if(owned){for(unsigned r=0;r<16;++r)CT_CHAIN_AT(p,c)[r]=(CtLink){CT_EMPTY,0};CT_CHAIN_OWNED(p,c/8)&=(uint8_t)~(1U<<(c%8));++freed;}
    }
    for(unsigned f=0;f<64;++f){
        if(!owned_bit(p->owned.phrase,f)||owned_bit(p->phrase_used,f))phrases|=1ULL<<f;
        if(phrases&(1ULL<<f))for(unsigned r=0;r<16;++r){const CtStep *v=&p->phrase[f][r];
            if(v->instrument<32)instruments|=1U<<v->instrument;
            if(v->fx=='A'&&v->value<32)tables|=1U<<v->value;}
        else {for(unsigned r=0;r<16;++r)p->phrase[f][r]=(CtStep){CT_EMPTY,CT_EMPTY,0,0,0};owned_clear(p->owned.phrase,f);++freed;}
    }
    for(unsigned v=0;v<3;++v)instruments|=1U<<p->live_instrument[v];
    for(unsigned i=0;i<32;++i){
        if(!owned_bit(p->owned.instrument,i)&&owned_bit(p->instrument_used,i))instruments|=1U<<i;
        if(instruments&(1U<<i)){
            if(p->table_ref[i]<32)tables|=1U<<p->table_ref[i];
            if(p->instrument[i].type==CT_WAVE)synths|=1U<<(p->lsdj_instrument[i].synth&15);
            samples|=ct_kit_sample_mask(&p->instrument[i],&p->lsdj_instrument[i]);
        }else if(owned_bit(p->owned.instrument,i)){
            ct_init_instrument(p,i,CT_PULSE);owned_clear(p->instrument_used,i);owned_clear(p->owned.instrument,i);++freed;
        }
        if(!owned_bit(p->owned.table,i)||owned_bit(p->table_used,i))tables|=1U<<i;
    }
    for(unsigned pass=0;pass<32;++pass){uint32_t before=tables;
        for(unsigned t=0;t<32;++t)if(tables&(1U<<t))for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){const CtLsdjTableRow *v=&p->lsdj_table[t].row[r];if(v->command[c]=='A'&&v->value[c]<32)tables|=1U<<v->value[c];}
        if(before==tables)break;
    }
    for(unsigned t=0;t<32;++t)if(!(tables&(1U<<t))){
        memset(&p->lsdj_table[t],0,sizeof p->lsdj_table[t]);CtInstrument *carrier=&p->instrument[t];
        memset(carrier->table,0,sizeof carrier->table);carrier->table_length=carrier->table_speed=1;carrier->table_loop=0;
        for(unsigned r=0;r<16;++r)carrier->table[r].volume=15;
        owned_clear(p->owned.table,t);owned_clear(p->table_factory,t);++freed;
    }
    for(unsigned y=0;y<16;++y)if(owned_bit(p->owned.synth,y)&&!(synths&(1U<<y))){memset(&p->lsdj_synth[y],0,sizeof p->lsdj_synth[y]);owned_clear(p->owned.synth,y);++freed;}
    for(unsigned i=0;i<4;++i)if((p->owned.sample&(1U<<i))&&!(samples&(1U<<i))){memset(&p->sample[i],0,sizeof p->sample[i]);p->sample[i].root=60;p->sample[i].rate_lo=0x40;p->sample[i].rate_hi=0x1f;p->owned.sample&=(uint8_t)~(1U<<i);++freed;}
    ct_song_length(p);return freed;
}

/* A loaded KIT can still be playing the previous generator until its first
 * note. Keep both identities alive through collection, including local PCM. */
uint32_t ct_voice_instrument_roots(const CtState *s){
    uint32_t roots=0;
    for(unsigned i=0;i<CT_VOICES;++i){const CtVoice *v=&s->voice[i];
        if(!v->active)continue;
        if(v->instrument<32)roots|=1U<<v->instrument;
        if(v->native.on&&v->native.generator_owner<32)roots|=1U<<v->native.generator_owner;
    }return roots;
}

/* LSDJ DEEP: SONG copies CHAIN+PHRASE, never sound dependencies.
 * PHRASE INSTR copies only the instrument; TABLE copies only that table.
 * All destinations are reserved first; repeated references map once. */
static unsigned clone_reserve(uint8_t *map,const uint8_t *wanted,uint8_t *used,unsigned count){
    memset(map,255,count);
    for(unsigned i=0;i<count;++i)if(wanted[i]){unsigned d=0;while(d<count&&used[d])++d;if(d==count)return 2;used[d]=1;map[i]=(uint8_t)d;}
    return 0;
}
int ct_project_unique(CtProject *p,const CtClone *a){
    uint8_t cw[CT_CHAINS]={0},pw[CT_PHRASES]={0},iw[32]={0},tw[32]={0};
    uint8_t cu[CT_CHAINS]={0},pu[CT_PHRASES]={0},iu[32]={0},tu[32]={0};
    uint8_t cm[CT_CHAINS],pm[CT_PHRASES],im[32],tm[32];
    if(!a->rows||!a->cols||a->row+a->rows>(a->page==CT_SONG_PAGE?256:16))return 1;
    for(unsigned c=0;c<CT_CHAINS;++c)cu[c]=owned_bit(p->chain_used,c);
    for(unsigned f=0;f<CT_PHRASES;++f)pu[f]=owned_bit(p->phrase_used,f);
    for(unsigned r=0;r<256;++r)for(unsigned t=0;t<CT_TRACKS;++t){unsigned c=CT_SONG_AT(p,r,t);if(c<CT_CHAINS)cu[c]=1;}
    for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r){CtLink l=CT_CHAIN_AT(p,c)[r];if(l.phrase<CT_PHRASES)cu[c]=pu[l.phrase]=1;if(l.transpose)cu[c]=1;}
    for(unsigned f=0;f<CT_PHRASES;++f)for(unsigned r=0;r<16;++r){CtStep v=p->phrase[f][r];if(v.note!=CT_EMPTY||v.instrument!=CT_EMPTY||v.fx||v.value)pu[f]=1;if(v.instrument<32)iu[v.instrument]=1;if(v.fx=='A'&&v.value<32)tu[v.value]=1;}
    for(unsigned i=0;i<3;++i)iu[p->live_instrument[i]]=1;
    for(unsigned i=0;i<32;++i){iu[i]|=(p->instrument_used[i/8]>>(i%8))&1;
        if(iu[i]&&p->table_ref[i]<32)tu[p->table_ref[i]]=1;
        if(p->lsdj_table[i].enabled||((p->table_used[i/8]|p->table_factory[i/8])&(1U<<(i%8)))||p->instrument[i].table_length>1)tu[i]=1;
        for(unsigned r=0;r<16;++r){const CtTableStep *v=&p->instrument[i].table[r];if(v->pitch||v->shape||v->noise_op||v->noise_value||(v->volume&&v->volume!=15))tu[i]=1;
            for(unsigned c=0;c<2;++c){CtLsdjTableRow v=p->lsdj_table[i].row[r];if(v.command[c]=='A'&&v.value[c]<32)tu[v.value[c]]=1;}}
    }
    if(a->page==CT_SONG_PAGE){if(a->col+a->cols>CT_TRACKS)return 1;for(unsigned r=a->row;r<a->row+a->rows;++r)for(unsigned t=a->col;t<a->col+a->cols;++t){unsigned c=CT_SONG_AT(p,r,t);if(c<CT_CHAINS)cw[c]=1;}}
    else if(a->page==CT_CHAIN_PAGE){if(a->object>=CT_CHAINS||a->col)return 1;for(unsigned r=a->row;r<a->row+a->rows;++r){unsigned f=CT_CHAIN_AT(p,a->object)[r].phrase;if(f<CT_PHRASES)pw[f]=1;}}
    else if(a->page==CT_PHRASE_PAGE){if(a->object>=CT_PHRASES)return 1;for(unsigned r=a->row;r<a->row+a->rows;++r){CtStep v=p->phrase[a->object][r];if(a->col<=1&&a->col+a->cols>1&&v.instrument<32)iw[v.instrument]=1;if(a->col<=2&&a->col+a->cols>2&&v.fx=='A'&&v.value<32)tw[v.value]=1;}}
    else if(a->page==CT_TABLE_PAGE){if(a->object>=32)return 1;for(unsigned r=a->row;r<a->row+a->rows;++r)for(unsigned c=0;c<2;++c)if(c+2>=a->col&&c+2<a->col+a->cols){CtLsdjTableRow v=p->lsdj_table[a->object].row[r];if(v.command[c]=='A'&&v.value[c]<32)tw[v.value[c]]=1;}}
    else if(a->page==CT_INST_PAGE){if(a->object>=32||p->table_ref[a->object]>=32)return 1;tw[p->table_ref[a->object]]=1;}else return 1;
    for(unsigned c=0;c<CT_CHAINS;++c)if(cw[c])for(unsigned r=0;r<16;++r){unsigned f=CT_CHAIN_AT(p,c)[r].phrase;if(f<CT_PHRASES)pw[f]=1;}
    for(unsigned t=0;t<32;++t)if(tw[t])tu[t]=1;
    if(clone_reserve(cm,cw,cu,CT_CHAINS)||clone_reserve(pm,pw,pu,CT_PHRASES)||clone_reserve(im,iw,iu,32)||clone_reserve(tm,tw,tu,32))return 2;
    for(unsigned t=0;t<32;++t)if(tw[t]){unsigned d=tm[t];p->lsdj_table[d]=p->lsdj_table[t];ct_table_copy(&p->instrument[d],&p->instrument[t]);
        p->table_used[t/8]|=(uint8_t)(1U<<(t%8));p->table_used[d/8]|=(uint8_t)(1U<<(d%8));owned_clear(p->owned.table,d);}
    for(unsigned i=0;i<32;++i)if(iw[i]){unsigned d=im[i];ct_patch_copy(p,d,&p->instrument[i]);p->lsdj_instrument[d]=p->lsdj_instrument[i];p->table_ref[d]=p->table_ref[i];p->instrument_used[d/8]|=(uint8_t)(1U<<(d%8));owned_clear(p->owned.instrument,d);}
    for(unsigned f=0;f<CT_PHRASES;++f)if(pw[f]){unsigned d=pm[f];memcpy(p->phrase[d],p->phrase[f],sizeof p->phrase[d]);p->phrase_used[f/8]|=(uint8_t)(1U<<(f%8));p->phrase_used[d/8]|=(uint8_t)(1U<<(d%8));owned_clear(p->owned.phrase,d);}
    for(unsigned c=0;c<CT_CHAINS;++c)if(cw[c]){unsigned d=cm[c];memcpy(CT_CHAIN_AT(p,d),CT_CHAIN_AT(p,c),sizeof CT_CHAIN_AT(p,d));for(unsigned r=0;r<16;++r){unsigned f=CT_CHAIN_AT(p,d)[r].phrase;if(f<CT_PHRASES)CT_CHAIN_AT(p,d)[r].phrase=pm[f];}p->chain_used[c/8]|=(uint8_t)(1U<<(c%8));p->chain_used[d/8]|=(uint8_t)(1U<<(d%8));CT_CHAIN_OWNED(p,d/8)&=(uint8_t)~(1U<<(d%8));}
    for(unsigned r=a->row;r<a->row+a->rows;++r){
        if(a->page==CT_SONG_PAGE)for(unsigned t=a->col;t<a->col+a->cols;++t){unsigned c=CT_SONG_AT(p,r,t);if(c<CT_CHAINS)CT_SONG_AT(p,r,t)=cm[c];}
        else if(a->page==CT_CHAIN_PAGE){unsigned f=CT_CHAIN_AT(p,a->object)[r].phrase;if(f<CT_PHRASES)CT_CHAIN_AT(p,a->object)[r].phrase=pm[f];}
        else if(a->page==CT_PHRASE_PAGE){CtStep *v=&p->phrase[a->object][r];if(v->instrument<32&&im[v->instrument]!=CT_EMPTY)v->instrument=im[v->instrument];if(v->fx=='A'&&v->value<32&&tm[v->value]!=CT_EMPTY)v->value=tm[v->value];}
        else if(a->page==CT_TABLE_PAGE)for(unsigned c=0;c<2;++c)if(c+2>=a->col&&c+2<a->col+a->cols){CtLsdjTableRow *v=&p->lsdj_table[a->object].row[r];if(v->command[c]=='A'&&v->value[c]<32&&tm[v->value[c]]!=CT_EMPTY)v->value[c]=tm[v->value[c]];}
    }
    if(a->page==CT_INST_PAGE)p->table_ref[a->object]=tm[p->table_ref[a->object]];
    return 0;
}

/* Permutations preserve every incoming edge and leave unrelated occupied slots
 * fixed. Selected objects move from the end; unused slots fill the vacated IDs. */
static void high_map(uint32_t selected,uint32_t used,uint8_t map[32]){
    uint32_t destinations=0;memset(map,255,32);
    for(unsigned i=0;i<32;++i)if((used&~selected)&(1U<<i)){map[i]=(uint8_t)i;destinations|=1U<<i;}
    for(unsigned i=0;i<32;++i)if(selected&(1U<<i)){unsigned d=32;while(d&&(destinations&(1U<<(d-1))))--d;if(!d)return;--d;map[i]=(uint8_t)d;destinations|=1U<<d;}
    for(unsigned i=0;i<32;++i)if(map[i]==CT_EMPTY){unsigned d=0;while(destinations&(1U<<d))++d;map[i]=(uint8_t)d;destinations|=1U<<d;}
}
static void remap_bits(uint8_t bits[4],const uint8_t map[32]){uint8_t old[4];memcpy(old,bits,4);memset(bits,0,4);for(unsigned i=0;i<32;++i)if(old[i/8]&(1U<<(i%8)))bits[map[i]/8]|=(uint8_t)(1U<<(map[i]%8));}
void ct_project_relocate(CtProject *p,uint32_t instruments,uint32_t tables,uint8_t imap[32],uint8_t tmap[32]){
    uint32_t iu=instruments,tu=tables;
    for(unsigned i=0;i<32;++i){if(p->instrument_used[i/8]&(1U<<(i%8)))iu|=1U<<i;
        if(p->lsdj_table[i].enabled||p->instrument[i].table_length>1||((p->table_used[i/8]|p->table_factory[i/8])&(1U<<(i%8))))tu|=1U<<i;
        for(unsigned r=0;r<16;++r){const CtTableStep *v=&p->instrument[i].table[r];if(v->pitch||v->shape||v->noise_op||v->noise_value||(v->volume&&v->volume!=15))tu|=1U<<i;
            for(unsigned c=0;c<2;++c){const CtLsdjTableRow *v=&p->lsdj_table[i].row[r];if(v->command[c]=='A'&&v->value[c]<32)tu|=1U<<v->value[c];}}}
    for(unsigned f=0;f<64;++f)for(unsigned r=0;r<16;++r){CtStep v=p->phrase[f][r];if(v.instrument<32)iu|=1U<<v.instrument;if(v.fx=='A'&&v.value<32)tu|=1U<<v.value;}
    for(unsigned v=0;v<3;++v)iu|=1U<<p->live_instrument[v];
    for(unsigned i=0;i<32;++i)if((iu&(1U<<i))&&p->table_ref[i]<32)tu|=1U<<p->table_ref[i];
    high_map(instruments,iu,imap);high_map(tables,tu,tmap);
    for(unsigned f=0;f<64;++f)for(unsigned r=0;r<16;++r){CtStep *v=&p->phrase[f][r];if(v->instrument<32)v->instrument=imap[v->instrument];if(v->fx=='A'&&v->value<32)v->value=tmap[v->value];}
    for(unsigned v=0;v<3;++v)p->live_instrument[v]=imap[p->live_instrument[v]];
    for(unsigned i=0;i<32;++i){if(p->table_ref[i]<32)p->table_ref[i]=tmap[p->table_ref[i]];
        for(unsigned r=0;r<16;++r){CtMotifStep *m=&p->instrument[i].motif[r];if(m->fx=='A'&&m->value<32)m->value=tmap[m->value];
            for(unsigned c=0;c<2;++c){CtLsdjTableRow *v=&p->lsdj_table[i].row[r];if(v->command[c]=='A'&&v->value[c]<32)v->value[c]=tmap[v->value[c]];}}}
    remap_bits(p->instrument_used,imap);remap_bits(p->owned.instrument,imap);remap_bits(p->table_used,tmap);remap_bits(p->table_factory,tmap);remap_bits(p->owned.table,tmap);
    uint8_t map[32];memcpy(map,imap,32);
    for(unsigned i=0;i<32;++i)while(map[i]!=i){unsigned d=map[i];CtInstrument a=p->instrument[i],b=p->instrument[d];CtLsdjInstrument n=p->lsdj_instrument[i];unsigned ref=p->table_ref[i];
        p->instrument[i]=b;ct_table_copy(&p->instrument[i],&a);p->instrument[d]=a;ct_table_copy(&p->instrument[d],&b);
        p->lsdj_instrument[i]=p->lsdj_instrument[d];p->lsdj_instrument[d]=n;p->table_ref[i]=p->table_ref[d];p->table_ref[d]=(uint8_t)ref;map[i]=map[d];map[d]=(uint8_t)d;}
    memcpy(map,tmap,32);for(unsigned i=0;i<32;++i)while(map[i]!=i){unsigned d=map[i];CtInstrument carrier=p->instrument[i];CtLsdjTable table=p->lsdj_table[i];
        ct_table_copy(&p->instrument[i],&p->instrument[d]);ct_table_copy(&p->instrument[d],&carrier);p->lsdj_table[i]=p->lsdj_table[d];p->lsdj_table[d]=table;map[i]=map[d];map[d]=(uint8_t)d;}
}
void ct_factory_slots_migrate(CtProject *p){
    static const char names[18][13]={"CHIP LEAD","ROUND BASS","TABLE ARP","NOISE HAT","SOFT PLUCK","DUTY LEAD","WAVE BELL","CHIP KICK","8BIT BRASS","SUB BASS","MINOR ARP","NOISE SNARE","GLASS KEYS","PWM PAD","ROBO WAVE","INIT PULSE","KIRPI4I TEST","PHRASE ARP"};
    uint32_t instruments=0,tables=0;uint8_t imap[32],tmap[32];
    for(unsigned i=0;i<32;++i){if(p->owned.instrument[i/8]&(1U<<(i%8)))instruments|=1U<<i;
        for(unsigned n=0;n<18;++n)if(!memcmp(p->instrument[i].name,names[n],12))instruments|=1U<<i;
        if((p->table_factory[i/8]|p->owned.table[i/8])&(1U<<(i%8)))tables|=1U<<i;
        if((instruments&(1U<<i))&&p->table_ref[i]<32)tables|=1U<<p->table_ref[i];}
    for(unsigned pass=0;pass<32;++pass){uint32_t before=tables;for(unsigned t=0;t<32;++t)if(tables&(1U<<t))for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){CtLsdjTableRow v=p->lsdj_table[t].row[r];if(v.command[c]=='A'&&v.value[c]<32)tables|=1U<<v.value[c];}if(before==tables)break;}
    ct_project_relocate(p,instruments,tables,imap,tmap);
    for(unsigned i=0;i<32;++i)if(!(p->instrument_used[i/8]&(1U<<(i%8)))){
        unsigned referenced=0;for(unsigned f=0;f<64;++f)for(unsigned r=0;r<16;++r)referenced|=p->phrase[f][r].instrument==i;
        for(unsigned v=0;v<3;++v)referenced|=p->live_instrument[v]==i;
        if(!referenced)ct_init_instrument(p,i,CT_PULSE);
    }
}
