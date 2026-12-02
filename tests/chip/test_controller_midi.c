#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
typedef struct {uint32_t keys,buttons;int16_t encoders[7];uint16_t master;} CtInput;
#include "../../ports/fm1-base/controller_midi.h"
static uint32_t output[100000];static unsigned count,room=100000;
static int emit(uint32_t p){if(!room)return 0;--room;output[count++]=p;return 1;}
static void flush(CtControllerMidi *t){for(unsigned i=0;i<20;++i)ct_tx_flush(t,1,emit);}
static unsigned find(unsigned at,unsigned status,unsigned a,unsigned b){for(unsigned i=at;i<count;++i)if(output[i]==ct_tx_packet(status,a,b))return 1;return 0;}
int main(void){
 CtControllerMidi t={0};CtInput in={.master=512};ct_tx_input(&t,&in,0);flush(&t);unsigned a=count;
 in.keys=1;in.buttons=1U<<6;in.encoders[5]=-127;ct_tx_input(&t,&in,0);flush(&t);
 assert(find(a,0x90,53,100)&&find(a,0xbf,80,127)&&find(a,0xbf,26,127));
 int delta=0;for(unsigned i=a;i<count;++i)if(((output[i]>>8)&255)==0xbf&&((output[i]>>16)&127)==45){int v=output[i]>>24;delta+=v<64?v:v-128;}assert(delta==-127);
 a=count;memset(in.encoders,0,sizeof in.encoders);in.keys=in.buttons=0;ct_tx_input(&t,&in,3);flush(&t);
 assert(find(a,0x80,53,0)&&!find(a,0x80,89,0)&&find(a,0xbf,26,0)); // original pitch on release
 in.keys=1U<<12;ct_tx_input(&t,&in,0);flush(&t);in.keys|=1;ct_tx_input(&t,&in,1);flush(&t);a=count;
 in.keys=1;ct_tx_input(&t,&in,1);flush(&t);assert(!find(a,0x80,65,0));in.keys=0;ct_tx_input(&t,&in,1);flush(&t);assert(find(a,0x80,65,0));
 // A long full queue stays bounded and eventually clears every held key/button.
 room=0;for(unsigned i=0;i<10000;++i){in.keys=i&1?0:0x7ffffffU;in.buttons=i&1?0:0x3fff;ct_tx_input(&t,&in,0);ct_tx_flush(&t,1,emit);assert(t.write-t.read<CT_TX_CAP);}
 in.keys=in.buttons=0;ct_tx_input(&t,&in,0);room=100000;a=count;flush(&t);assert(find(a,0xb0,123,0));
 unsigned notes[128]={0},buttons[14]={0},keys[27]={0};
 for(unsigned i=0;i<count;++i){unsigned s=(output[i]>>8)&255,n=(output[i]>>16)&127,v=output[i]>>24;
  if(s==0xb0&&n==123)memset(notes,0,sizeof notes);
  if(s==0x90)notes[n]=v;if(s==0x80)notes[n]=0;
  if(s==0xbf&&n==119){memset(buttons,0,sizeof buttons);memset(keys,0,sizeof keys);}
  if(s==0xbf&&n>=20&&n<34)buttons[n-20]=v;if(s==0xbf&&n>=80&&n<107)keys[n-80]=v;
 }
 for(unsigned i=0;i<128;++i)assert(!notes[i]);for(unsigned i=0;i<27;++i)assert(!keys[i]);for(unsigned i=0;i<14;++i)assert(!buttons[i]);
 in.keys=4;ct_tx_input(&t,&in,-2);flush(&t);a=count;ct_tx_flush(&t,2,emit);assert(find(a,0xb0,123,0)&&find(a,0x90,31,100));
 FILE *f=fopen("qa/controller-wire.json","w");assert(f);fputs("[",f);for(unsigned i=0;i<count;++i)fprintf(f,"%s%u",i?",":"",output[i]);fputs("]\n",f);fclose(f);
 printf("PASS native USB controller, all controls, original note-offs, queue saturation/reconnect (%zu bytes static)\n",sizeof t);
}
