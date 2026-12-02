#include "chip.h"
#include "storage_layout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
void web_init(unsigned keep);
uint8_t *web_flash(void);
unsigned web_revision(void);
uint16_t *web_screen(void);
static CtPreset b, loaded;
static CtState s;
static CtSample saved[CT_SAMPLES];
static long long render(unsigned blocks){
 long long energy=0;int32_t out[256];
 for(unsigned j=0;j<blocks;++j){ct_render(&s,out,128);for(unsigned n=0;n<256;++n){assert(out[n]>=-8388608&&out[n]<=8388607);energy+=out[n]<0?-(long long)out[n]:out[n];}}
 return energy;
}
static void knob(unsigned index,int delta){CtInput input={0};input.encoders[index]=(int16_t)delta;ct_lsdj_knobs(&s,&input);}
static void setting_knob(unsigned index,int delta){CtInput input={0};input.encoders[index]=(int16_t)delta;ct_input(&s,&input);}
static void tap(unsigned button){CtInput input={0};input.buttons=1U<<button;ct_input(&s,&input);input.buttons=0;ct_input(&s,&input);}
static uint32_t font_crc(const uint8_t *p,unsigned n){uint32_t c=~0U;while(n--){c^=*p++;for(unsigned i=0;i<8;++i)c=(c>>1)^((0U-(c&1U))&0xedb88320U);}return ~c;}
static void font_put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
static void font_reseal(uint8_t *p){font_put32(p+16,font_crc(p+32,7));font_put32(p+20,font_crc(p,20));}
static void screenshot(const CtView *v,uint16_t *dest){for(unsigned band=0;band<15;++band)chip_draw(v,band);memcpy(dest,web_screen(),240*240*2);}
static void row_bounds(void){
 static CtView v;static uint16_t plain[240*240],selected[240*240];ct_init(&s);ct_view(&s,&v);
 v.boot_frame=v.notice=v.map_visible=v.scope_enabled=v.selection=0;v.ghost_note=CT_EMPTY;v.play_row=CT_EMPTY;
 for(unsigned font=0;font<CT_FONT_COUNT;++font)for(unsigned help=0;help<2;++help)for(unsigned theme=0;theme<CT_THEME_COUNT;++theme){
  v.layout=(uint8_t)ct_font_id(font);v.help_enabled=(uint8_t)help;v.theme=(uint8_t)theme;unsigned height=help?12:13,end=help?226:240;
  v.page=CT_GLOBAL_PAGE;v.scroll=0;v.settings_cursor=CT_SET_USB_HOST;screenshot(&v,plain);
  for(unsigned row=0;row<(end-16)/14;++row){v.settings_cursor=(uint8_t)ct_settings_row(row);screenshot(&v,selected);unsigned changed=0;
   for(unsigned y=0;y<end;++y)for(unsigned x=0;x<240;++x)if(plain[y*240+x]!=selected[y*240+x]){assert(y>=16+row*14&&y<16+row*14+height);++changed;}assert(changed);
  }
  static const uint8_t grids[]={CT_SONG_PAGE,CT_CHAIN_PAGE,CT_PHRASE_PAGE,CT_TABLE_PAGE};
  for(unsigned g=0;g<4;++g){v.page=grids[g];v.visible_rows=help?14:15;v.first_row=0;v.row=v.song_edit=15;v.cursor_col=0;screenshot(&v,plain);
   v.row=v.song_edit=3;screenshot(&v,selected);unsigned y0=(v.page==CT_SONG_PAGE?11:end-v.visible_rows*CT_GRID_PITCH)+3*CT_GRID_PITCH+1,changed=0;
   for(unsigned y=0;y<end;++y)for(unsigned x=0;x<240;++x)if(plain[y*240+x]!=selected[y*240+x]){assert(y>=y0&&y<y0+height);++changed;}assert(changed);
  }
 }
 puts("PASS row highlight: complete rendered settings and four grids change only inside the selected row, both fonts/sizes and all themes");
}
static void fonts(void){
 ct_init(&s);assert(s.layout==CT_LAYOUT_CLASSIC&&CT_FONT_COUNT==2);
 unsigned rows=0;for(unsigned i=0;i<ct_settings_count();++i)rows+=ct_settings_row(i)==CT_SET_LAYOUT;assert(rows==1);
 s.page=CT_GLOBAL_PAGE;s.settings_cursor=CT_SET_LAYOUT;
 static CtView v;uint8_t classic[64],solid[64];
 ct_view(&s,&v);chip_draw(&v,0);for(unsigned i=0;i<64;++i)classic[i]=(uint8_t)chip_font_alpha('A',i%8,i/8);
 setting_knob(5,1);assert(s.layout==CT_LAYOUT_SOLID);
 ct_view(&s,&v);chip_draw(&v,0);for(unsigned i=0;i<64;++i)solid[i]=(uint8_t)chip_font_alpha('A',i%8,i/8);
 assert(memcmp(classic,solid,sizeof classic));
 setting_knob(5,1);assert(s.layout==CT_LAYOUT_SOLID);
 setting_knob(4,-1);assert(s.layout==CT_LAYOUT_CLASSIC);
 tap(CT_GLO);assert(s.layout==CT_LAYOUT_SOLID);tap(CT_GLO);assert(s.layout==CT_LAYOUT_CLASSIC);
 ct_view(&s,&v);chip_draw(&v,0);for(unsigned i=0;i<64;++i)assert(classic[i]==chip_font_alpha('A',i%8,i/8));
 uint8_t names,text,theme,help,scope,layout;
 assert(!chip_preferences_store(0,0,0,1,1,CT_LAYOUT_CLASSIC));
 assert(!chip_preferences_store(0,0,0,1,1,CT_LAYOUT_SOLID));
 assert(!chip_preferences_load(&names,&text,&theme,&help,&scope,&layout)&&layout==CT_LAYOUT_SOLID);
 uint8_t *flash=web_flash(),*newest=flash+CT_STORE_PREFS+4096;
 assert(newest[4]==14&&newest[37]==CT_LAYOUT_SOLID);
 newest[37]=255;font_reseal(newest); /* CRC-valid unknown ID falls back to older bank. */
 assert(!chip_preferences_load(&names,&text,&theme,&help,&scope,&layout)&&layout==CT_LAYOUT_CLASSIC);
 newest[37]=CT_LAYOUT_ZERO;font_put32(newest+4,13);font_reseal(newest);
 unsigned writes=web_revision();assert(!chip_preferences_load(&names,&text,&theme,&help,&scope,&layout)&&layout==CT_LAYOUT_CLASSIC);assert(web_revision()==writes);
 for(unsigned old=0;old<CT_LAYOUT_COUNT;++old){newest[37]=(uint8_t)old;font_reseal(newest);assert(!chip_preferences_load(&names,&text,&theme,&help,&scope,&layout)&&layout==CT_LAYOUT_CLASSIC);}
 assert(web_revision()==writes);
 assert(!chip_preferences_store(0,0,0,1,1,CT_LAYOUT_SOLID));
 web_init(1);assert(!chip_preferences_load(&names,&text,&theme,&help,&scope,&layout)&&layout==CT_LAYOUT_SOLID);
 puts("PASS fonts: CLASSIC default, SOLID, K3/K4/GLO, rendering, A/B persistence, reboot, old IDs read-only, invalid ID recovery");
}
int main(void){
 web_init(0);fonts();row_bounds();unsigned available=0;
 for(unsigned i=0;i<CT_FACTORY_PRESETS;++i){if(ct_user_preset(i,&b))continue;++available;assert(ct_bundle_valid(&b));assert(b.sample_count==0);}
 /* Historical source IDs resolve to the two banks, with no embedded user PCM. */
 for(unsigned id=62;id<=80;++id){assert(!ct_user_preset(id,&b));assert(!strncmp(b.name,"TR-",3));assert(!b.sample_count);assert(!ct_kit_sample_mask(&b.instrument[0],&b.lsdj_instrument[0]));}
 assert(!ct_kit_read(0,&b)&&!strcmp(b.name,"TR-808"));
 assert(!ct_kit_read(1,&b)&&!strcmp(b.name,"TR-909"));assert(ct_kit_read(2,&b));
 static const char *names[2][15]={
  {"BD-","SD-","CHH","OHH","HT-","MT-","LT-","CYM","HCO","LCO","MAL","RIM","CLA","COW","CLP"},
  {"BD-","SD-","CHH","OHH","HT-","MT-","LT-","CCY","RCY","RIM","CLP"}};
 unsigned samples=0,long_samples=0;
 for(unsigned bank=2;bank<4;++bank){assert(ct_kit_count(bank)==(bank==2?15:11));
  for(unsigned note=1;note<=ct_kit_count(bank);++note){
   unsigned frames=0,rate=0,alias_frames=0,alias_rate=0;
   const uint8_t *p=ct_rom_kit(bank,note,&frames,&rate);
   assert(p&&frames>32&&!(frames&1)&&rate==11468);
   assert(p==ct_rom_kit(bank-2,note,&alias_frames,&alias_rate)&&frames==alias_frames&&rate==alias_rate);
   assert(!strcmp(ct_kit_name(bank,note-1),names[bank-2][note-1]));
   unsigned moving=0;for(unsigned i=0;i<frames/2;++i)moving+=p[i]!=0x88;assert(moving>16);
   for(unsigned i=frames/2-16;i<frames/2;++i)assert(p[i]==0x88);
   ++samples;long_samples+=frames>CT_SAMPLE_FRAMES;
  }
  unsigned n,r;assert(!ct_rom_kit(bank,0,&n,&r));assert(!ct_rom_kit(bank,ct_kit_count(bank)+1,&n,&r));assert(!strcmp(ct_kit_name(bank,ct_kit_count(bank)),"---"));
  /* Every key and MIDI note wraps; every physical key produces finite audio. */
  ct_init(&s);s.page=CT_INST_PAGE;s.instrument=0;s.arp_active=0;
  assert(!ct_kit_read(bank-2,&b));assert(!ct_kit_apply(&s,&b));ct_select_instrument(&s);
  for(unsigned key=0;key<27;++key){CtInput input={0};input.keys=1U<<key;ct_input(&s,&input);
   assert(s.key_note[key]==key%ct_kit_count(bank));
   unsigned frames,rate;assert(ct_rom_kit(bank,key%ct_kit_count(bank)+1,&frames,&rate));
   assert(s.voice[CT_TRACKS].native.kit_stream[0].frames==frames);
   assert(render(24)>1000);render(frames*44100/rate/128+4);
   assert(!s.voice[CT_TRACKS].native.kit_stream[0].active);
   input.keys=0;ct_input(&s,&input);render(2);
  }
  for(unsigned note=0;note<128;++note){ct_midi_receive(&s,1,9|(0x90U<<8)|(note<<16)|(100U<<24),0);
   assert(s.midi.played[note]==(note+ct_kit_count(bank)*53-53)%ct_kit_count(bank));ct_midi_receive(&s,1,8|(0x80U<<8)|(note<<16),0);}
  /* Full user sample pool and an existing TABLE survive bank replacement. */
  ct_init(&s);s.instrument=0;
  for(unsigned i=0;i<CT_SAMPLES;++i){s.project.instrument[i+1].type=CT_SAMPLE;s.project.instrument[i+1].sample_slot=(uint8_t)i;s.project.lsdj_instrument[i+1].kit[0]=0;memset(&s.project.sample[i],0x55+i,sizeof s.project.sample[i]);}
  memcpy(saved,s.project.sample,sizeof saved);s.project.instrument[0].table[3].pitch=7;
  for(unsigned i=0;i<300;++i){assert(!ct_kit_read(i&1,&b));assert(!ct_kit_apply(&s,&b));}
  assert(!memcmp(saved,s.project.sample,sizeof saved));assert(s.project.instrument[0].table[3].pitch==7);
  assert(!ct_kit_read(bank-2,&b));assert(!chip_bundle_store(bank-2,&b));assert(!chip_bundle_load(bank-2,&loaded));assert(!memcmp(&loaded,&b,sizeof b));
 }
 assert(samples==26&&long_samples>10);
 /* Browser preset edits do not allocate user PCM for built-ins either. */
 ct_init(&s);s.bundle_edit=1;s.bundle_instrument=0;ct_preset_init(&s.preview);
 assert(!ct_kit_read(0,&b));assert(!ct_kit_apply(&s,&b));assert(!s.preview.sample_count&&ct_bundle_valid(&s.preview));
 s.page=CT_INST_PAGE;s.inst_cursor=3;
 knob(5,1);assert(s.preview.lsdj_instrument[0].kit[0]==0x83&&!s.preview.sample_count);
 knob(5,1);assert(s.preview.lsdj_instrument[0].kit[0]==0x40&&s.preview.sample_count==1);
 knob(5,3);assert(s.preview.lsdj_instrument[0].kit[0]==0x43&&s.preview.sample_count==4);
 knob(5,-4);assert(s.preview.lsdj_instrument[0].kit[0]==0x83);
 knob(5,-1);assert(s.preview.lsdj_instrument[0].kit[0]==0x82);
 /* New KIT type starts at 808. Selecting a user slot then allocates that slot. */
 ct_preset_init(&s.preview);s.inst_cursor=1;knob(5,3);
 assert(s.preview.instrument[0].type==CT_SAMPLE&&s.preview.lsdj_instrument[0].kit[0]==0x82&&!s.preview.sample_count&&ct_bundle_valid(&s.preview));
 s.inst_cursor=3;knob(5,-1);assert(!s.preview.lsdj_instrument[0].kit[0]&&s.preview.sample_count==1&&ct_bundle_valid(&s.preview));
 puts("PASS public KITs: 26 samples, exact names/order, long tails, all keys/MIDI wrap, two-bank UI, legacy IDs, full user pool unchanged, 600 bank switches, save/load; no PCM in owner recipes");
 printf("%u valid factory source IDs; %u samples exceed user-slot capacity without truncation\n",available,long_samples);
 return 0;
}
