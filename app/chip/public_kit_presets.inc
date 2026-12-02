/* Public two-bank recipes. Code GPL-3.0-only; PCM licenses in assets/kits/public. */
#include "public_kit_bank.inc"
static const struct {uint8_t source;const char *name;} kit_entries[] CT_DATA={
 {71,"TR-808"},{75,"TR-909"}
};
static int ct_public_kit_preset(unsigned source,CtPreset *out){
 if(source<62||source>80)return 1;
 unsigned bank=source<65?2:source<71?3:source<75?2:3;
 ct_preset_init(out);
 const char *name=bank==2?"TR-808":"TR-909";
 memset(out->name,0,12);strcpy(out->name,name);
 CtInstrument *in=&out->instrument[0];memcpy(in->name,out->name,12);
 in->type=CT_SAMPLE;in->category=CT_CAT_DRUMS;
 in->attack=in->decay=in->release=0;in->sustain=in->volume=15;
 memset(&out->lsdj_instrument[0],0,sizeof out->lsdj_instrument[0]);
 ct_lsdj_defaults(&out->lsdj_instrument[0],in);
 out->lsdj_instrument[0].kit[0]=(uint8_t)(0x80|bank);
 out->sample_count=0;
 return !ct_bundle_valid(out);
}
