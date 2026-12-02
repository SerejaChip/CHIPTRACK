/* Browser navigation uses cached metadata only; Flash is read by the control task. */
#include "chip.h"
#include <string.h>
CT_AUDIO unsigned ct_category(unsigned category){return category==CT_CAT_PLUCK?CT_CAT_LEAD:category;}
CT_AUDIO unsigned ct_category_order(unsigned position){
    /* Display order is independent of persisted category IDs. */
    static const uint8_t order[CT_FOLDERS] CT_DATA={CT_CAT_LEAD,CT_CAT_ARP,CT_CAT_BASS,CT_CAT_FX,CT_CAT_DRUMS};
    return order[position<CT_FOLDERS?position:0];
}
CT_AUDIO unsigned ct_browser_first(const CtState *s,unsigned category){
    for(unsigned i=0;i<s->library_count;++i)if(ct_category(s->library[i].category)==ct_category(category))return i;
    return CT_EMPTY;
}
CT_AUDIO unsigned ct_browser_count(const CtState *s){
    unsigned n=CT_FOLDERS+3;
    for(unsigned i=0;i<s->library_count;++i){unsigned bit=1U<<ct_category(s->library[i].category);
        if(s->browser_open&bit)++n;}return n;
}
CT_AUDIO unsigned ct_browser_item(const CtState *s,unsigned row,unsigned *category){
    return ct_browser_tree_item(s->library,s->library_count,s->browser_open,row,category);
}
CT_AUDIO unsigned ct_browser_tree_item(const CtLibraryEntry *library,unsigned count,unsigned open,unsigned row,unsigned *category){
    unsigned at=0;
    for(unsigned position=0;position<CT_FOLDERS;++position){unsigned c=ct_category_order(position);
        if(at++==row){*category=c;return CT_EMPTY;}
        if(c==CT_CAT_ARP){
            if(at++==row){*category=c;return CT_BROWSER_TONAL_MAJ;}
            if(at++==row){*category=c;return CT_BROWSER_TONAL_MIN;}
        }
        if(open&(1U<<c))for(unsigned i=0;i<count;++i)if(ct_category(library[i].category)==c){
            if(at++==row){*category=c;return i;}}
    }*category=CT_EMPTY;
    return row==at?CT_BROWSER_CREATE:CT_EMPTY;
}
CT_AUDIO void ct_browser_folder(CtState *s,unsigned expanded){
    unsigned category=0;ct_browser_item(s,s->browser_row,&category);
    if(category>=CT_CATEGORIES)return;
    unsigned bit=1U<<category;
    if(expanded){s->browser_open|=(uint8_t)bit;return;}
    /* Collapse to this category's own header before row indices change. */
    while(s->browser_row&&ct_browser_item(s,s->browser_row,&category)!=CT_EMPTY)--s->browser_row;
    s->browser_open&=(uint8_t)~bit;
}
static CT_AUDIO void browser_focus(CtState *s,unsigned item){
    if(item<s->library_count)s->browser_open|=(uint8_t)(1U<<s->library[item].category);
    for(unsigned r=0;r<ct_browser_count(s);++r){unsigned c;if(ct_browser_item(s,r,&c)==item){s->browser_row=(uint8_t)r;return;}}
}
CT_AUDIO void ct_browser_select(CtState *s,unsigned item,unsigned request){
    if(item!=s->browser_target){s->capture_ready=0;s->preset_failed=0;s->browser_expanded=s->browser_child=0;}
    s->arp_recalling=0;
    s->browser_arp=s->page==CT_LIVE_PAGE?s->arp_source+1:(item<s->library_count&&s->library[item].category==CT_CAT_ARP?CT_ARP_PRESET+1:0);
    if(request==7){s->arp_active=s->browser_arp!=0;s->arp_source=s->browser_arp?s->browser_arp-1:0;}
    if(request==7&&!s->browser_arp){s->arp_active=s->arp_source=0;
        if(item<s->library_count&&ct_category(s->library[item].category)==CT_CAT_LEAD)s->last_lead=(uint8_t)item;}
    s->browser_target=(uint8_t)item;s->preset_timer=132300;++s->preset_generation;
    if(item==s->browser_loaded&&request!=8&&
       !((item==CT_BROWSER_TONAL_MAJ||item==CT_BROWSER_TONAL_MIN)&&s->arp_source!=CT_ARP_TONAL)){s->preset_pending=0;if(request==7){s->audition_direct=0;s->quick_preset=s->browser_audition=1;s->bundle_edit=0;}return;}
    /* Browsing selects the sound immediately. The owner removed the factory
     * and draft-replacement prompts; never leave a silent candidate latched. */
    if(request==5&&s->preview_dirty){s->preset_pending=5;return;}
    s->preset_pending=0;s->library_request=(uint8_t)request;
}
CT_AUDIO void ct_browser_expire(CtState *s){
    s->preset_timer=0;
    if(s->browser_temporary&&s->page==CT_LIBRARY_PAGE){
        s->page=s->browser_return_page;
        /* Returning to a sound editor must edit the sound just selected. SONG
         * and PHRASE keep their project destination for recording the preview. */
        if(s->preview_valid&&(s->page==CT_INST_PAGE||s->page==CT_TABLE_PAGE||s->page==CT_SYNTH_PAGE)){
            s->bundle_edit=1;s->bundle_instrument=0;
        }
    }
    s->browser_temporary=0;
}
CT_AUDIO unsigned ct_filtered_count(const CtState *s,unsigned live){unsigned n=0;for(unsigned i=0;i<s->library_count;++i){unsigned c=s->library[i].category;if(!s->library[i].incomplete&&(live?(c==CT_CAT_LEAD||c==CT_CAT_PLUCK):c==CT_CAT_ARP))++n;}return n;}
CT_AUDIO unsigned ct_filtered_item(const CtState *s,unsigned live,unsigned row){for(unsigned i=0;i<s->library_count;++i){unsigned c=s->library[i].category;if(!s->library[i].incomplete&&(live?(c==CT_CAT_LEAD||c==CT_CAT_PLUCK):c==CT_CAT_ARP)){if(!row--)return i;}}return CT_EMPTY;}
CT_AUDIO void ct_browser_close(CtState *s){
    if(s->browser_temporary){s->page=s->browser_return_page;s->nav_restored=1;}
    else if(!ct_nav_back(s))s->page=CT_SONG_PAGE;
    s->browser_temporary=0;s->preset_timer=0;s->selection=s->browser_child=0;
    s->bundle_edit=s->preview_valid&&(s->page==CT_INST_PAGE||s->page==CT_TABLE_PAGE||s->page==CT_SYNTH_PAGE);
    if(s->bundle_edit)s->bundle_instrument=0;
}
CT_AUDIO void ct_arp_button(CtState *s,unsigned toggle){
    unsigned lead=s->last_lead;
    if(lead>=s->library_count||ct_category(s->library[lead].category)!=CT_CAT_LEAD)lead=ct_filtered_item(s,1,0);
    if(toggle){
        unsigned active=s->arp_active;
        if(active){s->arp_recall_source=s->arp_source;s->arp_recall_target=s->browser_loaded;}
        ct_panic(s);s->bundle_edit=0;s->live_mode=CT_ARP;s->arp_active=!active;
        s->arp_source=active?0:s->arp_recall_source;
        unsigned item=active?lead:s->arp_recall_target;
        if(item>=s->library_count&&item!=CT_BROWSER_TONAL_MAJ&&item!=CT_BROWSER_TONAL_MIN)item=s->arp_source==CT_ARP_PRESET?ct_filtered_item(s,0,s->arp_preset_row):lead;
        ct_browser_select(s,item,7);s->arp_active=!active;s->arp_source=active?0:s->arp_recall_source;s->browser_arp=active?0:s->arp_source+1;s->arp_recalling=!active;
        return;
    }
    if(s->page==CT_LIVE_PAGE){
        if(s->arp_source==CT_ARP_PRESET){ct_browser_close(s);return;}
        if(s->arp_source==CT_ARP_LIVE){ct_tonal_enable(s,1);s->browser_expanded=s->browser_child=0;return;}
        ct_panic(s);s->arp_source=CT_ARP_PRESET;s->arp_active=1;s->bundle_edit=0;
        s->browser_expanded=s->browser_child=0;ct_browser_select(s,ct_filtered_item(s,0,s->arp_preset_row),7);return;
    }
    ct_env_dismiss(s);
    if(!s->arp_active&&s->browser_loaded<s->library_count&&ct_category(s->library[s->browser_loaded].category)==CT_CAT_LEAD)lead=s->last_lead=s->browser_loaded;
    ct_nav_push(s);ct_panic(s);s->browser_temporary=0;s->page=CT_LIVE_PAGE;s->live_mode=CT_ARP;s->arp_source=CT_ARP_LIVE;s->arp_active=1;
    s->browser_expanded=s->browser_child=s->bundle_edit=0;s->audition_direct=0;
    ct_browser_select(s,lead,7);
}
CT_AUDIO void ct_capture_begin(CtState *s){
    s->capture_ready=0;
    unsigned local=s->bundle_edit,phrase=local?s->bundle_phrase:s->phrase;
    unsigned chain=s->page==CT_SONG_PAGE?CT_SONG_AT(&s->project,s->song_edit,s->track):s->chain;
    if(s->page==CT_SONG_PAGE&&chain>=CT_CHAINS){s->notice=26;return;}
    if(s->page==CT_CHAIN_PAGE||s->page==CT_SONG_PAGE){
        if(local){if(s->row>=s->preview.chain_length){s->notice=26;return;}phrase=s->preview.chain[s->row].phrase;}
        else phrase=CT_CHAIN_AT(&s->project,chain)[s->page==CT_CHAIN_PAGE?s->row:0].phrase;
        if(phrase>=(local?s->preview.phrase_count:CT_PHRASES)){s->notice=26;return;}
    }
    if(local)s->bundle_phrase=(uint8_t)phrase;else {s->phrase=(uint8_t)phrase;s->chain=(uint8_t)chain;}
    if(s->page!=CT_INST_PAGE){const CtStep *steps=local?s->preview.phrase[phrase]:s->project.phrase[phrase];
        for(unsigned r=0;r<16;++r)if(steps[r].note<CT_OFF&&steps[r].instrument<(local?s->preview.instrument_count:32)){
            if(local)s->bundle_instrument=steps[r].instrument;else s->instrument=steps[r].instrument;break;}}
    unsigned id=local?128+s->bundle_instrument:s->instrument;
    s->capture_mask=CT_KEEP_OSC|CT_KEEP_WAVE;
    if(s->page!=CT_INST_PAGE||(ct_table_id(s,id)!=CT_EMPTY&&ct_lsdj_instrument(s)->table_mode))s->capture_mask|=CT_KEEP_TABLE;
    if(s->page!=CT_INST_PAGE)s->capture_mask|=CT_KEEP_PHRASE;
    if(s->page==CT_SONG_PAGE)s->capture_mask|=CT_KEEP_CHAIN;
    s->capture_cursor=0;s->capture_root=local?s->preview.root:60;s->capture_dialog=1;s->selection=0;
}
CT_AUDIO void ct_browser_editor(CtState *s){
    ct_env_dismiss(s);
    if(s->page!=CT_LIBRARY_PAGE)ct_nav_push(s);s->page=CT_LIBRARY_PAGE;s->browser_temporary=0;s->preset_timer=0;s->bundle_edit=0;s->selection=0;s->browser_expanded=0;s->browser_child=0;browser_focus(s,s->browser_loaded);
}
CT_AUDIO void ct_browser_open(CtState *s){
    unsigned category=0,item=s->page==CT_LIVE_PAGE?ct_filtered_item(s,0,s->arp_preset_row):ct_browser_item(s,s->browser_row,&category);
    if(item==CT_EMPTY){ct_browser_folder(s,!(s->browser_open&(1U<<category)));return;}
    if(item==CT_BROWSER_CREATE){ct_browser_select(s,item,8);return;}
    if(item==CT_BROWSER_TONAL_MAJ||item==CT_BROWSER_TONAL_MIN){ct_nav_push(s);s->page=CT_LIVE_PAGE;s->live_mode=CT_ARP;ct_browser_select(s,item,7);return;}
    if(item!=s->browser_loaded){ct_browser_select(s,item,7);return;}
    if(!s->preview_valid)return;
    CtPortal portals[25];unsigned count=ct_preset_portals(&s->preview,portals);
    if(!s->browser_child){s->browser_expanded^=1;return;}
    CtPortal dest=portals[(s->browser_child-1)%count];
    ct_nav_push(s);s->table_browse=0;s->bundle_edit=1;s->quick_preset=s->browser_audition=0;s->bundle_instrument=dest.instrument;s->inst_cursor=s->inst_page=s->row=s->cursor_col=0;s->test_active=0;
    if(!dest.kind){if(!s->preview.phrase_count){ct_test_phrase(s);s->test_active=0;}else {s->bundle_phrase=s->preview.chain[0].phrase;s->page=CT_PHRASE_PAGE;}}
    else {s->page=dest.kind==1?CT_INST_PAGE:dest.kind==2?CT_TABLE_PAGE:CT_SYNTH_PAGE;ct_select_instrument(s);}
}
CT_AUDIO void ct_browser_input(CtState *s,const CtInput *in,uint32_t *pressed){
    if(s->page==CT_LIVE_PAGE&&s->arp_source!=CT_ARP_TONAL){
        unsigned live=s->arp_source==CT_ARP_LIVE,count=ct_filtered_count(s,live);if(!count)return;
        int delta=in->encoders[6]+(!live?(in->encoders[0]+in->encoders[1]+in->encoders[5]):0),at=0;
        if(live){for(unsigned i=0;i<count;++i)if(ct_filtered_item(s,1,i)==s->browser_loaded)at=(int)i;}else at=s->arp_preset_row;
        if(!live&&delta&&s->browser_expanded&&!in->encoders[6]){
            CtPortal portals[25];unsigned n=ct_preset_portals(&s->preview,portals);int child=s->browser_child+delta;
            if(child>=0&&child<=(int)n){s->browser_child=(uint8_t)child;delta=0;}
            else {delta=child<0?-1:1;s->browser_expanded=s->browser_child=0;}
        }
        if(delta){at=(at+delta)%(int)count;if(at<0)at+=count;if(!live)s->arp_preset_row=(uint8_t)at;
            s->browser_expanded=s->browser_child=0;ct_browser_select(s,ct_filtered_item(s,live,at),7);s->preset_timer=0;}
        if(!live&&(*pressed&(1U<<CT_EDIT))){if(s->preview_valid){s->browser_expanded^=1;s->browser_child=0;}*pressed&=~(1U<<CT_EDIT);}
        if(!live&&(*pressed&(1U<<CT_GLO))){
            if(s->browser_child)ct_browser_open(s);
            else {ct_browser_select(s,ct_filtered_item(s,0,s->arp_preset_row),7);ct_browser_close(s);}
            *pressed&=~(1U<<CT_GLO);
        }return;
    }
    int delta=in->encoders[6]+(s->page==CT_LIBRARY_PAGE?in->encoders[0]+in->encoders[1]+in->encoders[5]:0);unsigned opened=0;
    if(in->encoders[6]&&s->page!=CT_LIBRARY_PAGE){ct_env_dismiss(s);s->browser_return_page=s->page;s->browser_temporary=1;s->page=CT_LIBRARY_PAGE;s->bundle_edit=0;s->cell_edit=s->selection=0;s->browser_expanded=s->browser_child=0;opened=1;browser_focus(s,s->browser_loaded);}
    if(s->preset_pending){if(*pressed&(1U<<CT_EDIT)){s->library_request=s->preset_pending;s->preset_pending=0;*pressed&=~(1U<<CT_EDIT);}else if(*pressed&((1U<<CT_GLO)|(1U<<CT_FX))){s->preset_pending=0;*pressed&=~((1U<<CT_GLO)|(1U<<CT_FX));return;}}
    if(s->page!=CT_LIBRARY_PAGE)return;
    unsigned count=ct_browser_count(s),category=0;
    if(delta){
        if(s->browser_expanded&&!in->encoders[6]){CtPortal portals[25];unsigned children=ct_preset_portals(&s->preview,portals);int child=(int)s->browser_child+delta;
            if(child>=0&&child<=(int)children){s->browser_child=(uint8_t)child;delta=0;}else {delta=child<0?-1:1;s->browser_expanded=s->browser_child=0;}}
        else if(in->encoders[6])s->browser_expanded=s->browser_child=0;
        if(delta){int direction=delta<0?-1:1,steps=delta<0?-delta:delta;
            while(steps--)for(unsigned checked=0;checked<count;++checked){s->browser_row=(uint8_t)(((int)s->browser_row+direction+(int)count)%(int)count);unsigned item=ct_browser_item(s,s->browser_row,&category);
                if(item==CT_EMPTY&&(s->browser_open&(1U<<category)))continue;if(item<s->library_count&&s->library[item].incomplete)continue;break;}
            s->preset_timer=s->browser_temporary?132300:0;++s->preset_generation;}
    }
    unsigned item=ct_browser_item(s,s->browser_row,&category);
    if((item==CT_BROWSER_TONAL_MAJ||item==CT_BROWSER_TONAL_MIN)&&(*pressed&(1U<<CT_EDIT))){ct_browser_open(s);*pressed&=~(1U<<CT_EDIT);return;}
    if(*pressed&(1U<<CT_GLO)){
        if(item<s->library_count&&!s->browser_child){s->arp_active=s->arp_source=0;ct_browser_select(s,item,7);ct_browser_close(s);}
        else ct_browser_open(s);
        *pressed&=~(1U<<CT_GLO);return;
    }
    if(item==CT_BROWSER_CREATE){s->browser_target=item;if(*pressed&(1U<<CT_EDIT)){ct_browser_select(s,item,8);*pressed&=~(1U<<CT_EDIT);}return;}
    if(!delta&&!opened)return;if(item==CT_EMPTY)item=ct_browser_first(s,category);if(item!=CT_EMPTY)ct_browser_select(s,item,7);
}

