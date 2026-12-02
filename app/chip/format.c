#include "format.h"
#include <stdarg.h>
#include <limits.h>
typedef struct { char *out; size_t capacity,count; } CtText;
static void put(CtText *t,char c){
    if(t->capacity&&t->count<t->capacity-1)t->out[t->count]=c;
    ++t->count;
}
int ct_format(char *out,size_t capacity,const char *format,...){
    CtText t={out,capacity,0};va_list args;va_start(args,format);
    while(*format){
        if(*format!='%'){put(&t,*format++);continue;}
        ++format;if(*format=='%'){put(&t,*format++);continue;}
        unsigned left=0,plus=0,zero=0,width=0;int precision=-1;
        for(;;){if(*format=='-')left=1;else if(*format=='+')plus=1;else if(*format=='0')zero=1;else break;++format;}
        while(*format>='0'&&*format<='9')width=width*10+(unsigned)(*format++-'0');
        if(*format=='.'){++format;precision=0;while(*format>='0'&&*format<='9')precision=precision*10+(*format++-'0');}
        char kind=*format;if(!kind)break;++format;
        char digits[sizeof(unsigned)*CHAR_BIT+1],one,sign=0;const char *text=digits;
        unsigned length=0;
        if(kind=='s'){
            text=va_arg(args,const char *);if(!text)text="(null)";
            while((precision<0||length<(unsigned)precision)&&text[length])++length;
            zero=0;
        }else if(kind=='c'){one=(char)va_arg(args,int);text=&one;length=1;zero=0;}
        else if(kind=='d'||kind=='i'||kind=='u'||kind=='x'||kind=='X'){
            unsigned number;
            if(kind=='d'||kind=='i'){int value=va_arg(args,int);number=(unsigned)value;
                if(value<0){sign='-';number=0U-number;}else if(plus)sign='+';}
            else number=va_arg(args,unsigned);
            unsigned radix=kind=='x'||kind=='X'?16:10;
            const char *alphabet=kind=='x'?"0123456789abcdef":"0123456789ABCDEF";
            do{digits[length++]=alphabet[number%radix];number/=radix;}while(number);
            for(unsigned i=0;i<length/2;++i){char c=digits[i];digits[i]=digits[length-1-i];digits[length-1-i]=c;}
        }else {put(&t,'?');continue;} /* Unsupported formats are never unbounded. */
        unsigned used=length+(sign!=0),padding=width>used?width-used:0;
        if(!left&&!zero)for(unsigned i=0;i<padding;++i)put(&t,' ');
        if(sign)put(&t,sign);
        if(!left&&zero)for(unsigned i=0;i<padding;++i)put(&t,'0');
        for(unsigned i=0;i<length;++i)put(&t,text[i]);
        if(left)for(unsigned i=0;i<padding;++i)put(&t,' ');
    }
    va_end(args);
    if(capacity)out[t.count<capacity?t.count:capacity-1]=0;
    return t.count>INT_MAX?INT_MAX:(int)t.count;
}
