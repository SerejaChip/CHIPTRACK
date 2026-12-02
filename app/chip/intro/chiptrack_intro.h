#ifndef CHIPTRACK_LEMON_INTRO_H
#define CHIPTRACK_LEMON_INTRO_H
#include <stdint.h>
#define CT_INTRO_WIDTH 240u
#define CT_INTRO_HEIGHT 240u
#define CT_INTRO_FRAME_MS 50u
#define CT_INTRO_PLAY_MS 1800u
#define CT_INTRO_LOGO_AT_MS 2600u
#define CT_INTRO_FADE_AT_MS 4600u
#define CT_INTRO_DURATION_MS 5000u
#define CT_INTRO_BAND_ROWS 16u
#define CT_INTRO_COLORS 11u
#ifndef CT_INTRO_THEME565
#define CT_INTRO_THEME565 0xf526u
#endif
typedef struct { uint8_t pixels[120*120]; uint16_t palette[CT_INTRO_COLORS]; uint8_t scratch[120*120]; } CtIntro;
/* Render once, then finish all 15 bands before rendering another frame.
 * >=5000 returns 0 and renders uniform yellow matching the supplied UI theme.
 * Caller owns storage. No heap, floating point, IO or audio ISR work. */
int ct_intro_render(CtIntro *ctx,uint32_t elapsed_ms);
void ct_intro_rgb565_band(const CtIntro *ctx,unsigned top,unsigned rows,uint16_t *out);
#endif
