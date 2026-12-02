/* Native tiles enlarged uniformly to12x12 /13x13; help remains8x8, column labels5x7. */
static uint16_t large_selection(void){
    /* Preserve the theme hue, with enough darkness to retain the normal light ink. */
    if((theme==&ct_themes[CT_THEME_DEFAULT]||theme==&ct_themes[0]))return SELECTED;
    unsigned a=SELECTED,b=BG;
    return (uint16_t)(((((a>>11)+(b>>11))/2)<<11)|(((((a>>5)&63)+((b>>5)&63))/2)<<5)|(((a&31)+(b&31))/2));
}
static uint16_t big_ink(unsigned selected,unsigned dim){
    return selected&&(theme==&ct_themes[CT_THEME_DEFAULT]||theme==&ct_themes[0])?SELECT_TEXT:dim?DIM:FG;
}
static uint16_t grid_lane(void){
    unsigned a=theme->surfaceInset,b=BG;
    return (uint16_t)(((((a>>11)+3*(b>>11))/4)<<11)|(((((a>>5)&63)+3*((b>>5)&63))/4)<<5)|(((a&31)+3*(b&31))/4));
}
static CT_DRAW void big_char(int x,int y,char ch,uint16_t ink){
    const uint8_t *tile=native_glyph(ch),*fallback=tile?0:glyph(ch);
    for(unsigned r=0;r<8;++r)for(unsigned c=0;c<8;++c){unsigned a=native_alpha(tile,fallback,c,r);if(!a)continue;
        int px=x+(int)c,py=y+(int)r;
        if(px>=0&&px<240&&py>=0&&py<240)ink_rect((unsigned)px,(unsigned)py,1,1,ink,a);}
}
static CT_DRAW void scaled_char(int x,int y,char ch,unsigned size,uint16_t ink){
    if(y>=(int)top+16||y+(int)size<=(int)top)return;
    const uint8_t *tile=native_glyph(ch),*fallback=tile?0:glyph(ch);
    /* Exact area coverage of the source8x8 tile. Same scale on both axes;
     * no uneven duplicated strokes from fractional nearest-neighbor scaling. */
    for(unsigned r=0;r<size;++r)for(unsigned c=0;c<size;++c){unsigned sum=0;
        for(unsigned sy=r*8/size;sy<=((r+1)*8-1)/size;++sy){
            unsigned lo=r*8>sy*size?r*8:sy*size,hi=(r+1)*8<(sy+1)*size?(r+1)*8:(sy+1)*size,wy=hi-lo;
            for(unsigned sx=c*8/size;sx<=((c+1)*8-1)/size;++sx){
                lo=c*8>sx*size?c*8:sx*size;hi=(c+1)*8<(sx+1)*size?(c+1)*8:(sx+1)*size;
                sum+=native_alpha(tile,fallback,sx,sy)*(hi-lo)*wy;
            }
        }
        int px=x+(int)c,py=y+(int)r;
        unsigned coverage=(sum+32)/64;
        if(px>=0&&px<240&&py>=0&&py<240)ink_rect((unsigned)px,(unsigned)py,1,1,ink,coverage);
    }
}
static unsigned big_font=12;
/* Row backgrounds include their shadow inside the font cell. The remaining
 * pixels of the 14/15/16px row pitch stay clear, even with the 13px font. */
