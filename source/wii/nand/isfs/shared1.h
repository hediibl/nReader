#ifndef SHARED1_H
#define SHARED1_H

#include <gctypes.h>

#define SHARED1_CONTENTS    2048

typedef struct {
    char id[8];
    u8 hash[20];
} shared1_content_t;

typedef struct {
    u32 contents_count;
    shared1_content_t contents[SHARED1_CONTENTS];
} shared1_t;

s32 shared1_read(shared1_t *shared1);

#endif
