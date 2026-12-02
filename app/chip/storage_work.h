/* Control-task-only scratch, shared by synchronous storage operations.
 * Never retain a pointer here across a storage call or use it from audio.
 * Project read/validation, LZ encoding and preset IO are mutually exclusive.
 * The panel's source snapshot, SysEx staging and LCD snapshot stay separate. */
#ifndef CT_STORAGE_WORK_H
#define CT_STORAGE_WORK_H
#include "chip.h"
typedef union {
    struct { uint8_t header[32]; CtProject project; } load;
    uint8_t record[32+sizeof(CtProject)];
    struct { uint16_t heads[4096],previous[4096]; } lz;
    struct { uint8_t packed[8192]; CtPreset decoded; } bundle;
} CtStorageWork;
extern CtStorageWork ct_storage_work;
_Static_assert(sizeof(CtStorageWork)<=((32+sizeof(CtProject)+3)&~3U),"Storage scratch budget");
#endif
