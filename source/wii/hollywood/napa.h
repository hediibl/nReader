#ifndef NAPA_H
#define NAPA_H

#include <gctypes.h>

typedef struct {
    u32 size;
} napa_t;

void napa_read(napa_t *napa);

#endif
