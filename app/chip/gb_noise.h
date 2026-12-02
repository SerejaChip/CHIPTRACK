/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef CT_GB_NOISE_H
#define CT_GB_NOISE_H
#include "fm1.h"
/* Digital CH4 model. Time is DMG T-cycles (4194304 Hz), not MIDI frequency.
 * XOR/all-ones representation is the complement of Pan Docs' XNOR/zero state.
 * Analog filtering and model-specific DIV/zombie-write quirks are separate. */
typedef struct {
    uint32_t timer, envelope_cycles, length_cycles, clocks;
    uint16_t lfsr;
    uint8_t nr43,nr42,volume,enabled,length,length_enabled;
} GbNoise;
FM1_AUDIO_CODE uint32_t gbn_period(uint8_t nr43);
FM1_AUDIO_CODE void gbn_shape(GbNoise *n,uint8_t nr43);
FM1_AUDIO_CODE void gbn_trigger(GbNoise *n,uint8_t nr42,unsigned length);
FM1_AUDIO_CODE int32_t gbn_advance(GbNoise *n,unsigned cycles);
#endif
