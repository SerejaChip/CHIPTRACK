/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * CHIPTRACK 0.1: original tracker implementation; no LSDJ ROM code.
 * Optional font artwork: see native_fonts.inc provenance. */
#ifndef CHIPTRACK_H
#define CHIPTRACK_H
#include <stdint.h>
#include "fm1.h"
#include "gb_noise.h"
#define CT_AUDIO FM1_AUDIO_CODE
#define CT_DATA FM1_AUDIO_DATA
enum { CT_TRACKS=5, CT_VOICES=8, CT_PHRASES=64, CT_CHAINS=128,
       CT_ROWS=16, CT_SONG=256, CT_INSTRUMENTS=32, CT_EMPTY=255, CT_OFF=254,
       CT_SAMPLES=4, CT_SAMPLE_FRAMES=2048 };
enum { CT_SONG_PAGE, CT_CHAIN_PAGE, CT_PHRASE_PAGE, CT_INST_PAGE,
       CT_LIVE_PAGE, CT_MIX_PAGE, CT_GLOBAL_PAGE, CT_FILES_PAGE, CT_WAVE_PAGE, CT_TABLE_PAGE,
       CT_LIBRARY_PAGE,CT_GUIDE_PAGE,CT_SYNTH_PAGE,CT_SCALE_PAGE,CT_PAGE_COUNT };
enum { CT_PULSE, CT_WAVE, CT_NOISE, CT_SAMPLE };
enum { CT_FX_NONE, CT_FX_ARP, CT_FX_SLIDE, CT_FX_VIB, CT_FX_DUTY, CT_FX_NOISE, CT_FX_COUNT };
enum { CT_CAT_LEAD,CT_CAT_PLUCK,CT_CAT_ARP,CT_CAT_BASS,CT_CAT_DRUMS,CT_CAT_FX,CT_CATEGORIES };
enum { CT_FOLDERS=5 }; /* Stored category 1 remains readable as a LEAD alias. */
CT_AUDIO unsigned ct_category(unsigned category);
enum { CT_LEAD, CT_ARP, CT_BASS, CT_SPLIT };
/* Persisted historical IDs stay stable. Public CLASSIC inherits the default
 * slot; SOLID gets a new ID rather than reusing an old layout preference. */
enum { CT_LAYOUT_THIN,CT_LAYOUT_COMPACT,CT_LAYOUT_SIDE,CT_LAYOUT_BOLD,
       CT_LAYOUT_ATASCII,CT_LAYOUT_KONAMI,CT_LAYOUT_STRIDER,CT_LAYOUT_TETRIS,
       CT_LAYOUT_ZERO_WING,CT_LAYOUT_MONOFUR,CT_LAYOUT_SMOL,CT_LAYOUT_TRACKER,
       CT_LAYOUT_ZERO,CT_LAYOUT_COUNT };
enum { CT_LAYOUT_CLASSIC=CT_LAYOUT_ZERO,CT_LAYOUT_SOLID=CT_LAYOUT_COUNT };
#ifdef CT_PUBLIC_ASSETS
enum { CT_FONT_COUNT=2,CT_PREF_VERSION=14 };
#else
enum { CT_FONT_COUNT=1,CT_PREF_VERSION=13 };
#endif
enum { CT_THEME_COUNT=4,CT_THEME_DEFAULT=3,CT_MIX_UNITY=15,CT_MIX_MAX=21,CT_INST_TABLE_ROW=14 };
CT_AUDIO unsigned ct_font_id(unsigned index);
CT_AUDIO unsigned ct_font_index(unsigned id);
CT_AUDIO unsigned ct_large_layout(unsigned id);
CT_AUDIO unsigned ct_scope_visible(unsigned page,unsigned enabled);
CT_AUDIO unsigned ct_visible_rows(unsigned page,unsigned wave,unsigned help);
enum { CT_SCOPE_FRAMES=480,CT_GRID_PITCH=14 };
CT_AUDIO int ct_mixer_db10(unsigned gain);
enum { CT_PROJECT_SLOTS=32,CT_STORE_FULL=2,CT_STORE_LEGACY=3 };
/* Control-task cache; no Flash access while browsing with the panel. */
typedef struct { char name[12];uint8_t slot,status;uint16_t blocks; } CtProjectFile; /* 0 empty, 1 saved, 2 IO error */
enum { CT_SET_NAME,CT_SET_TEMPO,CT_SET_SWING,CT_SET_NAMES,CT_SET_TEXT,CT_SET_LAYOUT,CT_SET_HELP,
       CT_SET_SCOPE,CT_SET_THEME,CT_SET_FILES,CT_SET_PREFS,CT_SET_PURGE_SEQ,
       CT_SET_PURGE_INST,CT_SET_CAPTURE,CT_SET_SAVE_PRESET,CT_SET_MIXER,CT_SET_GUIDE,CT_SET_AUTOSAVE,CT_SET_RESTORE,CT_SET_RESET_PRESETS,CT_SET_SYNC,CT_SET_MIDI_CH,CT_SET_BEATS,CT_SET_USB_HOST,CT_SET_METRONOME,CT_SETTINGS_COUNT };
