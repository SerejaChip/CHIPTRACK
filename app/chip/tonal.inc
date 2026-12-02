/* Short, key-constrained voicings. This is our bank, not an LSDJ factory bank.
 * Cxy offsets are semitones in hexadecimal; order and octave duplicates matter. */
CT_AUDIO unsigned ct_tonal_scale(const CtTonal *t,uint8_t notes[7]){
    static const uint8_t scales[2][5][7] CT_DATA={
        {{0,2,4,5,7,9,11},{0,2,4,5,7,8,11},{0,2,4,5,7,8,10},{0,1,4,5,7,8,10},{0,2,3,4,7,9,0}},
        {{0,2,3,5,7,8,10},{0,2,3,5,7,8,11},{0,2,3,5,7,9,11},{0,1,3,5,7,8,10},{0,3,5,6,7,10,0}}};
    if(!t||t->key>=12||t->minor>1||t->mode>=CT_TONAL_MODES)return 0;
    unsigned count=t->mode==CT_TONAL_BLUES?6:7;
    for(unsigned i=0;i<count;++i)notes[i]=(uint8_t)((t->key+scales[t->minor][t->mode][i])%12);
    return count;
}
static CT_AUDIO unsigned tonal_has(const uint8_t *scale,unsigned count,unsigned root,unsigned offset){
    unsigned pc=(root+offset)%12;for(unsigned i=0;i<count;++i)if(scale[i]==pc)return 1;return 0;
}
CT_AUDIO unsigned ct_tonal_chord(const CtTonal *t,unsigned key,uint8_t notes[3],uint8_t *command){
    uint8_t scale[7];unsigned count=ct_tonal_scale(t,scale),degree=0,root=key%12;
    if(command)*command=0;if(!count||t->jazz>2||t->reg>7)return 0;
    while(degree<count&&scale[degree]!=root)++degree;if(degree==count)return 0;
    unsigned third=(scale[(degree+2)%count]+12-root)%12;
    unsigned fifth=(scale[(degree+4)%count]+12-root)%12;
    unsigned seventh=(scale[(degree+6)%count]+12-root)%12;
    unsigned x=third,y=fifth;
    if(count==6){
        /* Blues has six tones, so stacking alternate scale degrees is wrong.
         * Prefer available thirds/fifths; otherwise use a diatonic interval. */
        third=tonal_has(scale,count,root,3)?3:tonal_has(scale,count,root,4)?4:0;
        fifth=tonal_has(scale,count,root,7)?7:0;
        seventh=tonal_has(scale,count,root,10)?10:tonal_has(scale,count,root,11)?11:0;
        x=third?third:fifth?fifth:tonal_has(scale,count,root,5)?5:0;y=fifth?fifth:12;
    }else if(third==4&&fifth==8)return 0; /* No augmented chords. */
    if(third==3&&fifth==6){x=3;y=6;}
    else if(third==4&&fifth==7&&seventh==10){x=4;y=10;}
    else if(t->jazz){
        unsigned a=x,b=y;
        if(t->jazz==1){
            a=fifth?fifth:x;b=seventh?seventh:12;
            if(third==4&&tonal_has(scale,count,root,11)&&tonal_has(scale,count,root,14)){a=11;b=14;}
            else if(third==3&&degree==5&&tonal_has(scale,count,root,10)&&tonal_has(scale,count,root,14)){a=10;b=14;}
        }else{
            a=third?third:x;b=seventh?seventh:12;
            if(degree==0&&third==4){a=11;b=14;}
            else if(degree==1&&third==3){a=10;b=14;}
            else if(degree==2&&third==3){a=3;b=15;}
            else if(degree==3&&third==4){a=6;b=11;}
            else if(degree==3&&third==3){a=5;b=10;}
            else if(degree==5&&third==3){a=7;b=10;}
        }
        if(tonal_has(scale,count,root,a)&&tonal_has(scale,count,root,b)){x=a;y=b;}
    }
    unsigned base=(t->reg+1)*12+root;notes[0]=(uint8_t)base;notes[1]=(uint8_t)(base+x);notes[2]=(uint8_t)(base+y);
    if(command)*command=(uint8_t)((x<<4)|y);return 3;
}
CT_AUDIO uint32_t ct_tonal_available_keys(const CtTonal *t){
    unsigned roots=0;uint8_t notes[3];uint32_t keys=0;
    for(unsigned n=0;n<12;++n)if(ct_tonal_chord(t,n,notes,0))roots|=1U<<n;
    /* Physical keys F..G repeat pitch classes; octave shifts do not alter availability. */
    for(unsigned k=0;k<27;++k)if(roots&(1U<<((53+k)%12)))keys|=1U<<k;
    return keys;
}
static CT_AUDIO unsigned ct_arp_record_kind(const CtState *s){
    /* A sound wrapper has just its first note. Actual motifs keep every event,
     * including rests, OFF and commands, even when entered from PHRASE. */
    if(!s->arp_source&&s->page==CT_PHRASE_PAGE&&!s->bundle_edit){
        const CtPreset *b=&s->preview;unsigned motif=0;
        if(b->phrase_count)for(unsigned l=0;l<b->chain_length;++l)for(unsigned r=0;r<16;++r){
            const CtStep *v=&b->phrase[b->chain[l].phrase][r];
            if(v->note<CT_OFF)++motif;else if(v->note==CT_OFF||v->fx)motif+=2;
        }
        else if(b->instrument[0].motif_enabled)for(unsigned r=1;r<b->instrument[0].motif_length;++r){
            const CtMotifStep *m=&b->instrument[0].motif[r];
            if(m->offset!=CT_MOTIF_EMPTY||m->fx)motif=2;
        }
        if(motif<=1)return CT_RECORD_NOTE;
    }
    return s->arp_source==CT_ARP_TONAL?CT_RECORD_TONAL:s->arp_source?CT_RECORD_ARP:CT_RECORD_BUNDLE;
}
static CT_AUDIO unsigned ct_tonal_active(const CtState *s){
    return s->arp_active&&s->arp_source==CT_ARP_TONAL;
}
