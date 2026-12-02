/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Audio owns CtState. The control task produces panel snapshots in a bounded
 * SPSC ring; it never edits a sounding voice or performs Flash IO in the ISR. */
#include "chip.h"
#include "battery.h"
#include "fm1_device.h"
#include <string.h>
#if defined(FM1_OPEN_WEB)
void fm1_web_pause(void);
void fm1_web_resume(void);
#define fm1_audio_suspend fm1_web_pause
#define fm1_audio_resume fm1_web_resume
#define fm1_device_irq_save() 0U
#define fm1_device_irq_restore(irq) ((void)(irq))
#elif !defined(FM1_HOST_TEST)
#include "fm1_audio.h"
#else
void fm1_audio_suspend(void);
void fm1_audio_resume(void);
#endif
static CtState state;
static CtInput queue[32];
static volatile uint32_t read_pos, write_pos, overflow;
static CtView frame;
static uint8_t battery_level=255;
static CtProject storage_copy;
static CtPreset preset_copy,save_snapshot;
static CtSynthCache preset_synth_copy[8];
static CtProjectFile file_copy[CT_PROJECT_SLOTS];
static void tonal_poll(void){
    if(state.tonal_dialog!=2)return;
    fm1_audio_suspend();state.tonal_dialog=3;
    unsigned target=state.tonal_target,open=state.tonal_open;
    if(target&128)preset_copy=state.preview;else storage_copy=state.project;
    fm1_audio_resume();
    int result=ct_tonal_clean_tables(target&128?0:&storage_copy,target&128?&preset_copy:0,target&127);
    fm1_audio_suspend();
    if(!result){
        if(target&128){state.preview=preset_copy;state.preview_dirty=1;state.factory_edit_granted=1;}
        else {state.project=storage_copy;state.dirty=1;state.preset_dirty|=1U<<target;
            state.project.instrument_used[target/8]|=(uint8_t)(1U<<(target%8));}
        
        ct_tonal_enable(&state,open);
    }else state.tonal_dialog=4;
    fm1_audio_resume();
}
static void collect_roots(uint32_t *i,uint8_t c[16],uint64_t *f){
    *i=ct_voice_instrument_roots(&state);memset(c,0,16);*f=0;
    /* A running take can temporarily contain only the first voice of a bundle.
     * Keep the whole import until REC ends, so later voices reuse its IDs. */
    if(state.recording&&state.preview_valid&&state.record_map.valid)
        for(unsigned n=0;n<state.preview.instrument_count;++n)if(state.record_map.instrument[n]<32)*i|=1U<<state.record_map.instrument[n];
    if(!state.bundle_edit&&!state.quick_preset){
        if(state.page==CT_INST_PAGE||state.page==CT_TABLE_PAGE)*i|=1U<<state.instrument;
        if(state.page==CT_PHRASE_PAGE)*f|=1ULL<<state.phrase;
        if(state.page==CT_CHAIN_PAGE)c[state.chain/8]|=(uint8_t)(1U<<(state.chain%8));
    }
    if(state.playing&&!state.loop_bundle)for(unsigned t=0;t<CT_TRACKS;++t)if(state.play_mask&(1U<<t)){
        if(state.play_scope==CT_PHRASE_PAGE)*f|=1ULL<<state.loop_phrases[t];
        else {unsigned chain=state.play_scope==CT_CHAIN_PAGE?state.loop_chains[t]:CT_SONG_AT(&state.project,state.song_cursor[t],t);if(chain<CT_CHAINS)c[chain/8]|=(uint8_t)(1U<<(chain%8));}
    }
}
static void clone_poll(void){
    if(!state.clone_request)return;
    fm1_audio_suspend();unsigned local=state.clone_request==3;if(local)preset_copy=state.preview;else storage_copy=state.project;CtClone area=state.clone;state.clone_request=2;fm1_audio_resume();
    int result=local?ct_bundle_unique(&preset_copy,&area):ct_project_unique(&storage_copy,&area);
    fm1_audio_suspend();if(!result){if(local){state.preview=preset_copy;state.preview_dirty=1;}else {state.project=storage_copy;state.dirty=1;}state.record_map.valid=0;ct_grid_cloned(&state,&area,local);ct_synth_refresh(&state);}state.notice=result==2?16:result?23:24;state.clone_request=0;fm1_audio_resume();
}
static void collect_poll(void){
    if(!state.collect_request||state.record_busy||state.record_read!=state.record_write)return;
    fm1_audio_suspend();state.record_busy=1;state.collect_request=0;
    uint32_t i;uint8_t c[16];uint64_t f;collect_roots(&i,c,&f);storage_copy=state.project;fm1_audio_resume();
    unsigned freed=ct_project_collect_full(&storage_copy,i,c,f);
    fm1_audio_suspend();if(freed){
        state.project=storage_copy;state.dirty=1;
        /* Reclaiming an unrelated phrase must not invalidate a live import. */
        for(unsigned n=0;n<state.preview.instrument_count&&state.record_map.valid;++n){
            unsigned id=state.record_map.instrument[n];
            if(id>=32||!(state.project.instrument_used[id/8]&(1U<<(id%8))))state.record_map.valid=0;
        }
    }state.record_busy=0;fm1_audio_resume();
}
/* Resolve the same project graph that capture serializes, retaining source IDs
 * only until the named preset has been durably saved. */