#define CT_GUIDE_LINE(key, description) +1
enum { CT_GUIDE_LINES=0
#include "guide.inc"
};
#undef CT_GUIDE_LINE
/* Restored kit source IDs 62..80 retain their saved override identities. */
enum { CT_RECIPE_PRESETS=62,CT_FACTORY_PRESETS=84,CT_BROWSER_ITEMS=107,CT_BROWSER_TONAL_MAJ=251,CT_BROWSER_TONAL_MIN=252,CT_BROWSER_CAPTURE=253,CT_BROWSER_CREATE=254 };
enum { CT_ARP_PRESET=0,CT_ARP_LIVE=1,CT_ARP_TONAL=2 };
enum { CT_TONAL_NATURAL,CT_TONAL_HARMONIC,CT_TONAL_MELODIC,CT_TONAL_PHRYGIAN,CT_TONAL_BLUES,CT_TONAL_MODES };
/* Session controls, separate from the portable project/preset ABI. */
typedef struct { uint8_t key,minor,mode,jazz,reg; } CtTonal;
CT_AUDIO unsigned ct_tonal_scale(const CtTonal *t,uint8_t notes[7]);
CT_AUDIO unsigned ct_tonal_chord(const CtTonal *t,unsigned key,uint8_t notes[3],uint8_t *command);
CT_AUDIO uint32_t ct_tonal_available_keys(const CtTonal *t);
typedef struct { char name[32];uint8_t category,source,incomplete; } CtLibraryEntry;
enum { CT_OCT_DOWN, CT_OCT_UP, CT_FX, CT_SCL, CT_ENV, CT_LFO, CT_EDIT,
       CT_GLO, CT_HOME, CT_SAVE, CT_ARP_BUTTON, CT_SEQ, CT_PLAY, CT_REC };
typedef struct { uint8_t note, instrument, fx, value, gate; } CtStep;
typedef struct { uint8_t phrase; int8_t transpose; } CtLink;
typedef struct {uint8_t page,object,row,col,cols,deep;uint16_t rows;} CtClone;

typedef struct { int8_t pitch; uint8_t volume, shape, noise_op, noise_value; } CtTableStep;
typedef struct { int8_t offset; uint8_t gate, fx, value; } CtMotifStep;
enum { CT_MOTIF_EMPTY=-128,CT_MOTIF_OFF=-127 };
typedef struct { uint8_t type, duty, volume, attack, decay, sustain, release, pan, noise7;
                 uint8_t table_length, table_speed, table_loop, wave_index;
                 uint8_t category, noise_nr43, noise_nr42, noise_length, noise_filter, sample_slot;
                 uint8_t motif_enabled,motif_length,motif_ticks;
                 char name[12];
                 CtTableStep table[16]; uint8_t wave[4][32]; CtMotifStep motif[16]; } CtInstrument;
typedef struct { uint8_t frames_lo,frames_hi,rate_lo,rate_hi,root,loop;
                 uint8_t data[CT_SAMPLE_FRAMES/2]; } CtSample;
/* Lossless LSDJ workspace fields, appended after the legacy payload. A zero
 * profile keeps old CHIPTRACK projects and their sound unchanged. */
enum { CT_ENV_MASTER=128,CT_ENV_ADSR=64,CT_INST_GAIN=32,CT_PROFILE_MASK=31 };
typedef struct { uint8_t profile,env[6],duty,output,length,sweep,pitch,vibrato,
    transpose,pu2_tsp,finetune,cmd_rate,table_mode,synth,play,repeat,speed,volume,
    kit[2],offset[2],kit_length[2],loop[2],clip; } CtLsdjInstrument;
typedef struct { uint8_t vol,tsp,command[2],value[2]; } CtLsdjTableRow;
typedef struct { uint8_t enabled;CtLsdjTableRow row[16]; } CtLsdjTable;
typedef struct { uint8_t enabled,signal,filter,dist,phase_mode;
    uint8_t volume[2],cutoff[2],q[2],vshift[2],limit[2],phase[2]; } CtLsdjSynth;
typedef struct { CtLsdjSynth parameters;uint8_t valid,wave[16][32]; } CtSynthCache;
typedef struct { uint8_t level,stage,remaining; } CtEnvelope;
/* Runtime command contexts. Never serialized: PHRASE, TABLE left, TABLE right. */
enum { CT_COMMAND_CONTEXTS=3 };
typedef struct {
    uint16_t kill_left,retrigger_left,retrigger_period;
    uint8_t kill_on,retrigger_on,retrigger_once,retrigger_value;
} CtCommandSlot;
CT_AUDIO unsigned ct_env_interval(unsigned digit);
CT_AUDIO void ct_env_start(CtEnvelope *e,const CtLsdjInstrument *n);
CT_AUDIO void ct_env_tick(CtEnvelope *e,const CtLsdjInstrument *n);
void ct_env_graph(const CtLsdjInstrument *n,uint8_t levels[64]);
enum { CT_BUNDLE_INSTRUMENTS=8,CT_LIBRARY_SLOTS=16,
       CT_KEEP_OSC=1,CT_KEEP_TABLE=2,CT_KEEP_WAVE=4,CT_KEEP_PHRASE=8,CT_KEEP_CHAIN=16 };
