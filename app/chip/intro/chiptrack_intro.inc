#include "chiptrack_intro.h"
#include <string.h>
#include "lemon_assets.inc"
#include "logo_assets.inc"
/* Scene indices 0..5, approved PCB indices 6..10. */
static const uint16_t base_palette[CT_INTRO_COLORS] = {
  0x3940,0x82a0,0xb400,0xfe63,0xff0f,0xff94,
  0x3103,0xa511,0xc615,0xff78,0xfe65
};
enum { DARK, BROWN, OCHRE, YELLOW, BUTTER, CREAM };
static void box(CtIntro *c,int x,int y,int w,int h,unsigned ink){
    int x1=x+w,y1=y+h;if(x<0)x=0;if(y<0)y=0;if(x1>120)x1=120;if(y1>120)y1=120;
    for(int j=y;j<y1;++j)for(int i=x;i<x1;++i)c->pixels[j*120+i]=(uint8_t)ink;
}
static void sprite(CtIntro *c,int x,int y,const uint8_t *rle,unsigned w,unsigned h){
    unsigned p=0;
    while(p<w*h){unsigned n=*rle++,ink=*rle++;while(n--){
        int xx=x+(int)(p%w),yy=y+(int)(p/w);
        if(ink!=255&&xx>=0&&xx<120&&yy>=0&&yy<120)c->pixels[yy*120+xx]=(uint8_t)ink;
        ++p;
    }}
}
static void note(CtIntro *c,int x,int y,unsigned ink,int twin){
    box(c,x,y+5,3,2,ink);box(c,x+1,y+4,3,2,ink);box(c,x+3,y,1,6,ink);
    box(c,x+4,y,3,1,ink);box(c,x+6,y+1,1,2,ink);
    if(twin){box(c,x+6,y,1,7,ink);box(c,x+4,y+6,3,2,ink);}
}
static void sparkle(CtIntro *c,int x,int y,unsigned ink){
    box(c,x+1,y,1,3,ink);box(c,x,y+1,3,1,ink);
}
static void hand(CtIntro *c,int x,int y){
    box(c,x+2,y,5,1,DARK);box(c,x,y+1,9,5,DARK);box(c,x+1,y+6,6,2,DARK);
    box(c,x+2,y+1,4,1,CREAM);box(c,x+1,y+2,6,3,YELLOW);
    box(c,x+3,y+4,4,2,YELLOW);box(c,x+5,y+6,2,1,OCHRE);
}
static void click(CtIntro *c,int x,int y,int side,unsigned phase){
    if(phase>2)return;
    int d=2+(int)phase*2;
    box(c,x+side*d,y-d,2,2,CREAM);box(c,x+side*(d+3),y,3,1,CREAM);
    box(c,x+side*d,y+d,2,2,CREAM);
}
static void play(CtIntro *c,unsigned tick){
    memset(c->pixels,BUTTER,sizeof(c->pixels));
    /* Pixel clouds, stepped hills, familiar lemon trees. */
    box(c,5,9,23,5,CREAM);box(c,9,7,13,3,CREAM);box(c,11,5,8,3,CREAM);
    box(c,94,13,25,5,CREAM);box(c,99,10,16,4,CREAM);box(c,104,9,8,2,CREAM);
    for(int i=0;i<12;++i){int y=58+(i<6?i:11-i)*2;
        box(c,i*10,y,10,38,OCHRE);}
    for(int i=0;i<15;++i){int y=78+(i<7?7-i:i-7);
        box(c,i*8,y,8,96-y,YELLOW);}
    sprite(c,0,25,lemon_tree_left,LEMON_TREE_LEFT_W,LEMON_TREE_LEFT_H);
    sprite(c,89,31,lemon_tree_right,LEMON_TREE_RIGHT_W,LEMON_TREE_RIGHT_H);
    box(c,34,90,48,2,DARK);box(c,37,88,41,5,DARK);
    box(c,44,83,10,7,DARK);box(c,45,84,7,5,YELLOW);
    box(c,63,83,10,7,DARK);box(c,64,84,7,5,YELLOW);
    static const int8_t bob[10]={0,0,1,2,3,3,2,1,0,-1};
    int dy=bob[tick%10];
    sprite(c,31,24+dy,lemon_head,LEMON_HEAD_W,LEMON_HEAD_H);
    /* Fixed instrument, independently alternating hands and lit buttons. */
    box(c,40,72,36,2,DARK);box(c,39,74,38,10,DARK);
    box(c,41,74,34,5,OCHRE);box(c,40,79,36,4,BROWN);
    unsigned beat=(tick/3)%4;
    box(c,50,73,18,4,DARK);box(c,51,73,16,3,6);
    for(int i=0;i<5;++i)box(c,53+i*2,74,1,1,10);
    for(unsigned k=0;k<4;++k){int x=44+(int)k*8;
        box(c,x,78,6,2,k==beat?YELLOW:CREAM);
    }
    int l=(tick%12<6)?2:0,r=(tick%12>=6)?2:0;
    hand(c,42,65+l);hand(c,64,65+r);
    click(c,38,74,-1,(tick+1)%6);click(c,78,74,1,(tick+4)%6);
    /* Re-emitting notes have distinct trajectories and phase offsets. */
    for(unsigned n=0;n<4;++n){unsigned age=(tick+n*7)%24;
        int side=n&1?1:-1;
        int x=58+side*(10+(int)age+(int)n*2),y=26-(int)age;
        if(age<21)note(c,x,y,n&1?BROWN:DARK,(int)(n&1));
    }
    sparkle(c,45,16,OCHRE);sparkle(c,86,24,OCHRE);
    /* Sparse clipped notes: 20px pitch for an 8px glyph, 12px clear gap. */
    box(c,0,96,120,24,DARK);box(c,0,96,120,1,BROWN);
    for(int lane=0;lane<4;++lane){
        if(lane)box(c,lane*30,98,1,20,BROWN);
        int phase=(int)(tick*2+(unsigned)lane*4)%20;
        for(int row=-1;row<3;++row){
            int y=99+row*20-phase;
            for(int yy=0;yy<8;++yy)for(int xx=0;xx<7;++xx){
                int hit=(yy>=5&&yy<7&&xx<3)||(yy>=4&&yy<6&&xx>=1&&xx<4)||
                    (xx==3&&yy<6)||(yy==0&&xx>=4)||(xx==6&&yy>=1&&yy<3)||
                    ((lane&1)&&((xx==6&&yy<7)||(yy>=6&&xx>=4)));
                if(hit&&y+yy>=98&&y+yy<119)box(c,lane*30+12+xx,y+yy,1,1,lane&1?CREAM:YELLOW);
            }
        }
    }
}
/* One reusable texture buffer: first the world, then the logo. */
static void decode_logo(uint8_t *dst){
    const uint8_t *rle=logo_rle;unsigned p=0;
    while(p<14400){unsigned n=*rle++,ink=*rle++;while(n--)dst[p++]=(uint8_t)ink;}
}
static int lerp(int a,int b,int q){return a+(b-a)*q/256;}
static void trapezoid(CtIntro *c,int lt,int rt,int yt,int lb,int rb,int yb,unsigned ink){
    if(yb<=yt)return;
    int begin=yt<0?0:yt,end=yb>120?120:yb;
    for(int y=begin;y<end;++y){
        int left=lt+(lb-lt)*(y-yt)/(yb-yt),right=rt+(rb-rt)*(y-yt)/(yb-yt);
        box(c,left,y,right-left,1,ink);
    }
}
static void screen_texture(CtIntro *c,int lt,int rt,int yt,int lb,int rb,int yb){
    int h=yb-yt;if(h<=0)return;
    int begin=yt<0?0:yt,end=yb>120?120:yb;
    for(int y=begin;y<end;++y){
        int dy=y-yt,left=lt+(lb-lt)*dy/h,right=rt+(rb-rt)*dy/h;
        int width=right-left;if(width<=0)continue;
        /* Inverse projective mapping, not an affine bitmap stretch. */
        int denom=(rb-lb)*(h-dy)+(rt-lt)*dy;
        int sy=denom>0?120*(rt-lt)*dy/denom:0;
        if(sy>119)sy=119;
        int x0=left<0?0:left,x1=right>120?120:right;
        for(int x=x0;x<x1;++x){int sx=(x-left)*120/width;
            c->pixels[y*120+x]=c->scratch[sy*120+sx];
        }
    }
}
static void camera_push(CtIntro *c,unsigned tick,unsigned step){
    /* Smooth camera push, a foreshortened panel rotating toward the viewer.
     * 16 frames: the screen grows from the actual little instrument into the
     * full canvas. Everything uses bounded 32-bit integer arithmetic. */
    int q=(int)(step*step*(45-2*step)*256/3375);
    if(q>256)q=256;
    play(c,tick);
    memcpy(c->scratch,c->pixels,sizeof(c->pixels));
    int zoom=256+q*4,cx=lerp(58,60,q),cy=lerp(75,60,q);
    for(int y=0;y<120;++y)for(int x=0;x<120;++x){
        int sx=58+(x-cx)*256/zoom,sy=75+(y-cy)*256/zoom;
        if(sx<0)sx=0;if(sx>119)sx=119;if(sy<0)sy=0;if(sy>119)sy=119;
        c->pixels[y*120+x]=c->scratch[sy*120+sx];
    }
    int lt=lerp(51,0,q),rt=lerp(66,120,q),yt=lerp(73,0,q);
    int lb=lerp(50,0,q),rb=lerp(67,120,q),yb=lerp(77,120,q);
    int unit=256+q*4,side=10*unit/256,rim=1+q/85;
    int top=yt-2*unit/256,bottom=yb+7*unit/256,thick=3*unit/256;
    /* Cast shadow, extruded front edge, top panel, bright rim and keycaps. */
    trapezoid(c,lt-side+3,rt+side+3,top+thick+2,lb-side+4,rb+side+4,bottom+thick+3,DARK);
    trapezoid(c,lt-side,rt+side,top+thick,lb-side,rb+side,bottom+thick,DARK);
    trapezoid(c,lt-side,rt+side,top,lb-side,rb+side,bottom,OCHRE);
    trapezoid(c,lt-side+rim,rt+side-rim,top+rim,lb-side+rim,rb+side-rim,bottom-rim,BROWN);
    for(int key=0;key<4;++key){
        int x=lb-side+(4+key*8)*unit/256;
        int y=yb+2*unit/256,w=6*unit/256,h=2*unit/256;
        box(c,x+rim,y+rim,w,h,DARK);box(c,x,y,w,h,key==(int)((tick/3)%4)?YELLOW:CREAM);
    }
    trapezoid(c,lt-rim,rt+rim,yt-rim,lb-rim,rb+rim,yb+rim,DARK);
    decode_logo(c->scratch);
    screen_texture(c,lt,rt,yt,lb,rb,yb);
}
static uint16_t blend565(uint16_t a,uint16_t b,unsigned q){
    unsigned r=((a>>11)*(8-q)+(b>>11)*q+4)/8;
    unsigned g=(((a>>5)&63)*(8-q)+((b>>5)&63)*q+4)/8;
    unsigned blue=((a&31)*(8-q)+(b&31)*q+4)/8;
    return (uint16_t)((r<<11)|(g<<5)|blue);
}
int ct_intro_render(CtIntro *c,uint32_t ms){
    if(!c)return 0;
    memcpy(c->palette,base_palette,sizeof(base_palette));
    if(ms<CT_INTRO_PLAY_MS)play(c,ms/CT_INTRO_FRAME_MS);
    else if(ms<CT_INTRO_LOGO_AT_MS){
        unsigned step=(ms-CT_INTRO_PLAY_MS)/CT_INTRO_FRAME_MS;
        camera_push(c,ms/CT_INTRO_FRAME_MS,step);
    }else{
        sprite(c,0,0,logo_rle,120,120);
        if(ms>=CT_INTRO_FADE_AT_MS){
            unsigned q=ms>=CT_INTRO_DURATION_MS?8:1+(ms-CT_INTRO_FADE_AT_MS)/CT_INTRO_FRAME_MS;
            if(q>8)q=8;
            for(unsigned i=0;i<CT_INTRO_COLORS;++i)c->palette[i]=blend565(base_palette[i],CT_INTRO_THEME565,q);
        }
    }
    return ms<CT_INTRO_DURATION_MS;
}
void ct_intro_rgb565_band(const CtIntro *c,unsigned top,unsigned rows,uint16_t *out){
    if(!c||!out||top>=240||!rows||rows>240-top)return;
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<240;++x)
        out[y*240+x]=c->palette[c->pixels[((top+y)/2)*120+x/2]];
}
