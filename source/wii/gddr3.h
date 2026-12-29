#ifndef GDDR3_H
#define GDDR3_H

#include <gctypes.h>

typedef struct {
    u32 size;
    u16 vendor;
} gddr3_t;

void gddr3_read(gddr3_t *gddr3);

#endif
