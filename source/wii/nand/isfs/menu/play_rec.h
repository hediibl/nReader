#ifndef PLAY_REC_H
#define PLAY_REC_H

#include <gctypes.h>

typedef struct {
    u32 checksum;
    u8 name[84];
    u8 start[8];
    u8 end[8];
    u8 title_id[4];
    u8 unknown[20];
} play_rec_t;

s32 play_rec_read(play_rec_t *play_rec);

#endif
