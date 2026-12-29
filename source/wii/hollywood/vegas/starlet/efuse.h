#ifndef EFUSE_H
#define EFUSE_H

#include <gctypes.h>

typedef union {
    u32 data[32];
    struct {
        u32 boot1_hash[5];
        u32 common_aes_key[4];
        u32 console_id;
        union {
            struct {
                u8 _ng_ecdh_key[30];
                u8 _pad_a[18];
            };
            struct {
                u32 _pad_b[7];
                u32 _nand_hmac_key[5];
            };
        };
        u32 _nand_aes_key[4];
        u32 rng_key[4];
        u32 unknown;
        u32 debug;
    } fields;
} efuse_t;

void efuse_read(efuse_t *efuse);

#endif
