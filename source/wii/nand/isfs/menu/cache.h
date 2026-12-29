#ifndef CACHE_H
#define CACHE_H

#include <gctypes.h>

#define CACHE_PARTITIONS    64
#define CACHE_CONTENTS      512
#define CACHE_LANGUAGES     10
#define CACHE_NAME          42

typedef struct {
    u16 revision;
    u16 device_code;
    u32 release_date;
    u8 version;
} cache_drive_t;

typedef struct {
    char game_id[6];
    u8 number;
    u8 version;
    u32 region;
    u8 ratings[16];
} cache_disc_t;

typedef struct {
    u32 offset;
    u32 type;
} cache_partition_t;

typedef struct {
    u32 id;
    u16 index;
    u16 type;
    u8 size[8];
    u8 hash[20];
} cache_content_t;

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
    u32 contents_count;
    cache_content_t contents[CACHE_CONTENTS];
} cache_tmd_t;

typedef struct {
    char date[16];
    u32 entry_point;
    u32 size;
    u32 trailer_size;
    u8 hash[20];
} cache_apploader_t;

typedef struct {
    u32 dol_offset;
    u32 fst_offset;
    u32 fst_size;
    u32 fst_max_size;
    u32 fst_address;
    u32 user_offset;
    u32 user_size;
    u32 debug_monitor_size;
    u32 simulated_memory_size;
    u32 argument_offset;
    u32 debug_flag;
    u32 track_location;
    u32 track_size;
    u32 country_code;
    u8 reserved[52];
} cache_boot_t;

typedef struct {
    u32 entry_point;
    u32 bss_address;
    u32 bss_size;
    u32 size;
    u8 hash[20];
} cache_dol_t;

typedef struct {
    u32 entry_count;
    u32 size;
    u8 hash[20];
} cache_fst_t;

typedef struct {
    u16 names[CACHE_LANGUAGES][CACHE_NAME];
    u8 hash[20];
} cache_banner_t;

typedef struct {
    cache_drive_t drive;
    cache_disc_t disc;
    u32 partitions_count;
    cache_partition_t partitions[CACHE_PARTITIONS];
    cache_tmd_t tmd;
    cache_apploader_t apploader;
    cache_boot_t boot;
    cache_dol_t dol;
    cache_fst_t fst;
    cache_banner_t banner;
} cache_t;

s32 cache_read(cache_t *cache);

#endif