/* Local indices make a preset independent of the source project's slot numbers. */
typedef struct {
    uint8_t components,root,instrument_count,phrase_count,chain_length,sample_count;
    uint8_t source_phrase,source_chain;
    char name[12];
    CtInstrument instrument[CT_BUNDLE_INSTRUMENTS];
    CtStep phrase[16][16];CtLink chain[16];CtSample sample[CT_SAMPLES];
    uint8_t table_ref[CT_BUNDLE_INSTRUMENTS]; /* canonical local table owner */
    CtLsdjInstrument lsdj_instrument[CT_BUNDLE_INSTRUMENTS];
    CtLsdjTable lsdj_table[CT_BUNDLE_INSTRUMENTS];
    CtLsdjSynth lsdj_synth[CT_BUNDLE_INSTRUMENTS];
    uint8_t table_count;
    char name_tail[20]; /* v6 Flash / CTP5: append only; legacy 9077-byte prefix */
    uint8_t event_format; /* 1: empty INSTR=255; explicit INSTR-only rows execute */
} CtPreset;
void ct_bundle_upgrade(CtPreset *b);
void ct_preset_name(const CtPreset *b,char out[33]);
void ct_preset_set_name(CtPreset *b,const char text[32]);
CT_AUDIO unsigned ct_preset_root(const CtPreset *b,unsigned key);
/* Only byte fields: portable on-disk payload, no pointer/packing/endian ABI. */
typedef struct {
    uint8_t song[CT_SONG][4]; /* Stable schemas 2..7 prefix. */
    CtLink chain[32][CT_ROWS]; /* Stable legacy prefix; 20..7F appended below. */
    CtStep phrase[CT_PHRASES][CT_ROWS];
    CtInstrument instrument[CT_INSTRUMENTS];
    CtSample sample[CT_SAMPLES];
    uint8_t bpm_lo, bpm_hi, swing, song_length; /* song_length 0 encodes 256 rows. */
    uint8_t track_volume[4], live_instrument[3], arp_div, arp_octaves;
    uint8_t instrument_used[4];
    uint8_t instrument_names;
    char name[12];
    uint8_t text_entry_mode;
    /* Global TABLE 00..1F lives in instrument[id].table* storage, independent
     * of that slot's sound. This keeps legacy field offsets and avoids duplication. */
    uint8_t table_ref[CT_INSTRUMENTS];
    CtLsdjInstrument lsdj_instrument[CT_INSTRUMENTS];
    CtLsdjTable lsdj_table[CT_INSTRUMENTS];
    CtLsdjSynth lsdj_synth[16];
    uint8_t flex_song[CT_SONG],flex_volume; /* schema 8: fifth universal track */
    uint8_t table_factory[4]; /* legacy factory provenance, no write protection */
    struct { uint8_t instrument[4],table[4],synth[2],sample,phrase[8],chain[4]; } owned; /* schema 10: imported dependencies */
    uint8_t sync_mode,midi_channel,beats; /* schema 11; beats 0 means 4/4 */
    CtLink chain_extra[96][CT_ROWS]; /* schema 13 */
    uint8_t owned_chain_extra[12];
    uint8_t table_used[4]; /* schema 14: explicit TABLE allocation, including empty clones */
    uint8_t phrase_used[8],chain_used[16]; /* schema 15: manual objects survive until PURGE, even empty */
    uint8_t metronome; /* schema 16: playback click; recording always has a click */
} CtProject;
#define CT_CHAIN_AT(p,c) (*((c)<32?&(p)->chain[(c)&31]:&(p)->chain_extra[(c)>=32?(c)-32:0]))
#define CT_CHAIN_OWNED(p,b) (*((b)<4?&(p)->owned.chain[(b)]:&(p)->owned_chain_extra[(b)-4]))
int ct_project_unique(CtProject *p,const CtClone *area);
int ct_bundle_filter(CtPreset *preset,unsigned flags);
int ct_bundle_unique(CtPreset *b,const CtClone *area);
CT_AUDIO unsigned ct_settings_count(void);
CT_AUDIO unsigned ct_settings_row(unsigned index);
CT_AUDIO unsigned ct_settings_index(unsigned row);
#define CT_SONG_AT(p,r,t) (*((t)<4?&(p)->song[(r)][(t)]:&(p)->flex_song[(r)]))
#define CT_GAIN_AT(p,t) (*((t)<4?&(p)->track_volume[(t)]:&(p)->flex_volume))
void ct_factory_tables_migrate(CtProject *project);
void ct_project_relocate(CtProject *p,uint32_t instruments,uint32_t tables,uint8_t imap[32],uint8_t tmap[32]);
void ct_factory_slots_migrate(CtProject *p);
void ct_project_upgrade(CtProject *p,unsigned schema);
unsigned ct_project_collect(CtProject *p,uint32_t instruments,uint32_t chains,uint64_t phrases);
unsigned ct_project_collect_full(CtProject *p,uint32_t instruments,const uint8_t roots[16],uint64_t phrases);
/* KIT tags keep legacy payload offsets: 0 = legacy sample;
 * 40..43 = project/bundle sample; 80..83 = immutable ROM bank. */
