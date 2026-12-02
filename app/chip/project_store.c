/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Compact shared project pool: 32 IDs, 512-byte blocks, two platform-sized A/B snapshots.
 * Control-task only. Streaming copy/readback; commit last. No heap or ISR IO.
 * This is CHIPTRACK's lossless format, not an LSDj .sav/.lsdsng file. */
#include "chip.h"
#include "storage_work.h"
#include "storage_layout.h"
#include <string.h>
#include <stddef.h>
enum { ARENA=CT_STORE_ARENA, DIRECTORY=1024, ENTRY=28, BLOCK=512, BLOCKS=CT_STORE_BLOCKS,
       ARCHIVE_SLOTS=CT_PROJECT_SLOTS+1, OWNER=CT_STORE_OWNER, REQUIRED=CT_STORE_REQUIRED };
_Static_assert(32+ARCHIVE_SLOTS*ENTRY<=DIRECTORY,"Directory must contain all projects and the autosave");
_Static_assert(sizeof(CtProject)==28943,"Version the project archive before changing its payload");
static uint8_t directory[DIRECTORY],next_directory[DIRECTORY],chunk[BLOCK];
#define scratch (ct_storage_work.load.project)
static uint32_t read32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void write32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(n>>(8*i));}
static uint32_t checksum_more(uint32_t c,const uint8_t *p,unsigned n){
    while(n--){c^=*p++;for(unsigned bit=0;bit<8;++bit)c=(c>>1)^(0xedb88320U&(0U-(c&1U)));}return c;
}
static uint32_t checksum(const void *p,unsigned n){return ~checksum_more(~0U,p,n);}
static unsigned blocks_for(unsigned n){return (n+BLOCK-1)/BLOCK;}
/* Bounded LZSS: 4-KiB window, 3..258-byte matches, eight tokens per flag byte.
 * The chain search is capped at 64 candidates. Raw fallback never expands data. */
#define heads (ct_storage_work.lz.heads)
#define previous (ct_storage_work.lz.previous)
typedef struct { unsigned address,fill; uint32_t crc; int error; } PackedWriter;
static void flush_packed(PackedWriter *w){
    if(w->error||!w->fill)return;
    memset(chunk+w->fill,255,BLOCK-w->fill);
    w->crc=checksum_more(w->crc,chunk,BLOCK);
    w->error=fm1_flash_write(w->address,chunk,BLOCK);
    if(!w->error){uint8_t verify[BLOCK];w->error=fm1_flash_read(w->address,verify,BLOCK);
        if(!w->error&&memcmp(chunk,verify,BLOCK))w->error=FM1_FLASH_IO;}
    w->address+=BLOCK;w->fill=0;
}
static void packed_byte(PackedWriter *w,uint8_t value){
    if(!w||w->error)return;
    chunk[w->fill++]=value;if(w->fill==BLOCK)flush_packed(w);
}
/* First pass counts without writing. Only after capacity/ownership checks does
 * a second deterministic pass stream into the inactive bank, 512 bytes at a
 * time. The caller's immutable snapshot is outside ct_storage_work. */