/* A complete new preset starts with one voice and its own empty TABLE. */
void ct_preset_init(CtPreset *b){
    memset(b,0,sizeof *b);b->event_format=1;b->components=7;b->root=60;b->instrument_count=b->table_count=1;
    memcpy(b->name,"NEW SOUND",9);CtInstrument *p=&b->instrument[0];memcpy(p->name,b->name,12);
    p->duty=2;p->volume=15;p->decay=14;p->sustain=9;p->release=8;p->pan=7;p->noise_nr42=0xf2;
    p->table_length=p->table_speed=p->motif_ticks=1;p->motif_length=16;
    for(unsigned r=0;r<16;++r){p->table[r].volume=15;p->motif[r].offset=CT_MOTIF_EMPTY;}
    for(unsigned w=0;w<4;++w)for(unsigned n=0;n<32;++n)p->wave[w][n]=(uint8_t)(n<16?n:31-n);
    ct_lsdj_defaults(&b->lsdj_instrument[0],p);b->lsdj_instrument[0].table_mode=1;b->table_ref[0]=CT_EMPTY;
    b->lsdj_table[0].enabled=1;
}
void ct_browser_commit(CtState *s,const CtPreset *preset,unsigned target,unsigned request){
    if(s->page==CT_LIVE_PAGE&&!s->browser_arp)s->browser_arp=s->arp_source+1;
    if(!s->preview_valid||target!=s->browser_loaded||request==8){s->record_map.valid=0;s->factory_edit_granted=0;}
    unsigned hot=s->arp_active&&s->arp_source==CT_ARP_LIVE&&s->browser_arp==CT_ARP_LIVE+1&&request==7;
    uint8_t held[32],count=s->held_count[CT_ARP];memcpy(held,s->held[CT_ARP],count);unsigned source=s->browser_arp?s->browser_arp-1:0;
    s->factory_edit_dialog=0;s->capture_instruments=s->capture_tables=0;
    s->tonal_dialog=0;
    if(s->loop_bundle&&s->playing)ct_transport(s,0);
    for(unsigned v=0;v<CT_VOICES;++v)if(s->voice[v].instrument&128)s->voice[v].active=0;
    if(!hot){s->held_count[CT_ARP]=0;s->tonal_count=0;memset(s->arp_pressed,0,sizeof s->arp_pressed);
    for(unsigned k=0;k<27;++k)if(s->key_voice[k]==CT_ARP){s->key_note[k]=CT_EMPTY;s->blocked_keys|=1U<<k;}
    }
    s->audition_direct=0;
    s->test_active=0;memset(s->test_preview,CT_EMPTY,sizeof s->test_preview);
    s->preview=*preset;s->preview_valid=1;s->preview_dirty=request==8;s->quick_preset=1;
    s->bundle_edit=request!=7;s->bundle_instrument=s->bundle_phrase=0;
    s->browser_loaded=s->browser_target=(uint8_t)target;s->browser_audition=request!=8;s->preset_pending=s->preset_failed=0;s->arp_source=(uint8_t)source;s->arp_active=s->browser_arp!=0;
    if(!s->arp_active&&target<s->library_count&&ct_category(s->library[target].category)==CT_CAT_LEAD)s->last_lead=(uint8_t)target;
    if(target==CT_BROWSER_TONAL_MAJ||target==CT_BROWSER_TONAL_MIN){
        if(!s->arp_recalling)s->tonal=(CtTonal){0,target==CT_BROWSER_TONAL_MIN,target==CT_BROWSER_TONAL_MIN?CT_TONAL_HARMONIC:CT_TONAL_NATURAL,0,4};
        s->tonal_root=s->tonal.key;if(!s->arp_recalling)s->tonal_grid=0;s->parameter_focus=2;ct_tonal_enable(s,0);
    }
    s->arp_recalling=0;
    if(hot&&count){s->held_count[CT_ARP]=0;for(unsigned i=0;i<count;++i)ct_live(s,CT_ARP,held[i],1);}
    if(request==8){s->page=CT_INST_PAGE;s->inst_cursor=s->inst_page=0;s->quick_preset=0;s->library_slot=CT_EMPTY;}
}

