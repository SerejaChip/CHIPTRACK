/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Legacy four-project reader, preset A/B records and UI preferences.
 * New project writes live in project_store.c; the legacy writer is host-test only.
 * Offsets come from storage_layout.h; portable payload formats are unchanged. */
#include "chip.h"
#include "storage_work.h"
#include "storage_layout.h"
#include <stddef.h>
#include <string.h>
enum { BANK=32768, HEADER=32, SLOTS=4, FORMAT=16,
       LIB_BASE=CT_STORE_LIBRARY,LIB_BANK=8192,LIB_BYTES=sizeof(CtPreset) };
_Static_assert(sizeof(CtProject)+HEADER<=BANK,"CHIPTRACK project fits a bank");
CtStorageWork ct_storage_work;
#define record (ct_storage_work.record)
static uint32_t crc(const uint8_t *p,unsigned n) {
    uint32_t c=~0U;
    while(n--) { c^=*p++; for(unsigned b=0;b<8;++b) c=(c>>1)^(0xedb88320U&(0U-(c&1U))); }
    return ~c;
}
static uint32_t get32(const uint8_t *p) {
    return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static void put32(uint8_t *p,uint32_t n) {
    for(unsigned i=0;i<4;++i) p[i]=(uint8_t)(n>>(8*i));
}
static int read_bank(unsigned offset,uint32_t *generation) {
    int r=fm1_flash_read(offset,record,sizeof record); if(r) return r;
    unsigned version=get32(record+4),length=get32(record+8),extra=(CT_SONG-32)*4;
    unsigned legacy=version==2||version==3;
    if(memcmp(record,"CT01",4)||(version<2||version>FORMAT)||length!=(version<7?offsetof(CtProject,lsdj_instrument):version<8?offsetof(CtProject,flex_song):version<9?offsetof(CtProject,table_factory):version<10?offsetof(CtProject,owned):version<11?offsetof(CtProject,sync_mode):version<13?offsetof(CtProject,chain_extra):version<14?offsetof(CtProject,table_used):version<15?offsetof(CtProject,phrase_used):version<16?offsetof(CtProject,metronome):sizeof(CtProject))-(legacy?extra:0)-(version<6?CT_INSTRUMENTS:0)||
       get32(record+24)!=0||get32(record+20)!=crc(record,20)||get32(record+16)!=crc(record+HEADER,length))return 1;
    if(legacy){
        unsigned old_length=record[HEADER+offsetof(CtProject,song_length)-extra];
        if(!old_length||old_length>32)return 1;
        memmove(record+HEADER+CT_SONG*4,record+HEADER+32*4,length-32*4);
        memset(record+HEADER+32*4,CT_EMPTY,extra);
    }
    if(version<6)for(unsigned i=0;i<CT_INSTRUMENTS;++i)((CtProject *)(record+HEADER))->table_ref[i]=(uint8_t)i;
    if(version<7)memset(record+HEADER+offsetof(CtProject,lsdj_instrument),0,sizeof(CtProject)-offsetof(CtProject,lsdj_instrument));
    ct_project_upgrade((CtProject *)(record+HEADER),version);
    if(!ct_project_valid((const CtProject *)(record+HEADER)))return 1;
    *generation=get32(record+12); return 0;
}
static int newest(unsigned slot,unsigned *bank,uint32_t *generation) {
    if(slot>=SLOTS || fm1_flash_size()<BANK*2*SLOTS) return FM1_FLASH_UNAVAILABLE;
    uint32_t a=0,b=0;
    int ra=read_bank(slot*2*BANK,&a),rb=read_bank((slot*2+1)*BANK,&b);
    if(ra<0) return ra; if(rb<0) return rb;
    if(ra&&rb) return 1;
    *bank=ra ? 1U : rb ? 0U : ((int32_t)(b-a)>0 ? 1U : 0U);
    *generation=*bank ? b : a; return 0;
}
/* Fixture writer only; production never writes the retired four-slot format. */
#ifdef FM1_HOST_TEST
int chip_legacy_store(unsigned slot,const CtProject *project) {
    if(!project||!ct_project_valid(project)) return FM1_FLASH_INVALID;
    unsigned old=1; uint32_t generation=0;
    int r=newest(slot,&old,&generation); if(r<0) return r;
    unsigned address=(slot*2+(old^1))*BANK;
    memset(record,0xff,HEADER); memcpy(record,"CT01",4);
    put32(record+4,FORMAT); put32(record+8,sizeof *project); put32(record+12,generation+1);
    memcpy(record+HEADER,project,sizeof *project); put32(record+16,crc(record+HEADER,sizeof *project));
    put32(record+20,crc(record,20));
    for(unsigned at=0;at<BANK;at+=FM1_FLASH_SECTOR_BYTES) { r=fm1_flash_erase(address+at); if(r) return r; }
    r=fm1_flash_write(address,record,sizeof record); if(r) return r;
    /* Readback before commit prevents declaring a partially written bank valid. */
    uint8_t verify[128];
    for(unsigned at=0;at<sizeof record;at+=sizeof verify) {
        unsigned n=(unsigned)sizeof record-at; if(n>sizeof verify) n=sizeof verify;
        r=fm1_flash_read(address+at,verify,n); if(r) return r;
        if(memcmp(verify,record+at,n)) return FM1_FLASH_IO;
    }
    uint8_t commit[4]={0,0,0,0}; r=fm1_flash_write(address+24,commit,4); if(r) return r;
    return read_bank(address,&generation);
}
#endif
int chip_legacy_load(unsigned slot,CtProject *project) {
#ifdef CT_FELUCCA
    /* A different physical map: never interpret unrelated old flash as SDK slots. */
    (void)slot;(void)project;return 1;
#else
    if(!project) return FM1_FLASH_INVALID;
    unsigned bank; uint32_t generation;
    int r=newest(slot,&bank,&generation); if(r) return r;
    r=read_bank((slot*2+bank)*BANK,&generation);
    if(!r && project!=&ct_storage_work.load.project) memcpy(project,record+HEADER,sizeof *project);
    return r;
#endif
}
#define bundle_packed (ct_storage_work.bundle.packed)
#define bundle_decoded (ct_storage_work.bundle.decoded)
static unsigned bundle_origin=CT_EMPTY; /* FF user, FE tombstone, otherwise factory source */
static int bundle_read(unsigned slot,unsigned bank,uint32_t *generation) {
    if(slot>=CT_LIBRARY_SLOTS||fm1_flash_size()<LIB_BASE+2*LIB_BANK*CT_LIBRARY_SLOTS)return FM1_FLASH_UNAVAILABLE;
    unsigned address=LIB_BASE+(slot*2+bank)*LIB_BANK;
    int r=fm1_flash_read(address,bundle_packed,HEADER);if(r)return r;
    unsigned version=get32(bundle_packed+4),length=get32(bundle_packed+8);
    if(memcmp(bundle_packed,"CTB2",4)||version<2||version>8||length>LIB_BANK-HEADER||!length||
       get32(bundle_packed+24)!=0||get32(bundle_packed+20)!=crc(bundle_packed,20))return 1;
    r=fm1_flash_read(address+HEADER,bundle_packed+HEADER,length);if(r)return r;
    if(get32(bundle_packed+16)!=crc(bundle_packed+HEADER,length))return 1;
    bundle_origin=version>=7?bundle_packed[HEADER]:CT_EMPTY;
    if(bundle_origin!=CT_EMPTY&&bundle_origin!=254&&bundle_origin>=CT_FACTORY_PRESETS)return 1;
    if(version>=7&&bundle_origin==254){if(length!=1)return 1;*generation=get32(bundle_packed+12);return 0;}
    memset(&bundle_decoded,0,sizeof bundle_decoded);
    if(version>=5){unsigned prefix=version>=7;if(ct_unpack(bundle_packed+HEADER+prefix,length-prefix,(uint8_t *)&bundle_decoded,version==5?9077:version<8?9097:sizeof(CtPreset)))return 1;}
    else {if(length!=7908U-(version<4?CT_BUNDLE_INSTRUMENTS:0))return 1;memcpy((uint8_t *)&bundle_decoded,bundle_packed+HEADER,length);}
    if(version<4)for(unsigned i=0;i<CT_BUNDLE_INSTRUMENTS;++i)bundle_decoded.table_ref[i]=(uint8_t)i;
    ct_bundle_upgrade(&bundle_decoded);
    if(!ct_bundle_valid(&bundle_decoded))return 1;
    *generation=get32(bundle_packed+12);return 0;
}
static int bundle_newest(unsigned slot,unsigned *bank,uint32_t *generation) {
    uint32_t a=0,b=0;int ra=bundle_read(slot,0,&a),rb=bundle_read(slot,1,&b);
    if(ra<0)return ra;if(rb<0)return rb;if(ra&&rb)return 1;
    *bank=ra?1:rb?0:((int32_t)(b-a)>0?1:0);*generation=*bank?b:a;
    return bundle_read(slot,*bank,generation);
}
int chip_bundle_load(unsigned slot,CtPreset *preset) {
    if(!preset)return FM1_FLASH_INVALID;
    unsigned bank;uint32_t generation;int r=bundle_newest(slot,&bank,&generation);
    if(!r&&bundle_origin==254)return 1;
    if(!r)memcpy(preset,&bundle_decoded,sizeof *preset);return r;
}
static int bundle_store(unsigned slot,const CtPreset *preset,unsigned origin) {
    if(origin!=254&&!ct_bundle_valid(preset))return FM1_FLASH_INVALID;
    unsigned bank=1;uint32_t generation=0;int r=bundle_newest(slot,&bank,&generation);if(r<0)return r;
    unsigned bytes=origin==254?0:ct_pack((const uint8_t *)preset,sizeof *preset,bundle_packed+HEADER+1,LIB_BANK-HEADER-1);
    if(origin!=254&&!bytes)return CT_STORE_FULL;
    bundle_packed[HEADER]=(uint8_t)origin;++bytes;
    memset(bundle_packed,255,HEADER);memcpy(bundle_packed,"CTB2",4);put32(bundle_packed+4,8);put32(bundle_packed+8,bytes);
    put32(bundle_packed+12,generation+1);put32(bundle_packed+16,crc(bundle_packed+HEADER,bytes));put32(bundle_packed+20,crc(bundle_packed,20));
    unsigned address=LIB_BASE+(slot*2+(bank^1))*LIB_BANK;
    for(unsigned at=0;at<LIB_BANK;at+=4096){r=fm1_flash_erase(address+at);if(r)return r;}
    r=fm1_flash_write(address,bundle_packed,HEADER+bytes);if(r)return r;
    uint8_t verify[128];for(unsigned at=0;at<HEADER+bytes;at+=sizeof verify) {
        unsigned n=HEADER+bytes-at;if(n>sizeof verify)n=sizeof verify;
        r=fm1_flash_read(address+at,verify,n);if(r)return r;if(memcmp(verify,bundle_packed+at,n))return FM1_FLASH_IO;
    }
    uint8_t commit[4]={0};r=fm1_flash_write(address+24,commit,4);if(r)return r;
    return bundle_read(slot,bank^1,&generation);
}
int chip_bundle_store(unsigned slot,const CtPreset *preset){return bundle_store(slot,preset,CT_EMPTY);}
int chip_factory_load(unsigned factory,CtPreset *preset){
    if(factory>=CT_FACTORY_PRESETS)return FM1_FLASH_INVALID;
    if(fm1_flash_size()<LIB_BASE+2*LIB_BANK*CT_LIBRARY_SLOTS)return ct_user_preset(factory,preset);
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i){unsigned bank;uint32_t generation;int r=bundle_newest(i,&bank,&generation);
        if(r<0)return r;if(!r&&bundle_origin==factory){memcpy(preset,&bundle_decoded,sizeof *preset);return 0;}}
    return ct_user_preset(factory,preset);
}
int chip_factory_store(unsigned factory,const CtPreset *preset){
    if(factory>=CT_FACTORY_PRESETS||!ct_bundle_valid(preset))return FM1_FLASH_INVALID;
    unsigned free_slot=CT_LIBRARY_SLOTS;
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i){unsigned bank;uint32_t generation;int r=bundle_newest(i,&bank,&generation);
        if(r<0)return r;if(!r&&bundle_origin==factory)return bundle_store(i,preset,factory);
        if((r||bundle_origin==254)&&free_slot==CT_LIBRARY_SLOTS)free_slot=i;}
    return free_slot<CT_LIBRARY_SLOTS?bundle_store(free_slot,preset,factory):CT_STORE_FULL;
}
int chip_presets_reset(unsigned users){
    /* A committed tombstone supersedes both older copies, including on reboot.
     * Each slot is independently atomic; interrupted reset is safe to retry. */
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i){unsigned bank;uint32_t generation;int r=bundle_newest(i,&bank,&generation);
        if(r<0)return r;if(!r&&bundle_origin!=254&&(users||bundle_origin<CT_FACTORY_PRESETS)){
            r=bundle_store(i,0,254);if(r)return r;}}
    return 0;
}
int chip_factory_reset(unsigned source){
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i){unsigned bank;uint32_t generation;int r=bundle_newest(i,&bank,&generation);
        if(r<0)return r;if(!r&&bundle_origin<CT_FACTORY_PRESETS&&(source==CT_EMPTY||source==bundle_origin)){r=bundle_store(i,0,254);if(r)return r;}}
    return 0;
}
int chip_bundle_create(CtPreset *preset,unsigned *slot) {
    if(!slot||!ct_bundle_valid(preset))return FM1_FLASH_INVALID;
    unsigned available=CT_LIBRARY_SLOTS,version=2;char original[33],base[32];ct_preset_name(preset,original);
    unsigned length=(unsigned)strlen(original);while(length&&original[length-1]==' ')--length;
    unsigned prefix=length>12?28:8;memset(base,' ',32);
    for(unsigned i=0;i<prefix&&original[i];++i)base[i]=original[i];
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i){unsigned bank;uint32_t generation;int r=bundle_newest(i,&bank,&generation);if(r<0)return r;
        if(r||bundle_origin==254){if(available==CT_LIBRARY_SLOTS)available=i;continue;}
        if(bundle_origin!=CT_EMPTY)continue;
        char other[33];ct_preset_name(&bundle_decoded,other);
        if(!memcmp(other,base,prefix)&&other[prefix]==' '&&other[prefix+1]=='V'&&other[prefix+2]>='0'&&other[prefix+2]<='9'&&other[prefix+3]>='0'&&other[prefix+3]<='9'){
            unsigned n=(other[prefix+2]-'0')*10+other[prefix+3]-'0';if(n>=version)version=n+1;}
    }
    if(available==CT_LIBRARY_SLOTS||version>99)return 2;
    base[prefix]=' ';base[prefix+1]='V';base[prefix+2]=(char)('0'+version/10);base[prefix+3]=(char)('0'+version%10);
    if(prefix==8)memset(base+12,0,20);ct_preset_set_name(preset,base);
    int r=chip_bundle_store(available,preset);if(r)ct_preset_set_name(preset,original);else *slot=available;return r;
}
/* Compatibility helpers for single-instrument tests/tools; new UI stores bundles. */
static CtPreset single;
int chip_preset_store(unsigned slot,const CtInstrument *instrument) {
    if(!ct_instrument_valid(instrument)||instrument->type==CT_SAMPLE)return FM1_FLASH_INVALID;
    memset(&single,0,sizeof single);single.components=7;single.root=60;single.instrument_count=1;
    single.instrument[0]=*instrument;memcpy(single.name,instrument->name,12);return chip_bundle_store(slot,&single);
}
int chip_preset_load(unsigned slot,CtInstrument *instrument) {
    if(!instrument)return FM1_FLASH_INVALID;int r=chip_bundle_load(slot,&single);if(!r){*instrument=single.instrument[0];if(single.table_ref[0]<8)ct_table_copy(instrument,&single.instrument[single.table_ref[0]]);}return r;
}
int chip_preset_create(const CtInstrument *instrument,unsigned *slot,CtInstrument *created) {
    if(!instrument||!created||!slot||!ct_instrument_valid(instrument)||instrument->type==CT_SAMPLE)return FM1_FLASH_INVALID;
    memset(&single,0,sizeof single);single.components=7;single.root=60;single.instrument_count=1;
    single.instrument[0]=*instrument;memcpy(single.name,instrument->name,12);
    int r=chip_bundle_create(&single,slot);if(!r){*created=*instrument;memcpy(created->name,single.name,12);}return r;
}
/* Device preferences are separate from songs. Two sector-sized transactions. */
enum { PREF_BASE=CT_STORE_PREFS,PREF_BANK=4096 };
static int preference_read(unsigned bank,uint32_t *generation) {
    if(fm1_flash_size()<PREF_BASE+2*PREF_BANK)return FM1_FLASH_UNAVAILABLE;
    int r=fm1_flash_read(PREF_BASE+bank*PREF_BANK,record,39);if(r)return r;
    unsigned version=get32(record+4),length=get32(record+8);
    if(memcmp(record,"CTUI",4)||!((version==1&&length==2)||(version==2&&length==3)||(version==3&&length==4)||(version==4&&length==5)||((version>=5&&version<=8)&&length==6)||((version>=9&&version<=14)&&length==7))||get32(record+24)!=0||
       get32(record+20)!=crc(record,20)||get32(record+16)!=crc(record+32,length)||record[32]>1||record[33]>1||
       (version>=9&&record[38]>7)||(version>=2&&record[34]>(version<10?9:version==10?10:version==11?9:version==12?4:CT_THEME_COUNT-1))||(version>=3&&record[35]>1)||(version>=4&&record[36]>1)||
       (version>=5&&(record[37]>(version==5?CT_LAYOUT_SIDE:version==6?CT_LAYOUT_BOLD:version<14?CT_LAYOUT_COUNT-1:CT_LAYOUT_SOLID)||(version<8&&record[37]==CT_LAYOUT_THIN&&record[36]))))return 1;
    if(version==1)record[34]=0; /* Old UI preferences: default to LSDJ, no write. */
    if(version<3)record[35]=1;
    if(version<4)record[36]=1;
    if(version<5)record[37]=CT_LAYOUT_COMPACT;
    if(version<9)record[38]=0;
    /* Translate old IDs through the ten-theme v11 registry, then to v12.
     * Removed themes fall back to AMBER/GRAY. CRC uses original bytes and
     * loading never writes: existing preferences keep their A/B recovery. */
    if(version<11&&record[34]>=7)record[34]=record[34]==7?9:record[34]-1;
    if(version<12){
        static const uint8_t kept[10]={0,4,1,4,2,4,4,3,4,4};
        record[34]=kept[record[34]];
    }
    if(version<13){static const uint8_t remap[5]={0,1,3,3,3};record[34]=remap[record[34]];}
    record[38]=0;
    *generation=get32(record+12);return 0;
}
static int preference_newest(unsigned *bank,uint32_t *generation) {
    uint32_t a=0,b=0;int ra=preference_read(0,&a),rb=preference_read(1,&b);
    if(ra<0)return ra;if(rb<0)return rb;if(ra&&rb)return 1;
    *bank=ra?1:rb?0:((int32_t)(b-a)>0?1:0);return preference_read(*bank,generation);
}
int chip_preferences_load_auto(uint8_t *names,uint8_t *text_mode,uint8_t *theme,uint8_t *help,uint8_t *scope,uint8_t *layout,uint8_t *autosave) {
    if(!names||!text_mode||!theme||!help||!scope||!layout||!autosave)return FM1_FLASH_INVALID;
    unsigned bank;uint32_t generation;int r=preference_newest(&bank,&generation);
    if(!r){*names=record[32];*text_mode=record[33];*theme=record[34];*help=record[35];*scope=record[36];*layout=(uint8_t)ct_font_id(ct_font_index(record[37]));*autosave=record[38];}return r;
}
int chip_preferences_store_auto(unsigned names,unsigned text_mode,unsigned theme,unsigned help,unsigned scope,unsigned layout,unsigned autosave) {
    if(names>1||text_mode>1||theme>=CT_THEME_COUNT||help>1||scope>1||!ct_large_layout(layout)||autosave>7)return FM1_FLASH_INVALID;
    unsigned bank=1;uint32_t generation=0;int r=preference_newest(&bank,&generation);if(r<0)return r;
    memset(record,255,32);memcpy(record,"CTUI",4);put32(record+4,CT_PREF_VERSION);put32(record+8,7);put32(record+12,generation+1);
    record[32]=(uint8_t)names;record[33]=(uint8_t)text_mode;record[34]=(uint8_t)theme;record[35]=(uint8_t)help;
    record[36]=(uint8_t)scope;record[37]=(uint8_t)layout;record[38]=0;put32(record+16,crc(record+32,7));put32(record+20,crc(record,20));
    unsigned address=PREF_BASE+(bank^1)*PREF_BANK;r=fm1_flash_erase(address);if(r)return r;
    r=fm1_flash_write(address,record,39);if(r)return r;
    uint8_t verify[39];r=fm1_flash_read(address,verify,39);if(r)return r;if(memcmp(verify,record,39))return FM1_FLASH_IO;
    uint8_t commit[4]={0};r=fm1_flash_write(address+24,commit,4);if(r)return r;
    return preference_read(bank^1,&generation);
}

