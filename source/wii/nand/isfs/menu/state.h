#ifndef STATE_H
#define STATE_H

#include <gctypes.h>

typedef struct {
    u32 checksum;
    u8 flags;
    u8 type;
    u8 disc_state;
    u8 return_to;
    u8 unknown[24];
} state_t;

s32 state_read(state_t *state);

#endif
