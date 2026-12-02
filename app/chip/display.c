/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "chip.h"
#include "format.h"
#include <string.h>
#include "font.inc"
#ifdef CT_PUBLIC_ASSETS
#include "public_font.inc"
#else
#include "native_fonts.inc"
#endif
_Static_assert(sizeof ct_native_tiles/sizeof ct_native_tiles[0]==CT_FONT_COUNT,"Font registry and bitmap banks must match");
static unsigned active_font;
#include "themes.inc"
static const struct {const char *key,*description;} guide[]={
#define CT_GUIDE_LINE(key, description) {key, description},
#include "guide.inc"
#undef CT_GUIDE_LINE
};
static uint16_t pixels[240*16];
static unsigned top;
/* Keep repeated raster operations out of callers, including target LTO.
 * Clang's size optimisation is local to this control-task renderer, not DSP. */
#if defined(__clang__)
#define CT_DRAW __attribute__((noinline,minsize))
#else
#define CT_DRAW __attribute__((noinline))
#endif
static const CtTheme *theme=&ct_themes[0];
#define BG theme->background
#define FG theme->textPrimary
#define DIM theme->textSecondary
#define ACCENT theme->readableAccent
#define SELECTED theme->selectionBackground
#define SELECT_TEXT theme->selectionText
static CT_DRAW void rect(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color){
    if(x>=240||y>=240)return;unsigned end=y+h;if(end>top+16)end=top+16;if(y<top)y=top;if(x+w>240)w=240-x;
    for(unsigned r=y;r<end;++r)for(unsigned c=x;c<x+w;++c)pixels[(r-top)*240+c]=color;
}
/* One LCD pixel, right and bottom only. Blend with the plate's own theme
 * colour so even light skins never acquire a hard black outline. */
static CT_DRAW void plate(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t fill){
    unsigned a=theme->textSecondary,b=fill;
    uint16_t shade=(uint16_t)(((((a>>11)+3*(b>>11))/4)<<11)|
        (((((a>>5)&63)+3*((b>>5)&63))/4)<<5)|(((a&31)+3*(b&31))/4));
    rect(x+1,y+h,w,1,shade);rect(x+w,y+1,1,h,shade);rect(x,y,w,h,fill);
}
static CT_DRAW void ink_rect(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color,unsigned alpha){
    if(!alpha)return;if(alpha==255){rect(x,y,w,h,color);return;}
    if(x>=240||y>=240)return;unsigned end=y+h;if(end>top+16)end=top+16;if(y<top)y=top;if(x+w>240)w=240-x;
    for(unsigned r=y;r<end;++r)for(unsigned c=x;c<x+w;++c){unsigned at=(r-top)*240+c;uint16_t bg=pixels[at];
        unsigned red=(((color>>11)*alpha+(bg>>11)*(255-alpha)+127)/255);
        unsigned green=((((color>>5)&63)*alpha+((bg>>5)&63)*(255-alpha)+127)/255);
        unsigned blue=(((color&31)*alpha+(bg&31)*(255-alpha)+127)/255);
        pixels[at]=(uint16_t)((red<<11)|(green<<5)|blue);}
}
static const uint8_t *glyph(char ch){
    static const uint8_t dash[5]={8,8,8,8,8},underscore[5]={64,64,64,64,64},hash[5]={20,127,20,127,20};
    static const uint8_t colon[5]={0,54,54,0,0},dot[5]={0,96,96,0,0},plus[5]={8,8,62,8,8};
    static const uint8_t tri_right[5]={127,62,28,8,0},tri_left[5]={0,8,28,62,127};
    static const uint8_t slash[5]={64,48,8,6,1},right[5]={65,34,20,8,0},left[5]={0,8,20,34,65};
    static const uint8_t horizontal[5]={8,28,8,28,8},vertical[5]={2,127,34,127,32},question[5]={2,1,81,9,6};
    static const uint8_t percent[5]={0x63,0x13,8,0x64,0x63};
    static const uint8_t ampersand[5]={54,73,85,34,80},equals[5]={20,20,20,20,20};
    static const uint8_t bracket_left[5]={0,127,65,65,0},bracket_right[5]={0,65,65,127,0},bang[5]={0,0,95,0,0};
    if(ch>='a'&&ch<='z')ch=(char)(ch-'a'+'A');
    if(ch>='0'&&ch<='9')return font[ch-'0'];if(ch>='A'&&ch<='Z')return font[ch-'A'+10];
    switch(ch){case '-':return dash;case '_':return underscore;case '#':return hash;case ':':return colon;
    case '%':return percent;case '!':return bang;case '.':return dot;case '+':return plus;case '/':return slash;case '>':return right;case '<':return left;
    case '}':return tri_right;case '{':return tri_left;case '~':return horizontal;case '^':return vertical;case '?':return question;case '&':return ampersand;case '=':return equals;case '[':return bracket_left;case ']':return bracket_right;default:return 0;}
}
static const uint8_t *native_glyph(char ch){
    if(ch>='a'&&ch<='z')ch=(char)(ch-'a'+'A');
    const char *at=strchr(ct_native_chars,ch);
    return at&&ch?ct_native_tiles[active_font][at-ct_native_chars]:0;
}
static unsigned native_alpha(const uint8_t *tile,const uint8_t *fallback,unsigned x,unsigned y){
    if(tile){unsigned pixel=y*8+x;return ct_native_alpha[(tile[pixel/2]>>((pixel&1)*4))&15];}
    /* Navigation symbols absent in the source tiles retain the CHIPTRACK shapes. */
    return fallback&&x>=1&&x<6&&y<7&&(fallback[x-1]&(1U<<y))?255:0;
}
/* Platform recovery/update screens reuse the active face (default at boot). */
unsigned chip_font_alpha(char ch,unsigned x,unsigned y){
    return x<8&&y<8?native_alpha(native_glyph(ch),glyph(ch),x,y):0;
}
static void note_text(unsigned note,char out[5]){static const char n[12][3]={"C-","C#","D-","D#","E-","F-","F#","G-","G#","A-","A#","B-"};
    if(note==CT_EMPTY)memcpy(out,"---",4);else if(note==CT_OFF)memcpy(out,"OFF",4);else ct_format(out,5,"%s%d",n[note%12],(int)(note/12)-1);}
