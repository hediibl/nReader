#ifndef META_H
#define META_H

#include <gctypes.h>

#define META_TITLES         1024

typedef struct {
    char build_tag[32];
    u8 title_id[8];
    u16 title_version;
} meta_title_t;

typedef struct {
    u32 titles_count;
    meta_title_t titles[META_TITLES];
} meta_t;

s32 meta_read(meta_t *meta);

#endif
