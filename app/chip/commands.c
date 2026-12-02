/* Original implementation of the reviewed command contracts. Stored commands
 * are ASCII (legacy effects 0..5 remain unchanged); menu order is not an ABI. */
#include "chip.h"
#include <string.h>
static const uint8_t ct_command_letters[19] CT_DATA={0,'A','B','C','D','E','F','H','K','L','M','O','P','R','S','T','V','W','Z'};
CT_AUDIO unsigned ct_output_bits(unsigned value){return value==240?1:value==15?2:value&3;}
CT_AUDIO unsigned ct_command_at(unsigned n){return n<19?ct_command_letters[n]:0;}
CT_AUDIO unsigned ct_command_index(unsigned c){for(unsigned i=0;i<19;++i)if(ct_command_letters[i]==c)return i;return 0;}
CT_AUDIO unsigned ct_command_valid(unsigned c){return c<CT_FX_COUNT||ct_command_index(c)!=0;}
CT_AUDIO unsigned ct_command_available(unsigned c,unsigned value,unsigned type){
    (void)value;(void)type;return ct_command_valid(c);
}
CT_AUDIO unsigned ct_command_random(CtState *s){
    s->command_rng=(s->command_rng*17U+0x5c93U)&65535U;return s->command_rng>>8;
}
CT_AUDIO void ct_voice_kill(CtVoice *v){
    v->active=0;v->delay_ticks=v->kill_pending=0;v->native.table_active=0;
    v->native.bend=v->native.chord=v->native.vibrato=v->native.resync_rate=0;
    v->native.wave.running=0;v->native.pitch_rate=v->native.vibrato_rate=v->native.vibrato_offset=0;
    memset(v->command,0,sizeof v->command);
}
static CT_AUDIO unsigned ct_command_volume(unsigned old,unsigned n){
    if(n<8)return n;if(n==8)return old;
    int next=(int)old+(n<12?(int)n-8:(int)n-16);return next<0?0:next>7?7:(unsigned)next;
}
CT_AUDIO void ct_command_resolve(CtState *s,unsigned voice,unsigned *letter,unsigned *argument){
    if(voice>=CT_VOICES)return;
    unsigned command=*letter,value=*argument;
    CtVoice *v=&s->voice[voice];unsigned context=v->native.table_context;
    if(context>=CT_COMMAND_CONTEXTS)context=0;
    uint8_t *history=0;
    if(context&&v->native.command_table<(v->instrument&128?8:32))
        history=s->table_history[(v->instrument&128?32:0)+v->native.command_table][context-1];
    if(command=='Z'){
        unsigned base=history?history[1]:v->last_value;
        command=history?history[0]:v->last_command;if(!command||command=='H'||command=='Z'){*letter=0;return;}
        unsigned high=value>>4,low=value&15;
        high=high?ct_command_random(s)%(high+1):0;
        low=low?ct_command_random(s)%(low+1):0;
        value=(base+(high<<4)+low)&255;
    }else if(command>=65&&command!='H'&&ct_command_valid(command)){
        if(history){history[0]=(uint8_t)command;history[1]=(uint8_t)value;}
        else {v->last_command=(uint8_t)command;v->last_value=(uint8_t)value;}
    }
    *letter=command;*argument=value;
}
CT_AUDIO void ct_command_apply(CtState *s,unsigned voice,unsigned command,unsigned value){
    ct_command_resolve(s,voice,&command,&value);
    ct_command_dispatch(s,voice,command,value);
}
CT_AUDIO void ct_command_dispatch(CtState *s,unsigned voice,unsigned command,unsigned value){
    if(voice>=CT_VOICES)return;
    CtVoice *v=&s->voice[voice];unsigned context=v->native.table_context;
    if(context>=CT_COMMAND_CONTEXTS)context=0;
    if(!ct_command_valid(command)){
        s->missing_command=(uint8_t)command;s->notice=28;return;
    }
    CtCommandSlot *slot=&v->command[context];
    if(command=='K'){
        if(!value)ct_voice_kill(v);
        else {slot->kill_on=1;slot->kill_left=(uint16_t)(value-(context!=0));}
        return;
    }
    if(command=='R'){
        if(!v->active)return;
        unsigned rate=v->native.on?v->native.patch.cmd_rate+1:1;
        if((value>>4)==8){unsigned n=(value&15)*rate+1;
            v->native.resync_timer=(uint8_t)n;v->native.resync_rate=(uint8_t)(n&15);return;}
        slot->retrigger_value=(uint8_t)value;slot->retrigger_on=1;
        slot->retrigger_once=(value&15)==0;
        slot->retrigger_period=(uint16_t)(((value-1)&15)*rate);
        slot->retrigger_left=0;
        if(context)ct_command_retrigger(s,voice,context);
        return;
    }
    if(command=='M'){s->command_master[0]=(uint8_t)ct_command_volume(s->command_master[0],value>>4);s->command_master[1]=(uint8_t)ct_command_volume(s->command_master[1],value&15);return;}
    if(command=='T'){s->command_bpm=(uint16_t)(value<0x28?value+256:value);return;}
    if(command=='H'){
        if(!context&&value==255){ct_transport(s,0);ct_panic(s);}
        /* Other hops are resolved by the owning row reader. */
        return;
    }
    if(ct_native_command(s,voice,command,value))return;
    const CtInstrument *in=v->instrument&128?&s->preview.instrument[v->instrument&7]:&s->project.instrument[v->instrument&31];
    if(command=='O'){v->output_override=1;v->command_output=(uint8_t)ct_output_bits(value);}
    else if(command=='C'){v->fx='C';v->value=(uint8_t)value;v->chord_age=0;}
    else if(command=='W'&&in->type==CT_PULSE){v->duty_override=1;v->command_duty=(uint8_t)(value&3);}
    else if(command=='E'&&in->type==CT_NOISE)gbn_trigger(&v->noise,(uint8_t)value,0);
    else if(command=='S'&&in->type==CT_NOISE){
        unsigned shape=v->noise.nr43^255U;
        shape=(((shape+(value&240))&240)|((shape+value)&15));gbn_shape(&v->noise,(uint8_t)(shape^255U));
    }
}
