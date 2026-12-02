/* Bounded byte RLE. Control task only; capacity is checked before Flash erase. */
#include "chip.h"
#include <string.h>
unsigned ct_pack(const uint8_t *p,unsigned size,uint8_t *out,unsigned cap){
    unsigned at=0,n=0;
    while(at<size){unsigned run=1;while(at+run<size&&run<130&&p[at+run]==p[at])++run;
        if(run>=3){if(n+2>cap)return 0;out[n++]=(uint8_t)(128+run-3);out[n++]=p[at];at+=run;}
        else {unsigned start=at;at+=run;
            while(at<size&&at-start<128){run=1;while(at+run<size&&run<3&&p[at+run]==p[at])++run;if(run>=3)break;++at;}
            unsigned len=at-start;if(n+len+1>cap)return 0;out[n++]=(uint8_t)(len-1);memcpy(out+n,p+start,len);n+=len;}
    }return n;
}
int ct_unpack(const uint8_t *src,unsigned size,uint8_t *out,unsigned expected){
    unsigned at=0,n=0;while(at<size){unsigned tag=src[at++],len=tag<128?tag+1:tag-128+3;
        if(len>expected-n)return 1;
        if(tag<128){if(len>size-at)return 1;memcpy(out+n,src+at,len);at+=len;}
        else {if(at==size)return 1;memset(out+n,src[at++],len);}n+=len;
    }return n!=expected;
}