static void capture_roots(const CtProject *p,unsigned selected,unsigned phrase,unsigned chain,unsigned flags,uint32_t *instruments,uint32_t *tables){
    uint32_t ins=0,tbl=0;uint64_t phrases=0;
    if(flags&CT_KEEP_CHAIN){for(unsigned r=0;r<16;++r){unsigned f=CT_CHAIN_AT(p,chain)[r].phrase;if(f>=64)break;phrases|=1ULL<<f;}}
    else if(flags&CT_KEEP_PHRASE)phrases=1ULL<<phrase;
    for(unsigned f=0;f<64;++f)if(phrases&(1ULL<<f))for(unsigned r=0;r<16;++r){CtStep v=p->phrase[f][r];if(v.instrument<32)ins|=1U<<v.instrument;if(v.fx=='A'&&v.value<32)tbl|=1U<<v.value;}
    if(!ins)ins=1U<<selected;
    for(unsigned i=0;i<32;++i)if((ins&(1U<<i))&&p->table_ref[i]<32)tbl|=1U<<p->table_ref[i];
    for(unsigned pass=0;pass<32;++pass){uint32_t before=tbl;for(unsigned t=0;t<32;++t)if(tbl&(1U<<t))for(unsigned r=0;r<16;++r)for(unsigned c=0;c<2;++c){CtLsdjTableRow v=p->lsdj_table[t].row[r];if(v.command[c]=='A'&&v.value[c]<32)tbl|=1U<<v.value[c];}if(before==tbl)break;}
    *instruments=flags&CT_KEEP_OSC?ins:0;*tables=flags&CT_KEEP_TABLE?tbl:0;
}
static void relocate_state(const uint8_t im[32]){
    state.instrument=im[state.instrument];state.preset_dirty=0;state.record_map.valid=0;
    uint8_t origins[32],tests[32];memcpy(origins,state.preset_origin,32);memcpy(tests,state.test_project,32);
    for(unsigned i=0;i<32;++i){state.preset_origin[im[i]]=origins[i];state.test_project[im[i]]=tests[i];}
    for(unsigned t=0;t<CT_TRACKS;++t)if(state.track_sound[t]<32)state.track_sound[t]=im[state.track_sound[t]];
    if(!state.audition_local&&state.audition_instrument<32)state.audition_instrument=im[state.audition_instrument];
    if(!state.test_local&&state.test_owner<32)state.test_owner=im[state.test_owner];
    for(unsigned v=0;v<CT_VOICES;++v){state.voice[v].active=0;if(state.voice[v].instrument<32)state.voice[v].instrument=im[state.voice[v].instrument];}
    state.grid_clipboard.valid=0;state.capture_instruments=state.capture_tables=0;state.dirty=1;
}
static CtRecordJob record_next;
static void record_poll(void){
    if(state.record_read==state.record_write)return;
    fm1_audio_suspend();state.record_busy=1;
    unsigned read=state.record_read;
    CtRecordJob job=state.record_jobs[read&(CT_RECORD_QUEUE-1)],end;
    if(job.linear==2){
        job.song=record_next.song;job.chain=record_next.chain;job.link=record_next.link;
        job.phrase=record_next.phrase;job.row=record_next.row;
        /* Several key presses during one audible row replace that row; they
         * must not make the destination run ahead of the transport. */
        if(job.transport_row==record_next.transport_row&&job.row)--job.row;
    }
    CtBundleMap map=state.record_map;
    storage_copy=state.project;preset_copy=state.preview;
    uint32_t pinned_i;uint8_t pinned_c[16];uint64_t pinned_f;collect_roots(&pinned_i,pinned_c,&pinned_f);
    fm1_audio_resume();
    ct_project_collect_full(&storage_copy,pinned_i,pinned_c,pinned_f);
    int result=ct_record_build(&storage_copy,&preset_copy,&job,&map,&end);
    /* Each generated wave remains outside the audio callback and IRQ mask. */
    if(!result&&(job.kind==CT_RECORD_BUNDLE||job.kind==CT_RECORD_NOTE||job.kind==CT_RECORD_DIRECT||((job.kind==CT_RECORD_TONAL||job.kind==CT_RECORD_ARP)&&job.bundle)))for(unsigned i=0;i<preset_copy.instrument_count;++i){
        CtSynthCache *cache=&preset_synth_copy[i];cache->parameters=map.synth[i]<16?storage_copy.lsdj_synth[map.synth[i]]:preset_copy.lsdj_synth[i];cache->valid=cache->parameters.enabled;
        if(cache->valid){unsigned y=map.synth[i];
            if(y<16&&state.synth_cache[y].valid&&!memcmp(&state.synth_cache[y].parameters,&cache->parameters,sizeof cache->parameters))
                memcpy(cache->wave,state.synth_cache[y].wave,sizeof cache->wave);
            else ct_synth_generate(&cache->parameters,cache->wave);}
    }
    fm1_audio_suspend();
    if(state.record_read!=read){state.record_busy=0;fm1_audio_resume();return;}
    if(!result){
        state.project=storage_copy;state.record_map=map;state.dirty=1;state.collect_request=1;
        if(job.kind!=CT_RECORD_CLEAR){unsigned id=job.bundle?map.instrument[job.kind==CT_RECORD_DIRECT?job.instrument:0]:job.instrument;
            if(id<32)state.track_sound[job.track]=(uint8_t)id;}
        
        if(job.kind==CT_RECORD_BUNDLE||job.kind==CT_RECORD_NOTE||job.kind==CT_RECORD_DIRECT||((job.kind==CT_RECORD_TONAL||job.kind==CT_RECORD_ARP)&&job.bundle))for(unsigned i=0;i<preset_copy.instrument_count;++i)
            if(preset_synth_copy[i].valid&&map.synth[i]<16)state.synth_cache[map.synth[i]]=preset_synth_copy[i];
        state.record_end_phrase=end.phrase;state.record_end_row=end.row&15;
        state.record_end_chain=end.chain;state.record_end_link=end.link;
        if(job.linear){
            record_next=end;
            if(state.play_scope==CT_PHRASE_PAGE)state.loop_phrases[job.track]=end.phrase;
            else if(state.play_scope==CT_CHAIN_PAGE){state.loop_chains[job.track]=end.chain;state.chain_play[job.track]=end.link;}
            if(state.page==CT_PHRASE_PAGE&&state.track==job.track&&state.phrase!=end.phrase){
                state.phrase=end.phrase;state.chain=end.chain;state.chain_row=end.link;state.row=0;
            }
        }else if(!job.playing&&job.scope==CT_PHRASE_PAGE&&end.phrase!=job.phrase){
            /* Keep the entry cursor; expose its new parent for CHAIN navigation. */
            for(unsigned c=0;c<CT_CHAINS;++c)for(unsigned l=0;l<16;++l)if(CT_CHAIN_AT(&state.project,c)[l].phrase==job.phrase){state.chain=(uint8_t)c;state.chain_row=(uint8_t)l;goto linked;}
            linked:;
        }
        if(job.playing&&job.scope==CT_SONG_PAGE&&state.song_play==job.song&&state.chain_play[job.track]>=16){state.chain_play[job.track]=job.link;state.play_mask|=(uint8_t)(1U<<job.track);}
        state.notice=12;
    }else {state.notice=result==2?16:result==3?40:result==4?17:7;state.record_step_pending=0;
        state.record_grow=state.record_source=0;}
    ++state.record_read;state.record_busy=0;
    if(result)state.record_read=state.record_write;
    if(state.record_read==state.record_write&&state.record_step_pending&&!state.previous_keys&&!state.playing){
        state.record_step_pending=0;
    }
    fm1_audio_resume();
}
static uint32_t draw_at,selection_at,boot_at;
static unsigned boot_done;
static unsigned selection_active;
/* Legacy test/API stub: automatic saving is intentionally disabled. */
unsigned chip_autosave_interval_ms(unsigned choice){(void)choice;return 0;}