static unsigned encode(const CtProject *project,PackedWriter *writer){
    const uint8_t *p=(const uint8_t *)project;unsigned pos=0,out=1;
    packed_byte(writer,3);
    memset(heads,255,sizeof heads);memset(previous,255,sizeof previous);
    while(pos<sizeof *project){
        uint8_t tokens[24],flags=0;unsigned token_bytes=0;
        for(unsigned bit=0;bit<8&&pos<sizeof *project;++bit){unsigned best=0,distance=0;
            if(pos+2<sizeof *project){unsigned hash=((p[pos]*251U+p[pos+1])*251U+p[pos+2])&4095;
                unsigned candidate=heads[hash];
                for(unsigned tries=0;tries<64&&candidate<pos&&pos-candidate<=4096;++tries){unsigned len=0;
                    while(len<258&&pos+len<sizeof *project&&p[candidate+len]==p[pos+len])++len;
                    if(len>best){best=len;distance=pos-candidate;if(best==258)break;}
                    candidate=previous[candidate&4095];
                }
            }
            unsigned count=best>=3?best:1;
            if(best>=3){unsigned token=distance-1;
                flags|=(uint8_t)(1U<<bit);tokens[token_bytes++]=(uint8_t)token;tokens[token_bytes++]=(uint8_t)(token>>8);tokens[token_bytes++]=(uint8_t)(best-3);}
            else tokens[token_bytes++]=p[pos];
            for(unsigned i=0;i<count;++i,++pos)if(pos+2<sizeof *project){unsigned hash=((p[pos]*251U+p[pos+1])*251U+p[pos+2])&4095;
                previous[pos&4095]=heads[hash];heads[hash]=(uint16_t)pos;}
        }
        out+=1+token_bytes;if(out>=sizeof(CtProject)+1)return 0;
        packed_byte(writer,flags);for(unsigned i=0;i<token_bytes;++i)packed_byte(writer,tokens[i]);
        if(writer&&writer->error)return 0;
    }
    return out;
}
typedef struct { unsigned address,size,pos; int error; } PackedReader;
static unsigned read_byte(PackedReader *r){
    if(r->error)return 0;
    if(r->pos>=r->size){r->error=FM1_FLASH_INVALID;return 0;}
    if(!(r->pos%BLOCK)){unsigned n=r->size-r->pos;if(n>BLOCK)n=BLOCK;
        r->error=fm1_flash_read(r->address+r->pos,chunk,n);if(r->error)return 0;}
    return chunk[r->pos++%BLOCK];
}
static int decode(unsigned address,unsigned n,CtProject *out,unsigned raw_bytes){
    if(!n)return FM1_FLASH_INVALID;
    PackedReader reader={address,n,0,0};unsigned mode=read_byte(&reader);
    if(reader.error)return reader.error;
    if(!mode){if(n!=raw_bytes+1)return FM1_FLASH_INVALID;return fm1_flash_read(address+1,out,raw_bytes);}
    if(mode==2||mode==3){unsigned pos=0;uint8_t *p=(uint8_t *)out;
        while(reader.pos<n){unsigned flags=read_byte(&reader);if(reader.error)return reader.error;
            for(unsigned bit=0;bit<8&&reader.pos<n;++bit){
                if(flags&(1U<<bit)){if(n-reader.pos<(mode==3?3U:2U))return FM1_FLASH_INVALID;
                    unsigned lo=read_byte(&reader),hi=read_byte(&reader),token=lo|(hi<<8);
                    unsigned distance=mode==3?token+1:(token>>4)+1,count=mode==3?read_byte(&reader)+3U:(token&15)+3;
                    if(reader.error)return reader.error;
                    if(distance>4096)return 1;
                    if(distance>pos||count>raw_bytes-pos)return 1;
                    for(unsigned i=0;i<count;++i){p[pos]=p[pos-distance];++pos;}
                }else {if(pos==raw_bytes)return 1;p[pos++]=(uint8_t)read_byte(&reader);if(reader.error)return reader.error;}
            }
        }
        return pos!=raw_bytes;
    }
    if(mode!=1)return 1;
    unsigned pos=0;uint8_t *p=(uint8_t *)out;
    while(reader.pos<n){unsigned tag=read_byte(&reader),count=tag<128?tag+1:tag-128+3;
        if(reader.error)return reader.error;
        if(count>raw_bytes-pos)return 1;
        if(tag<128){if(count>n-reader.pos)return 1;for(unsigned i=0;i<count;++i)p[pos+i]=(uint8_t)read_byte(&reader);}
        else {if(reader.pos==n)return 1;unsigned value=read_byte(&reader);memset(p+pos,value,count);}
        if(reader.error)return reader.error;pos+=count;
    }
    return pos!=raw_bytes;
}
static int read_archive(unsigned bank,uint32_t *generation,unsigned *used,unsigned *committed){
    int r=fm1_flash_read(bank*ARENA,directory,DIRECTORY);if(r)return r;
    *committed=!memcmp(directory,"CTFS",4)&&read32(directory+24)==0;
    unsigned blocks=read32(directory+8),version=read32(directory+4);
    if(memcmp(directory,"CTFS",4)||(version!=1&&version!=2)||(read32(directory+28)<4||read32(directory+28)>11)||
       read32(directory+24)||blocks>BLOCKS||read32(directory+20)!=checksum(directory,20))return 1;
    unsigned cursor=DIRECTORY;
    for(unsigned slot=0;slot<(version==2?ARCHIVE_SLOTS:CT_PROJECT_SLOTS);++slot){const uint8_t *entry=directory+32+slot*ENTRY;
        unsigned offset=read32(entry),n=read32(entry+4);
        if(!n){if(offset)return 1;continue;}
        unsigned schema=read32(directory+28)<6?read32(directory+28):read32(entry+24)>>24;
        if(schema<4||schema>16)return 1;
        if(n>sizeof(CtProject)+1||offset!=cursor||offset+blocks_for(n)*BLOCK>ARENA)return 1;
        for(unsigned i=0;i<12;++i)if(entry[12+i]&&(entry[12+i]<32||entry[12+i]>126))return 1;
        cursor+=blocks_for(n)*BLOCK;
    }
    if(cursor!=DIRECTORY+blocks*BLOCK)return 1;
    uint32_t c=checksum_more(~0U,directory+32,DIRECTORY-32);
    for(unsigned at=DIRECTORY;at<cursor;at+=BLOCK){r=fm1_flash_read(bank*ARENA+at,chunk,BLOCK);if(r)return r;c=checksum_more(c,chunk,BLOCK);}
    if(~c!=read32(directory+16))return 1;
    if(version==1)memset(directory+32+CT_PROJECT_SLOTS*ENTRY,0,ENTRY); /* Normalize old padding only after CRC validation. */
    *generation=read32(directory+12);*used=blocks;return 0;
}
static int newest_archive(unsigned *bank,uint32_t *generation,unsigned *used){
    if(fm1_flash_size()<REQUIRED)return FM1_FLASH_UNAVAILABLE;
    uint32_t ga=0,gb=0;unsigned ua=0,ub=0,ca=0,cb=0;
    int a=read_archive(0,&ga,&ua,&ca),b=read_archive(1,&gb,&ub,&cb);
    if(a<0)return a;if(b<0)return b;
    if(a&&b)return ca||cb?FM1_FLASH_INVALID:1;
    *bank=a?1:b?0:((int32_t)(gb-ga)>0?1:0);
    unsigned committed=0;return read_archive(*bank,generation,used,&committed);
}
static int prepare_owner(void){
#ifdef CT_FELUCCA
    return fm1_flash_claim();
#else
    uint8_t owner[16];int r=fm1_flash_read(OWNER,owner,sizeof owner);if(r)return r;
    if(!memcmp(owner,"CTOW",4)&&read32(owner+4)==1&&read32(owner+8)==checksum(owner,8)&&!read32(owner+12))return 0;
    /* No automatic conversion/erasure of legacy or foreign songs. A failed first
     * owner write can be retried only while the entire project area is erased. */
    for(unsigned at=0;at<2*ARENA;at+=BLOCK){r=fm1_flash_read(at,chunk,BLOCK);if(r)return r;
        for(unsigned i=0;i<BLOCK;++i)if(chunk[i]!=255)return CT_STORE_LEGACY;}
    memset(owner,255,sizeof owner);memcpy(owner,"CTOW",4);write32(owner+4,1);write32(owner+8,checksum(owner,8));
    r=fm1_flash_erase(OWNER);if(r)return r;r=fm1_flash_write(OWNER,owner,12);if(r)return r;
    r=fm1_flash_read(OWNER,chunk,12);if(r)return r;if(memcmp(owner,chunk,12))return FM1_FLASH_IO;
    uint8_t commit[4]={0};return fm1_flash_write(OWNER+12,commit,4);
#endif
}
static int archive_store(unsigned slot,const CtProject *project){
    if(slot>=ARCHIVE_SLOTS)return FM1_FLASH_UNAVAILABLE;
    if(project&&!ct_project_valid(project))return FM1_FLASH_INVALID;
    unsigned old=1,used=0;uint32_t generation=0;int r=newest_archive(&old,&generation,&used);if(r<0)return r;
    if(!project&&r)return r==1?CT_STORE_LEGACY:r;
    unsigned existing=!r,version=slot==CT_PROJECT_SLOTS||(existing&&read32(directory+4)==2)?2:1;
    if(!existing)memset(directory+32,0,ARCHIVE_SLOTS*ENTRY);
    unsigned compressed=project?encode(project,0):0,bytes=project?(compressed?compressed:sizeof(CtProject)+1):0,needed=0;
    memset(next_directory,255,DIRECTORY);memset(next_directory+32,0,ARCHIVE_SLOTS*ENTRY);
    for(unsigned i=0;i<ARCHIVE_SLOTS;++i){const uint8_t *entry=directory+32+i*ENTRY;uint8_t *next=next_directory+32+i*ENTRY;
        unsigned n=i==slot?bytes:read32(entry+4);if(!n)continue;
        memcpy(next,entry,ENTRY);write32(next,DIRECTORY+needed*BLOCK);write32(next+4,n);needed+=blocks_for(n);
        unsigned schema=i==slot?16:read32(directory+28)<6?read32(directory+28):read32(entry+24)>>24;
        write32(next+24,(schema<<24)|((read32(entry+24)+(i==slot))&0xffffff));
        if(i==slot&&project){write32(next+8,checksum(project,sizeof *project));memcpy(next+12,project->name,12);}
    }
    if(needed>BLOCKS)return CT_STORE_FULL; /* No erase/write on insufficient space. */
    if(!existing){r=prepare_owner();if(r)return r;}
    unsigned target=old^1;
    for(unsigned at=0;at<ARENA;at+=FM1_FLASH_SECTOR_BYTES){r=fm1_flash_erase(target*ARENA+at);if(r)return r;}
    uint32_t c=checksum_more(~0U,next_directory+32,DIRECTORY-32);
    for(unsigned i=0;i<ARCHIVE_SLOTS;++i){const uint8_t *next=next_directory+32+i*ENTRY,*entry=directory+32+i*ENTRY;
        unsigned n=read32(next+4),offset=read32(next);
        if(i==slot&&project){
            PackedWriter writer={target*ARENA+offset,0,c,0};
            if(compressed){unsigned actual=encode(project,&writer);
                if(writer.error)return writer.error;if(actual!=bytes)return FM1_FLASH_INVALID;}
            else {packed_byte(&writer,0);const uint8_t *p=(const uint8_t *)project;
                for(unsigned at=0;at<sizeof *project;++at)packed_byte(&writer,p[at]);}
            flush_packed(&writer);if(writer.error)return writer.error;c=writer.crc;continue;
        }
        for(unsigned at=0;at<blocks_for(n)*BLOCK;at+=BLOCK){
            r=fm1_flash_read(old*ARENA+read32(entry)+at,chunk,BLOCK);if(r)return r;
            c=checksum_more(c,chunk,BLOCK);r=fm1_flash_write(target*ARENA+offset+at,chunk,BLOCK);if(r)return r;
            uint8_t verify[BLOCK];r=fm1_flash_read(target*ARENA+offset+at,verify,BLOCK);if(r)return r;if(memcmp(chunk,verify,BLOCK))return FM1_FLASH_IO;
        }
    }
    memcpy(next_directory,"CTFS",4);write32(next_directory+4,version);write32(next_directory+8,needed);
    write32(next_directory+12,generation+1);write32(next_directory+16,~c);write32(next_directory+20,checksum(next_directory,20));write32(next_directory+28,11);
    r=fm1_flash_write(target*ARENA,next_directory,DIRECTORY);if(r)return r;
    for(unsigned at=0;at<DIRECTORY;at+=BLOCK){r=fm1_flash_read(target*ARENA+at,chunk,BLOCK);if(r)return r;if(memcmp(chunk,next_directory+at,BLOCK))return FM1_FLASH_IO;}
    uint8_t commit[4]={0};r=fm1_flash_write(target*ARENA+24,commit,4);if(r)return r;
    unsigned committed=0;return read_archive(target,&generation,&used,&committed);
}
static int archive_load(unsigned slot,CtProject *project){
    if(!project)return FM1_FLASH_INVALID;if(slot>=ARCHIVE_SLOTS)return FM1_FLASH_UNAVAILABLE;
    unsigned bank=0,used=0;uint32_t generation=0;int r=newest_archive(&bank,&generation,&used);
    if(r==1)return slot<4?chip_legacy_load(slot,project):1;if(r)return r;
    const uint8_t *entry=directory+32+slot*ENTRY;unsigned n=read32(entry+4);if(!n)return 1;
    uint32_t expected=read32(entry+8);
    unsigned schema=read32(directory+28)<6?read32(directory+28):read32(entry+24)>>24;
    unsigned raw_bytes=(schema<7?offsetof(CtProject,lsdj_instrument):schema<8?offsetof(CtProject,flex_song):schema<9?offsetof(CtProject,table_factory):schema<10?offsetof(CtProject,owned):schema<11?offsetof(CtProject,sync_mode):schema<13?offsetof(CtProject,chain_extra):schema<14?offsetof(CtProject,table_used):schema<15?offsetof(CtProject,phrase_used):schema<16?offsetof(CtProject,metronome):sizeof scratch)-(schema<6?CT_INSTRUMENTS:0);
    memset(&scratch,0,sizeof scratch);
    r=decode(bank*ARENA+read32(entry),n,&scratch,raw_bytes);if(r)return r<0?r:FM1_FLASH_INVALID;
    if(checksum(&scratch,raw_bytes)!=expected)return FM1_FLASH_INVALID;
    if(schema<6)for(unsigned i=0;i<CT_INSTRUMENTS;++i)scratch.table_ref[i]=(uint8_t)i;
    ct_project_upgrade(&scratch,schema);
    if(!ct_project_valid(&scratch)||memcmp(scratch.name,entry+12,12))return FM1_FLASH_INVALID;
    if(project!=&scratch)memcpy(project,&scratch,sizeof *project);return 0;
}
int chip_project_delete(unsigned slot){return slot<CT_PROJECT_SLOTS?archive_store(slot,0):FM1_FLASH_INVALID;}
int chip_store(unsigned slot,const CtProject *project){return slot<CT_PROJECT_SLOTS?archive_store(slot,project):FM1_FLASH_UNAVAILABLE;}
int chip_load(unsigned slot,CtProject *project){return slot<CT_PROJECT_SLOTS?archive_load(slot,project):FM1_FLASH_UNAVAILABLE;}
int chip_autosave_store(const CtProject *project){return archive_store(CT_PROJECT_SLOTS,project);}
int chip_autosave_load(CtProject *project){return archive_load(CT_PROJECT_SLOTS,project);}
int chip_autosave_matches(const CtProject *project){
    return !archive_load(CT_PROJECT_SLOTS,&scratch)&&!memcmp(project,&scratch,sizeof *project);
}
unsigned chip_files_index(CtProjectFile files[CT_PROJECT_SLOTS],uint16_t *used_out,uint16_t *total_out){
    unsigned bank=0,used=0,count=0,empty_added=0;uint32_t generation=0;
    int r=newest_archive(&bank,&generation,&used);
    if(used_out)*used_out=(uint16_t)used;if(total_out)*total_out=BLOCKS;
    memset(files,0,sizeof(CtProjectFile)*CT_PROJECT_SLOTS);
    if(r==FM1_FLASH_UNAVAILABLE){files[0].status=3;if(total_out)*total_out=0;return 1;}
    for(unsigned slot=0;slot<CT_PROJECT_SLOTS;++slot){const uint8_t *entry=directory+32+slot*ENTRY;
        int status=r;unsigned n=0;
        if(!r){n=read32(entry+4);status=n?0:1;}
        else if(r==1)status=slot<4?chip_legacy_load(slot,&scratch):1;
        if(status==1&&empty_added)continue;
        CtProjectFile *file=&files[count++];file->slot=(uint8_t)slot;
        if(status==1)empty_added=1;
        else if(status)file->status=2;
        else {file->status=1;file->blocks=(uint16_t)(r?blocks_for(sizeof scratch+32):blocks_for(n));memcpy(file->name,r?scratch.name:(const char *)entry+12,12);
            if(r){if(total_out)*total_out=0;if(used_out)*used_out+=file->blocks;}}
    }
    return count;
}
