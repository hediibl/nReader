#ifndef NANDBOOTINFO_H
#define NANDBOOTINFO_H

#include <gctypes.h>

#define NANDBOOTINFO_ARGUMENTS  16

typedef struct {
    u32 checksum;
    u8 unknown_1[2];
    u8 app_type;
    u8 title_type;
    u32 launch_code;
    u8 unknown_2[8];
    u8 launcher_id[8];
    u32 arguments_count;
    char arguments[NANDBOOTINFO_ARGUMENTS][256];
} nandbootinfo_t;

s32 nandbootinfo_read(nandbootinfo_t *nandbootinfo);

#endif
