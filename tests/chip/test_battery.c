#include "chip.h"
#include "battery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
uint16_t *web_screen(void);
static CtState state;
static CtView view;
static uint16_t before[240*240],after[240*240];
static void capture(uint16_t *dest){
    for(unsigned band=0;band<15;++band)chip_draw(&view,band);
    memcpy(dest,web_screen(),sizeof before);
}
static void save(const char *name){
    char path[128];snprintf(path,sizeof path,"qa/battery-%s.ppm",name);
    FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n240 240\n255\n");
    for(unsigned i=0;i<240*240;++i){unsigned p=after[i];
        unsigned char rgb[3]={(p>>11)*255/31,((p>>5)&63)*255/63,(p&31)*255/31};fwrite(rgb,1,3,f);}
    fclose(f);
}
int main(void){
    assert(ct_battery_update(0,100)==255);
    assert(ct_battery_update(530,255)==0);
    assert(ct_battery_update(531,255)==33);
    assert(ct_battery_update(561,255)==67);
    assert(ct_battery_update(591,255)==100);
    assert(ct_battery_update(1023,255)==100);
    static const unsigned at[]={531,561,591};
    static const unsigned fill[]={0,33,67,100};
    for(unsigned n=0;n<3;++n){
        unsigned v=fill[n];
        for(unsigned j=0;j<10000;++j){v=ct_battery_update(at[n]+(j%7)-3,v);assert(v==fill[n]);}
        assert(ct_battery_update(at[n]+4,v)==fill[n+1]);v=fill[n+1];
        for(unsigned j=0;j<10000;++j){v=ct_battery_update(at[n]+(j%9)-4,v);assert(v==fill[n+1]);}
        assert(ct_battery_update(at[n]-5,v)==fill[n]);
    }
    ct_init(&state);ct_view(&state,&view);
    view.boot_frame=view.notice=view.map_visible=view.selection=0;
    view.ghost_note=view.play_row=CT_EMPTY;view.live_mode=CT_ARP;
    static const unsigned pages[]={CT_SONG_PAGE,CT_CHAIN_PAGE,CT_PHRASE_PAGE,CT_LIVE_PAGE,CT_LIVE_PAGE,CT_LIVE_PAGE,CT_SCALE_PAGE,CT_INST_PAGE,CT_GLOBAL_PAGE};
    static const char *names[]={"song","chain","phrase","arp-live","scale-arp","arp-presets","scale-lead","instr","settings"};
    unsigned cases=0;
    for(unsigned font=0;font<CT_FONT_COUNT;++font)for(unsigned theme=0;theme<CT_THEME_COUNT;++theme)for(unsigned scope=0;scope<2;++scope)for(unsigned p=0;p<9;++p){
        view.layout=ct_font_id(font);view.theme=theme;view.scope_enabled=scope;view.page=pages[p];
        view.arp_source=p==4?CT_ARP_TONAL:p==5?CT_ARP_PRESET:CT_ARP_LIVE;
        view.battery_level=255;capture(before);
        for(unsigned level=0;level<4;++level){
            view.battery_level=fill[level];capture(after);unsigned changed=0;
            unsigned x=p==0?194:p==1?147:p==2?141:p==6?163:205;
            unsigned y=4+(ct_scope_visible(view.page,scope)?20:0);
            for(unsigned i=0;i<240*240;++i)if(before[i]!=after[i]){
                assert(p<7);assert(i%240>=x&&i%240<x+10&&i/240>=y&&i/240<y+6);++changed;
            }
            assert((p<7)==(changed>0));++cases;
        }
        if(!font&&theme==CT_THEME_DEFAULT&&scope&&p<7)save(names[p]);
    }
    printf("PASS battery thresholds, hysteresis, unavailable reading and %u rendered cases; pixels outside icon unchanged\n",cases);
}
