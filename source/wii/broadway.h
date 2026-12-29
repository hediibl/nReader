#ifndef BROADWAY_H
#define BROADWAY_H

#include <gctypes.h>

typedef struct {
    u32 pvr;
    u32 ecid[4];
    u32 tdcl;
    u32 tdch;
} broadway_t;

void broadway_read(broadway_t *broadway);

#endif