/* CHIPTRACK platform facade. No official SDK or radio is linked by this port. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define FM1_AUDIO_CODE
#define FM1_AUDIO_DATA
enum { FM1_MIDI_DIN, FM1_MIDI_USB };
struct fm1_controls {
    uint32_t keys,buttons;
    int16_t encoders[7];
    uint16_t knob,battery;
};
void fm1_controls_init(void);
void fm1_controls_read(struct fm1_controls *state);
void fm1_led_set(unsigned key,int on);
uint32_t fm1_millis(void);
void fm1_control_request(void);
void fm1_screen_init(void);
int fm1_screen_pending(void);
int fm1_screen_submit(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t *pixels,size_t count);
unsigned fm1_midi_input_source(void);
int fm1_midi_send_port(unsigned port,const uint8_t *message,size_t bytes);
#define FM1_FLASH_SECTOR_BYTES 4096U
enum { FM1_FLASH_OK=0,FM1_FLASH_INVALID=-1,FM1_FLASH_IO=-2,FM1_FLASH_BUSY=-3,
       FM1_FLASH_NEEDS_ERASE=-4,FM1_FLASH_CONTEXT=-5,FM1_FLASH_UNAVAILABLE=-6 };
uint32_t fm1_flash_size(void);
int fm1_flash_claim(void);
int fm1_flash_prepare(void); /* Explicit, confirmed on-device setup only. */
int fm1_flash_read(uint32_t offset,void *dst,size_t bytes);
int fm1_flash_write(uint32_t offset,const void *src,size_t bytes);
int fm1_flash_erase(uint32_t offset);
