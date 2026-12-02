/* A factory package may be browsed freely. Authorisation is scoped to the
 * current draft, not its freely editable project recording copies. */
static CT_AUDIO unsigned factory_edit_attempt(const CtState *s,const CtInput *in,unsigned pressed,unsigned down){
    if(!s->preview_valid||s->factory_edit_granted||s->browser_loaded>=s->library_count||
       s->library[s->browser_loaded].source>=CT_FACTORY_PRESETS||s->name_dialog||s->save_dialog||s->capture_dialog)return 0;
    unsigned home=in->buttons&(1U<<CT_HOME),seq=in->buttons&(1U<<CT_SEQ);
    unsigned glo=!(in->buttons&(1U<<CT_GLO))&&s->glo_pending&&!s->glo_used&&s->glo_page==s->page;
    if(s->page==CT_LIBRARY_PAGE&&!home&&(pressed&(1U<<CT_SCL)))return 1;
    if(!home&&!seq&&!s->preview.phrase_count&&s->page==CT_LIVE_PAGE&&s->live_mode==CT_ARP&&!s->arp_source&&
       ((int)s->portal_cursor+in->encoders[0]<=0)&&(glo||in->encoders[5]>0))return 1;
    if(s->recording&&down&&!home&&!seq&&(s->playing?s->loop_bundle:s->bundle_edit)&&
       (s->page==CT_PHRASE_PAGE||(s->playing&&(s->page==CT_SONG_PAGE||s->page==CT_CHAIN_PAGE))))return 1;
    if(!s->bundle_edit)return 0;
    if(home)return !!(pressed&(1U<<CT_SEQ));
    const int16_t *e=in->encoders;
    if(s->page==CT_INST_PAGE){
        unsigned type=s->preview.instrument[s->bundle_instrument].type,profile=s->preview.lsdj_instrument[s->bundle_instrument].profile;
        unsigned cursor=(unsigned)ct_bound((int)s->inst_cursor+(!seq?e[0]:0),0,ct_lsdj_rows(type,profile)-1);
        unsigned field=ct_lsdj_row(type,profile,cursor);
        if(!s->preview.phrase_count&&(in->buttons&(1U<<CT_GLO))&&
           (pressed&((1U<<CT_OCT_DOWN)|(field==25?(1U<<CT_OCT_UP):0))))return 1;
        if(s->inst_page==1)return !seq&&ct_env_targets(s)&&(e[2]||e[3]||e[4]||e[5]);
        if(!field||s->inst_page==2)return glo||!!(pressed&(1U<<CT_EDIT));
        if(field==25)return !s->preview.phrase_count&&!!(pressed&(1U<<CT_EDIT));
        if(field==2)return !seq&&(e[1]||e[4]);
        return !seq&&(e[2]||e[3]||e[4]);
    }
    if(s->page==CT_SYNTH_PAGE)return !seq&&e[4];
    if(!s->preview.phrase_count){
        if((pressed&(1U<<CT_SEQ))&&!ct_tracker_page(s->page))return 1;
    }
    if(!ct_tracker_page(s->page))return 0;
    if(seq)return s->page==CT_TABLE_PAGE&&e[3];
    unsigned col=s->cursor_col,row=s->row;
    if((pressed&(1U<<CT_EDIT))||((s->previous_buttons&~in->buttons)&(1U<<CT_SAVE)))return 1;
    if((in->buttons&(1U<<CT_SCL))&&(in->buttons&~s->chord_consumed&((1U<<CT_LFO)|(1U<<CT_SAVE))))return 1;
    if(s->page==CT_PHRASE_PAGE){
        if(col==0?(e[3]||e[4]):col>=2?(e[2]||e[3]||e[4]):e[4])return 1;
        if(glo&&row<16&&s->bundle_phrase<s->preview.phrase_count){const CtStep *step=&s->preview.phrase[s->bundle_phrase][row];
            if((!col&&step->note==CT_EMPTY)||(col>=2&&!step->fx))return 1;}
    }else if(s->page==CT_TABLE_PAGE){
        if(e[2]||e[3]||e[4])return 1;
        if(glo&&col>=2&&col<4&&row<16&&(s->last_valid[3]&(1U<<col))&&s->last_cell[3][col]){
            unsigned id=ct_editor_table(s);CtLsdjTable table=s->preview.lsdj_table[id];
            ct_lsdj_table_defaults(&table,&s->preview.instrument[id]);
            if(!table.row[row].command[col-2]&&!table.row[row].value[col-2])return 1;}
    }else if(e[4]||(s->page==CT_CHAIN_PAGE&&e[0]))return 1;
    return 0;
}