static unsigned draw_band, draw_active;
static uint32_t preset_generation,preset_shown_at;
static CtInput previous_input;
static inline __attribute__((always_inline)) void barrier(void) {
#ifdef FM1_HOST_TEST
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#else
    __asm__ volatile("csync" ::: "memory");
#endif
}
CT_AUDIO void chip_audio(int32_t *out,unsigned frames) {
    if (!state.ready) { for(unsigned i=0;i<frames*2;++i) out[i]=0; return; }
    if (overflow) { ct_panic(&state); ct_transport(&state,0); state.notice=8; overflow=0; }
    unsigned count=0;
    while(read_pos!=write_pos && count++<32) {
        barrier(); ct_input(&state,&queue[read_pos&31]);
#ifdef CT_USB_CONTROLLER
        fm1_controller_input(&queue[read_pos&31],state.octave);
#endif
        barrier(); ++read_pos;
    }
    ct_render(&state,out,frames);
}
CT_AUDIO void chip_midi_received(unsigned source,uint32_t packet,uint32_t timestamp){if(state.ready)ct_midi_receive(&state,source,packet,timestamp);}
CT_AUDIO int chip_midi_output(uint32_t *packet){return ct_midi_output(&state,packet);}
unsigned chip_usb_host_mode(void){return state.midi.usb_host;}
void chip_midi_disconnect(unsigned source){
    if(source>1)return;fm1_audio_suspend();
    for(unsigned ch=0;ch<16;++ch)ct_midi_receive(&state,source,11U|((0xb0U+ch)<<8)|(120U<<16),0);
    if(state.midi.locked&&state.midi.source==source){state.midi.remote=1;ct_transport(&state,0);state.midi.remote=0;state.midi.locked=state.midi.known=0;}
    fm1_audio_resume();
}
CT_AUDIO unsigned chip_output_level(void) { return (state.master*127U+511U)/1023U; }
void chip_panel_panic(void) {
    fm1_audio_suspend();
    ct_transport(&state,0);ct_panic(&state);state.recording=0;
    state.record_read=state.record_write;read_pos=write_pos;overflow=0;
    memset(&previous_input,0,sizeof previous_input);
    fm1_audio_resume();
}
void chip_panel_init(void) {
    battery_level=255;
    ct_init(&state);ct_new_project(&state.project);ct_loaded(&state);state.page=CT_SONG_PAGE;ct_factory_tables_migrate(&state.project);
    ct_library_index(&state,&storage_copy,&preset_copy);
    state.file_count=(uint8_t)chip_files_index(state.files,&state.file_blocks_used,&state.file_blocks_total);
    state.project_slot_known=0;
    for(unsigned i=0;i<state.file_count;++i)if(!state.files[i].status){state.project_slot=state.files[i].slot;state.project_slot_known=1;break;}
    (void)chip_preferences_load_auto(&state.project.instrument_names,&state.project.text_entry_mode,&state.theme,&state.help_enabled,&state.scope_enabled,&state.layout,&state.autosave);
    state.page=CT_LIVE_PAGE;state.live_mode=CT_ARP;state.arp_source=CT_ARP_LIVE;state.arp_active=1;state.project.arp_div=0;
    for(unsigned i=0;i<state.library_count;++i)if(!strncmp(state.library[i].name,"LEAD 1 VIBR",11)){ct_browser_select(&state,i,7);break;}
    state.autosave=0;read_pos=write_pos=overflow=0; draw_active=0; draw_at=0; selection_active=0;
    boot_at=fm1_millis();boot_done=0;preset_generation=0;preset_shown_at=boot_at;

    memset(&previous_input,0,sizeof previous_input);
    fm1_controls_init(); fm1_screen_init();
    for(unsigned i=0;i<41;++i) fm1_led_set(i,0);
    /* No automatic Flash writes or automatic legacy-format imports. */
}
void chip_panel_control(void) {
    if(state.midi.seek_pending==1){fm1_audio_suspend();ct_midi_control(&state);fm1_audio_resume();}
    chip_transfer_poll(&state);
    clone_poll();collect_poll();
    struct fm1_controls physical;
    CtInput input;
    fm1_controls_read(&physical);
    battery_level=ct_battery_update(physical.battery,battery_level);
    memset(&input,0,sizeof input);
    input.keys=physical.keys; input.buttons=physical.buttons; input.master=physical.knob;
    memcpy(input.encoders,physical.encoders,sizeof input.encoders);
    int changed=input.keys!=previous_input.keys || input.buttons!=previous_input.buttons ||
        input.master!=previous_input.master;
    for(unsigned i=0;i<7;++i) if(input.encoders[i]) changed=1;
    if(changed&&(input.keys||input.buttons))boot_done=1;
    if(changed) {
        if(write_pos-read_pos<32) {
            queue[write_pos&31]=input; barrier(); ++write_pos; previous_input=input;
        } else overflow=1;
    }
    /* Save/load run only after the audio side has stopped the transport.
     * Suspend ensures exclusive access for the project-sized copy, while IRQs
     * remain enabled during Flash work. The SDK still handles updater traffic. */
    uint32_t now=fm1_millis();
    record_poll();tonal_poll();
    if(state.synth_request){fm1_audio_suspend();ct_synth_apply(&state);fm1_audio_resume();}
    uint8_t request=state.file_request;
    if(request&&request!=255) {
        fm1_audio_suspend();
        state.file_request=255;ct_panic(&state);ct_transport(&state,0);
        unsigned slot=state.file_slot;
        if(request!=2)storage_copy=state.project;
        fm1_audio_resume();
        unsigned chains=0,phrases=0,sounds=0;
        int result=0;
        if(request==3||request==4)ct_purge_project(&storage_copy,request==4,&chains,&phrases,&sounds);
        else if(request==5)result=FM1_FLASH_INVALID; /* Automatic writes are disabled. */
        else if(request==8){
#ifdef CT_FELUCCA
            result=fm1_flash_prepare();
#else
            result=FM1_FLASH_UNAVAILABLE;
#endif
        }
        else if(request==9)result=chip_project_delete(slot);
        else if(request==6)result=chip_autosave_load(&storage_copy);
        else if(request==7){result=chip_load(slot,&storage_copy);if(!result){memcpy(storage_copy.name,state.text,12);result=chip_store(slot,&storage_copy);}}
        else result=request==1?chip_store(slot,&storage_copy):chip_load(slot,&storage_copy);
        uint16_t blocks_used=0,blocks_total=0;
        unsigned file_count=request<=2||request>=5?chip_files_index(file_copy,&blocks_used,&blocks_total):0;
        fm1_audio_suspend();
        if(file_count){state.file_count=(uint8_t)file_count;memcpy(state.files,file_copy,sizeof file_copy);state.file_blocks_used=blocks_used;state.file_blocks_total=blocks_total;}
        if(!result){
            if(request==2||request==6){storage_copy.instrument_names=state.project.instrument_names;storage_copy.text_entry_mode=state.project.text_entry_mode;state.project=storage_copy;ct_loaded(&state);}
            else if(request==3||request==4){state.project=storage_copy;state.cell_edit=state.selection=0;
                state.grid_clipboard.valid=0;state.dirty=1;
                state.purge_chains=(uint8_t)chains;state.purge_phrases=(uint8_t)phrases;state.purge_instruments=(uint8_t)sounds;}
            if(request==9&&state.project_slot_known&&state.project_slot==slot)state.project_slot_known=0;
            if(request==7&&state.project_slot_known&&state.project_slot==slot)memcpy(state.project.name,storage_copy.name,12);
            if(request<=2){state.dirty=0;state.project_slot=(uint8_t)slot;state.project_slot_known=1;}
            if(request==6){state.dirty=1;state.project_slot_known=0;state.file_slot=0;
                for(unsigned i=0;i<state.file_count;++i)if(!state.files[i].status){state.file_slot=state.files[i].slot;break;}}
        }
        state.notice=result?(result==FM1_FLASH_UNAVAILABLE?42:result==1?7:result==CT_STORE_FULL?16:result==CT_STORE_LEGACY?34:6):request==1?4:request==2?5:request==3?29:request==4?30:request==5?35:request==7?4:request==9?43:36;
        if(request==8&&!result){state.notice=19;state.save_dialog=0;state.page=CT_FILES_PAGE;}
        if(result==FM1_FLASH_UNAVAILABLE){state.storage_dialog=1;state.storage_choice=0;}
        state.file_request=0;fm1_audio_resume();
    }
    if(state.preferences_request) {
        fm1_audio_suspend();ct_panic(&state);
        unsigned names=state.project.instrument_names,text_mode=state.project.text_entry_mode,theme=state.theme,help=state.help_enabled,scope=state.scope_enabled,layout=state.layout,autosave=state.autosave;
        fm1_audio_resume();int result=chip_preferences_store_auto(names,text_mode,theme,help,scope,layout,autosave);
        fm1_audio_suspend();state.preferences_request=0;state.notice=result==FM1_FLASH_UNAVAILABLE?42:result?6:19;if(result==FM1_FLASH_UNAVAILABLE){state.storage_dialog=1;state.storage_choice=0;}fm1_audio_resume();
    }
    request=state.library_request;
    if(request&&request!=255) {
        fm1_audio_suspend();state.library_request=0;
        unsigned browsing=request==6||request==7||request==8;
        if(!browsing){ct_panic(&state);ct_transport(&state,0);}
        unsigned slot=state.library_slot,instrument=state.instrument,target=state.browser_target;
        unsigned source=target<state.library_count?state.library[target].source:CT_EMPTY;
        unsigned phrase=state.phrase,chain=state.chain,root=state.insert_root;
        unsigned flags=state.capture_mask,capture_root=state.capture_root,editing=state.bundle_edit;
        unsigned saving=request==1||request==3||request==9;uint32_t move_i=state.capture_instruments,move_t=state.capture_tables;uint8_t im[32],tm[32];
        if(saving&&(move_i||move_t))storage_copy=state.project;
        if(request==5) {
            if(editing&&state.page!=CT_LIBRARY_PAGE){
                memset(&storage_copy,0,sizeof storage_copy);
                for(unsigned i=0;i<state.preview.instrument_count;++i){storage_copy.instrument[i]=state.preview.instrument[i];storage_copy.lsdj_instrument[i]=state.preview.lsdj_instrument[i];storage_copy.lsdj_instrument[i].synth=(uint8_t)i;storage_copy.table_ref[i]=state.preview.table_ref[i];}
                for(unsigned i=0;i<ct_lsdj_table_count(&state.preview);++i){ct_table_copy(&storage_copy.instrument[i],&state.preview.instrument[i]);storage_copy.lsdj_table[i]=state.preview.lsdj_table[i];}
                memcpy(storage_copy.sample,state.preview.sample,sizeof state.preview.sample);memcpy(storage_copy.lsdj_synth,state.preview.lsdj_synth,sizeof state.preview.lsdj_synth);
                memcpy(storage_copy.phrase,state.preview.phrase,sizeof state.preview.phrase);
                memcpy(CT_CHAIN_AT(&storage_copy,0),state.preview.chain,sizeof state.preview.chain);
                instrument=state.bundle_instrument;phrase=state.bundle_phrase;chain=0;
            }else if(editing)preset_copy=state.preview;else storage_copy=state.project;
        }
        if((request==1||request==3||request==9)&&editing){preset_copy=state.capture_ready?save_snapshot:state.preview;ct_preset_set_name(&preset_copy,state.text);preset_copy.instrument[0].category=state.save_category;
            if(!(flags&CT_KEEP_PHRASE)){preset_copy.components&=(uint8_t)~(CT_KEEP_PHRASE|CT_KEEP_CHAIN);
                preset_copy.phrase_count=preset_copy.chain_length=0;}}
        if(request==4){preset_copy=state.preview;storage_copy=state.project;}
        if(request==14)preset_copy=state.preview;
        /* No panel mutation may race with this control-side transaction. */
        state.library_request=255;fm1_audio_resume();
        int result=(request==1||request==3||request==9)?ct_bundle_filter(&preset_copy,flags):0;
        if(result){} /* Invalid component combinations must never reach Flash. */
        else if(request==13)result=ct_kit_read(state.kit_index,&preset_copy);
        else if(request==8)ct_preset_init(&preset_copy);
        else if(request==6||request==7){
            if(target==CT_BROWSER_TONAL_MAJ||target==CT_BROWSER_TONAL_MIN){
                ct_preset_init(&preset_copy);memcpy(preset_copy.name,target==CT_BROWSER_TONAL_MAJ?"SCALE C MAJ ":"SCALE C MIN ",12);
                memcpy(preset_copy.instrument[0].name,preset_copy.name,12);preset_copy.instrument[0].release=24;preset_copy.lsdj_instrument[0].profile|=CT_ENV_MASTER|CT_ENV_ADSR;
            }else if(source<CT_FACTORY_PRESETS){result=chip_factory_load(source,&preset_copy);}
            else if(source<CT_FACTORY_PRESETS+CT_LIBRARY_SLOTS){slot=source-CT_FACTORY_PRESETS;result=chip_bundle_load(slot,&preset_copy);}
            else result=1;
        }else if(request==5) {
            if(!editing||state.page!=CT_LIBRARY_PAGE)result=ct_bundle_capture(&storage_copy,instrument,phrase,chain,flags,capture_root,&preset_copy);
            if(!editing&&!result)result=ct_bundle_filter(&preset_copy,flags);
            move_i=move_t=0;if(!editing&&!result)capture_roots(&storage_copy,instrument,phrase,chain,flags,&move_i,&move_t);
        } else if(request==4)result=ct_bundle_insert(&storage_copy,&preset_copy,root,&instrument,&phrase,&chain);
        else if(request==14)result=source<CT_FACTORY_PRESETS?chip_factory_store(source,&preset_copy):chip_bundle_store(source-CT_FACTORY_PRESETS,&preset_copy);
        else if(request==9)result=chip_factory_store(state.save_target,&preset_copy);
        else if(request==10||request==11)result=chip_factory_reset(state.save_target);
        else if(request==1)result=chip_bundle_store(slot,&preset_copy);
        else if(request==3)result=chip_bundle_create_named(&preset_copy,&slot);
        else result=chip_bundle_load(slot,&preset_copy);
        if(!result&&saving&&(move_i||move_t))ct_project_relocate(&storage_copy,move_i,move_t,im,tm);
        /* Generate the candidate's waves in the control task while the old song
         * continues. Only the bounded buffer/cache swap requires suspension. */
        if(browsing&&!result)for(unsigned i=0;i<8;++i){CtSynthCache *c=&preset_synth_copy[i];
            c->parameters=preset_copy.lsdj_synth[i];c->valid=c->parameters.enabled;
            if(c->valid)ct_synth_generate(&c->parameters,c->wave);}
        fm1_audio_suspend();state.library_request=0;
        if(!result) {
            if(saving&&(move_i||move_t)){state.project=storage_copy;relocate_state(im);instrument=im[instrument];}
            if(!browsing||request!=7){state.grid_clipboard.valid=state.cell_edit=state.selection=0;}if(!browsing&&request!=14)state.arp_source=0;
            if(request==14){char full[33];ct_preset_name(&preset_copy,full);if(target<state.library_count)memcpy(state.library[target].name,full,32);state.preview_dirty=0;}
            else if(request==13)result=ct_kit_apply(&state,&preset_copy);
            else if(request==10||request==11){state.preview_valid=state.preview_dirty=state.bundle_edit=state.quick_preset=state.browser_audition=0;state.record_map.valid=0;}
            else if(request==5){state.capture_instruments=move_i;state.capture_tables=move_t;state.save_dialog=1;state.save_choice=1;
                save_snapshot=preset_copy;state.capture_ready=1;
                if(!editing){state.preview=preset_copy;state.preview_valid=1;state.bundle_edit=1;state.bundle_instrument=0;state.bundle_phrase=0;}
                char full[33];ct_preset_name(&preset_copy,full);memset(state.text,' ',32);for(unsigned i=0;i<32&&full[i];++i)state.text[i]=full[i];state.text_cursor=0;state.save_category=preset_copy.instrument[0].category;ct_save_begin(&state);
                if(!editing){state.record_map.valid=0;state.preview_dirty=1;state.browser_loaded=state.browser_target=CT_EMPTY;state.library_slot=state.preset_origin[instrument];}
                for(unsigned v=0;v<CT_VOICES;++v)if(state.voice[v].instrument&128)state.voice[v].active=0;}
            else if(browsing){
                ct_browser_commit(&state,&preset_copy,target,request);
                memcpy(state.synth_cache+16,preset_synth_copy,sizeof preset_synth_copy);
                state.library_slot=request==8||source<CT_FACTORY_PRESETS||target==CT_BROWSER_TONAL_MAJ||target==CT_BROWSER_TONAL_MIN?CT_EMPTY:(uint8_t)slot;
            }else if(request==4) {
                state.project=storage_copy;state.instrument=(uint8_t)instrument;
                if(phrase!=CT_EMPTY){state.phrase=(uint8_t)phrase;state.row=0;state.page=CT_PHRASE_PAGE;state.map_timer=26460;}
                if(chain!=CT_EMPTY)state.chain=(uint8_t)chain;
                state.dirty=1;state.bundle_edit=0;state.quick_preset=state.browser_audition=0;state.voice[CT_TRACKS+CT_ARP].active=0;
            } else {
                if(!editing||!(request==1||request==3||request==9))state.preview=preset_copy;
                else {char full[33];ct_preset_name(&preset_copy,full);ct_preset_set_name(&state.preview,full);state.preview.instrument[0].category=preset_copy.instrument[0].category;}
                state.preview_valid=1;state.bundle_edit=1;state.bundle_instrument=0;state.bundle_phrase=0;
                for(unsigned v=0;v<CT_VOICES;++v)if(state.voice[v].instrument&128)state.voice[v].active=0;
                state.preset_origin[instrument]=(uint8_t)slot;state.library_slot=(uint8_t)slot;
                state.preset_dirty&=~(1U<<instrument);
                state.preview_dirty=memcmp(&state.preview,&preset_copy,sizeof preset_copy)!=0;
            }
        }
        if(result&&(request==1||request==3||request==9))state.save_dialog=1;
        if(result&&browsing){state.preset_failed=1;state.preset_pending=0;state.browser_audition=0;}
        if(!result&&(request==1||request==3||(request>=9&&request<=11))){
            state.capture_ready=0;
            if(request==3||(request==1&&source!=CT_FACTORY_PRESETS+slot)||(request==9&&source!=state.save_target))state.record_map.valid=0;
            state.factory_edit_granted=0;
            unsigned saved=request==9?state.save_target:CT_FACTORY_PRESETS+slot;
            ct_library_index(&state,&storage_copy,&preset_copy);
            if(request<10)for(unsigned i=0;i<state.library_count;++i)if(state.library[i].source==saved){state.browser_loaded=state.browser_target=(uint8_t)i;break;}
        }
        if(result==FM1_FLASH_UNAVAILABLE&&!browsing){state.storage_dialog=1;state.storage_choice=0;}
        state.notice=result?(result==FM1_FLASH_UNAVAILABLE?42:browsing&&source<CT_FACTORY_PRESETS?38:result==2?16:result==1?7:6):
            browsing?0:request==5||request==13?0:request==4?18:request==3?15:request==1||request==9||request>=10?9:10;
        if(!browsing)ct_synth_refresh(&state);fm1_audio_resume();
    }
    if(!draw_active && now-draw_at>=(boot_done?66U:50U)) {
        /* Small, bounded snapshot only. No drawing/storage under IRQ mask. */
        uint32_t irq=fm1_device_irq_save();
        if(preset_generation!=state.preset_generation){preset_generation=state.preset_generation;preset_shown_at=now;}
        if(state.preset_timer&&(uint32_t)(now-preset_shown_at)>=3000U)ct_browser_expire(&state);
        ct_view(&state,&frame);fm1_device_irq_restore(irq);
        frame.battery_level=battery_level;
        if(now-boot_at>=5000)boot_done=1;
        frame.boot_frame=boot_done?0:(uint8_t)(1+(now-boot_at)/50);
        draw_band=0; draw_active=1; draw_at=now;
        unsigned selecting=frame.selection&&ct_tracker_page(frame.page)&&!frame.name_dialog&&!frame.capture_dialog&&!frame.save_dialog;
        if(selecting&&!selection_active)selection_at=now;
        selection_active=selecting;
        fm1_led_set(CT_SCL,frame.copy_flash?frame.copy_flash==2:selecting&&((now-selection_at)/250U)%2U==0);
        fm1_led_set(CT_OCT_DOWN,frame.octave<0);fm1_led_set(CT_OCT_UP,frame.octave>0);
        for(unsigned key=CT_FX;key<=CT_SEQ;++key)if(key!=CT_SCL)
            fm1_led_set(key,(physical.buttons&(1U<<key))!=0);
        fm1_led_set(CT_FX,frame.page==CT_GLOBAL_PAGE||(physical.buttons&(1U<<CT_FX)));
        fm1_led_set(CT_HOME,frame.page==CT_SONG_PAGE||(physical.buttons&(1U<<CT_HOME)));
        fm1_led_set(CT_SEQ,frame.page==CT_LIBRARY_PAGE||(physical.buttons&(1U<<CT_SEQ)));
        fm1_led_set(CT_ARP_BUTTON,frame.page==CT_LIVE_PAGE||frame.arp_active);
        fm1_led_set(CT_LFO,frame.page==CT_SCALE_PAGE||frame.lead_scale_enabled);
        fm1_led_set(CT_ENV,frame.page==CT_INST_PAGE&&frame.inst_page==1);
        fm1_led_set(CT_PLAY,frame.playing); fm1_led_set(CT_REC,frame.recording);
        unsigned tonal=frame.arp_active&&frame.arp_source==CT_ARP_TONAL;
        uint32_t available=tonal?ct_tonal_available_keys(&frame.tonal):frame.lead_scale_keys;
        for(unsigned i=0;i<27;++i){unsigned pressed=(physical.keys&(1U<<i))!=0;
            fm1_led_set(i+14,(tonal||frame.lead_scale_keys)?((available&(1U<<i))?(pressed?1:2):0):pressed);}
    }
    if(draw_active && fm1_screen_pending()==0) {
        chip_draw(&frame,draw_band);
        if(++draw_band==15) draw_active=0;
    }
}

#ifdef FM1_HOST_TEST
/* Host tests advance only the control timer, avoiding minutes of DSP simulation. */
void chip_test_autosave_elapsed(unsigned ms){(void)ms;}
void chip_test_preset_elapsed(unsigned ms){preset_shown_at=fm1_millis()-ms;}
void chip_test_view(CtView *view){ct_view(&state,view);}
void chip_test_project(CtProject *project){*project=state.project;}
void chip_test_replace(const CtState *source){fm1_audio_suspend();state=*source;read_pos=write_pos;memset(&previous_input,0,sizeof previous_input);ct_synth_refresh(&state);fm1_audio_resume();}
#endif