static CT_DRAW void scope(const CtView *v){
    if(!ct_scope_visible(v->page,v->scope_enabled)||top>=32)return;
    /* Fixed480-frame window (~10.9ms), one sample every2 frames. Retain Q8
     * subpixel height until drawing. No pitch auto-zoom or peak-envelope fill.
     * Coverage at the two edge pixels totals one pixel for horizontal traces. */
    int previous=0;
    for(unsigned x=0;x<240;++x){
        int y=2560-(int)v->scope_samples[x*2+1]/2; /* Fixed8x display gain. */
        if(y<256)y=256;if(y>18*256)y=18*256;
        int low=x&&previous<y?previous:y,high=x&&previous>y?previous:y;
        if(high-low<256){
            unsigned yy=(unsigned)y>>8,part=(unsigned)y&255;
            ink_rect(x,yy,1,1,FG,255-part);ink_rect(x,yy+1,1,1,FG,part);
        }else{
            unsigned lo=(unsigned)low>>8,hi=(unsigned)high>>8;
            ink_rect(x,lo,1,1,FG,255-((unsigned)low&255));
            if(hi>lo+1)rect(x,lo+1,1,hi-lo-1,FG);
            ink_rect(x,hi,1,1,FG,255-((unsigned)high&255));
            ink_rect(x,hi+1,1,1,FG,(unsigned)high&255);
        }
        previous=y;
    }
}
#include "display_large.inc"
/* Owner-supplied lemon v3 renderer; one frame is reused by all 15 bands. */
#include "intro/chiptrack_intro.inc"
static CtIntro boot_intro;
static CT_DRAW void chip_boot(unsigned frame){
    if(!top)ct_intro_render(&boot_intro,(frame-1)*CT_INTRO_FRAME_MS);
    ct_intro_rgb565_band(&boot_intro,top,16,pixels);
}

void chip_draw(const CtView *v,unsigned band){
    if(band>=15)return;active_font=ct_font_index(v->layout);theme=&ct_themes[v->theme<CT_THEME_COUNT?v->theme:CT_THEME_DEFAULT];top=band*16;
    for(unsigned i=0;i<240*16;++i)pixels[i]=BG;
    if(v->boot_frame)chip_boot(v->boot_frame);
    else chip_draw_large(v);
    (void)fm1_screen_submit(0,top,240,16,pixels,240*16);
}
