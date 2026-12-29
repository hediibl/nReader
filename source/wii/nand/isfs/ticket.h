#ifndef TICKET_H
#define TICKET_H

#include <gctypes.h>

#define TICKET_TICKETS      1024
#define TICKET_LIMITS       8

typedef struct {
    u32 code;
    u32 maximum;
} ticket_limit_t;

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
    ticket_limit_t limits[TICKET_LIMITS];
    u8 hash[20];
    char valid[12];
} ticket_entry_t;

typedef struct {
    u32 tickets_count;
    ticket_entry_t tickets[TICKET_TICKETS];
} ticket_t;

s32 ticket_read(ticket_t *ticket);

#endif
