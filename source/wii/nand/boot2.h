#ifndef BOOT2_H
#define BOOT2_H

#include <gctypes.h>

#define BOOT2_BLOCKS        7
#define BOOT2_LIMITS        8

typedef struct {
    u32 code;
    u32 maximum;
} boot2_limit_t;

typedef struct {
    char issuer[64];
    u8 format_version;
    u8 ca_crl_version;
    u8 signer_crl_version;
    u8 ticket_id[8];
    u32 console_id;
    u8 title_id[8];
    u16 system_access_mask;
    u16 title_version;
    u32 access_title_id;
    u32 access_title_mask;
    u8 license_type;
    u8 common_key_index;
    u8 reserved[47];
    u8 audit;
    u8 content_mask[64];
    u32 limits_count;
    boot2_limit_t limits[BOOT2_LIMITS];
    u8 hash[20];
    char valid[12];
} boot2_ticket_t;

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
    u32 content_id;
    u16 content_index;
    u16 content_type;
    u32 content_size;
    u8 content_hash[20];
    u8 hash[20];
    char valid[12];
} boot2_tmd_t;

typedef struct {
    u8 block;
    u32 generation;
    boot2_ticket_t ticket;
    boot2_tmd_t tmd;
} boot2_copy_t;

typedef struct {
    u32 copies_count;
    boot2_copy_t copies[BOOT2_BLOCKS];
} boot2_t;

s32 boot2_read(boot2_t *boot2);

#endif
