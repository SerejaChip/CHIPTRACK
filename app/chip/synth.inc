/* Control-task Fourier wavetable synthesis. Original implementation; coefficient
 * provenance is the mathematical generator, not LSDJ's copyrighted ROM. */
#include "synth_tables.inc"
static unsigned synth_curve(const uint8_t ends[2],unsigned frame){
    unsigned lo=ends[0]<ends[1]?ends[0]:ends[1],span=ends[0]<ends[1]?ends[1]-ends[0]:ends[0]-ends[1];
    if(span<255)++span;
    return lo+((ends[0]<=ends[1]?frame:15-frame)*span)/16;
}
static int synth_floor16(int value){return value>=0?value/16:-((-value+15)/16);}
static void synth_phase(uint8_t wave[32],unsigned mode,unsigned phase){
    if(!phase||!mode)return;
    uint8_t source[32];memcpy(source,wave,32);
    if(mode==2){unsigned length=32-(phase>>3);
        for(unsigned i=0;i<32;++i)wave[(i+1)&31]=source[(((i*32+16)/length)+1)&31];
        return;
    }
    /* Area-weighted compression preserves DC and avoids empty samples. */
    unsigned sum[32]={0},weight[32]={0},position=0,step,span=32,index=0;
    if(mode==1){step=256-phase;
        while(step<128){step*=2;span/=2;for(unsigned i=0;i<span;++i)source[i]=(source[i*2]+source[i*2+1])/2;index=span;}
    }else step=(256-phase-(phase>>5))&255;
    for(unsigned i=0;i<512;++i){
        unsigned at=position>>8;if(at>=32)break;
        unsigned f=position&255,next=(at+1)&31,sample=source[((mode==1?index:i)+1)&31];
        sum[at]=(sum[at]+sample*(256-f))&65535;weight[at]=(weight[at]+256-f)&65535;sum[next]=(sum[next]+sample*f)&65535;weight[next]=(weight[next]+f)&65535;
        if(mode==1){position+=step;index=(index+1)&(span-1);}
        else {position+=mode==4&&i>=15?512-step:step;if(i==31)break;}
    }
    for(unsigned i=0;i<32;++i){
        if(mode==3&&weight[i]<256){sum[i]+=(256-weight[i])*8;weight[i]=256;}
        wave[(i+1)&31]=(uint8_t)(weight[i]?sum[i]/weight[i]:255);
    }
}
void ct_synth_generate(const CtLsdjSynth *y,uint8_t waves[16][32]){
    unsigned signal=y->signal%3,filter=y->filter%4;
    for(unsigned frame=0;frame<16;++frame){
        unsigned cutoff=synth_curve(y->cutoff,frame),k=cutoff>>(signal==1?4:5);
        unsigned fraction=signal==1?cutoff&15:(cutoff&31)/2,q=synth_curve(y->q,frame)&15;
        unsigned volume=synth_curve(y->volume,frame),limit=synth_curve(y->limit,frame),shift=synth_curve(y->vshift,frame);
        int span=16-(int)limit,low=(span>=0?span/2:-((-span+1)/2))*16;
        int high=256-((span+1>=0?(span+1)/2:-((-span)/2))*16);
        for(unsigned x=0;x<32;++x){
            int value=0;unsigned a=q,b=q;
            if(filter==0){value=synth_low[signal][k][x];++a;}
            else if(filter==1){value=synth_high[signal][k][x];++b;}
            else if(filter==2){if(!q)a=b=1;}
            else {unsigned at=(signal==1?240:112)+x;value=synth_low[signal][at/32][at%32];}
            value+=synth_floor16(synth_term[signal][k][x]*((fraction*a)&255));
            if(k)value+=synth_floor16(synth_term[signal][k-1][x]*(((15-fraction)*b)&255));
            /* 16-bit accumulator and four-bit DAC quantisation. */
            value=synth_floor16((int16_t)(value*(int)volume))+128+(int)shift;
            if(!y->dist){if(value<low)value=low;if(value>high)value=high;}
            else {
                value=synth_floor16(value)*16;
                if(high==low)value=low;
                else if(y->dist==1){int width=high-low+16;value=low+((value-low)%width+width)%width;}
                else {int width=high-low,p=((value-low)%(width*2)+width*2)%(width*2);value=low+(p>width?width*2-p:p);}
            }
            waves[frame][x]=(uint8_t)synth_floor16(value);
        }
        uint8_t phase_ends[2]={(uint8_t)(y->phase[0]*8),(uint8_t)(y->phase[1]*8)};
        synth_phase(waves[frame],y->phase_mode,synth_curve(phase_ends,frame));
        /* DAC samples are packed in pairs; extended LIMIT can carry from the
         * low nibble into its neighbour before the four-bit wrap. */
        for(unsigned x=0;x<32;x+=2){unsigned packed=(waves[frame][x]*16+waves[frame][x+1])&255;
            waves[frame][x]=(uint8_t)(packed>>4);waves[frame][x+1]=(uint8_t)(packed&15);}
    }
}
void ct_synth_refresh(CtState *s){
    for(unsigned i=0;i<24;++i){
        const CtLsdjSynth *y=i<16?&s->project.lsdj_synth[i]:&s->preview.lsdj_synth[i-16];
        CtSynthCache *c=&s->synth_cache[i];
        if(!y->enabled){c->valid=0;continue;}
        if(c->valid&&!memcmp(&c->parameters,y,sizeof *y))continue;
        ct_synth_generate(y,c->wave);c->parameters=*y;c->valid=1;
    }
    s->synth_request=0;
}