#include "user_bank.inc"
#include "device_leads.inc"
#ifdef CT_PUBLIC_ASSETS
#include "public_kit_presets.inc"
#else
#include "local_kit_bank.inc"
#endif
void ct_user_library(CtState *s){
    s->library_count=0;
    for(unsigned i=0;i<CT_RECIPE_PRESETS;++i){if(!user_entries[i].name[0])continue;CtLibraryEntry *e=&s->library[s->library_count++];
        memset(e,0,sizeof *e);unsigned n=(unsigned)strlen(user_entries[i].name);if(n>sizeof e->name)n=sizeof e->name;
        memcpy(e->name,user_entries[i].name,n);e->category=(uint8_t)ct_category(user_entries[i].category);e->source=(uint8_t)i;e->incomplete=!user_entries[i].size;}
    for(unsigned i=0;i<3;++i){CtLibraryEntry *e=&s->library[s->library_count++];memset(e,0,sizeof *e);strcpy(e->name,device_leads[i].name);e->source=device_leads[i].source;e->category=CT_CAT_LEAD;}
    /* ROM kit source IDs remain loadable from INSTR, outside PRESETS. */
}
/* ROM kits remain available in INSTR, independent of the quick preset bank. */
CT_AUDIO void ct_kit_select(CtState *s,int delta){
    const CtInstrument *in=s->bundle_edit?&s->preview.instrument[s->bundle_instrument]:&s->project.instrument[s->instrument];
    int count=(int)(sizeof kit_entries/sizeof *kit_entries),at=delta>0?-1:0;
    for(int i=0;i<count;++i)if(!strncmp(in->name,kit_entries[i].name,12)){at=i;break;}
    at=(at+delta)%count;if(at<0)at+=count;
    s->kit_index=(uint8_t)at;s->library_request=13;
}
int ct_kit_read(unsigned index,CtPreset *out){
    return index<sizeof kit_entries/sizeof *kit_entries?ct_user_preset(kit_entries[index].source,out):1;
}
int ct_kit_apply(CtState *s,const CtPreset *kit){
    unsigned local=s->bundle_edit,id=local?s->bundle_instrument:s->instrument;
    CtInstrument *sounds=local?s->preview.instrument:s->project.instrument;
    unsigned count=local?s->preview.instrument_count:CT_INSTRUMENTS,used=0;
    unsigned sample_mask=ct_kit_sample_mask(&kit->instrument[0],&kit->lsdj_instrument[0]);
    unsigned slot=sounds[id].sample_slot,source=0;
    if(sample_mask){
        /* The KIT picker supplies either a bank reference or one PCM sound. */
        if(sample_mask&(sample_mask-1))return 1;
        while(!(sample_mask&(1U<<source)))++source;
        if(source>=kit->sample_count)return 1;
        for(unsigned i=0;i<count;++i)if(i!=id)used|=ct_kit_sample_mask(&sounds[i],local?&s->preview.lsdj_instrument[i]:&s->project.lsdj_instrument[i]);
        if(slot>=CT_SAMPLES||(used&(1U<<slot))){for(slot=0;slot<CT_SAMPLES&&(used&(1U<<slot));++slot);}
        if(slot==CT_SAMPLES)return 2; /* Keep other instruments and samples intact. */
    }
    CtLsdjInstrument *native=local?s->preview.lsdj_instrument:s->project.lsdj_instrument;
    CtInstrument next=kit->instrument[0];ct_table_copy(&next,&sounds[id]);sounds[id]=next;
    native[id]=kit->lsdj_instrument[0];native[id].table_mode=1;
    if(sample_mask){
        CtSample *samples=local?s->preview.sample:s->project.sample;
        sounds[id].sample_slot=(uint8_t)slot;samples[slot]=kit->sample[source];
        if((native[id].kit[0]&0xfc)==0x40)native[id].kit[0]=(uint8_t)(0x40|slot);
        if(local&&s->preview.sample_count<=slot)s->preview.sample_count=(uint8_t)(slot+1);
    }
    if(local){s->preview_dirty=1;}
    else {s->project.instrument_used[id/8]|=(uint8_t)(1U<<(id%8));s->dirty=1;}
    s->record_map.valid=0;s->preset_dirty|=1U<<s->instrument;return 0;
}
int ct_user_preset(unsigned index,CtPreset *out){
    if(index>=CT_FACTORY_PRESETS||!out)return 1;
    if(index>=81){unsigned i=index-81;memset(out,0,sizeof *out);if(ct_unpack(device_lead_bytes+device_leads[i].offset,device_leads[i].size,(uint8_t *)out,sizeof *out))return 1;ct_bundle_upgrade(out);return !ct_bundle_valid(out);}
    if(index>=CT_RECIPE_PRESETS){
#ifdef CT_PUBLIC_ASSETS
        return ct_public_kit_preset(index,out);
#else
        for(unsigned i=0;i<sizeof kit_entries/sizeof *kit_entries;++i)if(kit_entries[i].source==index){
            memset(out,0,sizeof *out);if(ct_unpack(kit_bytes+kit_entries[i].offset,kit_entries[i].size,(uint8_t *)out,sizeof *out)&&ct_unpack(kit_bytes+kit_entries[i].offset,kit_entries[i].size,(uint8_t *)out,9097))return 1;ct_bundle_upgrade(out);return !ct_bundle_valid(out);}
        return 1; /* Unknown source ID; never substitute another sound. */
#endif
    }
    if(!user_entries[index].size)return 1;
    memset(out,0,sizeof *out);
    if(ct_unpack(user_bytes+user_entries[index].offset,user_entries[index].size,(uint8_t *)out,sizeof *out)&&ct_unpack(user_bytes+user_entries[index].offset,user_entries[index].size,(uint8_t *)out,9097)){memset(out,0,sizeof *out);
        if(ct_unpack(user_bytes+user_entries[index].offset,user_entries[index].size,(uint8_t *)out,9077))return 1;}
    ct_bundle_upgrade(out);return ct_bundle_valid(out)?0:1;
}

