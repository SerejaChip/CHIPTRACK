/* Included by fm1-base/device/unity.c, after its LCD and platform definitions. */
#include "adapter.c"
#ifndef FM1_HOST_TEST
#include "strings.c"
#endif
static unsigned ct_screen_busy;
void fm1_screen_init(void){lcd_sync();ct_screen_busy=0;}
int fm1_screen_pending(void){if(ct_screen_busy){lcd_sync();ct_screen_busy=0;}return 0;}
int fm1_screen_submit(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t *pixels,size_t count){
    if(!pixels||!w||!h||x>=240||y>=240||w>240-x||h>240-y||w*h>240*16||count<w*h)return -1;
    if(ct_screen_busy)return 1;
    for(unsigned i=0;i<w*h;++i)pixels[i]=swap16(pixels[i]);
    lcd_blit(x,y,w,h,pixels);ct_screen_busy=1;return 0;
}
static int32_t app_sys_h(int face){return face==SYS_BIG?24:face==SYS_B?16:8;}
static int32_t app_sys_w(int face,const char *s){return (int32_t)strlen(s)*app_sys_h(face);}
static void app_sys_text(int32_t x,int32_t y,int face,const char *s,uint16_t color){
    int scale=app_sys_h(face)/8;
    for(;*s;++s,x+=scale*8)for(unsigned yy=0;yy<8;++yy)for(unsigned xx=0;xx<8;++xx)
        if(chip_font_alpha(*s,xx,yy)>=128)cv_rect(x+(int)xx*scale,y+(int)yy*scale,scale,scale,color);
}
void app_splash(void){ /* CHIPTRACK draws its own 800 ms startup in chip_panel_control. */ }
void app_ui_init(void){fm1_screen_init();}
void app_say(const char *a,const char *b){sys_box(0,96,240,SYS_S,a,C_WHITE,1);sys_box(0,112,240,SYS_S,b,C_WHITE,1);}
