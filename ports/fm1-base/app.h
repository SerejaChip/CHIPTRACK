/* CHIPTRACK on fm1-base / Felucca. Separate from the original SDK target. */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "CHIPTRACK"
#define APP_VERSION "1.0"
#define APP_BLOCK 128u
#define APP_CANVAS_PX (240u*32u)
#define APP_SYS_TEXT
#define APP_LOCAL_OUTPUT
#define APP_SYSEX
#define APP_SPLASH
#define APP_BATTERY_RAW
enum { OBJ_PANEL,OBJ_NOBJ };
#define APP_STORE_MAP {0xDE000u}
void app_init(void);
void app_render(int32_t *,uint32_t,uint32_t);
void app_panic(void);
void app_local_output(int32_t *,uint32_t);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *,const char *);
void app_splash(void);
int app_sysex(const uint8_t *,uint32_t);
