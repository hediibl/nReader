#ifndef CHIPSET_H
#define CHIPSET_H

#include <gctypes.h>

typedef struct {
    u32 version;
} chipset_t;

void chipset_read(chipset_t *chipset);

#endif