/* Save destinations mirror the browser, plus one NEW row per category. */
CT_AUDIO unsigned ct_save_tree_count(const CtLibraryEntry *e,unsigned count,unsigned open){
    unsigned n=CT_FOLDERS;for(unsigned p=0;p<CT_FOLDERS;++p){unsigned c=ct_category_order(p);if(open&(1U<<c)){
        ++n;for(unsigned i=0;i<count;++i)n+=ct_category(e[i].category)==c;}}
    return n;
}
CT_AUDIO unsigned ct_save_tree_item(const CtLibraryEntry *e,unsigned count,unsigned open,unsigned row,unsigned *category){
    unsigned at=0;for(unsigned p=0;p<CT_FOLDERS;++p){unsigned c=ct_category_order(p);
        if(at++==row){*category=c;return CT_EMPTY;}if(!(open&(1U<<c)))continue;
        if(at++==row){*category=c;return CT_BROWSER_CREATE;}
        for(unsigned i=0;i<count;++i)if(ct_category(e[i].category)==c&&at++==row){*category=c;return i;}}
    *category=0;return CT_EMPTY;
}
CT_AUDIO void ct_save_begin(CtState *s){
    s->save_dialog=1;s->factory_confirm=0;s->save_choice=1;s->save_target=CT_EMPTY;
    s->save_category=(uint8_t)ct_category(s->save_category);s->save_open=(uint8_t)(1U<<s->save_category);
    for(unsigned row=0;row<ct_save_tree_count(s->library,s->library_count,s->save_open);++row){unsigned c;
        if(ct_save_tree_item(s->library,s->library_count,s->save_open,row,&c)==CT_BROWSER_CREATE&&c==s->save_category){s->save_row=(uint8_t)row;break;}}
}
CT_AUDIO void ct_save_input(CtState *s,const CtInput *in,uint32_t pressed){
    unsigned count=ct_save_tree_count(s->library,s->library_count,s->save_open),c;
    int next=(s->save_row+in->encoders[0]+in->encoders[1]+in->encoders[5])%(int)count;if(next<0)next+=(int)count;s->save_row=(uint8_t)next;
    unsigned item=ct_save_tree_item(s->library,s->library_count,s->save_open,s->save_row,&c);s->save_category=(uint8_t)c;
    if(item==CT_EMPTY&&(pressed&((1U<<CT_GLO)|(1U<<CT_SAVE)))){s->save_open^=(uint8_t)(1U<<c);return;}
    s->save_target=item<s->library_count?s->library[item].source:CT_EMPTY;
    if(s->save_target>=CT_FACTORY_PRESETS&&s->save_target!=CT_EMPTY)s->library_slot=s->save_target-CT_FACTORY_PRESETS;
    if(pressed&((1U<<CT_FX)|(1U<<CT_HOME))){s->save_dialog=0;s->capture_dialog=1;return;}
    if(pressed&(1U<<CT_SAVE)){s->save_dialog=0;s->name_dialog=5;s->text_cursor=0;memset(s->text,' ',32);}
}