CT_AUDIO unsigned ct_kit_count(unsigned bank);
CT_AUDIO const char *ct_kit_name(unsigned bank,unsigned index);
CT_AUDIO unsigned ct_kit_sample_mask(const CtInstrument *in,const CtLsdjInstrument *n);
CT_AUDIO const uint8_t *ct_rom_kit(unsigned bank,unsigned note,unsigned *frames,unsigned *rate);
CT_AUDIO void ct_kit_remap(CtLsdjInstrument *n,const uint8_t map[4]);
typedef struct {const uint8_t *data;uint32_t phase,increment,base;uint16_t frames,rate,start,end;uint8_t active,loop;} CtKitStream;
typedef struct { int32_t level,start,target;uint32_t remaining,phase,step;uint8_t value[4],stage; } CtAdsr;
/* W is playback state, not an edit of the instrument. mode: manual/once/loop/pingpong. */
typedef struct {int8_t delta[32];uint8_t start,suffix,steps,speed,mode,cursor,loop,running;} CtWaveSequence;
typedef struct {
    CtLsdjInstrument patch;
    CtEnvelope env;
    CtAdsr adsr;
    CtKitStream kit_stream[1];
    CtWaveSequence wave;
    uint32_t fast_phase,env_phase,length_frames,sample_base,sample_pitch;
    int32_t period,slide_from,slide_to;
    uint16_t pitch_current,pitch_target,vibrato_rate;
    int16_t pitch_rate,vibrato_offset;uint8_t base_note,drum_base;
    uint16_t slide_total,slide_pos,vibrato_phase,sweep_phase;
    uint8_t on,instrument,type,generator,generator_owner,output,env_override,env_rate,env_target,env_count;
    uint8_t table_id,table_active,table_row[2],table_loops[2][16];
    uint8_t table_last_command[2],table_last_value[2];
    uint8_t table_context,table_period,table_wait,table_fresh,command_table;
    uint8_t vol_row,vol_count,vol_active,table_level;
    int8_t transpose,bend;
    uint8_t chord,chord_pos,chord_count,vibrato,retrig,retrig_count;
    uint8_t noise_latch,resync_timer,resync_rate;int8_t command_transpose;
    uint8_t sweep,sweep_count,clock_count,wave_frame,wave_timer,wave_done,noise_delta;
} CtNativeVoice;
typedef struct {
    uint32_t phase, increment, age, gate_left, noise_phase, chord_age;
    int32_t envelope, last_sample, hp_input, hp_output;
    uint16_t lfsr;
    GbNoise noise;
    CtNativeVoice native;
    CtCommandSlot command[CT_COMMAND_CONTEXTS];
    uint32_t noise_fraction, table_tick, sample_phase, sample_increment;
    uint8_t active, released, note, velocity, instrument, fx, value;
    uint8_t delay_ticks,delay_fresh,delay_note,delay_instrument,kill_ticks,kill_pending;
    uint8_t last_command,last_value,command_duty,duty_override,output_override,command_output;
} CtVoice;
typedef struct {
    uint32_t keys, buttons;
    int16_t encoders[7]; /* SELECT, ALGORITHM, K1..K4, PRESETS */
    uint16_t master;
} CtInput;
typedef struct {
    union { int16_t value[32][5];uint8_t song[CT_SONG][CT_TRACKS]; } data;
    uint8_t gate[32]; /* Preserve legacy hidden gates when copying full rows. */
    uint16_t rows;
    uint8_t valid,page,object,bundle,row,col,cols,table_noise;
} CtGridBlock;
typedef struct {uint8_t kind,instrument;} CtPortal;
typedef struct {uint8_t page,row,col,phrase,chain,bundle,bundle_phrase,bundle_instrument,inst_cursor,inst_page,test_active;uint16_t scroll;} CtNav;
CT_AUDIO unsigned ct_preset_portals(const CtPreset *preset,CtPortal out[25]);
/* Runtime-only record transactions. Portable files retain their existing ABI. */
typedef struct { uint32_t source_hash;uint8_t valid,instrument[8],table[8],sample[4],synth[8]; } CtBundleMap;
typedef struct {
    uint8_t kind,root,track,scope,playing,song,chain,link,phrase,row;
    uint8_t instrument,count,octaves,division,held[32],bundle,reuse,linear;
    uint16_t source_step;
    uint32_t transport_row;
} CtRecordJob;
enum { CT_RECORD_BUNDLE=1,CT_RECORD_ARP=2,CT_RECORD_CLEAR=3,CT_RECORD_TONAL=4,CT_RECORD_NOTE=5,CT_RECORD_DIRECT=6,CT_RECORD_QUEUE=8 };
typedef struct {
    uint32_t last_stamp,last_frame,period,elapsed,pulses,phase,next_row,previous_phase,clock_remainder,frame_step;
    uint16_t keys[2][128],sustain[2][128],pedal[2],position;
    uint8_t part[128],played[128],source,locked,running,armed,known,remote,seek_pending,beat,usb_host;
    uint8_t out[32],out_read,out_write;
} CtMidi;
enum { CT_SYNC_INTERNAL,CT_SYNC_AUTO,CT_SYNC_DIN,CT_SYNC_USB };
typedef struct {
    CtProject project;
    CtMidi midi;
    CtInput table_pending_input;uint32_t table_previous_buttons,table_grants;
    CtInput factory_pending_input;uint32_t factory_previous_buttons,factory_previous_keys;
    CtSynthCache synth_cache[24];
    CtVoice voice[CT_VOICES];
    uint32_t previous_keys, previous_buttons, blocked_keys;
    uint32_t row_phase, arp_phase, clock_frames, rows_played;
    uint32_t command_phase,command_rng;
    uint8_t table_history[40][2][2]; /* Project 00..1F, transient 00..07. */
    uint8_t defer_tables,swing_phase,swing_current;
    uint8_t countin_left,song_start;uint16_t click_frames;uint32_t countin_phase,record_phase;
    uint8_t arp_internal,arp_tail,arp_tail_notes[32];
    uint8_t song_cursor[CT_TRACKS],phrase_row[CT_TRACKS],phrase_hop[CT_TRACKS];
    uint8_t phrase_loops[CT_TRACKS][16];
    uint16_t command_bpm;
    uint8_t command_master[2],missing_command;
    uint8_t key_note[27], key_voice[27],ghost_key;
    uint8_t held[3][32], held_count[3];
    uint8_t page, track, row, phrase, chain, song_edit, song_first, instrument, wave_cursor, inst_page;
    uint8_t env_return_page,env_return_cursor,env_return_bundle;
    CtNav navigation[8];uint8_t nav_depth,nav_restored,audition_direct,audition_local,audition_instrument;
    uint8_t table_browse,table_cursor; /* Editor only; never changes instrument TABLE references. */
    uint8_t record_track,record_grow,record_linear;
    uint8_t playing, recording, song_play, step_play, chain_play[CT_TRACKS], muted;
    uint8_t play_scope,loop_track,loop_chain,loop_phrase,loop_bundle;
    uint8_t play_mask,loop_chains[CT_TRACKS],loop_phrases[CT_TRACKS],chain_row;
    uint16_t transport_pending,transport_consumed;
    uint8_t transport_page,play_all_request;
    uint8_t live_mode, arp_index, file_slot, file_request;
    CtProjectFile files[CT_PROJECT_SLOTS];
    uint8_t file_count;
    uint16_t file_blocks_used,file_blocks_total;
    uint16_t pending_scene; /* CT_SONG means none, leaving FF available. */
    uint8_t clipboard_valid, dirty, notice, ready, step_armed;
    uint8_t library_slot, category_filter, name_cursor, library_request,kit_index;
    CtLibraryEntry library[CT_BROWSER_ITEMS];
    uint8_t library_count,browser_row,browser_open,browser_target,browser_loaded;
    uint8_t browser_audition,project_slot,project_slot_known;
    uint8_t quick_preset,preset_pending,preview_dirty,preset_failed;
    uint32_t preset_timer,preset_generation;
    uint8_t browser_temporary,browser_return_page;
    uint8_t purge_chains,purge_phrases,purge_instruments;
    uint8_t save_dialog, save_choice, preset_origin[CT_INSTRUMENTS];
    uint32_t preset_dirty;
    CtPreset preview;
    uint8_t preview_valid, bundle_edit, bundle_instrument, preview_row, preview_chain,bundle_phrase;
    uint8_t storage_dialog,storage_choice;
    uint8_t capture_dialog,capture_cursor,capture_mask,capture_root,insert_root,capture_ready;
    uint32_t capture_instruments,capture_tables;
    uint32_t preview_phase;uint8_t preview_done;
    uint8_t parameter_focus;
    uint8_t save_row,save_open,save_target,factory_confirm,reset_dialog,reset_choice,portal_cursor;
    uint8_t browser_expanded,browser_child,arp_preset_row;
    uint8_t table_dialog,table_unlock;
    uint8_t factory_edit_dialog,factory_edit_granted,confirmation_choice;
    uint8_t name_dialog,text_cursor,save_category;char text[32];
    uint8_t oct_up_pending,oct_up_used,file_delete_dialog,paste_repeat;
    uint8_t global_page,preferences_request,home_used,theme,layout,autosave;
    uint8_t settings_cursor,settings_edit;
    uint16_t scroll[CT_PAGE_COUNT];
    uint8_t inst_cursor,glo_pending,glo_used,glo_page;
    int16_t last_cell[4][5];
    uint8_t last_valid[4],tap_was_empty,tap_valid,tap_page,tap_object,tap_row,tap_col,tap_bundle;
    uint32_t tap_clock,edit_down_clock,delete_clock;
    uint8_t edit_pending,edit_used,edit_page,delete_valid,delete_page,delete_object,delete_row,delete_col,delete_bundle;
    uint8_t synth_shape,synth_width,synth_level,synth_phase,synth_request;
    uint8_t help_enabled,cursor_col,cell_edit,selection,anchor_row,anchor_col,seq_used;
    uint8_t sel_pending,sel_used,sel_page;
    uint16_t chord_pending,chord_consumed,guide_scroll;
    uint8_t chord_page,chord_context;
    int16_t edit_value;
    uint8_t edit_command,edit_byte,last_command;
    uint8_t arp_source,arp_sustain,arp_limit,sustain_used,arp_active;
    uint8_t arp_tap_pending,arp_recall_source,arp_recall_target,last_lead,browser_arp,arp_recalling;
    uint32_t arp_tap_clock;
    CtTonal lead_scale;uint8_t lead_scale_enabled,scale_return_page,lfo_tap_valid,lfo_tap_page;uint32_t lfo_tap_clock;
    uint8_t arp_pressed[16];
    CtTonal tonal;
    uint8_t tonal_keys[32],tonal_count,tonal_root;
    int8_t tonal_grid; /* -3..3, C in the centre; symmetric 1/16,1/8,1/4 */
    uint8_t tonal_dialog,tonal_target,tonal_open; /* 1 choice,2 requested,3 busy,4 no room */
    uint32_t volume_timer,map_timer,copy_timer;
    uint16_t volume_adc;
    uint8_t volume_level,volume_seen;
    CtGridBlock grid_clipboard;
    uint8_t collect_request,clone_request;CtClone clone;
    uint8_t test_active,test_owner,test_local,test_cursor;
    uint8_t test_project[32],test_preview[8];
    CtBundleMap record_map;
    CtRecordJob record_jobs[CT_RECORD_QUEUE];
    uint8_t record_read,record_write,record_busy;
    uint8_t record_end_phrase,record_end_row,record_end_chain,record_end_link;
    uint8_t record_step_pending;
    uint8_t record_source,record_root,arp_grid_row;
    uint16_t record_source_pos;
    uint8_t track_sound[CT_TRACKS],instrument_track;
    uint8_t scope_enabled,scope_active,scope_voice;
    uint16_t scope_head;
    int16_t scope_samples[CT_SCOPE_FRAMES];
    int16_t pulse_scope[2][CT_SCOPE_FRAMES];
    int16_t phrase_scope_samples[CT_SCOPE_FRAMES];
    uint8_t copy_flash,boot_frame;
    int8_t octave;
    uint16_t master, smoothed_master;
    CtStep clipboard[16];
} CtState;
typedef struct {
    CtStep steps[16]; CtLink links[16]; CtInstrument instrument_data;
    CtLsdjInstrument lsdj_instrument;CtLsdjTable lsdj_table;CtLsdjSynth lsdj_synth;
    uint8_t song[16][CT_TRACKS], volumes[CT_TRACKS];
    uint8_t page, track, row, phrase, chain, song_edit, instrument, wave_cursor, inst_page;
    uint8_t record_track,record_grow;
    uint8_t playing, recording, song_play, step_play, muted, live_mode;
    uint8_t file_slot, dirty, notice, swing, song_length, arp_div, arp_octaves;
    CtProjectFile files[CT_PROJECT_SLOTS];
    uint8_t file_count;
    uint16_t file_blocks_used,file_blocks_total;
    uint8_t library_slot, category_filter, name_cursor;
    CtLibraryEntry library[CT_BROWSER_ITEMS];
    uint8_t library_count,browser_row,browser_open;
    uint8_t preset_visible,preset_pending,preset_target,preview_dirty;
    uint8_t purge_chains,purge_phrases,purge_instruments;
    uint8_t save_dialog, save_choice, preset_edited;
    uint8_t storage_dialog,storage_choice;
    uint8_t capture_dialog,capture_cursor,capture_mask,capture_root;
    uint8_t bundle_edit,bundle_instruments,bundle_phrases,env_master_available;
    uint8_t portal_count;CtPortal portals[25];
    uint8_t instrument_names;char step_names[16][8];uint8_t step_types[16],step_kits[16];char step_samples[16][4];
    uint8_t parameter_focus;
    uint8_t save_row,save_open,save_target,factory_confirm,reset_dialog,reset_choice,portal_cursor;
    uint8_t browser_expanded,browser_child,arp_preset_row;
    uint8_t table_dialog,table_unlock;
    uint8_t factory_edit_dialog,confirmation_choice;
    uint8_t name_dialog,text_cursor,save_category,file_delete_dialog;char text[32],project_name[12],bundle_name[33];
    uint8_t global_page,text_entry_mode,theme,layout,autosave;
    uint16_t play_row; /* CT_SONG means no visible playhead. */
    int16_t settings_value;
    uint8_t settings_cursor,settings_edit;
    uint8_t sync_mode,midi_channel,beats,midi_beat,midi_locked,usb_host,metronome;
    uint16_t scroll;
    uint8_t table_id,inst_cursor,synth_shape,synth_width,synth_level,synth_phase;
    uint16_t guide_scroll;
    uint8_t help_enabled,cursor_col,cell_edit,selection,anchor_row,anchor_col,first_row,visible_rows;
    uint8_t test_active;
    uint8_t arp_source,arp_sustain,arp_limit,arp_focus,arp_active;
    CtTonal lead_scale;uint8_t lead_scale_enabled;uint32_t lead_scale_keys;
    CtTonal tonal;
    uint8_t tonal_notes[3],tonal_count,tonal_command,tonal_root,tonal_step,tonal_active,tonal_rate;
    int8_t tonal_grid;
    uint8_t tonal_dialog;
    uint16_t help_phase;
    uint8_t battery_level,volume_visible,volume_level,map_visible,ghost_note;
    uint8_t scope_enabled;
    int16_t scope_samples[CT_SCOPE_FRAMES];
    int16_t pulse_scope[2][CT_SCOPE_FRAMES];
    uint8_t copy_flash,boot_frame;
    int8_t octave;
    uint16_t bpm;
} CtView;
void ct_user_library(CtState *s);
int ct_user_preset(unsigned index,CtPreset *out);
unsigned ct_pack(const uint8_t *src,unsigned size,uint8_t *out,unsigned capacity);
int ct_unpack(const uint8_t *src,unsigned size,uint8_t *out,unsigned expected);
CT_AUDIO CtLsdjInstrument *ct_lsdj_instrument(CtState *s);
CT_AUDIO CtLsdjTable *ct_lsdj_table(CtState *s,unsigned local,unsigned id);
CT_AUDIO CtLsdjSynth *ct_lsdj_synth(CtState *s);
CT_AUDIO unsigned ct_lsdj_table_count(const CtPreset *b);
CT_AUDIO unsigned ct_tonal_conflict(const CtState *s,unsigned instrument);
CT_AUDIO unsigned ct_tonal_enable(CtState *s,unsigned open);
int ct_tonal_clean_tables(CtProject *p,CtPreset *b,unsigned instrument);
CT_AUDIO unsigned ct_env_supported(const CtInstrument *in);
CT_AUDIO unsigned ct_env_targets(const CtState *s);
CT_AUDIO void ct_env_changed(CtState *s,unsigned master);
CT_AUDIO unsigned ct_adsr_ms(unsigned value);
CT_AUDIO unsigned ct_adsr_curve(unsigned stage,unsigned t);
CT_AUDIO void ct_adsr_values(const CtInstrument *in,const CtLsdjInstrument *n,uint8_t out[4]);
CT_AUDIO void ct_lsdj_knobs(CtState *s,const CtInput *in);
CT_AUDIO void ct_lsdj_defaults(CtLsdjInstrument *n,const CtInstrument *in);
CT_AUDIO void ct_lsdj_table_defaults(CtLsdjTable *n,const CtInstrument *in);
CT_AUDIO unsigned ct_lsdj_rows(unsigned type,unsigned profile);
CT_AUDIO unsigned ct_lsdj_row(unsigned type,unsigned profile,unsigned cursor);
CT_AUDIO void ct_synth_move_row(CtState *s,int delta);
void ct_lsdj_field(const CtView *v,unsigned row,char *label,char *value);
int ct_lsdj_valid(const CtLsdjInstrument *n,const CtLsdjTable *t,const CtLsdjSynth *y);
uint32_t ct_voice_instrument_roots(const CtState *s);
void ct_init(CtState *s);
void ct_audition_step(CtState *s,const CtStep *step,unsigned local);
void ct_demo(CtProject *p);
void ct_new_project(CtProject *p);
CT_AUDIO void ct_init_instrument(CtProject *p,unsigned id,unsigned type);
CT_AUDIO unsigned ct_assign_table(CtState *s,int delta);
void ct_kit_select(CtState *s,int delta);
int ct_kit_read(unsigned index,CtPreset *out);
int ct_kit_apply(CtState *s,const CtPreset *kit);
void ct_table_copy(CtInstrument *to,const CtInstrument *from);
void ct_patch_copy(CtProject *p,unsigned id,const CtInstrument *patch);
CT_AUDIO unsigned ct_table_id(const CtState *s,unsigned instrument);
CT_AUDIO unsigned ct_editor_table(const CtState *s);
CT_AUDIO void ct_table_dirty(CtState *s,unsigned table);
int ct_project_valid(const CtProject *p);
int ct_instrument_valid(const CtInstrument *in);
int ct_sample_valid(const CtSample *sample);
CT_AUDIO void ct_input(CtState *s, const CtInput *input);
CT_AUDIO void ct_render(CtState *s, int32_t *stereo_q23, unsigned frames);
CT_AUDIO void ct_transport(CtState *s, int play);
CT_AUDIO void ct_live(CtState *s, unsigned part, unsigned note, int on);
CT_AUDIO void ct_panic(CtState *s);
CT_AUDIO unsigned ct_print_motif(CtState *s,unsigned root);
CT_AUDIO unsigned ct_command_valid(unsigned command);
CT_AUDIO unsigned ct_native_command(CtState *s,unsigned voice,unsigned command,unsigned value);
CT_AUDIO unsigned ct_output_bits(unsigned value);
CT_AUDIO unsigned ct_track_accepts(unsigned track,unsigned type);
CT_AUDIO unsigned ct_command_random(CtState *s);
CT_AUDIO void ct_voice_kill(CtVoice *v);
CT_AUDIO void ct_command_retrigger(CtState *s,unsigned voice,unsigned context);
CT_AUDIO unsigned ct_command_at(unsigned index);
CT_AUDIO unsigned ct_command_index(unsigned command);
CT_AUDIO unsigned ct_command_available(unsigned command,unsigned value,unsigned type);
CT_AUDIO void ct_command_apply(CtState *s,unsigned voice,unsigned command,unsigned value);
CT_AUDIO void ct_command_resolve(CtState *s,unsigned voice,unsigned *command,unsigned *value);
CT_AUDIO void ct_command_dispatch(CtState *s,unsigned voice,unsigned command,unsigned value);
void ct_view(const CtState *s, CtView *v);
void ct_loaded(CtState *s);
CT_AUDIO unsigned ct_tracker_page(unsigned page);
CT_AUDIO int ct_setting_get(const CtState *s,unsigned n);
CT_AUDIO void ct_setting_set(CtState *s,unsigned n,int value);
CT_AUDIO void ct_grid_record(CtState *s,unsigned phrase,unsigned row,unsigned note,unsigned instrument,unsigned local);
CT_AUDIO uint32_t ct_tracker_input(CtState *s,const CtInput *input,uint32_t pressed);
CT_AUDIO uint32_t ct_grid_gestures(CtState *s,const CtInput *input,uint32_t pressed);
CT_AUDIO void ct_map_input(CtState *s,const CtInput *input);
CT_AUDIO void ct_grid_screen(CtState *s,int direction);
CT_AUDIO void ct_test_phrase(CtState *s);
void ct_synth_apply(CtState *s);
void ct_synth_refresh(CtState *s);
void ct_synth_generate(const CtLsdjSynth *s,uint8_t waves[16][32]);
CT_AUDIO void ct_tracker_follow(CtState *s);
void ct_tracker_view(const CtState *s,CtView *v);
CT_AUDIO unsigned ct_category_order(unsigned position);
CT_AUDIO unsigned ct_browser_first(const CtState *s,unsigned category);
CT_AUDIO void ct_browser_folder(CtState *s,unsigned expanded);
CT_AUDIO unsigned ct_save_tree_item(const CtLibraryEntry *entries,unsigned count,unsigned open,unsigned row,unsigned *category);
CT_AUDIO unsigned ct_save_tree_count(const CtLibraryEntry *entries,unsigned count,unsigned open);
CT_AUDIO void ct_env_dismiss(CtState *s);
CT_AUDIO void ct_nav_push(CtState *state);
CT_AUDIO unsigned ct_nav_back(CtState *state);
CT_AUDIO void ct_select_instrument(CtState *state);
CT_AUDIO void ct_refresh_selected_type(CtState *state);
int chip_factory_reset(unsigned source);
int chip_bundle_create_named(CtPreset *preset,unsigned *slot);
CT_AUDIO void ct_browser_editor(CtState *state);
CT_AUDIO void ct_browser_open(CtState *state);
CT_AUDIO void ct_browser_close(CtState *state);
CT_AUDIO void ct_arp_button(CtState *state,unsigned toggle);
CT_AUDIO void ct_capture_begin(CtState *state);
void ct_grid_cloned(CtState *s,const CtClone *area,unsigned local);
CT_AUDIO unsigned ct_filtered_count(const CtState *state,unsigned live);
CT_AUDIO unsigned ct_filtered_item(const CtState *state,unsigned live,unsigned row);
CT_AUDIO void ct_save_begin(CtState *state);
CT_AUDIO void ct_save_input(CtState *state,const CtInput *input,uint32_t pressed);
CT_AUDIO unsigned ct_browser_count(const CtState *s);
CT_AUDIO unsigned ct_browser_item(const CtState *s,unsigned row,unsigned *category);
CT_AUDIO unsigned ct_browser_tree_item(const CtLibraryEntry *library,unsigned count,unsigned open,unsigned row,unsigned *category);
CT_AUDIO void ct_browser_expire(CtState *s);
CT_AUDIO void ct_browser_input(CtState *s,const CtInput *input,uint32_t *pressed);
CT_AUDIO void ct_browser_select(CtState *s,unsigned item,unsigned request);
void ct_browser_commit(CtState *s,const CtPreset *preset,unsigned target,unsigned request);
void ct_preset_init(CtPreset *preset);
CT_AUDIO unsigned ct_free_block(const CtProject *p,unsigned phrase);
CT_AUDIO unsigned ct_free_instrument(const CtProject *p);
CT_AUDIO void ct_song_length(CtProject *p);
void ct_purge_project(CtProject *p,unsigned instruments,unsigned *chains,unsigned *phrases,unsigned *sounds);
void ct_library_index(CtState *s,CtProject *scratch,CtPreset *preset);