int chip_preferences_load(uint8_t *names,uint8_t *text_mode,uint8_t *theme,uint8_t *help,uint8_t *scope,uint8_t *layout){
    uint8_t autosave;return chip_preferences_load_auto(names,text_mode,theme,help,scope,layout,&autosave);
}
int chip_preferences_store(unsigned names,unsigned text_mode,unsigned theme,unsigned help,unsigned scope,unsigned layout){
    return chip_preferences_store_auto(names,text_mode,theme,help,scope,layout,0);
}

void ct_library_index(CtState *s,CtProject *scratch,CtPreset *preset){
    (void)scratch;ct_user_library(s);
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i)if(!chip_bundle_load(i,preset)){
        unsigned source=bundle_origin<CT_FACTORY_PRESETS?bundle_origin:CT_FACTORY_PRESETS+i;
        if(source>=CT_RECIPE_PRESETS&&source<81)continue;
        /* Browser rows are dense, factory source IDs are stable and may have gaps.
         * A saved override of a removed kit remains accessible until explicit reset. */
        unsigned index=0;while(index<s->library_count&&s->library[index].source!=source)++index;
        if(index==s->library_count){if(source<CT_FACTORY_PRESETS)continue;++s->library_count;}
        CtLibraryEntry *e=&s->library[index];memset(e,0,sizeof *e);char full[33];ct_preset_name(preset,full);memcpy(e->name,full,32);
        e->category=(uint8_t)ct_category(preset->instrument[0].category);e->source=(uint8_t)source;}
    s->browser_loaded=CT_EMPTY;
    if(s->browser_row>=ct_browser_count(s))s->browser_row=0;
}

int chip_bundle_create_named(CtPreset *preset,unsigned *slot){if(!slot||!ct_bundle_valid(preset))return FM1_FLASH_INVALID;
    for(unsigned i=0;i<CT_LIBRARY_SLOTS;++i){unsigned bank;uint32_t generation;int r=bundle_newest(i,&bank,&generation);if(r<0)return r;
        if(r||bundle_origin==254){int result=chip_bundle_store(i,preset);if(!result)*slot=i;return result;}}return CT_STORE_FULL;}
