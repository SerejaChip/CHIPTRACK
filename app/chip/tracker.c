/* CHIPTRACK grid navigation. Audio-owned, bounded operations; no Flash or allocation. */
#include "chip.h"
#include <string.h>
static CT_AUDIO int ct_grid_bound(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
CT_AUDIO unsigned ct_tracker_page(unsigned p){return p<=CT_PHRASE_PAGE||p==CT_TABLE_PAGE;}
static CT_AUDIO unsigned ct_grid_columns(unsigned p){return p==CT_SONG_PAGE?CT_TRACKS:p==CT_CHAIN_PAGE?2:p==CT_PHRASE_PAGE?5:4;}
static CT_AUDIO unsigned ct_grid_rows(const CtState *s){return s->page==CT_SONG_PAGE?CT_SONG:
    s->page==CT_CHAIN_PAGE&&s->bundle_edit&&s->preview.chain_length<16?s->preview.chain_length+1:16;}
static CT_AUDIO CtGridBlock ct_grid_area(const CtState *s) {
    CtGridBlock b={0};b.valid=1;b.page=s->page;b.bundle=s->bundle_edit;
    b.object=s->page==CT_CHAIN_PAGE?s->chain:s->page==CT_PHRASE_PAGE?s->phrase:s->project.table_ref[s->instrument];
    if(s->bundle_edit)b.object=s->page==CT_CHAIN_PAGE?0:s->page==CT_PHRASE_PAGE?s->bundle_phrase:s->preview.table_ref[s->bundle_instrument];
    if(b.page==CT_TABLE_PAGE){b.object=(uint8_t)ct_editor_table(s);b.table_noise=0;} /* Same schema for every type. */
    unsigned row=s->page==CT_SONG_PAGE?s->song_edit:s->row,col=s->page==CT_SONG_PAGE?s->track:s->cursor_col;
    b.row=(uint8_t)(s->selection&&s->anchor_row<row?s->anchor_row:row);
    b.col=(uint8_t)(s->selection&&s->anchor_col<col?s->anchor_col:col);
    b.rows=(uint16_t)((s->selection&&s->anchor_row>row?s->anchor_row:row)-b.row+1);
    b.cols=(uint8_t)((s->selection&&s->anchor_col>col?s->anchor_col:col)-b.col+1);
    if(b.page==CT_PHRASE_PAGE && b.col+b.cols>2){if(b.col>2)b.col=2;b.cols=(uint8_t)(5-b.col);}
    return b;
}
static CT_AUDIO CtInstrument *ct_grid_sound(CtState *s,const CtGridBlock *b){return b->bundle?&s->preview.instrument[b->object]:&s->project.instrument[b->object];}
static CT_AUDIO int ct_grid_get(CtState *s,const CtGridBlock *b,unsigned row,unsigned col) {
    if(b->page==CT_GLOBAL_PAGE)return ct_setting_get(s,row);
    if(b->page==CT_SONG_PAGE)return CT_SONG_AT(&s->project,row,col);
    if(b->page==CT_CHAIN_PAGE){if(b->bundle&&row>=s->preview.chain_length)return col?0:CT_EMPTY;CtLink *l=b->bundle?&s->preview.chain[row]:&CT_CHAIN_AT(&s->project,b->object)[row];return col?l->transpose:l->phrase;}
    if(b->page==CT_PHRASE_PAGE){CtStep *p=b->bundle?&s->preview.phrase[b->object][row]:&s->project.phrase[b->object][row];
        return col<3?((uint8_t *)p)[col]:col==3?p->value>>4:p->value&15;}
    CtLsdjTable native=*ct_lsdj_table(s,b->bundle,b->object);ct_lsdj_table_defaults(&native,ct_grid_sound(s,b));
    const CtLsdjTableRow *t=&native.row[row];return col==0?t->vol:col==1?t->tsp:(t->command[col-2]<<8)|t->value[col-2];
}
static CT_AUDIO void ct_grid_set(CtState *s,const CtGridBlock *b,unsigned row,unsigned col,int value) {
    if(b->page==CT_GLOBAL_PAGE){ct_setting_set(s,row,value);return;}
    if(!b->bundle){
        if(b->page==CT_SONG_PAGE|| (b->page==CT_CHAIN_PAGE&&!col)){
            unsigned old=(unsigned)ct_grid_get(s,b,row,col),count=b->page==CT_SONG_PAGE?CT_CHAINS:CT_PHRASES;
            uint8_t *used=b->page==CT_SONG_PAGE?s->project.chain_used:s->project.phrase_used;
            if(old<count)used[old/8]|=(uint8_t)(1U<<(old%8));if((unsigned)value<count)used[value/8]|=(uint8_t)(1U<<(value%8));
        }
        if(b->page==CT_PHRASE_PAGE)s->project.phrase_used[b->object/8]|=(uint8_t)(1U<<(b->object%8));
    }
    if(b->page==CT_SONG_PAGE)CT_SONG_AT(&s->project,row,col)=(uint8_t)value;
    else if(b->page==CT_CHAIN_PAGE){if(b->bundle&&!col&&row==s->preview.chain_length&&value<s->preview.phrase_count){++s->preview.chain_length;s->preview.components|=CT_KEEP_PHRASE;}CtLink *l=b->bundle?&s->preview.chain[row]:&CT_CHAIN_AT(&s->project,b->object)[row];if(col)l->transpose=(int8_t)value;else l->phrase=(uint8_t)value;}
    else if(b->page==CT_PHRASE_PAGE){CtStep *p=b->bundle?&s->preview.phrase[b->object][row]:&s->project.phrase[b->object][row];
        if(col==1&&value!=CT_EMPTY&&p->note>=CT_OFF)return;
        if(!col&&value==CT_EMPTY){p->instrument=CT_EMPTY;p->gate=0;}
        if(col<3){if(!col&&p->note==CT_EMPTY&&value>=0&&value<=127)p->gate=0;
            ((uint8_t *)p)[col]=(uint8_t)(!col&&value<0?CT_OFF:value);}
        else if(col==3)p->value=(uint8_t)((p->value&15)|(value<<4));
        else p->value=(uint8_t)((p->value&240)|value);
        if(col==1&&!b->bundle&&value>=0&&value<32)s->project.instrument_used[value/8]|=(uint8_t)(1U<<(value%8));}
    else {CtLsdjTable *n=ct_lsdj_table(s,b->bundle,b->object);ct_lsdj_table_defaults(n,ct_grid_sound(s,b));CtLsdjTableRow *t=&n->row[row];
        if(!col)t->vol=(uint8_t)value;else if(col==1)t->tsp=(uint8_t)value;else {t->command[col-2]=(uint8_t)(value>>8);t->value[col-2]=(uint8_t)value;}
        ct_table_dirty(s,b->object);}
    s->dirty=1;if(b->bundle)s->preview_dirty=1;else s->collect_request=1;
}
static CT_AUDIO unsigned ct_grid_pulse(CtState *s,const CtGridBlock *b,unsigned row){
    unsigned id=b->bundle?s->bundle_instrument:s->instrument;
    if(b->page==CT_PHRASE_PAGE){const CtStep *steps=b->bundle?s->preview.phrase[b->object]:s->project.phrase[b->object];
        for(unsigned r=0;r<=row;++r)if(steps[r].instrument<(b->bundle?8:32))id=steps[r].instrument;}
    return (b->bundle?s->preview.instrument[id].type:s->project.instrument[id].type)==CT_PULSE;
}
static CT_AUDIO void ct_grid_limits(CtState *s,const CtGridBlock *b,unsigned col,int *lo,int *hi,int *blank) {
    *lo=0;*blank=0;
    if(b->page==CT_SONG_PAGE){*hi=CT_CHAINS-1;*blank=CT_EMPTY;}
    else if(b->page==CT_CHAIN_PAGE){if(col){*lo=-48;*hi=48;}else {*hi=b->bundle?s->preview.phrase_count-1:63;*blank=CT_EMPTY;}}
    else if(b->page==CT_PHRASE_PAGE){
        *hi=col==0?127:col==1?(b->bundle?s->preview.instrument_count-1:31):col==2?'Z':15;
        if(col==0){*lo=-1;*blank=CT_EMPTY;}else if(col==1)*blank=CT_EMPTY;
    } else {*hi=col<2?255:('Z'<<8)|255;}
}
static CT_AUDIO void ct_grid_buffer_set(CtGridBlock *b,unsigned r,unsigned c,int value){
    if(b->page==CT_SONG_PAGE)b->data.song[r][c]=(uint8_t)value;else b->data.value[r][c]=(int16_t)value;
}
static CT_AUDIO int ct_grid_buffer_get(const CtGridBlock *b,unsigned r,unsigned c){
    return b->page==CT_SONG_PAGE?b->data.song[r][c]:b->data.value[r][c];
}
static CT_AUDIO void ct_grid_snapshot(CtState *s,CtGridBlock *b){
    for(unsigned r=0;r<b->rows;++r)for(unsigned c=0;c<b->cols;++c)ct_grid_buffer_set(b,r,c,ct_grid_get(s,b,b->row+r,b->col+c));
    if(b->page==CT_PHRASE_PAGE)for(unsigned r=0;r<b->rows;++r)b->gate[r]=(b->bundle?s->preview.phrase[b->object]:s->project.phrase[b->object])[b->row+r].gate;
}
static CT_AUDIO void ct_grid_apply(CtState *s,const CtGridBlock *b){
    for(unsigned r=0;r<b->rows;++r)for(unsigned c=0;c<b->cols;++c)ct_grid_set(s,b,b->row+r,b->col+c,ct_grid_buffer_get(b,r,c));
    if(b->page==CT_SONG_PAGE)ct_song_length(&s->project);
    if(b->page==CT_PHRASE_PAGE&&!b->col)for(unsigned r=0;r<b->rows;++r)(b->bundle?s->preview.phrase[b->object]:s->project.phrase[b->object])[b->row+r].gate=b->gate[r];
}
static CT_AUDIO void ct_grid_clear(CtState *s,CtGridBlock *b){
    if(b->bundle&&b->page==CT_CHAIN_PAGE&&b->col==0){
        unsigned end=b->row+b->rows;if(end>s->preview.chain_length)end=s->preview.chain_length;
        if(end>b->row){unsigned removed=end-b->row;memmove(s->preview.chain+b->row,s->preview.chain+end,(s->preview.chain_length-end)*sizeof(CtLink));s->preview.chain_length-=(uint8_t)removed;
            if(!s->preview.chain_length)s->preview.components&=(uint8_t)~CT_KEEP_CHAIN;
            s->preview_dirty=1;}s->notice=22;return;
    }
    /* Deleting events must not implicitly purge their sounds or tables. */
    if(!b->bundle){
        /* Unlink is not PURGE. Retain the pool and all sound dependencies. */
        memset(&s->project.owned,0,sizeof s->project.owned);
        for(unsigned i=0;i<CT_CHAINS/8;++i)CT_CHAIN_OWNED(&s->project,i)=0;
    }
    for(unsigned r=0;r<b->rows;++r)for(unsigned c=0;c<b->cols;++c){int lo,hi,blank;ct_grid_limits(s,b,b->col+c,&lo,&hi,&blank);ct_grid_set(s,b,b->row+r,b->col+c,blank);}
    if(b->page==CT_SONG_PAGE)ct_song_length(&s->project);
    s->notice=22;
}
static CT_AUDIO void ct_grid_clip(CtState *s,unsigned action){
    CtGridBlock area=ct_grid_area(s);s->cell_edit=0;
    if(action>3)return;
    if(action<2){
        s->grid_clipboard=area;ct_grid_snapshot(s,&s->grid_clipboard);
        if(action==1)ct_grid_clear(s,&area);s->selection=0;s->notice=action?21:20;s->copy_timer=44100;return;
    }
    CtGridBlock *clip=&s->grid_clipboard;
    unsigned row=s->page==CT_SONG_PAGE?s->song_edit:s->row,col=s->page==CT_SONG_PAGE?s->track:s->cursor_col;
    if(!clip->valid||clip->page!=area.page||clip->bundle!=area.bundle||
       (area.page!=CT_SONG_PAGE&&clip->col!=col)||
       row+clip->rows>ct_grid_rows(s)||col+clip->cols>ct_grid_columns(s->page)||
       (area.page==CT_TABLE_PAGE&&clip->table_noise!=area.table_noise)){s->notice=23;return;}
    area.row=(uint8_t)row;area.col=(uint8_t)col;area.rows=clip->rows;area.cols=clip->cols;
    for(unsigned r=0;r<area.rows;++r)for(unsigned c=0;c<area.cols;++c){
        int lo,hi,blank,v=ct_grid_buffer_get(clip,r,c);ct_grid_limits(s,&area,col+c,&lo,&hi,&blank);
        unsigned sentinel=v==CT_EMPTY&&(area.page==CT_SONG_PAGE||(area.page==CT_CHAIN_PAGE&&!area.bundle&&col+c==0)||(area.page==CT_PHRASE_PAGE&&col+c<=1));
        sentinel|=v==CT_OFF&&area.page==CT_PHRASE_PAGE&&col+c==0;
        if(!sentinel&&(v<lo||v>hi)){s->notice=23;return;}
        if(area.page==CT_TABLE_PAGE&&col+c>=2&&!ct_command_valid((unsigned)v>>8)){s->notice=23;return;}
        if(area.page==CT_PHRASE_PAGE&&col+c==2&&!ct_command_valid((unsigned)v)){s->notice=23;return;}
        ct_grid_buffer_set(&area,r,c,v);
    }
    if(area.page==CT_PHRASE_PAGE)for(unsigned r=0;r<area.rows;++r)area.gate[r]=clip->gate[r];
    if(area.page==CT_SONG_PAGE){
        /* Shift only destination tracks. Reject before mutation if a tail would be lost. */
        for(unsigned r=CT_SONG-area.rows;r<CT_SONG;++r)for(unsigned c=0;c<area.cols;++c)
            if(CT_SONG_AT(&s->project,r,col+c)!=CT_EMPTY){s->notice=16;return;}
        for(unsigned r=CT_SONG;r-->row+area.rows;)for(unsigned c=0;c<area.cols;++c)
            ct_grid_set(s,&area,r,col+c,CT_SONG_AT(&s->project,r-area.rows,col+c));
    }
    ct_grid_apply(s,&area);if(action!=3){clip->valid=0;s->copy_timer=0;}s->selection=0;s->notice=24;
}
static CT_AUDIO void ct_grid_remember(CtState *s,unsigned bank,unsigned col,int value){
    if(bank==CT_SONG_PAGE){for(unsigned c=0;c<CT_TRACKS;++c)s->last_cell[bank][c]=(int16_t)value;s->last_valid[bank]=(1U<<CT_TRACKS)-1;}
    else {s->last_cell[bank][col]=(int16_t)value;s->last_valid[bank]|=(uint8_t)(1U<<col);}
}
void ct_grid_cloned(CtState *s,const CtClone *a,unsigned local){
    if(!ct_tracker_page(a->page))return;
    CtGridBlock b={0};b.page=a->page;b.object=a->object;b.bundle=(uint8_t)local;
    unsigned bank=a->page==CT_TABLE_PAGE?3:a->page;
    for(unsigned c=a->col;c<a->col+a->cols;++c){
        ct_grid_remember(s,bank,c,ct_grid_get(s,&b,a->row,c));
    }
    s->tap_valid=s->delete_valid=0;
}
static CT_AUDIO void ct_grid_unique(CtState *s,const CtGridBlock *a,unsigned deep){
    s->clone=(CtClone){a->page,a->object,a->row,a->col,a->cols,(uint8_t)deep,a->rows};s->clone_request=a->bundle?3:1;s->selection=0;s->tap_valid=0;
}
static CT_AUDIO unsigned ct_cursor_instrument(CtState *s,const CtGridBlock *b){
    if(b->bundle)return s->bundle_instrument;
    if(s->test_active)return s->test_owner;
    unsigned id=s->track_sound[s->track];
    if(id>=32){for(unsigned r=0;r<16;++r){unsigned ref=s->project.phrase[b->object][r].instrument;if(ref<32){id=ref;break;}}}
    if(id>=32){id=ct_free_instrument(&s->project);if(id>=32){s->notice=16;return CT_EMPTY;}
        unsigned type=s->track==2?CT_WAVE:s->track==3?CT_NOISE:CT_PULSE;ct_init_instrument(&s->project,id,type);
        s->project.instrument_used[id/8]|=(uint8_t)(1U<<(id%8));
        if(type==CT_WAVE){CtLsdjSynth *y=&s->project.lsdj_synth[s->project.lsdj_instrument[id].synth];if(!y->enabled){y->enabled=1;y->volume[0]=y->volume[1]=16;y->cutoff[0]=y->cutoff[1]=255;y->limit[0]=y->limit[1]=15;s->synth_request=1;}}
    }
    s->track_sound[s->track]=(uint8_t)id;return id;
}
static CT_AUDIO void ct_grid_commit(CtState *s,CtGridBlock *b,unsigned row,unsigned col){
    b->row=(uint8_t)row;b->col=(uint8_t)col;b->rows=b->cols=1;
    unsigned cmd=s->page==CT_PHRASE_PAGE&&col>=2;
    unsigned new_note=s->page==CT_PHRASE_PAGE&&!col&&ct_grid_get(s,b,row,0)==CT_EMPTY&&s->edit_value>=0;
    unsigned note_instrument=new_note?ct_cursor_instrument(s,b):CT_EMPTY;if(new_note&&note_instrument==CT_EMPTY)return;
    if(cmd){b->col=2;b->cols=3;}else if(new_note)b->cols=2;
    if(cmd){ct_grid_set(s,b,row,2,s->edit_command);ct_grid_set(s,b,row,3,s->edit_byte>>4);ct_grid_set(s,b,row,4,s->edit_byte&15);}
    else {ct_grid_set(s,b,row,col,s->edit_value);if(new_note)ct_grid_set(s,b,row,1,(int)note_instrument);}
    if(b->page==CT_SONG_PAGE)ct_song_length(&s->project);
    if(b->page==CT_PHRASE_PAGE&&col==1&&!b->bundle&&s->edit_value!=CT_EMPTY){
        s->record_map.valid=0;s->quick_preset=s->browser_audition=0;
        s->instrument=(uint8_t)s->edit_value;s->track_sound[s->track]=s->instrument;ct_select_instrument(s);
    }
    s->cell_edit=0;
}
CT_AUDIO void ct_grid_record(CtState *s,unsigned phrase,unsigned row,unsigned note,unsigned instrument,unsigned local){
    if(s->countin_left)return;
    CtGridBlock b={0};b.valid=1;b.page=CT_PHRASE_PAGE;b.object=(uint8_t)phrase;b.bundle=(uint8_t)local;
    b.row=(uint8_t)row;b.rows=1;b.cols=2;
    ct_grid_set(s,&b,row,0,(int)note);ct_grid_set(s,&b,row,1,(int)instrument);
    if(!local&&instrument<32&&note<CT_OFF)s->track_sound[s->playing?s->record_track:s->track]=(uint8_t)instrument;
}
CT_AUDIO void ct_test_phrase(CtState *s){
    unsigned local=s->bundle_edit,owner=local?s->bundle_instrument:s->instrument;
    uint8_t *saved=local?&s->test_preview[owner]:&s->test_project[owner];
    unsigned phrase=*saved,created=0;
    if(phrase==CT_EMPTY){
        if(local){if(s->preview.phrase_count==16){s->notice=16;return;}phrase=s->preview.phrase_count++;
            if(!s->preview.chain_length){s->preview.chain_length=1;s->preview.chain[0]=(CtLink){(uint8_t)phrase,0};}
            s->preview.components|=CT_KEEP_PHRASE;
        }else {
            for(phrase=64;phrase-->0;){unsigned used=(s->project.phrase_used[phrase/8]>>(phrase%8))&1;
                for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned r=0;r<16;++r)used|=CT_CHAIN_AT(&s->project,c)[r].phrase==phrase;
                for(unsigned r=0;r<16;++r)used|=s->project.phrase[phrase][r].note!=CT_EMPTY||s->project.phrase[phrase][r].fx;
                for(unsigned i=0;i<32;++i)used|=s->test_project[i]==phrase;
                if(!used)break;
            }
            if(phrase>=64){s->notice=16;return;}
        }
        *saved=(uint8_t)phrase;created=1;
    }
    CtStep *steps=local?s->preview.phrase[phrase]:s->project.phrase[phrase];
    if(created){for(unsigned r=0;r<16;++r)steps[r]=(CtStep){CT_EMPTY,(uint8_t)owner,0,0,0};
        steps[0].note=60;
        if(s->arp_source==CT_ARP_TONAL){uint8_t notes[3],command;if(ct_tonal_chord(&s->tonal,s->tonal_root,notes,&command)){steps[0].note=notes[0];steps[0].fx='C';steps[0].value=command;}}
    }
    for(unsigned r=0;r<16;++r)steps[r].instrument=steps[r].note<CT_OFF?(uint8_t)owner:CT_EMPTY;
    if(s->page==CT_INST_PAGE)ct_nav_push(s);
    s->test_active=1;s->test_owner=(uint8_t)owner;s->test_local=(uint8_t)local;s->test_cursor=s->inst_cursor;
    if(local){s->bundle_phrase=(uint8_t)phrase;s->preview_dirty=1;}else {s->phrase=(uint8_t)phrase;s->dirty=1;}
    s->quick_preset=s->browser_audition=0;s->page=CT_PHRASE_PAGE;s->cursor_col=s->row=0;
}
/* ENV is a transient editor, never a parent of another window. Sound stays live. */
CT_AUDIO void ct_env_dismiss(CtState *s){
    if(s->page!=CT_INST_PAGE||s->inst_page!=1)return;
    s->page=CT_SONG_PAGE;s->inst_page=s->bundle_edit=s->test_active=s->nav_depth=0;
}
CT_AUDIO void ct_nav_push(CtState *s){
    if(s->nav_depth==8){memmove(s->navigation,s->navigation+1,7*sizeof(CtNav));s->nav_depth=7;}
    s->navigation[s->nav_depth++]=(CtNav){s->page,s->row,s->cursor_col,s->phrase,s->chain,s->bundle_edit,s->bundle_phrase,s->bundle_instrument,s->inst_cursor,s->inst_page,s->test_active,s->scroll[s->page]};
}
CT_AUDIO unsigned ct_nav_back(CtState *s){
    if(!s->nav_depth)return 0;CtNav n=s->navigation[--s->nav_depth];
    s->page=n.page;s->row=n.row;s->cursor_col=n.col;s->phrase=n.phrase;s->chain=n.chain;s->bundle_edit=n.bundle;s->bundle_phrase=n.bundle_phrase;s->bundle_instrument=n.bundle_instrument;s->inst_cursor=n.inst_cursor;s->inst_page=n.inst_page;s->test_active=n.test_active;s->scroll[s->page]=n.scroll;
    if(s->page==CT_LIVE_PAGE){s->arp_active=1;s->audition_direct=0;s->quick_preset=s->preview_valid;}
    s->nav_restored=1;s->cell_edit=s->selection=0;s->map_timer=26460;return 1;
}
CT_AUDIO void ct_select_instrument(CtState *s){
    if(!s->bundle_edit)s->track_sound[s->track]=s->instrument;
    s->arp_active=0;s->audition_direct=1;s->audition_local=s->bundle_edit;s->audition_instrument=s->bundle_edit?s->bundle_instrument:s->instrument;s->quick_preset=s->browser_audition=0;
}
/* Keep the parent cursor on the link now being inspected, not the old sibling. */
static CT_AUDIO void ct_nav_parent(CtState *s){
    if(!s->nav_depth)return;CtNav *n=&s->navigation[s->nav_depth-1];
    if(n->bundle!=s->bundle_edit)return;
    if(s->page==CT_PHRASE_PAGE&&n->page==CT_CHAIN_PAGE){
        n->row=s->chain_row;n->chain=s->chain;n->phrase=s->phrase;n->bundle_phrase=s->bundle_phrase;
    }else if(s->page==CT_CHAIN_PAGE&&n->page==CT_SONG_PAGE)n->chain=s->chain;
}
static CT_AUDIO void ct_grid_sibling(CtState *s,int direction){
    if(s->test_active){s->notice=26;return;}
    if(s->page==CT_PHRASE_PAGE){
        unsigned count=s->bundle_edit?s->preview.chain_length:16;
        unsigned limit=s->bundle_edit?s->preview.phrase_count:CT_PHRASES;
        unsigned phrase=s->bundle_edit?s->bundle_phrase:s->phrase;
        if(!s->bundle_edit&&s->chain>=CT_CHAINS){s->notice=26;return;}
        const CtLink *links=s->bundle_edit?s->preview.chain:CT_CHAIN_AT(&s->project,s->chain);
        unsigned at=s->chain_row;
        if(at>=count||links[at].phrase!=phrase){for(at=0;at<count&&links[at].phrase!=phrase;++at);}
        if(at<count)for(int r=(int)at+direction;r>=0&&r<(int)count;r+=direction)if(links[r].phrase<limit){
            s->chain_row=(uint8_t)r;if(s->bundle_edit)s->bundle_phrase=links[r].phrase;else s->phrase=links[r].phrase;
            s->cell_edit=s->selection=0;ct_nav_parent(s);return;
        }
    }else if(!s->bundle_edit){
        for(int r=(int)s->song_edit+direction;r>=0&&r<CT_SONG;r+=direction){unsigned chain=CT_SONG_AT(&s->project,r,s->track);
            if(chain<CT_CHAINS){s->song_edit=(uint8_t)r;s->chain=(uint8_t)chain;s->cell_edit=s->selection=0;ct_nav_parent(s);return;}
        }
    }
    s->notice=26;
}
static CT_AUDIO void ct_editor_sibling(CtState *s,int direction){
    if(s->page==CT_TABLE_PAGE){
        unsigned count=s->bundle_edit?ct_lsdj_table_count(&s->preview):32;if(!count)return;
        s->table_cursor=(uint8_t)ct_grid_bound((int)ct_editor_table(s)+direction,0,count-1);s->table_browse=1;
    }else {
        unsigned count=s->bundle_edit?s->preview.instrument_count:CT_INSTRUMENTS;
        unsigned id=s->bundle_edit?s->bundle_instrument:s->instrument;
        int next=(int)id+direction;
        for(;next>=0&&next<(int)count;next+=direction){
            if(s->bundle_edit||(s->project.instrument_used[next/8]&(1U<<(next%8))))break;
        }
        if(next<0||next>=(int)count){s->notice=26;return;}
        if(s->bundle_edit)s->bundle_instrument=(uint8_t)next;else s->instrument=(uint8_t)next;
        unsigned rows=s->inst_page==1?4:ct_lsdj_rows((s->bundle_edit?s->preview.instrument[next]:s->project.instrument[next]).type,ct_lsdj_instrument(s)->profile);
        if(s->inst_cursor>=rows)s->inst_cursor=(uint8_t)(rows-1);
        ct_select_instrument(s);s->table_browse=0;
    }
    s->cell_edit=s->selection=s->tap_valid=s->delete_valid=0;
}
CT_AUDIO void ct_grid_screen(CtState *s,int direction) {
    unsigned page=s->page;
    if(direction<0&&ct_nav_back(s))return;
    if(direction>0){
        if(page==CT_LIBRARY_PAGE){ct_browser_open(s);return;}
        if(page==CT_SONG_PAGE){unsigned c=CT_SONG_AT(&s->project,s->song_edit,s->track);if(c>=CT_CHAINS){s->notice=26;return;}ct_nav_push(s);s->chain=(uint8_t)c;s->page=CT_CHAIN_PAGE;s->row=0;}
        else if(page==CT_CHAIN_PAGE){unsigned p=s->bundle_edit?s->preview.chain[s->row].phrase:CT_CHAIN_AT(&s->project,s->chain)[s->row].phrase;
            if(p>=(s->bundle_edit?s->preview.phrase_count:CT_PHRASES)){s->notice=26;return;}ct_nav_push(s);
            s->test_active=0;s->chain_row=s->row;if(s->bundle_edit)s->bundle_phrase=(uint8_t)p;else s->phrase=(uint8_t)p;s->page=CT_PHRASE_PAGE;s->row=0;}
        else if(page==CT_PHRASE_PAGE){CtStep *p=s->bundle_edit?&s->preview.phrase[s->bundle_phrase][s->row]:&s->project.phrase[s->phrase][s->row];ct_nav_push(s);
            unsigned id=p->instrument;if(id==CT_EMPTY){id=s->bundle_edit?s->bundle_instrument:s->instrument;for(unsigned r=0;r<s->row;++r){unsigned ref=(s->bundle_edit?s->preview.phrase[s->bundle_phrase]:s->project.phrase[s->phrase])[r].instrument;if(ref!=CT_EMPTY)id=ref;}}
            if(s->bundle_edit)s->bundle_instrument=(uint8_t)id;else s->instrument=(uint8_t)id;s->page=CT_INST_PAGE;s->inst_page=s->inst_cursor=0;ct_select_instrument(s);}
        else if(page==CT_INST_PAGE){unsigned field=ct_lsdj_row((s->bundle_edit?s->preview.instrument[s->bundle_instrument]:s->project.instrument[s->instrument]).type,ct_lsdj_instrument(s)->profile,s->inst_cursor);
            if(field==25){ct_test_phrase(s);return;}if(field==CT_INST_TABLE_ROW&&ct_table_id(s,s->bundle_edit?128+s->bundle_instrument:s->instrument)==CT_EMPTY){ct_assign_table(s,1);s->dirty=1;if(s->bundle_edit)s->preview_dirty=1;}ct_nav_push(s);s->table_browse=0;s->page=field==CT_INST_TABLE_ROW?CT_TABLE_PAGE:CT_SYNTH_PAGE;s->row=0;}
    }else{
        if(page==CT_TABLE_PAGE||page==CT_WAVE_PAGE||page==CT_SYNTH_PAGE)s->page=CT_INST_PAGE;
        else if(page==CT_INST_PAGE){s->page=CT_PHRASE_PAGE;}
        else if(page==CT_PHRASE_PAGE&&s->test_active){s->page=CT_INST_PAGE;s->bundle_edit=s->test_local;s->inst_cursor=s->test_cursor;if(s->test_local)s->bundle_instrument=s->test_owner;else s->instrument=s->test_owner;}
        else if(page==CT_PHRASE_PAGE){s->page=CT_CHAIN_PAGE;s->row=s->chain_row;}
        else if(page==CT_CHAIN_PAGE&&!s->bundle_edit)s->page=CT_SONG_PAGE;
        else if(page==CT_FILES_PAGE||page==CT_GUIDE_PAGE||page==CT_MIX_PAGE||page==CT_SONG_PAGE){s->page=CT_GLOBAL_PAGE;s->settings_cursor=CT_SET_TEMPO;s->settings_edit=0;}
    }
    s->cell_edit=s->selection=s->cursor_col=0;if(s->page!=page){s->scroll[s->page]=0;s->map_timer=26460;}
}
/* Retained entry point: knobs now operate within the page, never on the map. */
CT_AUDIO void ct_map_input(CtState *s,const CtInput *in){
    int delta=in->encoders[0]+(s->page==CT_GUIDE_PAGE?in->encoders[5]:0)+((s->page==CT_INST_PAGE&&!s->inst_page)||s->page==CT_FILES_PAGE?in->encoders[1]:0);if(!delta)return;unsigned page=s->page;
    if(page==CT_CHAIN_PAGE)return;
    if(ct_tracker_page(page)){
        unsigned count=ct_visible_rows(s->page,s->scope_enabled,s->help_enabled),rows=ct_grid_rows(s);
        uint16_t *first=&s->scroll[page];
        *first=(uint16_t)ct_grid_bound((int)*first+delta,0,rows>count?rows-count:0);
        uint8_t *cursor=page==CT_SONG_PAGE?&s->song_edit:&s->row;
        *cursor=(uint8_t)ct_grid_bound(*cursor,*first,*first+count-1);
        if(page==CT_SONG_PAGE)s->song_first=(uint8_t)*first;
        s->cell_edit=0;
    }else if(page==CT_INST_PAGE){s->inst_cursor=(uint8_t)ct_grid_bound(s->inst_cursor+delta,0,s->inst_page==1?3:ct_lsdj_rows((s->bundle_edit?s->preview.instrument[s->bundle_instrument]:s->project.instrument[s->instrument]).type,ct_lsdj_instrument(s)->profile)-1);}
    else if(page==CT_SYNTH_PAGE)ct_synth_move_row(s,delta);
    else if(page==CT_GUIDE_PAGE)s->guide_scroll=(uint16_t)ct_grid_bound(s->guide_scroll+delta,0,CT_GUIDE_LINES-1);
    else if(page==CT_GLOBAL_PAGE){s->settings_edit=0;unsigned count=(240-16-(s->help_enabled?14:0))/14,total=ct_settings_count();uint16_t *first=&s->scroll[page];*first=(uint16_t)ct_grid_bound(*first+delta,0,total>count?total-count:0);unsigned at=ct_settings_index(s->settings_cursor);s->settings_cursor=(uint8_t)ct_settings_row(ct_grid_bound(at,*first,*first+count-1));}
    else if(page==CT_LIBRARY_PAGE){ /* Browser owns all its row controls. */ }
    else if(page==CT_FILES_PAGE&&s->file_count){unsigned row=0;for(unsigned i=0;i<s->file_count;++i)if(s->files[i].slot==s->file_slot)row=i;
        row=(unsigned)ct_grid_bound((int)row+delta,0,s->file_count-1);s->file_slot=s->files[row].slot;}
    else s->scroll[page]=(uint16_t)ct_grid_bound((int)s->scroll[page]+delta,0,8);
}
/* Standalone ENV/LFO/SAVE act on release, including save/name dialogs.
 * In grids either key may start a clipboard chord.
 * There is no timing window: hold either key, add the other, release in any order. */