/* FM-1 integration. The original board drivers and updater remain in place. */
void chip_panel_init(void);
void chip_panel_panic(void);
unsigned chip_font_alpha(char ch,unsigned x,unsigned y);
void chip_panel_control(void);
CT_AUDIO void chip_audio(int32_t *out, unsigned frames);
#ifdef CT_USB_CONTROLLER
void fm1_controller_input(const CtInput *input,int octave);
#endif
CT_AUDIO unsigned chip_output_level(void);
void chip_draw(const CtView *v, unsigned band);
int chip_store(unsigned slot, const CtProject *project);
int chip_load(unsigned slot, CtProject *project);
int chip_project_delete(unsigned slot);
int chip_preset_store(unsigned slot,const CtInstrument *instrument);
int chip_preset_load(unsigned slot,CtInstrument *instrument);
int chip_preset_create(const CtInstrument *instrument,unsigned *slot,CtInstrument *created);
int ct_bundle_valid(const CtPreset *preset);
int ct_bundle_capture(const CtProject *project,unsigned instrument,unsigned phrase,unsigned chain,
                      unsigned components,unsigned root,CtPreset *out);
int ct_bundle_insert(CtProject *project,const CtPreset *preset,unsigned root,
                     unsigned *first_instrument,unsigned *first_phrase,unsigned *chain);
