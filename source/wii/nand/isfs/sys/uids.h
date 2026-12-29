#ifndef UIDS_H
#define UIDS_H

#include <gctypes.h>

#define UIDS_TITLES         4096

typedef struct {
    u8 title_id[8];
    u32 uid;
} uids_title_t;

typedef struct {
    u32 titles_count;
    uids_title_t titles[UIDS_TITLES];
} uids_t;

s32 uids_read(uids_t *uids);

#endif
