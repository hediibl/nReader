#ifndef SEEPROM_H
#define SEEPROM_H

#include <gctypes.h>

typedef union {
    u16 data[128];
    struct {
        u32 ms_id;
        u32 ca_id;
        u32 mfr_date;
        u8 _ng_signature[60];
        struct {
            u8 boot2_version;
            u8 ca_crl_version;
            u8 signer_crl_version;
            u8 _pad;
            u16 update_tag[2];
            u16 checksum;
        } boot2_counters[2];
        struct {
            u16 nand_generation[2];
            u16 checksum;
        } nand_counters[3];
        u16 lot_number[2];
        u16 crusher_count;
        u16 korean_key[8];
        u16 bollywood_ss;
        u16 unused[57];
        u16 rng_state[4];
    } fields;
} seeprom_t;

void seeprom_read(seeprom_t *seeprom);

#endif
