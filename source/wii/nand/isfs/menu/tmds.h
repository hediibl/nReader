#ifndef TMDS_H
#define TMDS_H

#include <gctypes.h>

#define TMDS_TITLES         512
#define TMDS_CONTENTS       2048

typedef struct {
    char issuer[64];
    u8 format_version;
    u8 ca_crl_version;
    u8 signer_crl_version;
    u8 system_version[8];
    u8 title_id[8];
    u32 title_type;
    u16 group_id;
    u16 region;
    u8 ratings[16];
    u8 reserved_1[12];
    u8 ipc_mask[12];
    u8 reserved_2[18];
    u32 access_rights;
    u16 title_version;
    u16 content_count;
    u16 boot_index;
    u16 minor_version;
    u8 hash[20];
    char valid[12];
} tmds_title_t;

typedef struct {
    u8 title_id[8];
    u32 id;
    u16 index;
    u16 type;
    u8 size[8];
    u8 hash[20];
} tmds_content_t;

typedef struct {
    u32 titles_count;
    tmds_title_t titles[TMDS_TITLES];
    u32 contents_count;
    tmds_content_t contents[TMDS_CONTENTS];
} tmds_t;

s32 tmds_read(tmds_t *tmds);

#endif
