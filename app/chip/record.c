/* Expanded, destructive-range recording. Planning runs on a control-task copy;
 * no Flash, allocation, SYNTH generation or project-sized work in the ISR. */
#include "chip.h"
#include <string.h>
CT_AUDIO unsigned ct_tonal_grid_div(int position){
    unsigned distance=(unsigned)(position<0?-position:position);
    return !distance?0:distance==1?4:distance==2?2:1;
}
CT_AUDIO unsigned ct_arp_grid_rows(unsigned division){return division>=4?1:division>=2?2:4;}
CT_AUDIO unsigned ct_record_enqueue(CtState *s,unsigned kind,unsigned root){
    if(s->countin_left)return 0;
    if((uint8_t)(s->record_write-s->record_read)>=CT_RECORD_QUEUE){s->notice=8;s->recording=0;return 0;}
    CtRecordJob *j=&s->record_jobs[s->record_write&(CT_RECORD_QUEUE-1)];memset(j,0,sizeof *j);
    j->kind=(uint8_t)kind;j->root=(uint8_t)root;j->playing=s->playing;j->track=s->playing?s->record_track:s->track;
    j->source_step=s->record_source_pos;j->reuse=s->recording;
    j->transport_row=s->rows_played;
    j->scope=s->playing?s->play_scope:s->page==CT_SONG_PAGE?CT_SONG_PAGE:s->page==CT_CHAIN_PAGE?CT_CHAIN_PAGE:CT_PHRASE_PAGE;
    if(j->playing&&kind!=CT_RECORD_NOTE&&kind!=CT_RECORD_DIRECT&&j->scope==CT_PHRASE_PAGE&&!s->loop_bundle){
        j->linear=s->record_linear?2:1;s->record_linear=2;
    }
    j->song=s->playing?s->song_cursor[j->track]:s->song_edit;j->link=s->playing?s->chain_play[j->track]:s->page==CT_CHAIN_PAGE?s->row:s->chain_row;
    j->chain=j->scope==CT_SONG_PAGE?CT_SONG_AT(&s->project,j->song,j->track):s->playing?s->loop_chains[j->track]:s->chain;
    j->phrase=s->playing&&j->scope==CT_PHRASE_PAGE?s->loop_phrases[j->track]:s->phrase;
    j->row=s->playing?s->phrase_row[j->track]:s->page==CT_CHAIN_PAGE||s->page==CT_SONG_PAGE?0:s->row;
    j->instrument=s->project.live_instrument[CT_ARP];j->count=s->held_count[CT_ARP];
    j->octaves=s->arp_source==CT_ARP_TONAL?1:s->project.arp_octaves;j->division=s->arp_source==CT_ARP_TONAL?ct_tonal_grid_div(s->tonal_grid):s->project.arp_div;
    j->bundle=s->preview_valid;
    if(kind==CT_RECORD_DIRECT)j->instrument=s->audition_instrument;
    memcpy(j->held,s->held[CT_ARP],j->count);
    ++s->record_write;return 1;
}
static unsigned free_phrase(CtProject *p,const uint8_t reserved[64]){
    for(unsigned f=64;f-->0;){if(reserved[f])continue;unsigned used=(p->phrase_used[f/8]>>(f%8))&1;
        for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r)used|=CT_CHAIN_AT(p,c)[r].phrase==f;
        for(unsigned r=0;r<16;++r){const CtStep *v=&p->phrase[f][r];used|=v->note!=CT_EMPTY||v->instrument!=CT_EMPTY||v->fx||v->value;}
        if(!used)return f;
    }return CT_EMPTY;
}
static unsigned phrase_refs(const CtProject *p,unsigned f){unsigned n=0;for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r)n+=CT_CHAIN_AT(p,c)[r].phrase==f;return n;}
static unsigned ensure_chain(CtProject *p,unsigned song,unsigned track){
    unsigned c=CT_SONG_AT(p,song,track),refs=0;
    if(c<CT_CHAINS)for(unsigned r=0;r<256;++r)for(unsigned t=0;t<CT_TRACKS;++t)refs+=CT_SONG_AT(p,r,t)==c;
    if(c>=CT_CHAINS||refs>1){unsigned next=ct_free_block(p,0);if(next>=CT_CHAINS)return CT_EMPTY;
        if(c<CT_CHAINS)memcpy(CT_CHAIN_AT(p,next),CT_CHAIN_AT(p,c),sizeof CT_CHAIN_AT(p,next));
        CT_SONG_AT(p,song,track)=(uint8_t)next;CT_CHAIN_OWNED(p,next/8)|=(uint8_t)(1U<<(next%8));c=next;}
    return c;
}
static int add_phrase(CtProject *p,unsigned chain,unsigned link,uint8_t reserved[64]){
    if(chain>=CT_CHAINS||link>=16)return 2;
    for(unsigned r=0;r<=link;++r)if(CT_CHAIN_AT(p,chain)[r].phrase>=64){unsigned f=free_phrase(p,reserved);if(f>=64)return 2;
        CT_CHAIN_AT(p,chain)[r]=(CtLink){(uint8_t)f,0};p->owned.phrase[f/8]|=(uint8_t)(1U<<(f%8));}
    return 0;
}
/* A standalone Chain needs a SONG link only when it actually overflows.
 * Keep existing later cells by inserting in this track, not overwriting them. */