CT_AUDIO unsigned ct_preset_portals(const CtPreset *b,CtPortal out[25]){
    unsigned n=0,seen=0;out[n++]=(CtPortal){0,0};
    for(unsigned i=0;i<b->instrument_count;++i){out[n++]=(CtPortal){1,(uint8_t)i};
        unsigned t=b->table_ref[i];if(t<ct_lsdj_table_count(b)&&!(seen&(1U<<t))){out[n++]=(CtPortal){2,(uint8_t)i};seen|=1U<<t;}
        if(b->instrument[i].type==CT_WAVE&&b->lsdj_synth[i].enabled)out[n++]=(CtPortal){3,(uint8_t)i};}
    return n;
}

#ifndef CT_PUBLIC_ASSETS
#include "rom_kit_bank.inc"
#endif
static CT_AUDIO unsigned kit_bank(unsigned bank){
#ifdef CT_PUBLIC_ASSETS
    if(bank<2)bank+=2; /* Read old 606/707 IDs as 808/909; expose only two banks. */
#endif
    return bank;
}
CT_AUDIO unsigned ct_kit_count(unsigned bank){bank=kit_bank(bank);return bank<4?rom_kit_counts[bank]:1;}
CT_AUDIO const char *ct_kit_name(unsigned bank,unsigned index){
#ifdef CT_PUBLIC_ASSETS
    const char (*names)[4]=public_kit_names;
#else
    static const char names[][4] CT_DATA={"BD-","SD-","CHH","OHH","HT-","LT-","CYM","BD-","SD-","CHH","OHH","HT-","MT-","LT-","CCY","RCY","RIM","COW","TAM","CLP","BD-","SD-","CHH","OHH","HT-","MT-","LT-","CYM","HCO","LCO","MAL","RIM","CLA","COW","CLP","BD-","SD-","CHH","OHH","HT-","MT-","LT-","CCY","RCY","RIM","CLP"};
#endif
    bank=kit_bank(bank);
    if(bank>=4||index>=rom_kit_counts[bank])return "---";for(unsigned b=0;b<bank;++b)index+=rom_kit_counts[b];return names[index];}
CT_AUDIO const uint8_t *ct_rom_kit(unsigned bank,unsigned note,unsigned *frames,unsigned *rate){
    bank=kit_bank(bank);
    if(bank>=4||!note||note>rom_kit_counts[bank])return 0;
    unsigned index=note-1;for(unsigned i=0;i<bank;++i)index+=rom_kit_counts[i];
    *frames=rom_kit_samples[index].frames;*rate=rom_kit_samples[index].rate;
    return rom_kit_data+rom_kit_samples[index].offset;
}
CT_AUDIO unsigned ct_kit_sample_mask(const CtInstrument *in,const CtLsdjInstrument *n){
    if(in->type!=CT_SAMPLE)return 0;
    unsigned mask=(n->kit[0]&0xc0)?0:1U<<in->sample_slot;
    for(unsigned k=0;k<1;++k)if((n->kit[k]&0xfc)==0x40)mask|=1U<<(n->kit[k]&3);
    return mask;
}
CT_AUDIO void ct_kit_remap(CtLsdjInstrument *n,const uint8_t map[4]){
    for(unsigned k=0;k<1;++k)if((n->kit[k]&0xfc)==0x40)n->kit[k]=(uint8_t)(0x40|map[n->kit[k]&3]);
}
