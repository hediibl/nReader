#ifndef BOOT0_H
#define BOOT0_H

#include <gctypes.h>

typedef struct {
    u32 version;
    u8 hash[20];
} boot0_t;

s32 boot0_read(boot0_t *boot0);

#endif