static int continue_chain(CtProject *p,unsigned track,unsigned *song,unsigned *chain,unsigned scope){
    if(scope==CT_CHAIN_PAGE)return 2; /* CHAIN recording ends at link F. */
    if(scope!=CT_SONG_PAGE){
        if(CT_SONG_AT(p,*song,track)!=*chain){
            unsigned at=256;
            for(unsigned r=0;r<256;++r)if(CT_SONG_AT(p,r,track)==*chain){at=r;break;}
            if(at==256)for(unsigned r=0;r<255;++r){unsigned empty=1;
                for(unsigned t=0;t<CT_TRACKS;++t)if(CT_SONG_AT(p,r,t)!=CT_EMPTY)empty=0;
                if(empty){at=r;break;}}
            if(at==256)return 2;*song=at;CT_SONG_AT(p,at,track)=(uint8_t)*chain;
        }
        if(*song==255||CT_SONG_AT(p,255,track)!=CT_EMPTY)return 2;
        for(unsigned r=255;r>*song+1;--r)CT_SONG_AT(p,r,track)=CT_SONG_AT(p,r-1,track);
        CT_SONG_AT(p,*song+1,track)=CT_EMPTY;
    }
    if(*song==255)return 2;
    ++*song;*chain=ensure_chain(p,*song,track);return *chain>=CT_CHAINS?2:0;
}
int ct_record_build(CtProject *p,const CtPreset *b,const CtRecordJob *j,CtBundleMap *map,CtRecordJob *end){
    if(!p||!j||!end||j->track>=CT_TRACKS||j->row>(j->linear?16:15)||j->root>127)return 1;
    CtStep source[256];unsigned count=0;uint8_t reserved[64]={0};
    if(j->kind==CT_RECORD_BUNDLE||j->kind==CT_RECORD_NOTE||j->kind==CT_RECORD_DIRECT){
        if(!ct_bundle_valid(b)||(j->kind!=CT_RECORD_DIRECT&&b->phrase_count&&!b->chain_length))return 1;
        unsigned root=ct_preset_root(b,j->root);
        if(!(j->reuse&&!ct_bundle_map_update(p,b,map))&&!ct_bundle_map_matches(p,b,map)){int error=ct_bundle_import(p,b,map);if(error)return error;}
        if(j->kind==CT_RECORD_DIRECT){if(j->instrument>=b->instrument_count)return 1;source[count++]=(CtStep){j->root,map->instrument[j->instrument],0,0,0};}
        else if(j->kind==CT_RECORD_NOTE){
            CtStep step={(uint8_t)root,0,0,0,0};
            if(b->phrase_count){
                const CtLink *link=&b->chain[0];const CtStep *first=&b->phrase[link->phrase][0];
                for(unsigned r=0;r<16;++r)if(b->phrase[link->phrase][r].note<CT_OFF){first=&b->phrase[link->phrase][r];break;}
                if(first->note<CT_OFF){step=*first;
                    {
                        int note=(int)step.note+(int)root-b->root+link->transpose;
                        step.note=(uint8_t)(note<0?0:note>127?127:note);}}
            }
            step.instrument=map->instrument[step.instrument==CT_EMPTY?0:step.instrument];
            if(step.fx=='A')step.value=map->table[step.value];
            source[count++]=step;
        }else if(b->phrase_count){
            unsigned inherited=0;
            for(unsigned l=0;l<b->chain_length;++l)for(unsigned r=0;r<16;++r){CtStep step=b->phrase[b->chain[l].phrase][r];if(step.instrument!=CT_EMPTY)inherited=step.instrument;unsigned local=inherited;
                if(step.note<CT_OFF){
                    if(!ct_track_accepts(j->track,b->instrument[local].type))return 3;
                    {
                        int n=(int)step.note+(int)root-b->root+b->chain[l].transpose,max=b->lsdj_instrument[local].profile?253:127;
                        step.note=(uint8_t)(n<0?0:n>max?max:n);}
                }
                step.instrument=step.instrument==CT_EMPTY&&count?CT_EMPTY:map->instrument[local];if(step.fx=='A')step.value=map->table[step.value];source[count++]=step;
            }
        }else if(b->instrument[0].motif_enabled){
            const CtInstrument *in=&b->instrument[0];if(in->motif_ticks%6)return 4;
            unsigned rows=in->motif_ticks/6;if(!rows||rows*in->motif_length>256)return 4;
            for(unsigned r=0;r<in->motif_length;++r){const CtMotifStep *m=&in->motif[r];int n=(int)root+m->offset;
                CtStep step={(uint8_t)(m->offset==CT_MOTIF_EMPTY?CT_EMPTY:m->offset==CT_MOTIF_OFF?CT_OFF:n<0?0:n>127?127:n),(m->offset==CT_MOTIF_EMPTY||m->offset==CT_MOTIF_OFF)?CT_EMPTY:map->instrument[0],m->fx,m->value,m->gate};
                if(step.fx=='A'){if(step.value>=ct_lsdj_table_count(b))return 1;step.value=map->table[step.value];}source[count++]=step;
                for(unsigned r2=1;r2<rows;++r2)source[count++]=(CtStep){CT_EMPTY,CT_EMPTY,0,0,0};
            }
        }else source[count++]=(CtStep){j->playing&&j->source_step?CT_EMPTY:root,j->playing&&j->source_step?CT_EMPTY:map->instrument[0],0,0,0};
    }else if(j->kind==CT_RECORD_CLEAR){source[count++]=(CtStep){CT_OFF,CT_EMPTY,0,0,0};
    }else if(j->kind==CT_RECORD_ARP||j->kind==CT_RECORD_TONAL){
        if(!j->count||j->count>32||j->instrument>=32||!j->octaves||j->octaves>3)return 1;
        unsigned instrument=j->instrument;
        if(j->bundle){
            if(!ct_bundle_valid(b)||(j->kind!=CT_RECORD_DIRECT&&b->phrase_count&&!b->chain_length))return 1;
            if(!(j->reuse&&!ct_bundle_map_update(p,b,map))&&!ct_bundle_map_matches(p,b,map)){int error=ct_bundle_import(p,b,map);if(error)return error;}
            instrument=map->instrument[0];
        }
        if(!ct_track_accepts(j->track,p->instrument[instrument].type))return 3;
        if(!j->division){
            if(!j->count)return 1;
            unsigned type=p->instrument[instrument].type;
            if(type!=CT_PULSE&&type!=CT_WAVE)return 3; /* Current C backend capabilities. */
            int x=j->count>1?((int)j->held[1]-j->held[0]+12)%12:0,y=j->count>2?((int)j->held[2]-j->held[0]+12)%12:0;
            if(x<0||x>15||y<0||y>15)return 1;
            source[count++]=j->playing&&j->source_step?(CtStep){CT_EMPTY,CT_EMPTY,0,0,0}:
                (CtStep){j->held[0],(uint8_t)instrument,'C',(uint8_t)((x<<4)|y),0};
        }else {
            unsigned rows=ct_arp_grid_rows(j->division),off=rows*3/4;
            if(j->count*j->octaves*rows>256)return 2;
            for(unsigned o=0;o<j->octaves;++o)for(unsigned n=0;n<j->count;++n){unsigned note=j->held[n]+12*o;
                source[count++]=(CtStep){(uint8_t)(note>127?127:note),(uint8_t)instrument,0,0,(uint8_t)(rows==1?12:0)};
                for(unsigned r=1;r<rows;++r)source[count++]=(CtStep){r==off?CT_OFF:CT_EMPTY,CT_EMPTY,0,0,0};
            }
        }
    }else return 1;
    if(j->playing){source[0]=source[j->source_step%count];count=1;}
    for(unsigned n=0;n<count;++n)if(source[n].instrument<32&&source[n].note<CT_OFF&&!ct_track_accepts(j->track,p->instrument[source[n].instrument].type))return 3;
    unsigned song=j->song,c=j->chain,l=j->link,f=j->phrase,row=j->row;
    unsigned circular=j->playing&&!j->linear&&j->scope==CT_PHRASE_PAGE;
    if(circular&&count>16)return 4; /* A one-phrase loop cannot contain a longer take. */
    if(j->scope==CT_SONG_PAGE){c=ensure_chain(p,song,j->track);if(c>=CT_CHAINS)return 2;}
    if(j->scope!=CT_PHRASE_PAGE){if(l>=16)l=0;if(add_phrase(p,c,l,reserved))return 2;f=CT_CHAIN_AT(p,c)[l].phrase;}
    if(f>=64)return 1;
    if(j->scope!=CT_PHRASE_PAGE&&phrase_refs(p,f)>1){unsigned fresh=free_phrase(p,reserved);if(fresh>=64)return 2;
        memcpy(p->phrase[fresh],p->phrase[f],sizeof p->phrase[fresh]);CT_CHAIN_AT(p,c)[l].phrase=(uint8_t)fresh;p->owned.phrase[fresh/8]|=(uint8_t)(1U<<(fresh%8));f=fresh;}
    reserved[f]=1;
    /* A stopped standalone phrase may grow into a Chain, without inserting the
     * Chain into an unrelated SONG position. */
    if(j->scope==CT_PHRASE_PAGE&&!circular&&count>16-row){
        if(c>=CT_CHAINS||l>=16||CT_CHAIN_AT(p,c)[l].phrase!=f){c=ct_free_block(p,0);if(c>=CT_CHAINS)return 2;l=0;CT_CHAIN_AT(p,c)[0]=(CtLink){(uint8_t)f,0};}
    }
    unsigned initial=1;uint8_t destination_phrase[256],destination_row[256];
    for(unsigned n=0;n<count;++n){
        if(row==16){row=0;
            if(!circular){
                ++l;
                if(l==16){if(continue_chain(p,j->track,&song,&c,j->scope))return 2;l=0;}
                if(add_phrase(p,c,l,reserved))return 2;f=CT_CHAIN_AT(p,c)[l].phrase;
                if(reserved[f]||phrase_refs(p,f)>1){unsigned fresh=free_phrase(p,reserved);if(fresh>=64)return 2;
                    memcpy(p->phrase[fresh],p->phrase[f],sizeof p->phrase[fresh]);CT_CHAIN_AT(p,c)[l].phrase=(uint8_t)fresh;p->owned.phrase[fresh/8]|=(uint8_t)(1U<<(fresh%8));f=fresh;}
                reserved[f]=1;
            }
            initial=0;
        }
        CtStep step=source[n];
        int transpose=j->scope==CT_PHRASE_PAGE&&initial?0:c<CT_CHAINS&&l<16?CT_CHAIN_AT(p,c)[l].transpose:0;
        unsigned native=step.instrument<32?p->lsdj_instrument[step.instrument].profile:0;
        if(step.note<CT_OFF&&transpose){
            int note=(int)step.note-transpose,max=native?253:127;step.note=(uint8_t)(note<0?0:note>max?max:note);}
        /* Full replacement includes empty notes, gates, commands and both hex digits. */
        source[n]=step;destination_phrase[n]=(uint8_t)f;destination_row[n]=(uint8_t)row++;
    }
    for(unsigned n=0;n<count;++n)p->phrase[destination_phrase[n]][destination_row[n]]=source[n];
    *end=*j;end->song=(uint8_t)song;end->chain=(uint8_t)c;end->link=(uint8_t)l;end->phrase=(uint8_t)f;end->row=(uint8_t)row;
    ct_song_length(p);return ct_project_valid(p)?0:1;
}
