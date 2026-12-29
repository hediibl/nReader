#ifndef TMD_H
#define TMD_H

#include <gctypes.h>

#define TMD_TITLES_MAX      1024
#define TMD_CONTENTS_MAX    4096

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
} tmd_title_t;

typedef struct {
    u8 title_id[8];
    u32 id;
    u16 index;
    u16 type;
    u8 size[8];
    u8 hash[20];
} tmd_content_t;

typedef struct {
    u32 titles_count;
    tmd_title_t titles[TMD_TITLES_MAX];
    u32 contents_count;
    tmd_content_t contents[TMD_CONTENTS_MAX];
} tmd_t;

s32 tmd_read(tmd_t *tmd);

#endif