static CT_DRAW void row_plate(unsigned x,unsigned y,unsigned w,uint16_t fill){
    if(w>1)plate(x,y,w-1,big_font-1,fill);
}
static CT_DRAW void big_text(int x,int y,const char *text,uint16_t ink){
    for(;*text&&x+(int)big_font<=240;++text,x+=(int)big_font)scaled_char(x,y,*text,big_font,ink);
}
static CT_DRAW void big_fit(int x,int y,const char *text,unsigned chars,uint16_t ink){
    for(unsigned i=0;i<chars&&text[i]&&x+(int)(i+1)*(int)big_font<=240;++i)scaled_char(x+(int)i*(int)big_font,y,text[i],big_font,ink);
}
static CT_DRAW void column_label_ink(unsigned x,unsigned y,const char *text,uint16_t ink){
    for(;*text&&x+5<=240;++text,x+=6){const uint8_t *g=glyph(*text);
        if(g)for(unsigned c=0;c<5;++c)for(unsigned r=0;r<7;++r)
            if(g[c]&(1U<<r))rect(x+c,y+r,1,1,ink);}
}
static CT_DRAW void column_label(unsigned x,unsigned y,const char *text){column_label_ink(x,y,text,DIM);}
static CT_DRAW void big_title(const char *title,unsigned y){
    unsigned width=(unsigned)strlen(title)*6+3,x=240-width;
    plate(x,y,width,11,large_selection());
    for(unsigned i=0;title[i];++i){const uint8_t *g=glyph(title[i]);
        if(g)for(unsigned c=0;c<5;++c)for(unsigned r=0;r<7;++r)
            if(g[c]&(1U<<r))rect(x+2+i*6+c,y+2+r,1,1,0xffff);}
}
/* Ten by six pixels, one uninterrupted fill. No text or segmented bars. */
static CT_DRAW void title_battery(unsigned x,unsigned y,unsigned level){
    rect(x+1,y,7,1,FG);rect(x+1,y+5,7,1,FG);
    rect(x,y+1,1,4,FG);rect(x+8,y+1,1,4,FG);
    rect(x+9,y+2,1,2,FG);
    unsigned fill=(level*7+50)/100;
    if(fill)rect(x+1,y+1,fill,4,FG);
}
static CT_DRAW void big_scrollbar(unsigned begin,unsigned end,unsigned first,unsigned visible,unsigned total,const char *label){
    if(end<=begin+10||!total)return;
    unsigned y=begin+4,height=end-begin-8,thumb=height*visible/total;
    if(thumb<3)thumb=3;if(thumb>height)thumb=height;
    unsigned offset=total>visible?(height-thumb)*first/(total-visible):0;
    rect(237,y,1,height,theme->surfaceRaised);rect(237,y+offset,1,thumb,DIM);
    /* Both triangles share the scrollbar's x centre. */
    for(unsigned r=0;r<3;++r){rect(237-r,begin+r,2*r+1,1,DIM);rect(237-r,end-1-r,2*r+1,1,DIM);}
    /* Counterclockwise90deg: rotate the right edge towards the reader to read. */
    unsigned length=(unsigned)strlen(label),middle=begin+(end-begin-length*6)/2;
    for(unsigned i=0;i<length;++i){const uint8_t *g=glyph(label[i]);
        for(unsigned c=0;c<5;++c)for(unsigned r=0;r<7;++r)
            if(g[c]&(1U<<r))rect(227+r,middle+length*6-1-i*6-c,1,1,DIM);}
}
static CT_DRAW void big_ticker(const CtView *v,const char *message){
    char chars[384];uint8_t styles[384];unsigned n=0,key=0;
    for(unsigned i=0;message[i]&&n<378;++i){if(message[i]=='['){key=1;continue;}if(message[i]==']'){key=0;continue;}chars[n]=message[i];styles[n++]=(uint8_t)key;}
    for(unsigned i=0;i<6;++i){chars[n]=' ';styles[n++]=0;}
    unsigned phase=v->help_phase%(n*8+20),offset=phase<20?0:phase-20;
    plate(0,226,240,14,theme->surfaceInset);
    for(unsigned i=0;i<31;++i){unsigned at=(offset/8+i)%n;int x=(int)i*8-(int)(offset%8);
        if(styles[at]){int start=x<0?0:x;plate((unsigned)start,226,(unsigned)(x+8-start),14,0xc618);}
        big_char(x,229,chars[at],styles[at]?0x1082:DIM);}
}
static void big_play(const CtView *v,unsigned row,unsigned y){
    if(v->play_row!=row)return;
    for(unsigned x=0;x<4;++x)rect(x,y+3+x,1,7-2*x,ACCENT);
}
static CT_DRAW void big_cell(const CtView *v,unsigned row,unsigned col,unsigned x,unsigned y,unsigned w,const char *value){
    unsigned current=v->page==CT_SONG_PAGE?v->song_edit:v->row;
    unsigned r0=v->anchor_row<current?v->anchor_row:current,r1=v->anchor_row>current?v->anchor_row:current;
    unsigned c0=v->anchor_col<v->cursor_col?v->anchor_col:v->cursor_col,c1=v->anchor_col>v->cursor_col?v->anchor_col:v->cursor_col;
    unsigned selected=(row==current&&col==v->cursor_col)||(v->selection&&row>=r0&&row<=r1&&col>=c0&&col<=c1);
    if(selected)row_plate(x?x-1:0,y+1,w*big_font/10+2,large_selection());
    /* Selection only paints the background, never changes font geometry or ink. */
    big_text((int)x,(int)y+1,value,big_ink(selected,0));
}
/* The same two-character glyph is used in instruments and command cells. */
static uint16_t mix_ink(uint16_t a,uint16_t b,unsigned weight){
    return (uint16_t)(((((a>>11)*weight+(b>>11)*(8-weight))/8)<<11)|
        (((((a>>5)&63)*weight+((b>>5)&63)*(8-weight))/8)<<5)|(((a&31)*weight+(b&31)*(8-weight))/8));
}
static void arp_tabs(const CtView *v){
    static const char *names[]={"LIVE","SCALE ARP","ARP.PRES"};
    static const uint8_t ids[]={CT_ARP_LIVE,CT_ARP_TONAL,CT_ARP_PRESET},xs[]={2,52,150},widths[]={48,96,88};
    unsigned font=big_font;big_font=10;
    for(unsigned i=0;i<3;++i){unsigned x=xs[i],w=widths[i],selected=ids[i]==v->arp_source;uint16_t ink=selected?large_selection():DIM;
        plate(x,14,w,18,selected?ink:BG);
        if(!selected){rect(x,14,w,1,ink);rect(x,31,w,1,ink);rect(x,14,1,18,ink);rect(x+w-1,14,1,18,ink);}
        big_text(x+(w-10*(unsigned)strlen(names[i]))/2,18,names[i],big_ink(selected,0));}
    big_font=font;
}
static uint16_t tonal_inactive_ink(unsigned selected){
    unsigned a=big_ink(selected,0),b=selected?large_selection():theme->surfaceInset;
    return mix_ink((uint16_t)a,(uint16_t)b,3);
}
static CT_DRAW void tonal_screen(const CtView *v){
    static const char *keys[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    static const char *modes[]={"NATURAL","HARMONIC","MELODIC","PHRYGIAN","BLUES"};
    const char *labels[]={"KEY","MAJ/MIN","GRID","REG"};char text[32],values[4][8];
    ct_format(values[0],8,"%s",keys[v->tonal.key%12]);ct_format(values[1],8,"%s",v->tonal.minor?"MIN":"MAJ");
    if(v->tonal_grid)ct_format(values[2],8,"1/%u",16/ct_arp_grid_rows(ct_tonal_grid_div(v->tonal_grid)));else ct_format(values[2],8,"C");ct_format(values[3],8,"%u",v->tonal.reg);
    for(unsigned i=0;i<4;++i){unsigned x=3+i*60,sel=v->parameter_focus==i+2;column_label(x,37,labels[i]);plate(x,48,54,16,sel?large_selection():theme->surfaceInset);big_text(x+3,51,values[i],big_ink(sel,0));}
    plate(3,76,107,17,v->parameter_focus==0?large_selection():theme->surfaceInset);big_text(6,79,modes[v->tonal.mode%CT_TONAL_MODES],big_ink(v->parameter_focus==0,0));
    plate(3,99,107,17,v->parameter_focus==1?large_selection():theme->surfaceInset);big_text(6,102,v->tonal.jazz==1?"JAZZ1":v->tonal.jazz==2?"JAZZ2":"JAZZ?",v->tonal.jazz?big_ink(v->parameter_focus==1,0):tonal_inactive_ink(v->parameter_focus==1));
    ct_format(text,sizeof text,"%s%u",keys[v->tonal_root%12],v->tonal.reg);big_text(125,79,text,FG);
    if(v->tonal_count){ct_format(text,sizeof text,"C%02X",v->tonal_command);big_text(198,79,text,DIM);}
    else big_text(125,102,"SILENT",DIM);
    if(v->tonal_count){unsigned span=v->tonal_grid?ct_arp_grid_rows(ct_tonal_grid_div(v->tonal_grid)):(v->tonal_rate?v->tonal_rate:1),base=(v->tonal.reg+1)*12;
        unsigned window=v->tonal_grid?16:span*3;
        if(!v->tonal_grid){ct_format(text,sizeof text,"C / %u TICKS",window);column_label(4,122,text);}
        /* 16 project rows, equal semitone spacing within the chosen register.
         * Grid changes stretch note widths; the exact same notes drive audio/REC. */
        unsigned highest=0;for(unsigned n=0;n<3;++n)if(v->tonal_notes[n]-base>highest)highest=v->tonal_notes[n]-base;
        unsigned scale=80/(highest+1);if(scale>8)scale=8;
        rect(4,214,231,1,DIM);
        for(unsigned n=0;n<3;++n){char note[5];note_text(v->tonal_notes[n],note);column_label(125+n*36,102,note);}
        unsigned previous_y=214;
        for(unsigned row=0;row<window;row+=span){unsigned step=(row/span)%v->tonal_count;
            unsigned end=row+span<window?row+span:window;
            unsigned x=4+row*224/window,y=214-(v->tonal_notes[step]-base)*scale,w=4+end*224/window-x;
            rect(x,y,w-1,2,FG);
            if(row){unsigned lo=y<previous_y?y:previous_y,hi=y>previous_y?y:previous_y;rect(x,lo,1,hi-lo+1,DIM);}
            if(v->tonal_active&&step==v->tonal_step&&row<3*span)rect(x+1,y>3?y-3:0,4,4,ACCENT);
            previous_y=y;
        }
    }
}
static void pulse_icon(unsigned x,unsigned y,unsigned duty,uint16_t ink){
    static const uint8_t widths[]={2,5,10,15};unsigned w=widths[duty&3];
    rect(x,y+1,w,1,ink);rect(x,y+1,1,9,ink);rect(x+w,y+1,1,8,ink);rect(x+w,y+9,20-w,1,ink);
}
static void output_icon(unsigned x,unsigned y,unsigned output,unsigned selected,uint16_t background){
    output=ct_output_bits(output);
    uint16_t on=big_ink(selected,0),off=mix_ink(on,background,3);
    scaled_char(x,y,'L',10,output&1?on:off);scaled_char(x+10,y,'R',10,output&2?on:off);
}
static unsigned cell_selected(const CtView *v,unsigned row,unsigned col){
    unsigned current=v->page==CT_SONG_PAGE?v->song_edit:v->row;
    unsigned r0=v->anchor_row<current?v->anchor_row:current,r1=v->anchor_row>current?v->anchor_row:current;
    unsigned c0=v->anchor_col<v->cursor_col?v->anchor_col:v->cursor_col,c1=v->anchor_col>v->cursor_col?v->anchor_col:v->cursor_col;
    return (row==current&&col==v->cursor_col)||(v->selection&&row>=r0&&row<=r1&&col>=c0&&col<=c1);
}
static CT_DRAW void command_cell(const CtView *v,unsigned row,unsigned col,unsigned x,unsigned y,unsigned cmd,unsigned value,unsigned type){
    char text[8];unsigned sel=cell_selected(v,row,col);uint16_t bg=sel?large_selection():BG;
    if(!cmd)memcpy(text,"---",4);else ct_format(text,sizeof text,"%c%02X",cmd>=65?cmd:'?',value);
    if(cmd=='O'||(cmd=='W'&&type==CT_PULSE)){text[1]=0;big_cell(v,row,col,x,y,30,text);
        if(cmd=='O')output_icon(x+big_font,y+2,value,sel,bg);else pulse_icon(x+big_font,y+2,value,big_ink(sel,0));
    }else big_cell(v,row,col,x,y,30,text);
}
/* A/D/R widths follow their times, with a short minimum for zero-time stages.
 * Sustain is a held gate, not a fourth timed segment. */
static CT_DRAW void adsr_graph(const CtInstrument *in,unsigned x,unsigned y,unsigned w,unsigned h){
    unsigned duration[4]={in->attack?ct_adsr_ms(in->attack)+80:1,in->decay?ct_adsr_ms(in->decay)+80:1,400,in->release?ct_adsr_ms(in->release)+80:1};
    unsigned total=duration[0]+duration[1]+duration[2]+duration[3],times[5]={0};
    int levels[5]={0,15,in->sustain,in->sustain,0};
    for(unsigned i=0;i<4;++i)times[i+1]=times[i]+duration[i];
    rect(x,y+h,w,1,DIM);int last=-1;unsigned stage=0;
    for(unsigned px=0;px<w;++px){unsigned t=px*total/(w-1);
        while(stage<3&&t>=times[stage+1])++stage;
        unsigned shape=ct_adsr_curve(stage,(t-times[stage])*32768/duration[stage]);
        int level=levels[stage]*256+(levels[stage+1]-levels[stage])*256*(int)shape/32768;
        level=(level/256)*256;
        int fy=(int)(y+h)*256-level*(int)h/15;
        if(last>=0){int lo=fy<last?fy:last,hi=fy>last?fy:last;
            for(int py=lo/256;py<=hi/256+1;++py){int alpha=256;
                if(py==lo/256)alpha=256-lo%256;if(py==hi/256+1)alpha=hi%256;
                if(alpha>0&&py>=(int)y&&py<=(int)(y+h))ink_rect(x+px,py,1,1,FG,alpha>255?255:alpha);}}
        last=fy;
    }
    unsigned off=x+times[3]*(w-1)/total;
    for(unsigned yy=y;yy<y+h;yy+=5)rect(off,yy,1,2,mix_ink(DIM,BG,2));
}
static CT_DRAW void live_wave(const CtView *v){
    unsigned lower=v->live_mode==CT_ARP?177:211,upper=64,centre=(lower+upper)/2;
    rect(2,centre,236,1,mix_ink(DIM,BG,2));
    for(unsigned track=0;track<1;++track){unsigned last=centre;uint16_t ink=FG;
        for(unsigned x=0;x<236;++x){int yy=(int)centre-v->scope_samples[x*2+1]*(int)(lower-upper)/8192;
            if(yy<(int)upper)yy=upper;if(yy>(int)lower)yy=lower;
            unsigned y=(unsigned)yy,lo=x&&last<y?last:y,hi=x&&last>y?last:y;rect(x+2,lo,1,hi-lo+1,ink);last=y;}}
}
static void name_strip(const CtView *v,unsigned y,unsigned limit){
    unsigned capacity=222/big_font,first=v->text_cursor>=capacity?v->text_cursor-capacity+1:0;plate(3,y-5,234,27,theme->surfaceInset);
    big_fit(8,y,v->text+first,limit-first<capacity?limit-first:capacity,FG);rect(8+(v->text_cursor-first)*big_font,y+big_font+1,big_font-1,1,ACCENT);

}
static CT_DRAW void portal_label(const CtPortal *p,char out[32]){if(!p->kind)strcpy(out,"phrase motif");else ct_format(out,32,"%s %u",p->kind==1?"instr":p->kind==2?"table":"synth",p->instrument+1);}
static CT_DRAW void bank_screen(const CtView *v,unsigned body){
    static const char *groups[]={"LEAD","LEAD","ARP","BASS","DRUMS","NOISE FX"};
    unsigned flat=v->page==CT_LIVE_PAGE,base_row=flat?v->arp_preset_row:v->browser_row;
    unsigned total=flat?0:CT_FOLDERS+3;
    for(unsigned n=0;n<v->library_count;++n)if(flat?(v->library[n].category==CT_CAT_ARP&&!v->library[n].incomplete):(v->browser_open&(1U<<v->library[n].category)))++total;
    unsigned added=v->browser_expanded?v->portal_count:0,focus=base_row+v->browser_child,bottom=240-(v->help_enabled?14:0),count=(bottom-body)/15,first=v->scroll;
    for(unsigned row=first;row<total+added&&row<first+count;++row){unsigned y=body+(row-first)*15,sel=row==focus;char line[40];
        if(sel)row_plate(2,y,235,large_selection());
        if(added&&row>base_row&&row<=base_row+added){portal_label(&v->portals[row-base_row-1],line);big_fit(25,y,line,17,big_ink(sel,0));continue;}
        unsigned base=row>base_row?row-added:row,category=CT_CAT_ARP,item=CT_EMPTY;
        if(flat){unsigned at=0;for(unsigned i=0;i<v->library_count;++i)if(v->library[i].category==CT_CAT_ARP&&!v->library[i].incomplete&&at++==base){item=i;break;}}
        else item=ct_browser_tree_item(v->library,v->library_count,v->browser_open,base,&category);
        if(item==CT_EMPTY){if(!sel)row_plate(0,y,237,theme->surfaceInset);ct_format(line,sizeof line,"%c %s",v->browser_open&(1U<<category)?'{':'}',groups[category]);big_fit(2,y,line,19,big_ink(sel,0));continue;}
        const char *name=item==CT_BROWSER_CREATE?"+ CREATE INSTRUMENT":item==CT_BROWSER_TONAL_MAJ?"SCALE ARP C MAJ":item==CT_BROWSER_TONAL_MIN?"SCALE ARP C MIN":v->library[item].name;
        unsigned length=0;while(length<32&&name[length])++length;unsigned width=212/big_font;
        if(sel&&length>width){unsigned cycle=length+width-2,phase=v->help_phase/4%(cycle+6),shift=phase<6?0:phase-6;char window[33];
            for(unsigned j=0;j<width;++j){unsigned at=(shift+j)%cycle;window[j]=at<length?name[at]:' ';}window[width]=0;big_fit(14,y,window,width,big_ink(1,0));}
        else big_fit(14,y,name,width,big_ink(sel,0));
    }
    if(total+added>count)big_scrollbar(body,bottom,first,count,total+added,"SELECT");
}
static CT_DRAW void save_screen(const CtView *v){
    static const char *groups[]={"LEAD","LEAD","ARP","BASS","DRUMS","NOISE FX"};
    rect(0,0,240,240,BG);big_text(2,2,"SAVE PRESET",FG);
    unsigned count=ct_save_tree_count(v->library,v->library_count,v->save_open);
    unsigned first=v->save_row>2?v->save_row-2:0;
    for(unsigned row=first;row<count&&row<first+7;++row){unsigned c,item=ct_save_tree_item(v->library,v->library_count,v->save_open,row,&c);
        unsigned y=22+(row-first)*14,sel=row==v->save_row;
        if(sel||item==CT_EMPTY)row_plate(2,y,236,sel?large_selection():theme->surfaceInset);
        if(item==CT_EMPTY){char label[24];ct_format(label,sizeof label,"%c %s",v->save_open&(1U<<c)?'{':'}',groups[c]);big_text(3,y,label,big_ink(sel,0));}
        else big_fit(15,y,item==CT_BROWSER_CREATE?"+ NEW PRESET":v->library[item].name,21,big_ink(sel,0));
    }
    column_label(8,171,"SELECT / ALG / K4: DESTINATION");
    column_label(8,188,"GLO: OPEN FOLDER");column_label(8,205,"SAVE: NAME PRESET   FX: BACK");
    if(v->factory_confirm){plate(4,35,232,191,theme->surfaceInset);
        big_text(12,47,"FACTORY PRESET",FG);
        column_label(12,71,"REPLACE THIS BUILT-IN PRESET?");column_label(12,83,"RESET PRESETS RESTORES ORIGINALS.");
        plate(10,106,220,36,large_selection());big_text(16,111,"REPLACE",big_ink(1,0));column_label(16,128,"OCT- : REPLACE FACTORY PRESET");
        plate(10,151,220,36,theme->surfaceRaised);big_text(16,156,"SAVE NEW COPY",FG);column_label(16,173,"OCT+ : INDEPENDENT USER PRESET");
        column_label(12,207,"FX : BACK");}
}
static CT_DRAW void reset_screen(const CtView *v){
    rect(0,0,240,240,BG);big_text(2,2,"RESET PRESETS",FG);column_label(8,24,"USER PRESETS ARE KEPT");
    unsigned first=v->reset_choice>8?v->reset_choice-8:0,row=0;
    for(unsigned i=0;i<=v->library_count;++i){if(i&&v->library[i-1].source>=CT_FACTORY_PRESETS)continue;
        if(row>=first&&row<first+11){unsigned y=42+(row-first)*15,sel=row==v->reset_choice;if(sel)row_plate(2,y,235,large_selection());big_fit(5,y,i?v->library[i-1].name:"RESET ALL PRESETS",19,big_ink(sel,0));}++row;}
    column_label(8,222,"GLO: RESET    FX: BACK");
}
static CT_DRAW void big_map(const CtView *v){
    if(!v->map_visible||v->page==CT_MIX_PAGE||v->page==CT_FILES_PAGE||v->page==CT_GUIDE_PAGE)return;
    plate(73,96,94,48,theme->surfaceInset);
    static const unsigned pages[]={CT_SONG_PAGE,CT_CHAIN_PAGE,CT_PHRASE_PAGE,CT_INST_PAGE,CT_SYNTH_PAGE};
    static const char letters[]="SCPIY";
    for(unsigned i=0;i<5;++i){unsigned x=86+i*14;if(v->page==pages[i])plate(x-1,114,10,12,large_selection());big_char((int)x,116,letters[i],big_ink(v->page==pages[i],0));}
    if(v->page==CT_GLOBAL_PAGE)plate(92,99,10,12,large_selection());big_char(93,101,'P',big_ink(v->page==CT_GLOBAL_PAGE,0));
    if(v->page==CT_LIBRARY_PAGE)plate(148,99,10,12,large_selection());big_char(149,101,'B',big_ink(v->page==CT_LIBRARY_PAGE,0));
    if(v->page==CT_TABLE_PAGE)plate(134,129,10,12,large_selection());big_char(135,131,'T',big_ink(v->page==CT_TABLE_PAGE,0));
}
static unsigned big_menu_count(const CtView *v){return (240-16-(v->help_enabled?14:0))/24;}
static CT_DRAW void chip_draw_large(const CtView *v){
    big_font=v->help_enabled?12:13;
    if(v->capture_dialog){rect(0,0,240,240,BG);big_text(4,8,"SAVE PRESET",FG);static const char *parts[]={"instruments","table","phrase","NEXT >"};static const uint8_t masks[]={CT_KEEP_OSC,CT_KEEP_TABLE,CT_KEEP_PHRASE,0};
        for(unsigned i=0;i<4;++i){unsigned y=48+i*35,sel=i==v->capture_cursor;if(sel)plate(3,y-4,234,25,large_selection());big_text(8,y,parts[i],big_ink(sel,0));
            if(i<3&&(v->capture_mask&masks[i])){uint16_t ink=big_ink(sel,0);for(unsigned j=0;j<4;++j)rect(210+j,y+7+j,2,2,ink);for(unsigned j=0;j<8;++j)rect(214+j,y+10-j,2,2,ink);}}
        if(v->help_enabled)big_ticker(v,"[SELECT/ALG/K4] ROW [GLO/EDIT] CHECK [SAVE] NEXT [FX] BACK");return;}
    if(v->storage_dialog){
        rect(0,0,240,240,BG);big_font=12;big_text(6,10,"STORAGE SETUP",FG);
        column_label(8,42,"PREPARE MEMORY FOR CHIPTRACK?");
        column_label(8,64,"OLD FIRMWARE PROJECTS / PRESETS");column_label(8,77,"IN THIS MEMORY WILL BE ERASED.");
        column_label(8,100,"KEEP A FULL M-FLASHER BACKUP.");column_label(8,113,"CURRENT UNSAVED SONG STAYS IN RAM.");
        for(unsigned i=0;i<2;++i){unsigned y=148+i*30;if(v->storage_choice==i)plate(4,y-4,232,23,large_selection());big_text(10,y,i?"ERASE AND PREPARE":"CANCEL",big_ink(v->storage_choice==i,0));}
        column_label(8,220,"SELECT: CHOOSE  GLO: OK  FX: BACK");return;
    }
    if(v->save_dialog){big_font=12;save_screen(v);return;}
    if(v->reset_dialog){big_font=12;reset_screen(v);return;}
    char line[64],value[40],numbered_title[24];unsigned start=ct_scope_visible(v->page,v->scope_enabled)?20:0,body=start+16;
    const char *help="[HOME] SONG [FX] PROJECT [PRESETS] BROWSER [GLO+OCT] SCREENS";
    static const char *pages[]={"SONG","CHAIN","PHRASE","INSTR","LIVE","MIXER","PROJECT","SAVE/LOAD PROJ","","TABLE","PRESETS","GUIDE","SYNTH","SCALE LEAD"};
    const char *title=pages[v->page<CT_PAGE_COUNT?v->page:0];
    if(v->page==CT_LIVE_PAGE&&v->live_mode==CT_ARP)title="ARP";
    if(v->page==CT_PHRASE_PAGE||v->page==CT_CHAIN_PAGE||v->page==CT_TABLE_PAGE||v->page==CT_INST_PAGE||v->page==CT_SYNTH_PAGE){
        unsigned id=v->page==CT_PHRASE_PAGE?v->phrase:v->page==CT_CHAIN_PAGE?v->chain:v->page==CT_INST_PAGE?v->instrument:v->page==CT_SYNTH_PAGE?v->lsdj_instrument.synth:v->table_id;
        ct_format(numbered_title,sizeof numbered_title,"%s %02X",title,id);title=numbered_title;
    }
    if(ct_tracker_page(v->page)){
        unsigned end=240-(v->help_enabled?14:0),first_y=v->page==CT_SONG_PAGE?start+11:end-v->visible_rows*CT_GRID_PITCH,labels_y=v->page==CT_SONG_PAGE?start+3:first_y-11;
        rect(4,labels_y-2,v->page==CT_SONG_PAGE?2*big_font:big_font,end-labels_y+2,large_selection());
        unsigned command_x=v->test_active?112:v->instrument_names?158:122;
        if(v->page==CT_PHRASE_PAGE)rect(command_x-1,labels_y-2,big_font+1,end-labels_y+2,grid_lane());
        if(v->page==CT_PHRASE_PAGE){
            column_label(32,labels_y,"NOTE");if(!v->test_active)column_label(80,labels_y,"INSTR");column_label(command_x,labels_y,"CMD");
        }else if(v->page==CT_SONG_PAGE){static const char *tracks[]={"PU1","PU2","WAV","NOI","UNI"};for(unsigned t=0;t<CT_TRACKS;++t)column_label(38+t*34,labels_y,tracks[t]);}
        else if(v->page==CT_CHAIN_PAGE){rect(105,labels_y-2,24,end-labels_y+2,grid_lane());column_label(36,labels_y,"PHR");column_label(106,labels_y,"TSP");}
        else {rect(59,labels_y-2,24,end-labels_y+2,grid_lane());column_label(28,labels_y,"VOL");column_label(60,labels_y,"TSP");column_label(96,labels_y,"CMD");column_label(138,labels_y,"CMD");
            rect(95,first_y,11,end-first_y,grid_lane());rect(137,first_y,11,end-first_y,grid_lane());}

        for(unsigned i=0;i<v->visible_rows;++i){unsigned r=v->first_row+i,y=first_y+i*CT_GRID_PITCH;
            if(v->page!=CT_SONG_PAGE&&r>=16)break;
            ct_format(line,sizeof line,v->page==CT_SONG_PAGE?"%02X":"%X",r);big_text(4,y+1,line,big_ink(1,0));big_play(v,r,y);
            if(v->page==CT_PHRASE_PAGE){CtStep p=v->steps[r];char note[5];
                if(r==v->row&&v->ghost_note!=CT_EMPTY){
                    unsigned selected=cell_selected(v,r,0);uint16_t bg=selected?large_selection():BG;
                    note_text(v->ghost_note,note);row_plate(31,y+1,3*big_font+2,bg);
                    big_text(32,y+1,note,mix_ink(big_ink(selected,0),bg,5));
                }else {if(v->step_kits[r]&&p.note<CT_OFF)memcpy(note,v->step_samples[r],4);else note_text(p.note,note);big_cell(v,r,0,32,y,30,note);}
                if(p.instrument==CT_EMPTY)strcpy(line,"--");else if(v->instrument_names)ct_format(line,sizeof line,"%.5s",v->step_names[r]);else ct_format(line,sizeof line,"%02X",p.instrument);
                if(!v->test_active)big_cell(v,r,1,80,y,v->instrument_names?50:20,line);command_cell(v,r,2,command_x,y,p.fx,p.value,v->step_types[r]);
            }else if(v->page==CT_SONG_PAGE){for(unsigned t=0;t<CT_TRACKS;++t){if(v->song[i][t]==CT_EMPTY)memcpy(line,"--",3);else ct_format(line,sizeof line,"%02X",v->song[i][t]);big_cell(v,r,t,38+t*34,y,20,line);}}
            else if(v->page==CT_CHAIN_PAGE){if(v->links[r].phrase==CT_EMPTY)memcpy(line,"--",3);else ct_format(line,sizeof line,"%02X",v->links[r].phrase);big_cell(v,r,0,36,y,20,line);
                ct_format(line,sizeof line,"%02X",(uint8_t)v->links[r].transpose);big_cell(v,r,1,106,y,20,line);}
            else {const CtLsdjTableRow *t=&v->lsdj_table.row[r];if((t->vol&15)==15)ct_format(line,sizeof line,"%XH",t->vol>>4);else ct_format(line,sizeof line,"%02X",t->vol);big_cell(v,r,0,28,y,20,line);
                ct_format(line,sizeof line,"%02X",t->tsp);big_cell(v,r,1,60,y,20,line);
                for(unsigned c=0;c<2;++c){command_cell(v,r,c+2,96+c*42,y,t->command[c],t->value[c],v->instrument_data.type);}}

        }
        big_scrollbar(v->page==CT_SONG_PAGE?start+29:first_y,end,v->first_row,v->visible_rows,v->page==CT_SONG_PAGE?256:16,"K4");
        if(v->page==CT_PHRASE_PAGE&&v->scope_enabled){
            /* The spare right lane shows only this phrase's sounding voice. */
            unsigned x0=v->instrument_names?198:command_x+3*big_font+5,w=225-x0,y0=first_y+14;plate(x0,y0,w,45,theme->surfaceInset);
            column_label(x0+3,y0+3,"WAVE");int previous=0;
            for(unsigned x=0;x<w-2;++x){int y=26-v->scope_samples[x*(CT_SCOPE_FRAMES-1)/(w-2)]/512;
                if(y<14)y=14;if(y>40)y=40;
                int lo=x&&previous<y?previous:y,hi=x&&previous>y?previous:y;
                rect(x0+1+x,y0+lo,1,hi-lo+1,FG);previous=y;}
        }
        help=v->page==CT_SONG_PAGE?"[ALG] COLUMN [K4] ROW [SELECT] SCROLL [K3] VALUE [GLO+OCT] SCREEN":v->page==CT_CHAIN_PAGE?"[ALG] COLUMN [K4] ROW [SELECT/K3] VALUE [EDIT EDIT] CLEAR [SAVE] PASTE/SAVE [GLO+OCT] SCREEN":(v->page==CT_PHRASE_PAGE||v->page==CT_TABLE_PAGE)&&v->cursor_col>=2?"[K1] CMD [K2] HI [K3] LO [EDIT EDIT] CLEAR [SAVE] PASTE/SAVE [ALG] COLUMN [K4] ROW [SELECT] SCROLL [GLO+OCT] SCREEN":"[ALG] COLUMN [K4] ROW [SELECT] SCROLL [K1/K2/K3] VALUE [EDIT EDIT] CLEAR [SAVE] PASTE/SAVE [GLO+OCT] SCREEN";
        if(v->page==CT_PHRASE_PAGE)help="[ALG] COLUMN [K4] ROW [SELECT] SCROLL [K1/K2/K3] VALUE [GLO] NOTE/CMD [EDIT EDIT] CLEAR [SAVE] PASTE/SAVE";
        if(v->cursor_col>=2&&((v->page==CT_PHRASE_PAGE&&v->steps[v->row].fx=='W'&&v->step_types[v->row]==CT_PULSE)||(v->page==CT_TABLE_PAGE&&v->lsdj_table.row[v->row].command[v->cursor_col-2]=='W'&&v->instrument_data.type==CT_PULSE)))help="[K1] CMD [K2/K3] WAVE [ALG] COLUMN [K4] ROW [SELECT] SCROLL [EDIT EDIT] CLEAR [OCT++SAVE] REPEAT PASTE";

    }else if(v->page==CT_GLOBAL_PAGE){
        static const char *items[]={"NAME","TEMPO","SWING","INSTRUMENT","TEXT INPUT","FONT","HELP LINE","SCOPE","THEME","SAVE/LOAD PROJ","SAVE SETTINGS","PURGE SEQ","PURGE INSTR","PROJECT TO PRESET","SAVE PRESET EDITS","MIXER","HOTKEYS/GUIDE","AUTOSAVE","RESTORE AUTOSAVE","RESET PRESETS","SYNC","MIDI CHANNEL","BEATS / BAR","USB MODE","METRONOME"};
        unsigned count=(240-body-(v->help_enabled?14:0))/14,first=v->scroll,total=ct_settings_count();
        for(unsigned i=0;i<count&&first+i<total;++i){unsigned r=ct_settings_row(first+i);value[0]=0;
            int n=r==CT_SET_METRONOME?v->metronome:r==CT_SET_SYNC?v->sync_mode:r==CT_SET_MIDI_CH?v->midi_channel:r==CT_SET_BEATS?v->beats:r==CT_SET_USB_HOST?v->usb_host:r==CT_SET_TEMPO?v->bpm:r==CT_SET_SWING?v->swing:r==CT_SET_NAMES?v->instrument_names:r==CT_SET_TEXT?v->text_entry_mode:r==CT_SET_LAYOUT?(int)ct_font_index(v->layout):r==CT_SET_HELP?v->help_enabled:r==CT_SET_SCOPE?v->scope_enabled:r==CT_SET_AUTOSAVE?v->autosave:v->theme;
            if(r==v->settings_cursor&&v->settings_edit)n=v->settings_value;
            if(!r)ct_format(value,sizeof value,"%.12s",v->project_name);
            else if(r==CT_SET_AUTOSAVE){static const unsigned minutes[]={0,5,8,10,15,20,25,30};if(n)ct_format(value,sizeof value,"%u MIN",minutes[n<8?n:0]);else ct_format(value,sizeof value,"OFF");}
            else if(r==CT_SET_SYNC){static const char *m[]={"INTERNAL","AUTO","MIDI IN","USB MIDI"};strcpy(value,m[n&3]);}
            else if(r==CT_SET_MIDI_CH){if(n)ct_format(value,sizeof value,"%u",n);else strcpy(value,"OMNI");}
            else if(r==CT_SET_BEATS)ct_format(value,sizeof value,"%u / 4",n);
            else if(r==CT_SET_USB_HOST)strcpy(value,n?"HOST":"DEVICE");
            else if(r==CT_SET_NAMES)ct_format(value,sizeof value,"%s",n?"NAME5":"NUMBER");
            else if(r==CT_SET_TEXT)ct_format(value,sizeof value,"%s","KNOBS");
            else if(r==CT_SET_LAYOUT){
#ifdef CT_PUBLIC_ASSETS
                strcpy(value,n==1?"SOLID":"CHIP CLASSIC");
#else
                strcpy(value,"ZERO");
#endif
            }
            else if(r==CT_SET_METRONOME||r==CT_SET_HELP||r==CT_SET_SCOPE)ct_format(value,sizeof value,"%s",n?"ON":"OFF");
            else if(r==CT_SET_THEME)ct_format(value,sizeof value,"%s",n==0?"BLUE/CORAL":ct_themes[n>0&&n<CT_THEME_COUNT?n:CT_THEME_DEFAULT].name);
            else if(r<CT_SET_NAMES)ct_format(value,sizeof value,"%d",n);
            unsigned y=body+i*14;
            if(r==v->settings_cursor)row_plate(3,y,234,large_selection());
            big_text(6,(int)y,items[r],big_ink(r==v->settings_cursor,0));
            if(*value)big_text(236-(int)big_font*(int)strlen(value),(int)y,value,big_ink(r==v->settings_cursor,1));
        }help="[SELECT] SCROLL [ALGORITHM] ROW [GLO] OPEN/OK [K3/K4] VALUE [HOME] SONG";
        /* Minimal scrollbar makes an offscreen part of the same menu explicit. */
        if(count<total){unsigned height=count*14,thumb=height*count/total;
            rect(239,body,1,height,theme->surfaceInset);
            rect(239,body+(height-thumb)*first/(total-count),1,thumb,DIM);}
    }else if(v->page==CT_INST_PAGE){
        if(v->inst_page==1){
            CtLsdjInstrument n=v->lsdj_instrument;ct_lsdj_defaults(&n,&v->instrument_data);
            big_text(4,body+2,"ADSR",FG);
            if(v->env_master_available){
                CtInstrument env=v->instrument_data;uint8_t values[4];ct_adsr_values(&env,&v->lsdj_instrument,values);
                env.attack=values[0];env.decay=values[1];env.sustain=values[2];env.release=values[3];
                adsr_graph(&env,4,57,231,105);
                static const char *names[]={"ATTACK","DECAY","SUSTAIN","RELEASE"};
                for(unsigned i=0;i<4;++i){unsigned x=3+i*59;
                    plate(x,181,56,36,i==v->parameter_focus?large_selection():theme->surfaceInset);
                    ct_format(line,sizeof line,"K%u %c",i+1,names[i][0]);column_label_ink(x+5,185,line,big_ink(i==v->parameter_focus,0));
                    ct_format(line,sizeof line,i==2?"%u%%":"%ums",i==2?values[i]*100/15:ct_adsr_ms(values[i]));column_label_ink(x+3,202,line,big_ink(i==v->parameter_focus,0));
                }
                column_label(4,171,n.profile&CT_ENV_ADSR?"INSTRUMENT ENVELOPE":"TURN K1-K4 TO APPLY");
            }else {big_text(12,80,"OWN ENVELOPES",DIM);column_label(12,105,"DRUMS / NOISE / KIT");}
            help="[K1] ATTACK [K2] DECAY [K3] SUSTAIN [K4] RELEASE [ENV] BACK";
        }else {unsigned total=ct_lsdj_rows(v->instrument_data.type,v->lsdj_instrument.profile),has_env=v->instrument_data.type!=CT_SAMPLE;
            unsigned count=(226-body-(has_env?28:0))/14,first=v->inst_cursor>=count?v->inst_cursor-count+1:0,offset=0;
            CtLsdjInstrument n=v->lsdj_instrument;ct_lsdj_defaults(&n,&v->instrument_data);
            for(unsigned i=0;i<count&&first+i<total;++i){unsigned r=first+i,y=body+i*14+offset,field=ct_lsdj_row(v->instrument_data.type,v->lsdj_instrument.profile,r);char key[32];ct_lsdj_field(v,r,key,value);
                unsigned selected=r==v->inst_cursor;big_text(2,y,key,FG);
                unsigned width=(unsigned)strlen(value)*big_font;if(field==7&&v->instrument_data.type!=CT_NOISE&&(n.profile&CT_PROFILE_MASK)==2)width+=30;if(width<20)width=20;if(width>120)width=120;
                unsigned x=222-width;uint16_t bg=selected?large_selection():theme->surfaceInset;
                if(field==2){
                    CtInstrument env=v->instrument_data;uint8_t values[4];ct_adsr_values(&env,&v->lsdj_instrument,values);
                    env.attack=values[0];env.decay=values[1];env.sustain=values[2];env.release=values[3];
                    for(unsigned a=0;a<4;++a){unsigned xx=79+a*39,focus=selected&&a==v->parameter_focus;
                        ct_format(value,sizeof value,"%c%u","ADSR"[a],values[a]);row_plate(xx-1,y,38,focus?large_selection():theme->surfaceInset);
                        column_label_ink(xx,y+2,value,big_ink(focus,0));}
                    adsr_graph(&env,6,y+16,221,23);offset+=28;
                }else {row_plate(x-1,y,width+2,bg);
                    if(field==3&&v->instrument_data.type==CT_PULSE)pulse_icon(202,y,n.duty,big_ink(selected,0));
                    else if(field==CT_INST_TABLE_ROW){static const char *mode[]={"TICK","TICK","STEP"};rect(x-1,y,width+2,big_font,BG);row_plate(122,y,4*big_font+2,bg);big_text(123,y,mode[n.table_mode%3],big_ink(selected,0));row_plate(198,y,2*big_font+2,bg);if(v->table_id==CT_EMPTY)strcpy(line,"--");else ct_format(line,sizeof line,"%02X",v->table_id);big_text(199,y,line,big_ink(selected,0));}
                    else if(field==4)output_icon(202,y,n.output,selected,bg);
                    else if(field==18){big_fit(x,y,value,12,big_ink(selected,0));plate(202,y,20,10,bg);output_icon(202,y,n.output,selected,bg);}
                    else if(field==7&&v->instrument_data.type!=CT_NOISE&&(n.profile&CT_PROFILE_MASK)==2){
                        big_text(x,y,value,big_ink(selected,0));unsigned last=0,shape=n.vibrato%6;
                        for(unsigned px=0;px<20;++px){unsigned phase=px%10,h=shape/2==1?phase*8/10:shape/2==2?(phase<5?0:7):(phase<5?phase:9-phase)*7/4;
                            if(shape&1)h=7-h;unsigned low=px?(h<last?h:last):h,high=px?(h>last?h:last):h;
                            rect(202+px,y+1+low,1,high-low+1,big_ink(selected,0));last=h;}}
                    else big_fit(x,y,value,width/big_font,big_ink(selected,0));}
            }
            if(total>count)big_scrollbar(body,226,first,count,total,"SELECT");
            help=ct_lsdj_row(v->instrument_data.type,v->lsdj_instrument.profile,v->inst_cursor)==2?
                "[SELECT/ALGORITHM] ROW [K1] ATTACK [K2] DECAY [K3] SUSTAIN [K4] RELEASE":
                "[SELECT/ALGORITHM] ROW [K1-K4] VALUE [K3] LEFT [K4] RIGHT [GLO+OCT-] BACK";
        }

    }else if(v->page==CT_SYNTH_PAGE){
        const CtLsdjSynth *n=&v->lsdj_synth;
        static const char *keys[]={"WAVE","FILTER","DIST","PHASE"};
        static const char *signals[]={"PULSE","SAW","TRIANGLE"},*filters[]={"LOWP","HIGHP","BANDP","ALLP"},*modes[]={"NORMAL","RESYNC","RESYN2","PINCH","WARP"};
        for(unsigned r=0;r<4;++r){unsigned y=body+r*16;unsigned selected=v->scroll==r;big_text(6,y,keys[r],DIM);
            row_plate(120,y,102,selected?large_selection():theme->surfaceInset);
            const char *text=r==0?signals[n->signal%3]:r==1?filters[n->filter%4]:r==2?(n->dist==2?"FOLD":n->dist?"WRAP":"CLIP"):modes[n->phase_mode%5];if(r)big_text(122,y,text,big_ink(selected,0));else {unsigned previous=0;uint16_t ink=big_ink(selected,0);
                for(unsigned j=0;j<96;++j){unsigned phase=j%24,h=!n->signal?(phase<12?0:8):n->signal==1?phase*8/23:(phase<12?phase:23-phase)*8/11;
                    unsigned lo=j&&previous<h?previous:h,hi=j&&previous>h?previous:h;rect(122+j,y+1+lo,1,hi-lo+1,ink);previous=h;}}}
        unsigned y=body+74;big_text(6,y,"WAVE",DIM);ct_format(line,sizeof line,"%02X-%02X",v->lsdj_instrument.synth*16,v->lsdj_instrument.synth*16+15);big_text(122,y,line,FG);
        column_label(126,y+17,"START");column_label(186,y+17,"END");
        static const char *params[]={"VOLUME","CUTOFF","Q","VSHIFT","LIMIT","PHASE"};
        for(unsigned r=0;r<6;++r){unsigned yy=y+28+r*14;const uint8_t *p=r==0?n->volume:r==1?n->cutoff:r==2?n->q:r==3?n->vshift:r==4?n->limit:n->phase;
            big_text(6,yy,params[r],DIM);for(unsigned c=0;c<2;++c){unsigned selected=v->scroll==r+5,x=126+c*60;
                row_plate(x-1,yy,2*big_font+2,selected?large_selection():theme->surfaceInset);ct_format(line,sizeof line,"%02X",p[c]);big_text(x,yy,line,big_ink(selected,0));}}
        help="[SELECT] ROW [K3] START [K4] END [GLO+OCT-] INSTRUMENT";
    }else if(v->page==CT_MIX_PAGE){
        
        for(unsigned i=0;i<CT_TRACKS;++i){unsigned x=8+i*45;int db=ct_mixer_db10(v->volumes[i]);
            static const char *names[]={"PU1","PU2","WAV","NOI","UNI"};column_label(x,body+6,names[i]);
            if(i==v->cursor_col)rect(x,body+17,26,1,ACCENT);
            if(i)ct_format(line,sizeof line,"K%u",i);else strcpy(line,"ALG");column_label(x+4,body+169,line);
            unsigned yy=body+32+(CT_MIX_MAX-v->volumes[i])*120/CT_MIX_MAX;
            rect(x+12,body+32,2,120,theme->surfaceInset);rect(x+4,body+32+(CT_MIX_MAX-15)*120/CT_MIX_MAX,18,1,DIM);
            rect(x+9,yy,8,body+152-yy,ACCENT);rect(x+3,yy,20,4,FG);
            if(!v->volumes[i])strcpy(value,"MUTE");else ct_format(value,sizeof value,"%+d",db/10);
            big_text(x-2,body+188,value,FG);}
        help="[SELECT] TRACK [ALG] PU1 [K1] PU2 [K2] WAV [K3] NOI [K4] UNI 0 DB UNITY +6 DB MAX [GLO/FX] BACK";

    }else if(v->page==CT_FILES_PAGE){
        big_text(6,body,"WRITE",DIM);big_fit(82,body,v->project_name,12,FG);
        static const char *buttons[]={"SAVE","EDIT","ENV"},*actions[]={"WRITE","LOAD","RENAME"};
        for(unsigned j=0;j<3;++j){unsigned x=4+j*80,n=(unsigned)strlen(buttons[j]);plate(x,body+13,n*8,12,0xc618);
            for(unsigned c=0;buttons[j][c];++c)big_char(x+c*8,body+15,buttons[j][c],0x1082);
            column_label(x+n*8+2,body+16,actions[j]);}
        column_label(4,body+30,"LFO: DELETE PROJECT");
        unsigned list_y=body+44,end=240-(v->help_enabled?14:0),count=(end-list_y-14)/14,selected=0;
        if(!count)count=1;for(unsigned i=0;i<v->file_count;++i){if(v->files[i].slot==v->file_slot)selected=i;}
        unsigned first=selected>=count?selected-count+1:0;
        for(unsigned i=first;i<v->file_count&&i<first+count;++i){unsigned y=list_y+(i-first)*14;const CtProjectFile *e=&v->files[i];if(i==selected)row_plate(3,y,234,large_selection());
            ct_format(line,sizeof line,"%02u",e->slot);big_text(4,y,line,big_ink(i==selected,1));big_fit(36,y,e->status==1?e->name:e->status==3?"NEEDS SETUP":e->status?"IO ERROR":"+ NEW PROJECT",13,big_ink(i==selected,0));}
#ifdef CT_FELUCCA
        ct_format(line,sizeof line,"%02X/%02X BLK",v->file_blocks_used,v->file_blocks_total);
#else
        ct_format(line,sizeof line,"%u/%u BLK",v->file_blocks_used,v->file_blocks_total);
#endif
        big_text(6,end-12,line,DIM);
        help="[SELECT/ALG/K4] SLOT [SAVE] NAME/WRITE [EDIT] LOAD [ENV] RENAME [LFO] DELETE [FX] BACK [HOME] SONG";
    }else if(v->page==CT_GUIDE_PAGE){unsigned count=big_menu_count(v),first=v->guide_scroll;if(first>CT_GUIDE_LINES-count)first=CT_GUIDE_LINES-count;
        for(unsigned i=0;i<count;++i){unsigned y=body+i*24;const char *key=guide[first+i].key,*desc=guide[first+i].description;
            ct_format(line,sizeof line,"%s%s%s",key,*key?" ":"",desc);unsigned keys=(unsigned)strlen(key);
            if(keys)plate(6,y-1,keys*8,12,0xc618);
            for(unsigned c=0;line[c]&&c<28;++c){unsigned x=6+c*8,yy=y;
                big_char((int)x,(int)yy,line[c],c<keys?0x1082:*key?DIM:FG);}}
        help="[SELECT/K4] SCROLL [GLO/FX] BACK [HOME] SONG";
    }else if(v->page==CT_LIBRARY_PAGE){
        bank_screen(v,body);
        help="[SELECT/ALG/K4] ROW [EDIT] CONTENT [SEL] RENAME [GLO] SELECT/OPEN [OCT-+GLO] BACK [SAVE] SAVE";

    }else if(v->page==CT_SCALE_PAGE){
        static const char *keys[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        static const char *modes[]={"NATURAL","HARMONIC","MELODIC","PHRYGIAN","BLUES"};
        big_text(8,38,"KEY",DIM);big_text(110,38,v->lead_scale_enabled?keys[v->lead_scale.key%12]:"OFF",FG);
        big_text(8,68,"SCALE",DIM);big_text(110,68,v->lead_scale.minor?"MINOR":"MAJOR",FG);
        big_text(8,98,modes[v->lead_scale.mode%5],FG);
        uint8_t scale[7];unsigned count=ct_tonal_scale(&v->lead_scale,scale);
        for(unsigned k=0;k<12;++k){unsigned active=0;for(unsigned n=0;n<count;++n)if(scale[n]==k)active=1;
            unsigned x=8+(k%6)*38,y=143+(k/6)*31;plate(x-2,y-3,33,24,active&&v->lead_scale_enabled?large_selection():theme->surfaceInset);big_text(x,y,keys[k],big_ink(active&&v->lead_scale_enabled,0));}
        help="[K1] OFF/KEY [K2] MAJ/MIN [SELECT/ALG/K3/K4] SCALE [LFO] BACK 2X LFO ON/OFF";
    }else if(v->page==CT_LIVE_PAGE){
        if(v->live_mode==CT_ARP){arp_tabs(v);
          if(v->arp_source==CT_ARP_TONAL)tonal_screen(v);
          else {if(v->arp_source)big_fit(6,47,v->instrument_data.name,12,DIM);
            if(v->arp_source){ct_format(line,sizeof line,"SUSTAIN %s",v->arp_sustain?"ON":"OFF");big_text(6,184,line,FG);}
            if(v->arp_source)column_label(160,186,"SEL ON/OFF");
            if(v->arp_source){if(!v->arp_div)ct_format(line,sizeof line,"GRID C OCT %u",v->arp_octaves);else ct_format(line,sizeof line,"GRID 1/%u OCT %u",16/ct_arp_grid_rows(v->arp_div),v->arp_octaves);big_text(6,207,line,FG);}}}
        if(!v->arp_source)bank_screen(v,43);
        else if(v->arp_source!=CT_ARP_TONAL)live_wave(v);
        help=v->arp_source==CT_ARP_TONAL?"[ARP] TAB [K1] KEY [K2] MAJ/MIN [K3] GRID [K4] REG [SELECT] SCALE [ALG] JAZZ":!v->arp_source?"[SELECT/ALG/K4] ROW [EDIT] CONTENT [SEL] RENAME [GLO] SELECT [ARP] CLOSE":"[PRESETS] LEAD [SEL] SUSTAIN [K2] GRID [K3] OCTAVES [REC] RECORD";
    }
    if(v->name_dialog==3||v->name_dialog==4||v->name_dialog==6){rect(0,14,240,226,BG);big_text(6,23,v->name_dialog==6?"SAVE PROJECT":"RENAME",DIM);name_strip(v,72,12);
        column_label(8,108,"SELECT / ALG : CURSOR");column_label(8,121,"K1 / K2 / K3 / K4 : LETTER");column_label(8,134,"SAVE : CONFIRM");column_label(8,147,"EDIT : BACKSPACE");column_label(8,160,"FX : CANCEL");help="[SELECT/ALG] CURSOR [K1/K2/K3/K4] LETTER [EDIT] DELETE [SAVE] OK [FX] CANCEL";
    }
    if(v->help_enabled&&!v->name_dialog)big_ticker(v,help);
    if(v->notice){static const char *notes[]={"","COPIED","PASTED","STOP FIRST","PROJECT SAVED","LOADED","STORAGE ERROR","EMPTY/INVALID","INPUT FULL","PRESET SAVED","PRESET LOADED","IMPORTED","ARP PRINTED","HOLD ROOT","EDITS KEPT","VERSION SAVED","NO FREE SPACE","NO ROOM/TIMING","INSERTED","SETTINGS SAVED","COPIED","CUT","CLEARED","TYPE / SPACE","PASTED","","EMPTY LINK","","CMD PENDING","PURGED SEQ","PURGED INSTR","CHOOSE SLOT","USE NEW VERSION","WAVE OFF","CONVERT LEGACY","BACKUP SAVED","BACKUP RESTORED","BUFFER EMPTY","SOURCE INCOMPLETE","LSDJ DSP PENDING","TYPE / TRACK","INSERT PRESET FIRST","STORAGE NEEDS SETUP","PROJECT DELETED"};rect(0,226,240,14,BG);big_fit(4,227,notes[v->notice<44?v->notice:6],28,ACCENT);}
    if(v->page==CT_PHRASE_PAGE&&v->test_active)title="TEST PHRASE";
    unsigned title_y=start+1;
    if(v->page==CT_SONG_PAGE){unsigned w=34;plate(240-w,title_y,w,14,large_selection());column_label_ink(240-w+3,title_y+3,"SONG",0xffff);ct_format(line,sizeof line,"%u",v->bpm);column_label(208,title_y+17,line);}
    else {big_title(title,title_y);if(v->page==CT_CHAIN_PAGE||v->page==CT_PHRASE_PAGE){ct_format(line,sizeof line,"%u",v->bpm);unsigned x=240-(unsigned)strlen(title)*6-3;column_label(x>30?x-28:2,title_y+3,line);}}
    if(v->battery_level<=100&&(v->page==CT_SONG_PAGE||v->page==CT_CHAIN_PAGE||v->page==CT_PHRASE_PAGE||v->page==CT_LIVE_PAGE||v->page==CT_SCALE_PAGE)){
        unsigned x=v->page==CT_SONG_PAGE?194:240-(unsigned)strlen(title)*6-17;
        if(v->page==CT_CHAIN_PAGE||v->page==CT_PHRASE_PAGE)x-=28;
        title_battery(x,title_y+3,v->battery_level);
    }
    if(v->page==CT_FILES_PAGE||v->page==CT_GUIDE_PAGE||v->page==CT_MIX_PAGE)column_label(4,start+3,"FX BACK");
    big_font=12;scope(v);big_map(v);
    if(v->midi_locked&&!v->map_visible&&v->page!=CT_FILES_PAGE&&v->page!=CT_GUIDE_PAGE&&v->page!=CT_MIX_PAGE){
        /* SONG labels share its title row. Put the external clock status in
         * the scope strip, or use only the free row-number lane without scope. */
        unsigned compact=v->page==CT_SONG_PAGE&&!start,y=start?6:3;
        ct_format(line,sizeof line,compact?"%u/%u":"EXT %u/%u",v->midi_beat,v->beats);
        rect(3,y-1,(unsigned)strlen(line)*6+2,9,BG);
        column_label_ink(4,y,line,v->midi_beat==1?FG:DIM);
    }
    if(v->volume_visible){plate(50,104,140,28,theme->surfaceInset);ct_format(line,sizeof line,"VOLUME %u",v->volume_level);big_text(60,114,line,FG);}
    if(v->name_dialog&&(v->name_dialog<3||v->name_dialog==5)){
        plate(8,80,224,92,theme->surfaceInset);column_label(16,87,(v->name_dialog==2||v->name_dialog==5)?"PRESET NAME":"INSTRUMENT NAME");
        unsigned limit=(v->name_dialog==2||v->name_dialog==5)?32:12,capacity=208/big_font,first=v->text_cursor>=capacity?v->text_cursor-capacity+1:0;
        big_fit(16,102,v->text+first,limit-first<capacity?limit-first:capacity,FG);
        rect(16+(v->text_cursor-first)*big_font,116,big_font-1,1,ACCENT);
        column_label(16,128,"SELECT/ALG: CURSOR  K1-K4: LETTER");column_label(16,141,"EDIT: BACKSPACE");column_label(16,157,"GLO: OK   FX: CANCEL");
    }
    if(v->file_delete_dialog){plate(6,70,228,107,theme->surfaceInset);column_label(16,82,"DELETE SAVED PROJECT?");
        const char *name="";for(unsigned i=0;i<v->file_count;++i)if(v->files[i].slot==v->file_slot)name=v->files[i].name;
        big_fit(16,103,name,12,FG);plate(16,133,92,18,v->confirmation_choice?BG:large_selection());plate(126,133,92,18,v->confirmation_choice?large_selection():BG);
        column_label(22,138,"CANCEL");column_label(136,138,"DELETE");column_label(16,161,"SELECT: CHOOSE  GLO: OK");}
    if(v->factory_edit_dialog){plate(4,41,232,172,theme->surfaceInset);big_text(12,53,"FACTORY PRESET",FG);
        column_label(12,78,"EDIT THIS PREINSTALLED PRESET?");column_label(12,92,"CHANGES STAY IN THE DRAFT.");
        column_label(12,106,"SAVE CONFIRMS REPLACEMENT.");
        plate(10,129,220,30,v->confirmation_choice?theme->surfaceRaised:large_selection());big_text(16,133,"EDIT PRESET",big_ink(!v->confirmation_choice,0));column_label_ink(16,148,"OCT- : CONFIRM",big_ink(!v->confirmation_choice,0));
        plate(10,168,220,32,v->confirmation_choice?large_selection():theme->surfaceRaised);big_text(16,172,"KEEP UNCHANGED",big_ink(v->confirmation_choice,0));column_label_ink(16,189,"OCT+ / FX : CANCEL",big_ink(v->confirmation_choice,0));column_label(12,204,"SELECT / K4: CHOOSE  GLO: OK");
    }
    if(v->table_dialog){plate(4,41,232,172,theme->surfaceInset);big_text(12,53,"FACTORY TABLE",FG);
        column_label(12,79,"THIS TABLE BELONGS TO A");column_label(12,91,"PREINSTALLED INSTRUMENT.");
        column_label(12,112,"EDIT THIS PROJECT TABLE?");
        plate(10,132,220,28,v->confirmation_choice?theme->surfaceRaised:large_selection());big_text(16,136,"EDIT TABLE",big_ink(!v->confirmation_choice,0));column_label_ink(16,150,"OCT- : CONFIRM",big_ink(!v->confirmation_choice,0));
        plate(10,168,220,32,v->confirmation_choice?large_selection():theme->surfaceRaised);big_text(16,172,"KEEP UNCHANGED",big_ink(v->confirmation_choice,0));column_label_ink(16,189,"OCT+ / FX : CANCEL",big_ink(v->confirmation_choice,0));column_label(12,204,"SELECT / K4: CHOOSE  GLO: OK");}
    if(v->tonal_dialog){
        /* Last layer: no scope, popup or navigation map may cover the choice. */
        rect(0,226,240,14,BG);
        plate(5,31,230,181,theme->border);rect(6,32,228,179,theme->surfaceInset);
        plate(6,32,228,23,theme->surfaceRaised);big_text(16,39,"TONAL ARP",FG);
        if(v->tonal_dialog==4){
            big_text(16,66,"NO FREE TABLE",FG);
            column_label(16,85,"SHARED TABLES ARE PROTECTED.");
            column_label(16,97,"NOTHING WAS CHANGED.");
        }else {
            big_text(16,66,"TABLE CONTAINS C",FG);
            column_label(16,82,"C = ARPEGGIO COMMAND IN THE");
            column_label(16,93,"CURRENT INSTRUMENT TABLE.");
            column_label(16,104,"REMOVE C TO USE TONAL ARP?");
        }
        plate(13,117,214,35,theme->controlBackground);
        big_text(19,122,v->tonal_dialog==2||v->tonal_dialog==3?"PREPARING...":"REMOVE C + ENABLE",v->tonal_dialog==4?DIM:FG);
        column_label(19,139,"OCT- : 1ST OPTION");
        plate(13,162,214,35,theme->controlBackground);big_text(19,167,"DO NOT ENABLE",FG);
        column_label(19,184,"OCT+ : 2ND OPTION");
    }
}