CT_AUDIO uint32_t ct_grid_gestures(CtState *s,const CtInput *in,uint32_t pressed){
    const uint32_t companions=(1U<<CT_ENV)|(1U<<CT_LFO)|(1U<<CT_SAVE);
    unsigned seq=!!(in->buttons&(1U<<CT_SEQ));
    unsigned context=!!s->name_dialog|((!!s->capture_dialog)<<1)|((!!s->save_dialog)<<2);
    unsigned busy=s->file_request||s->library_request||s->preferences_request;
    unsigned sel=!!(in->buttons&(1U<<CT_SCL)),grid=ct_tracker_page(s->page)&&!context&&!busy;
    /* EDIT: two complete short clicks on the same target. Never delete on
     * key-down, on a hold, after moving, or when participating in a chord. */
    if((pressed&(1U<<CT_EDIT))&&grid){s->edit_pending=1;s->edit_used=0;s->edit_page=s->page;s->edit_down_clock=s->clock_frames;}
    if(s->edit_pending){
        if(!grid||s->edit_page!=s->page||(in->buttons&~(1U<<CT_EDIT)))s->edit_used=1;
        for(unsigned e=0;e<7;++e)if(in->encoders[e])s->edit_used=1;
        pressed&=~(1U<<CT_EDIT);
        if(!(in->buttons&(1U<<CT_EDIT))){
            if(!s->edit_used&&(uint32_t)(s->clock_frames-s->edit_down_clock)<=13230U){
                CtGridBlock at=ct_grid_area(s);
                unsigned row=s->page==CT_SONG_PAGE?s->song_edit:s->row,col=s->page==CT_SONG_PAGE?s->track:s->cursor_col;
                unsigned twice=s->delete_valid&&s->delete_page==s->page&&s->delete_object==at.object&&
                    s->delete_bundle==at.bundle&&s->delete_row==row&&s->delete_col==col&&
                    (uint32_t)(s->clock_frames-s->delete_clock)<=13230U;
                if(twice||s->selection){pressed|=1U<<CT_EDIT;s->delete_valid=0;}
                else {s->delete_valid=1;s->delete_page=s->page;s->delete_object=at.object;
                    s->delete_bundle=at.bundle;s->delete_row=(uint8_t)row;s->delete_col=(uint8_t)col;s->delete_clock=s->clock_frames;}
            }else s->delete_valid=0;
            s->edit_pending=0;
        }
    }
    unsigned defer=!seq&&!(in->buttons&(1U<<CT_HOME))&&!busy;
    if(!defer||s->chord_page!=s->page||s->chord_context!=context)s->chord_pending=0;
    s->chord_consumed&=(uint16_t)in->buttons;
    if(defer){
        s->chord_page=s->page;s->chord_context=(uint8_t)context;s->chord_pending|=(uint16_t)(pressed&companions);
        /* An unrelated panel gesture cancels deferred standalone actions.
         * Held musical keys must not prevent quick-save or opening ENV. */
        if(pressed&~(companions|(1U<<CT_SCL)))s->chord_pending=0;
        for(unsigned e=0;e<7;++e)if(in->encoders[e])s->chord_pending=0;
    }
    if((pressed&(1U<<CT_SCL))&&grid&&!seq&&!(in->buttons&(1U<<CT_HOME))){
        s->sel_pending=1;s->sel_used=0;s->sel_page=s->page;
    }
    if(s->sel_pending){
        if(s->page!=s->sel_page||seq||(in->buttons&(1U<<CT_HOME)))s->sel_used=1;
        if(sel){
            pressed&=~(1U<<CT_SCL);
            uint32_t others=pressed&~(1U<<CT_SCL);
            if(others)s->sel_used=1;
            for(unsigned e=0;e<7;++e)if(in->encoders[e])s->sel_used=1;
            if(grid&&s->page==s->sel_page&&!seq&&!(in->buttons&(1U<<CT_HOME))){
                uint32_t chord=in->buttons&companions&~s->chord_consumed;
                if(chord&&ct_grid_rows(s)){
                    uint32_t button=chord&(1U<<CT_ENV)?1U<<CT_ENV:chord&(1U<<CT_LFO)?1U<<CT_LFO:1U<<CT_SAVE;
                    ct_grid_clip(s,button==(1U<<CT_ENV)?0:button==(1U<<CT_LFO)?1:2);
                    s->chord_consumed|=(uint16_t)chord;s->chord_pending&=(uint16_t)~chord;s->sel_used=1;
                }
            }
        }else {
            if(!s->sel_used&&grid&&ct_grid_rows(s)){
                s->cell_edit=0;s->selection^=1;
                s->anchor_row=s->page==CT_SONG_PAGE?s->song_edit:s->row;
                s->anchor_col=s->page==CT_SONG_PAGE?s->track:s->cursor_col;
            }
            s->sel_pending=0;
        }
    }
    if(defer){
        uint32_t released=s->chord_pending&~in->buttons;
        s->chord_pending&=(uint16_t)in->buttons;
        pressed=(pressed&~companions)|(released&~s->chord_consumed);
    }
    return pressed;
}
CT_AUDIO uint32_t ct_tracker_input(CtState *s,const CtInput *in,uint32_t pressed) {
    unsigned seq=!!(in->buttons&(1U<<CT_SEQ));uint32_t consumed=0;
    if(pressed&(1U<<CT_SEQ))s->seq_used=0;
    if(seq){
        consumed|=pressed&((1U<<CT_SEQ)|(1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP)|(1U<<CT_GLO)|(1U<<CT_EDIT)|(1U<<CT_SAVE)|(1U<<CT_REC)|(1U<<CT_PLAY)|(1U<<CT_SCL));
        if((pressed&~(1U<<CT_SEQ))||in->keys)s->seq_used=1;
        for(unsigned e=0;e<7;++e)if(in->encoders[e])s->seq_used=1;
        if(!s->bundle_edit&&(pressed&((1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP)))&&(s->page==CT_CHAIN_PAGE||s->page==CT_PHRASE_PAGE)){
            unsigned track=(unsigned)ct_grid_bound((int)s->track+((pressed&(1U<<CT_OCT_UP))?1:-1),0,CT_TRACKS-1);
            unsigned chain=CT_SONG_AT(&s->project,s->song_edit,track);
            unsigned phrase=chain<CT_CHAINS?CT_CHAIN_AT(&s->project,chain)[s->page==CT_CHAIN_PAGE?s->row:s->chain_row].phrase:CT_EMPTY;
            if(chain<CT_CHAINS&&(s->page==CT_CHAIN_PAGE||phrase<CT_PHRASES)){
                s->track=(uint8_t)track;s->chain=(uint8_t)chain;if(s->page==CT_PHRASE_PAGE)s->phrase=(uint8_t)phrase;
                s->cell_edit=s->selection=0;
                ct_nav_parent(s);
            }else s->notice=26;
        }
        if((pressed&((1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP)))&&(s->page==CT_INST_PAGE||s->page==CT_TABLE_PAGE))
            ct_editor_sibling(s,(pressed&(1U<<CT_OCT_UP))?1:-1);
        if((ct_tracker_page(s->page)||s->page==CT_GLOBAL_PAGE)&&ct_grid_rows(s)){
            if(s->page==CT_TABLE_PAGE&&in->encoders[3]){CtGridBlock b=ct_grid_area(s);CtInstrument *sound=ct_grid_sound(s,&b);sound->table_speed=(uint8_t)ct_grid_bound(sound->table_speed+in->encoders[3],1,24);ct_table_dirty(s,b.object);}
        }
        return consumed;
    }
    if(!ct_tracker_page(s->page)||in->buttons&(1U<<CT_HOME))return consumed;
    if((s->page==CT_CHAIN_PAGE||s->page==CT_PHRASE_PAGE)&&(in->buttons&(1U<<CT_EDIT))&&
       (pressed&((1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP)))){
        s->edit_used=1;s->tap_valid=s->delete_valid=0;
        ct_grid_sibling(s,(pressed&(1U<<CT_OCT_UP))?1:-1);
        return consumed|(pressed&((1U<<CT_OCT_DOWN)|(1U<<CT_OCT_UP)))|(1U<<CT_EDIT);
    }
    if(s->selection&&(pressed&((1U<<CT_ENV)|(1U<<CT_LFO)))){uint32_t b=pressed&((1U<<CT_ENV)|(1U<<CT_LFO));ct_grid_clip(s,(b&(1U<<CT_ENV))?0:1);consumed|=b;pressed&=~b;}
    if(pressed&(1U<<CT_SAVE)){
        if(s->grid_clipboard.valid)ct_grid_clip(s,s->paste_repeat?3:2);
        else if(s->page!=CT_TABLE_PAGE)ct_capture_begin(s);else s->notice=37;
        s->paste_repeat=0;
        consumed|=1U<<CT_SAVE;pressed&=~(1U<<CT_SAVE);
    }
    unsigned cols=ct_grid_columns(s->page),rows=ct_grid_rows(s);if(!rows)return consumed;
    uint8_t *row=s->page==CT_SONG_PAGE?&s->song_edit:&s->row,*col=s->page==CT_SONG_PAGE?&s->track:&s->cursor_col;
    if(*row>=rows)*row=(uint8_t)(rows-1);if(*col>=cols)*col=0;if(s->page==CT_PHRASE_PAGE&&*col>2)*col=2;
    /* Values are applied in this input event. There is no modal cell draft. */
    s->cell_edit=0;
    CtGridBlock area=ct_grid_area(s);
    unsigned bank=s->page==CT_TABLE_PAGE?3:s->page;
    if(s->page==CT_PHRASE_PAGE&&s->test_active&&s->cursor_col==1)s->cursor_col=in->encoders[1]<0?0:2;
    unsigned reference=!s->bundle_edit&&(s->page==CT_SONG_PAGE||(s->page==CT_CHAIN_PAGE&&!*col));
    unsigned clone_reference=reference||(s->bundle_edit&&s->page==CT_CHAIN_PAGE&&!*col)||(s->page==CT_PHRASE_PAGE&&(*col==1||(*col==2&&ct_grid_get(s,&area,*row,2)=='A')));
    int value_delta=in->encoders[4]+(s->page==CT_CHAIN_PAGE&&*col?in->encoders[3]:0)+(s->page==CT_CHAIN_PAGE?in->encoders[0]:s->page==CT_PHRASE_PAGE?in->encoders[2]+in->encoders[3]:0);
    unsigned change=s->page==CT_PHRASE_PAGE?(in->encoders[2]||in->encoders[3]||in->encoders[4]):value_delta!=0;
    unsigned tap=!!(pressed&(1U<<CT_GLO));
    if(s->selection&&(pressed&(1U<<CT_FX))){ct_grid_unique(s,&area,0);return consumed|(1U<<CT_FX);}
    if(tap&&s->page==CT_TABLE_PAGE&&*col>=2&&(ct_grid_get(s,&area,*row,*col)>>8)=='A'){
        unsigned twice=s->tap_valid&&s->tap_page==s->page&&s->tap_object==area.object&&s->tap_bundle==area.bundle&&s->tap_row==*row&&s->tap_col==*col&&(uint32_t)(s->clock_frames-s->tap_clock)<=13230U;
        if(twice){area.row=*row;area.col=*col;area.rows=area.cols=1;ct_grid_unique(s,&area,0);}
        else {s->tap_valid=1;s->tap_page=s->page;s->tap_object=area.object;s->tap_bundle=area.bundle;s->tap_row=*row;s->tap_col=*col;s->tap_clock=s->clock_frames;}
        return consumed|(1U<<CT_GLO);
    }
    if(pressed&(1U<<CT_EDIT)){
        ct_grid_clear(s,&area);s->selection=0;s->tap_valid=0;
    }else if(s->page==CT_TABLE_PAGE&&*col>=2&&(tap||in->encoders[2]||in->encoders[3]||in->encoders[4])){
        unsigned old=(unsigned)ct_grid_get(s,&area,*row,*col),cmd=old>>8,value=old&255;
        unsigned empty=!cmd;
        if(empty){cmd=s->last_command?s->last_command:'V';value=0;}
        if(!empty&&in->encoders[2])cmd=ct_command_at((unsigned)ct_grid_bound((int)ct_command_index(cmd)+in->encoders[2],0,18));
        if(empty)value=0;
        else if(cmd=='W'&&ct_grid_pulse(s,&area,*row))value=(unsigned)ct_grid_bound((int)(value&3)+in->encoders[3]+in->encoders[4],0,3);
        else if(cmd=='O')value=ct_output_bits(value)^((in->encoders[3]&1)?1:0)^((in->encoders[4]&1)?2:0);
        else value=((((value>>4)+in->encoders[3])&15)<<4)|(((value&15)+in->encoders[4])&15);
        if(cmd=='W'&&ct_grid_pulse(s,&area,*row))value&=3;
        if(cmd)s->last_command=(uint8_t)cmd;
        unsigned next=(cmd<<8)|value;
        if(next!=(unsigned)ct_grid_get(s,&area,*row,*col)){area.row=*row;area.col=*col;area.rows=area.cols=1;
            ct_grid_set(s,&area,*row,*col,(int)next);s->selection=0;}
        s->last_cell[3][*col]=(int16_t)next;s->last_valid[3]|=(uint8_t)(1U<<*col);
    }else if(tap||change){
        if(s->page==CT_PHRASE_PAGE&&*col==1&&ct_grid_get(s,&area,*row,0)>=CT_OFF)return consumed|(pressed&(1U<<CT_GLO));
        int value=ct_grid_get(s,&area,*row,*col),lo,hi,blank;
        ct_grid_limits(s,&area,*col,&lo,&hi,&blank);
        unsigned cmd=s->page==CT_PHRASE_PAGE&&*col==2;
        unsigned empty=value==CT_EMPTY||(cmd&&value==0);
        /* First turn repeats the last note/reference without applying its delta.
         * Later turns edit the inserted value with the normal knob mapping. */
        unsigned repeat=empty&&change&&(s->page==CT_SONG_PAGE||
            ((s->page==CT_CHAIN_PAGE||s->page==CT_PHRASE_PAGE)&&!*col))&&
            (s->last_valid[bank]&(1U<<*col))&&s->last_cell[bank][*col]>=lo&&s->last_cell[bank][*col]<=hi;
        unsigned twice=tap&&clone_reference&&s->tap_valid&&s->tap_page==s->page&&
            s->tap_object==area.object&&s->tap_bundle==area.bundle&&s->tap_row==*row&&s->tap_col==*col&&
            (uint32_t)(s->clock_frames-s->tap_clock)<=13230U;
        if(twice){
            if(!s->tap_was_empty||(s->page==CT_SONG_PAGE&&s->tap_was_empty==1)){area.row=*row;area.col=*col;area.rows=area.cols=1;ct_grid_unique(s,&area,0);}
            else if(s->tap_was_empty==1&&reference){ct_grid_set(s,&area,*row,*col,CT_EMPTY);unsigned free=ct_free_block(&s->project,s->page==CT_CHAIN_PAGE);ct_grid_set(s,&area,*row,*col,free==CT_EMPTY?value:(int)free);if(s->page==CT_SONG_PAGE)ct_song_length(&s->project);if(free==CT_EMPTY)s->notice=16;}
            if(!s->clone_request){ct_grid_remember(s,bank,*col,ct_grid_get(s,&area,*row,*col));}
            s->tap_valid=0;
        }else{
            s->tap_valid=0;unsigned allocated_reference=0;
            if(empty){
                if(cmd)value=s->last_command?s->last_command:'V';
                else if((tap||repeat)&&(s->last_valid[bank]&(1U<<*col)))value=s->last_cell[bank][*col];
                else if(reference){value=(int)ct_free_block(&s->project,s->page==CT_CHAIN_PAGE);allocated_reference=1;}
                else value=s->page==CT_PHRASE_PAGE&&!*col?60:0;
                if(value==CT_EMPTY){s->notice=16;return pressed&(1U<<CT_GLO);}
            }
            if(s->page==CT_PHRASE_PAGE&&!*col&&value==CT_OFF)value=-1;
            s->edit_value=(int16_t)value;
            if(cmd){
                s->edit_command=(uint8_t)value;
                s->edit_byte=empty?0:(uint8_t)((ct_grid_get(s,&area,*row,3)<<4)|ct_grid_get(s,&area,*row,4));
                if(!empty&&in->encoders[2])s->edit_command=(uint8_t)ct_command_at((unsigned)ct_grid_bound((int)ct_command_index(s->edit_command)+in->encoders[2],0,18));
                unsigned high=(unsigned)((s->edit_byte>>4)+in->encoders[3])&15;
                unsigned low=(unsigned)((s->edit_byte&15)+in->encoders[4])&15;
                if(empty)s->edit_byte=0;
                else if(s->edit_command=='W'&&ct_grid_pulse(s,&area,*row))s->edit_byte=(uint8_t)ct_grid_bound((s->edit_byte&3)+in->encoders[3]+in->encoders[4],0,3);
                else if(s->edit_command=='O')s->edit_byte=(uint8_t)(ct_output_bits(s->edit_byte)^((in->encoders[3]&1)?1:0)^((in->encoders[4]&1)?2:0));
                else s->edit_byte=(uint8_t)(((high<<4)|low));
                if(s->edit_command=='W'&&ct_grid_pulse(s,&area,*row))s->edit_byte&=3;
                if(s->edit_command)s->last_command=s->edit_command;
            }else if(change&&!repeat&&s->page==CT_PHRASE_PAGE&&!*col){
                int note=ct_grid_bound((value<0?60:value)+in->encoders[2],0,127);
                int pitch=((note%12+in->encoders[3])%12+12)%12;
                int octave=ct_grid_bound(note/12+in->encoders[4],0,10);
                s->edit_value=(int16_t)ct_grid_bound(octave*12+pitch,0,127);
            }else if(change&&s->page==CT_CHAIN_PAGE&&*col){unsigned byte=(uint8_t)value;byte=((((byte>>4)+in->encoders[3])&15)<<4)|(((byte&15)+in->encoders[4])&15);s->edit_value=(int16_t)ct_grid_bound((int8_t)byte+in->encoders[0],lo,hi);}
            else if(change&&!repeat)s->edit_value=(int16_t)ct_grid_bound(value+value_delta,lo,hi);
            unsigned differs=cmd?(s->edit_command!=ct_grid_get(s,&area,*row,2)||s->edit_byte!=((ct_grid_get(s,&area,*row,3)<<4)|ct_grid_get(s,&area,*row,4))):
                s->edit_value!=ct_grid_get(s,&area,*row,*col);
            if(differs){s->selection=0;ct_grid_commit(s,&area,*row,*col);}
            unsigned end=cmd?5:*col+1;
            for(unsigned c=*col;c<end;++c)ct_grid_remember(s,bank,c,ct_grid_get(s,&area,*row,c));
            if(tap&&clone_reference){s->tap_was_empty=(uint8_t)(empty?(allocated_reference?2:1):0);s->tap_valid=1;s->tap_page=s->page;s->tap_object=area.object;
                s->tap_bundle=area.bundle;s->tap_row=*row;s->tap_col=*col;s->tap_clock=s->clock_frames;}
        }
    }
    if(tap&&s->page==CT_PHRASE_PAGE&&!*col){
        const CtStep *step=s->bundle_edit?&s->preview.phrase[s->bundle_phrase][*row]:&s->project.phrase[s->phrase][*row];
        if(step->note<CT_OFF)ct_audition_step(s,step,s->bundle_edit);
    }
    consumed|=pressed&((1U<<CT_GLO)|(1U<<CT_EDIT)|(1U<<CT_SCL));
    if(s->page==CT_PHRASE_PAGE&&s->test_active){int at=*col==2?1:0;*col=ct_grid_bound(at+in->encoders[1],0,1)?2:0;}
    else *col=(uint8_t)ct_grid_bound(*col+in->encoders[1],0,s->page==CT_PHRASE_PAGE?2:cols-1);
    *row=(uint8_t)ct_grid_bound(*row+in->encoders[5],0,rows-1);
    return consumed;
}
CT_AUDIO unsigned ct_scope_visible(unsigned page,unsigned enabled){return enabled&&page==CT_SONG_PAGE;}
CT_AUDIO unsigned ct_visible_rows(unsigned page,unsigned wave,unsigned help){
    unsigned first=(ct_scope_visible(page,wave)?20:0)+(page==CT_SONG_PAGE?11:26);
    unsigned n=(240-first-(help?14:0))/CT_GRID_PITCH;return n>16?16:n;
}
CT_AUDIO void ct_tracker_follow(CtState *s){
    if(s->page==CT_LIBRARY_PAGE||(s->page==CT_LIVE_PAGE&&s->arp_source==CT_ARP_PRESET)){
        unsigned flat=s->page==CT_LIVE_PAGE,body=flat?43:16,count=(240-(s->help_enabled?14:0)-body)/15;
        CtPortal portals[25];unsigned added=s->browser_expanded?ct_preset_portals(&s->preview,portals):0;
        unsigned total=(flat?ct_filtered_count(s,0):ct_browser_count(s))+added;
        unsigned row=(flat?s->arp_preset_row:s->browser_row)+s->browser_child;uint16_t *first=&s->scroll[s->page];
        if(row<*first)*first=(uint16_t)row;else if(row>=*first+count)*first=(uint16_t)(row-count+1);
        if(*first>(total>count?total-count:0))*first=(uint16_t)(total>count?total-count:0);return;
    }
    if(!ct_tracker_page(s->page))return;
    unsigned count=ct_visible_rows(s->page,s->scope_enabled,s->help_enabled),rows=ct_grid_rows(s),row=s->page==CT_SONG_PAGE?s->song_edit:s->row;
    uint16_t *first=&s->scroll[s->page];
    if(row<*first)*first=(uint16_t)row;else if(row>=*first+count)*first=(uint16_t)(row-count+1);
    if(*first>(rows>count?rows-count:0))*first=(uint16_t)(rows>count?rows-count:0);
    if(s->page==CT_SONG_PAGE)s->song_first=(uint8_t)*first;
}
void ct_tracker_view(const CtState *s,CtView *v){
    v->help_enabled=s->help_enabled;v->help_phase=(uint16_t)(s->clock_frames/4410U); /* Pixels: 10px/s. */
    v->cursor_col=s->page==CT_SONG_PAGE?s->track:s->cursor_col;v->cell_edit=s->cell_edit;
    v->selection=s->selection;v->anchor_row=s->anchor_row;v->anchor_col=s->anchor_col;
    unsigned row=s->page==CT_SONG_PAGE?s->song_edit:s->row;
    /* Fixed text size; every grid has a manually controlled viewport. */
    v->visible_rows=(uint8_t)ct_visible_rows(s->page,s->scope_enabled,s->help_enabled);
    v->first_row=(uint8_t)s->scroll[s->page];
    for(unsigned r=0;r<16;++r)for(unsigned c=0;c<CT_TRACKS;++c)v->song[r][c]=v->first_row+r<CT_SONG?CT_SONG_AT(&s->project,v->first_row+r,c):CT_EMPTY;
    if(!s->cell_edit)return;
    unsigned col=v->cursor_col;int value=s->edit_value;
    if(s->page==CT_PHRASE_PAGE&&col>=2){v->steps[row].fx=s->edit_command;v->steps[row].value=s->edit_byte;return;}
    if(s->page==CT_SONG_PAGE)v->song[row-v->first_row][col]=(uint8_t)value;
    else if(s->page==CT_CHAIN_PAGE){if(col)v->links[row].transpose=(int8_t)value;else v->links[row].phrase=(uint8_t)value;}
    else if(s->page==CT_PHRASE_PAGE){if(col<3)((uint8_t *)&v->steps[row])[col]=(uint8_t)(!col&&value<0?CT_OFF:value);
        else if(col==3)v->steps[row].value=(uint8_t)((v->steps[row].value&15)|(value<<4));
        else v->steps[row].value=(uint8_t)((v->steps[row].value&240)|value);
        if(col==1){const CtInstrument *in=s->bundle_edit?&s->preview.instrument[value]:&s->project.instrument[value];for(unsigned c=0;c<7;++c)v->step_names[row][c]=in->name[c];}}
    else if(s->page==CT_TABLE_PAGE){CtLsdjTableRow *t=&v->lsdj_table.row[row];if(!col)t->vol=(uint8_t)value;else if(col==1)t->tsp=(uint8_t)value;else {t->command[col-2]=(uint8_t)(value>>8);t->value[col-2]=(uint8_t)value;}}
}
