#ifndef BOOT1_H
#define BOOT1_H

#include <gctypes.h>

typedef struct {
    u8 hash[20];
} boot1_t;

s32 boot1_read(boot1_t *boot1);

#endif