int ct_bundle_import(CtProject *project,const CtPreset *preset,CtBundleMap *map);
int ct_bundle_map_update(CtProject *project,const CtPreset *preset,CtBundleMap *map);
int ct_bundle_map_matches(const CtProject *project,const CtPreset *preset,const CtBundleMap *map);
CT_AUDIO unsigned ct_record_enqueue(CtState *state,unsigned kind,unsigned root);
/* Work on a control-side project copy; publish only after complete success. */
int ct_record_build(CtProject *project,const CtPreset *preset,const CtRecordJob *job,
                    CtBundleMap *map,CtRecordJob *end);
CT_AUDIO unsigned ct_arp_grid_rows(unsigned division);
CT_AUDIO unsigned ct_tonal_grid_div(int position);
int chip_factory_load(unsigned factory,CtPreset *preset);
int chip_factory_store(unsigned factory,const CtPreset *preset);
int chip_presets_reset(unsigned users);
int chip_bundle_store(unsigned slot,const CtPreset *preset);
int chip_bundle_load(unsigned slot,CtPreset *preset);
int chip_bundle_create(CtPreset *preset,unsigned *slot);
int chip_autosave_store(const CtProject *project);
int chip_autosave_load(CtProject *project);
int chip_autosave_matches(const CtProject *project);
int chip_preferences_store_auto(unsigned names,unsigned text_mode,unsigned theme,unsigned help,unsigned scope,unsigned layout,unsigned autosave);
int chip_preferences_load_auto(uint8_t *names,uint8_t *text_mode,uint8_t *theme,uint8_t *help,uint8_t *scope,uint8_t *layout,uint8_t *autosave);
unsigned chip_autosave_interval_ms(unsigned choice);
int chip_preferences_store(unsigned names,unsigned text_mode,unsigned theme,unsigned help,unsigned scope,unsigned layout);
int chip_preferences_load(uint8_t *names,uint8_t *text_mode,uint8_t *theme,uint8_t *help,uint8_t *scope,uint8_t *layout);
unsigned chip_files_index(CtProjectFile files[CT_PROJECT_SLOTS],uint16_t *used,uint16_t *total);
int chip_legacy_load(unsigned slot,CtProject *project);
void chip_sysex_received(const uint8_t *message,size_t bytes);
void chip_transfer_reset(void);
void chip_transfer_poll(CtState *state);
CT_AUDIO void ct_midi_receive(CtState *s,unsigned source,uint32_t packet,uint32_t timestamp24);
CT_AUDIO void ct_midi_sample(CtState *s);
CT_AUDIO unsigned ct_midi_holds(const CtState *s,unsigned note);
CT_AUDIO int ct_midi_output(CtState *s,uint32_t *packet);
void ct_midi_control(CtState *s);
CT_AUDIO void chip_midi_received(unsigned source,uint32_t packet,uint32_t timestamp24);
CT_AUDIO int chip_midi_output(uint32_t *packet);
unsigned chip_usb_host_mode(void);
void chip_midi_disconnect(unsigned source);
#endif
