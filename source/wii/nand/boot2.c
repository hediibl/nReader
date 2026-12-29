#include "boot2.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <gctypes.h>
#include <ogc/aes.h>
#include <ogc/cache.h>
#include <ogc/sha.h>
#include <ogc/system.h>

#define NAND_CONTROL        (*(vu32 *)0xCD010000)
#define NAND_COLUMN         (*(vu32 *)0xCD010008)
#define NAND_PAGE           (*(vu32 *)0xCD01000C)
#define NAND_DATA           (*(vu32 *)0xCD010010)
#define NAND_SPARE          (*(vu32 *)0xCD010014)

#define EFUSE_COMMAND       (*(vu32 *)0xCD8001EC)
#define EFUSE_DATA          (*(vu32 *)0xCD8001F0)
#define EFUSE_READ          0x80000000
#define EFUSE_COMMON_KEY    5

#define MEMORY_FLUSH        (*(vu16 *)0xCD8B4228)
#define MEMORY_FLUSH_DONE   (*(vu16 *)0xCD8B422A)
#define MEMORY_FLUSH_NAND   0x0008

#define NAND_BUSY           0x80000000
#define NAND_READ_ADDRESS   0x9F000000
#define NAND_READ_DATA      0x8030B840

#define NAND_TIMEOUT        1000
#define NAND_DELAY          10

#define ERROR_UNKNOWN       -117

#define PAGE_SIZE           0x800
#define SPARE_SIZE          0x80
#define SECTOR_SIZE         0x200

#define BLOCK_PAGES         64
#define BLOCK_SIZE          (BLOCK_PAGES * PAGE_SIZE)

#define BLOCKMAP_OFFSET     (BLOCK_SIZE - PAGE_SIZE)
#define BLOCKMAP_MAGIC      "\x26\xF2\x9A\x40\x1E\xE6\x84\xCF"

#define RSA_4096            0x00010000
#define RSA_2048            0x00010001
#define RSA_EXPONENT        0x00010001

#define HEADER_SIZE         0x20
#define HASH_SIZE           20
#define KEY_SIZE            16

typedef enum {
    SIGNATURE_NONE,
    SIGNATURE_FAKE,
    SIGNATURE_REAL
} signature_t;

typedef struct {
    u8 magic[8];
    u32 generation;
    u8 blocks[64];
} blockmap_t;

typedef struct {
    u32 header_size;
    u32 data_offset;
    u32 certificates_size;
    u32 ticket_size;
    u32 tmd_size;
} header_t;

typedef struct {
    char issuer[64];
    u32 key_type;
    char name[64];
    u32 id;
    u32 key[64];
    u32 exponent;
    u8 _pad1[52];
} certificate_t;

typedef struct {
    u8 signature[320];
    char issuer[64];
    u8 _pad1[60];
    u8 format_version;
    u8 ca_crl_version;
    u8 signer_crl_version;
    u8 title_key[KEY_SIZE];
    u8 _pad2[1];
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
    u8 _pad3[2];
    boot2_limit_t limits[BOOT2_LIMITS];
} ticket_t;

typedef struct {
    u8 signature[320];
    char issuer[64];
    u8 format_version;
    u8 ca_crl_version;
    u8 signer_crl_version;
    u8 _pad1[1];
    u8 system_version[8];
    u8 title_id[8];
    u32 title_type;
    u16 group_id;
    u8 _pad2[2];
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
    u8 _pad3[4];
    u32 content_size;
    u8 content_hash[HASH_SIZE];
} tmd_t;

_Static_assert(sizeof(blockmap_t) == 0x4C, "blockmap_t must match the layout stored in the NAND");
_Static_assert(sizeof(certificate_t) == 0x1C0, "certificate_t must match the layout stored in the NAND");
_Static_assert(offsetof(ticket_t, title_id) == 0x1DC && offsetof(ticket_t, limits) == 0x264 && sizeof(ticket_t) == 0x2A4, "ticket_t must match the layout stored in the NAND");
_Static_assert(offsetof(tmd_t, access_rights) == 0x1D8 && offsetof(tmd_t, content_index) == 0x1E8 && sizeof(tmd_t) == 0x208, "tmd_t must match the layout stored in the NAND");

static const u32 root_keys[2][128] = {
    {
        0xf8246c58, 0xbae75003, 0x01fbb7c2, 0xebe00105, 0x71da9223, 0x78f0514e, 0xc0031dd0, 0xd21ed3d0,
        0x7efc8520, 0x69b5de9b, 0xb951a8bc, 0x90a24492, 0x6d379295, 0xae9436aa, 0xa6a30251, 0x0c7b1ded,
        0xd5fb2086, 0x9d7f3016, 0xf6be65d3, 0x83a16db3, 0x321b9535, 0x1890b170, 0x02937ee1, 0x93f57e99,
        0xa2474e9d, 0x3824c7ae, 0xe38541f5, 0x67e7518c, 0x7a0e38e7, 0xebaf4119, 0x1bcff17b, 0x42a6b4ed,
        0xe6ce8de7, 0x318f7f52, 0x04b3990e, 0x226745af, 0xd485b244, 0x93008b08, 0xc7f6b7e5, 0x6b02b3e8,
        0xfe0c9d85, 0x9cb8b682, 0x23b8ab27, 0xee5f6538, 0x078b2db9, 0x1e2a153e, 0x85818072, 0xa23b6dd9,
        0x3281054f, 0x6fb0f6f5, 0xad283eca, 0x0b7af354, 0x55e03da7, 0xb68326f3, 0xec834af3, 0x14048ac6,
        0xdf20d285, 0x08673cab, 0x62a2c7bc, 0x131a533e, 0x0b66806b, 0x1c30664b, 0x372331bd, 0xc4b0cad8,
        0xd11ee7bb, 0xd9285548, 0xaaec1f66, 0xe821b3c8, 0xa0476900, 0xc5e688e8, 0x0cce3c61, 0xd69cbba1,
        0x37c6604f, 0x7a72dd8c, 0x7b3e3d51, 0x290daa6a, 0x597b081f, 0x9d3633a3, 0x467a3561, 0x09aca7dd,
        0x7d2e2fb2, 0xc1aeb8e2, 0x0f4892d8, 0xb9f8b46f, 0x4e3c11f4, 0xf47d8b75, 0x7dfefea3, 0x899c3359,
        0x5c5efdeb, 0xcbabe841, 0x3e3a9a80, 0x3c69356e, 0xb2b2ad5c, 0xc4c85845, 0x5ef5f7b3, 0x0644b47c,
        0x64068cdf, 0x809f7602, 0x5a2db446, 0xe03d7cf6, 0x2f34e702, 0x457b02a4, 0xcf5d9dd5, 0x3ca53a7c,
        0xa629788c, 0x67ca08bf, 0xecca43a9, 0x57ad16c9, 0x4e1cd875, 0xca107dce, 0x7e0118f0, 0xdf6bfee5,
        0x1ddbd991, 0xc26e60cd, 0x4858aa59, 0x2c820075, 0xf29f526c, 0x917c6fe5, 0x403ea7d4, 0xa50cec3b,
        0x7384de88, 0x6e82d2eb, 0x4d4e42b5, 0xf2b149a8, 0x1ea7ce71, 0x44dc2994, 0xcfc44e1f, 0x91cbd495,
    },
    {
        0xd01fe100, 0xd43556b2, 0x4b56dae9, 0x71b5a5d3, 0x84b93003, 0xbe1bbf28, 0xa2305b06, 0x0645467d,
        0x5b0251d2, 0x561a274f, 0x9e9f9cec, 0x646150ab, 0x3d2ae336, 0x6866aca4, 0xbae81ae3, 0xd79aa6b0,
        0x4a8bcba7, 0xe6fb6489, 0x45ebdfdb, 0x85ba091f, 0xd7d114b5, 0xa3a780e3, 0xa22e6ecd, 0x87b5a4c6,
        0xf910e403, 0x2208814b, 0x0ceea1a1, 0x7df73969, 0x5f617ef6, 0x3528db94, 0x9637a056, 0x037f7b32,
        0x413895c0, 0xa8f1982e, 0x1565e38e, 0xedc22e59, 0x0ee2677b, 0x8609f48c, 0x2e303fbc, 0x405cac18,
        0x042f8220, 0x84e49368, 0x03da7f41, 0x34924856, 0x2b8ee12f, 0x78f80324, 0x6330bc7b, 0xe7ee724a,
        0xf458a472, 0xe7ab46a1, 0xa7c10c2f, 0x18fa07c3, 0xddd89806, 0xa11c9cc1, 0x30b247a3, 0x3c8d47de,
        0x67f29e55, 0x77b11c43, 0x493d5bba, 0x7634a7e4, 0xe71531b7, 0xdf5981fe, 0x24a11455, 0x4cbd8f00,
        0x5ce1db35, 0x085ccfc7, 0x7806b6de, 0x254068a2, 0x6cb5492d, 0x4580438f, 0xe1e5a9ed, 0x75c5ed45,
        0x1dce7894, 0x39ccc3ba, 0x28a2312a, 0x1b8719ef, 0x0f73b713, 0x950c0259, 0x1a7462a6, 0x07f37c0a,
        0xa7a18fa9, 0x43a36d75, 0x2a5f4192, 0xf0136100, 0xaa9cb41b, 0xbe14beb1, 0xf9fc692f, 0xdfa09446,
        0xde5a9dde, 0x2ca5f68c, 0x1c0c2142, 0x9287cb2d, 0xaaa3d263, 0x752f73e0, 0x9faf4479, 0xd2817429,
        0xf69800af, 0xde6b592d, 0xc19882bd, 0xf581ccab, 0xf2cb9102, 0x9ef35c4c, 0xfdbbff49, 0xc1fa1b2f,
        0xe31de7a5, 0x60ecb47e, 0xbcfe3242, 0x5b956f81, 0xb6991748, 0x7e3b7891, 0x51db2e78, 0xb1fd2ebe,
        0x7e626b3e, 0xa165b4fb, 0x00ccb751, 0xaf507329, 0xc4a3939e, 0xa6dd9c50, 0xa0e7386b, 0x0145796b,
        0x41af61f7, 0x8555944f, 0x3bc22dc3, 0xbd0d00f8, 0x798a42b1, 0xaaa08320, 0x659ac739, 0x5ab4f329,
    },
};

static u8 blocks[BOOT2_BLOCKS][BLOCK_SIZE] ATTRIBUTE_ALIGN(64);
static u8 content[2 * BLOCK_SIZE] ATTRIBUTE_ALIGN(64);
static u8 spare[SPARE_SIZE] ATTRIBUTE_ALIGN(128);

static s32 nand_command(u32 command) {
    NAND_CONTROL = command;
    for (u32 i = 0; i < NAND_TIMEOUT; i++) {
        if (!(NAND_CONTROL & NAND_BUSY))
            return 0;
        usleep(NAND_DELAY);
    }
    return ERROR_UNKNOWN;
}

static void nand_flush(void) {
    MEMORY_FLUSH = MEMORY_FLUSH_NAND;
    for (u32 i = 0; i < NAND_TIMEOUT && MEMORY_FLUSH_DONE != MEMORY_FLUSH_NAND; i++)
        usleep(NAND_DELAY);
    MEMORY_FLUSH = 0;
}

static s32 nand_read(u32 number, u8 *page) {
    memset(spare, 0, SPARE_SIZE / 2);
    memset(spare + SPARE_SIZE / 2, 0xFF, SPARE_SIZE / 2);
    DCFlushRange(page, PAGE_SIZE);
    DCFlushRange(spare, SPARE_SIZE);

    NAND_CONTROL = 0;
    NAND_COLUMN = 0;
    NAND_PAGE = number;
    s32 result = nand_command(NAND_READ_ADDRESS);
    if (result < 0)
        return result;
    NAND_DATA = MEM_VIRTUAL_TO_PHYSICAL(page);
    NAND_SPARE = MEM_VIRTUAL_TO_PHYSICAL(spare);
    result = nand_command(NAND_READ_DATA);
    if (result < 0)
        return result;
    nand_flush();

    DCInvalidateRange(page, PAGE_SIZE);
    DCInvalidateRange(spare, SPARE_SIZE);
    const u32 *computed = (const u32 *)(spare + 0x40);
    return (computed[0] & computed[1] & computed[2] & computed[3]) == 0xFFFFFFFF ? ERROR_UNKNOWN : 0;
}

static void page_correct(u8 *page) {
    const u32 *stored = (const u32 *)(spare + 0x30);
    const u32 *computed = (const u32 *)(spare + 0x40);

    for (u32 i = 0; i < PAGE_SIZE / SECTOR_SIZE; i++) {
        u32 difference = __builtin_bswap32(stored[i] ^ computed[i]);
        u32 even = difference & 0xFFF;
        u32 odd = difference >> 16;
        if (stored[i] != 0xFFFFFFFF && (even ^ odd) == 0xFFF)
            page[i * SECTOR_SIZE + (odd >> 3)] ^= 1 << (odd & 7);
    }
}

static s32 block_load(u32 index) {
    for (u32 i = 0; i < BLOCK_PAGES; i++) {
        u8 *page = blocks[index] + i * PAGE_SIZE;
        s32 result = nand_read((index + 1) * BLOCK_PAGES + i, page);
        if (result < 0)
            return result;
        page_correct(page);
    }
    return 0;
}

static bool sha1(const void *data, u32 size, u8 *hash) {
    static u8 digest[32] ATTRIBUTE_ALIGN(32);
    if (SHA_Calculate(data, size, digest) < 0)
        return false;
    memcpy(hash, digest, HASH_SIZE);
    return true;
}

static void rsa_add(u32 *a, const u32 *b, const u32 *modulus, u32 words) {
    u64 carry = 0;
    for (u32 i = words; i--;) {
        carry += (u64)a[i] + b[i];
        a[i] = carry;
        carry >>= 32;
    }
    if (!carry && memcmp(a, modulus, words * 4) < 0)
        return;
    u32 borrow = 0;
    for (u32 i = words; i--;) {
        u64 difference = (u64)a[i] - modulus[i] - borrow;
        a[i] = difference;
        borrow = difference >> 63;
    }
}

static void rsa_multiply(u32 *a, const u32 *b, const u32 *modulus, u32 words) {
    u32 product[128] = {0};
    for (u32 i = 0; i < words * 32; i++) {
        rsa_add(product, product, modulus, words);
        if (b[i / 32] << i % 32 & 0x80000000)
            rsa_add(product, a, modulus, words);
    }
    memcpy(a, product, words * 4);
}

static bool rsa_decrypt(u32 *message, const u32 *signature, const u32 *modulus, u32 exponent, u32 words) {
    if (!exponent || memcmp(signature, modulus, words * 4) >= 0)
        return false;
    memcpy(message, signature, words * 4);
    for (u32 bit = 31 - __builtin_clz(exponent); bit--;) {
        rsa_multiply(message, message, modulus, words);
        if (exponent >> bit & 1)
            rsa_multiply(message, signature, modulus, words);
    }
    return true;
}

static signature_t signature_check(const void *data, u32 size, const u32 *modulus, u32 exponent, u32 words) {
    static const u8 prefix[] = {
        0x00, 0x30, 0x21, 0x30, 0x09, 0x06, 0x05, 0x2B, 0x0E, 0x03, 0x02, 0x1A, 0x05, 0x00, 0x04, 0x14,
    };
    const u32 *signature = data;
    u32 payload = words * 4 + 64;
    u32 message[128];
    u8 expected[512];
    u8 *hash = expected + words * 4 - HASH_SIZE;

    if (signature[0] != (words == 128 ? RSA_4096 : RSA_2048))
        return SIGNATURE_NONE;
    if (!rsa_decrypt(message, signature + 1, modulus, exponent, words))
        return SIGNATURE_NONE;
    memset(expected, 0xFF, sizeof(expected));
    expected[0] = 0x00;
    expected[1] = 0x01;
    memcpy(hash - sizeof(prefix), prefix, sizeof(prefix));
    if (!sha1((const u8 *)data + payload, size - payload, hash))
        return SIGNATURE_NONE;
    if (!memcmp(message, expected, words * 4))
        return SIGNATURE_REAL;
    if (!strncmp((const char *)message + words * 4 - HASH_SIZE, (const char *)hash, HASH_SIZE))
        return SIGNATURE_FAKE;
    return SIGNATURE_NONE;
}

static const certificate_t *certificate_find(const u8 *certificates, u32 size, const char *issuer, const u8 **start) {
    u32 offset = 0;
    while (offset + 4 <= size) {
        u32 type = *(const u32 *)(certificates + offset);
        u32 signature_size = type == RSA_4096 ? 576 : 320;
        char name[130];
        if ((type != RSA_4096 && type != RSA_2048) || offset + signature_size + sizeof(certificate_t) > size)
            return NULL;
        const certificate_t *certificate = (const certificate_t *)(certificates + offset + signature_size);
        snprintf(name, sizeof(name), "%.64s-%.64s", certificate -> issuer, certificate -> name);
        if (!strncmp(name, issuer, sizeof(certificate -> issuer))) {
            *start = certificates + offset;
            return certificate;
        }
        offset += signature_size + sizeof(certificate_t);
    }
    return NULL;
}

static bool certificate_check(const u8 *certificates, u32 size, const char *issuer) {
    const u8 *start;
    const u8 *ca_start;
    const certificate_t *certificate = certificate_find(certificates, size, issuer, &start);
    if (!certificate)
        return false;
    const certificate_t *ca = certificate_find(certificates, size, certificate -> issuer, &ca_start);
    if (!ca || strncmp(ca -> issuer, "Root", sizeof(ca -> issuer)))
        return false;
    if (signature_check(start, (const u8 *)(certificate + 1) - start, ca -> key, ca -> exponent, 64) != SIGNATURE_REAL)
        return false;
    for (u32 i = 0; i < 2; i++) {
        if (signature_check(ca_start, (const u8 *)(ca + 1) - ca_start, root_keys[i], RSA_EXPONENT, 128) == SIGNATURE_REAL)
            return true;
    }
    return false;
}

static signature_t issuer_check(const u8 *certificates, u32 size, const char *issuer, const void *data, u32 data_size) {
    const u8 *start;
    const certificate_t *certificate = certificate_find(certificates, size, issuer, &start);
    if (!certificate || !certificate_check(certificates, size, issuer))
        return SIGNATURE_NONE;
    return signature_check(data, data_size, certificate -> key, certificate -> exponent, 64);
}

static bool aes_decrypt(const u8 *key, const void *iv, u32 iv_size, u8 *data, u32 size) {
    static u8 aes_key[32] ATTRIBUTE_ALIGN(32);
    static u8 aes_iv[32] ATTRIBUTE_ALIGN(32);
    memcpy(aes_key, key, KEY_SIZE);
    memset(aes_iv, 0, sizeof(aes_iv));
    memcpy(aes_iv, iv, iv_size);
    return AES_Decrypt(aes_key, KEY_SIZE, aes_iv, KEY_SIZE, data, data, size) >= 0;
}

static bool title_key_read(const ticket_t *ticket, u8 *title_key) {
    u32 common_key[KEY_SIZE / sizeof(u32)];
    for (u32 i = 0; i < KEY_SIZE / sizeof(u32); i++) {
        EFUSE_COMMAND = EFUSE_READ | (EFUSE_COMMON_KEY + i);
        common_key[i] = EFUSE_DATA;
    }
    memcpy(title_key, ticket -> title_key, KEY_SIZE);
    return aes_decrypt((const u8 *)common_key, ticket -> title_id, sizeof(ticket -> title_id), title_key, KEY_SIZE);
}

static bool content_check(const tmd_t *tmd, const u8 *title_key, const u8 *first, u32 first_size, const u8 *second) {
    u8 hash[HASH_SIZE];
    memcpy(content, first, first_size);
    if (second)
        memcpy(content + first_size, second, BLOCK_SIZE);
    return aes_decrypt(title_key, &tmd -> content_index, sizeof(tmd -> content_index), content, (tmd -> content_size + 15) & ~15)
        && sha1(content, tmd -> content_size, hash)
        && !memcmp(hash, tmd -> content_hash, HASH_SIZE);
}

static u32 last_find(u32 index, u32 offset, const ticket_t *ticket, const tmd_t *tmd) {
    static u8 title_key[32] ATTRIBUTE_ALIGN(32);
    const u8 *first = blocks[index] + offset;
    u32 first_size = BLOCK_SIZE - offset;
    u32 size = tmd -> content_size;

    if (size <= first_size || size > first_size + BLOCK_SIZE - 15 || !title_key_read(ticket, title_key))
        return index;
    for (u32 i = 0; i < 2 * (BOOT2_BLOCKS - 1); i++) {
        s32 distance = i / 2 + 1;
        s32 next = i % 2 == index / 4 ? index + distance : index - distance;
        if (next >= 0 && next < BOOT2_BLOCKS && content_check(tmd, title_key, first, first_size, blocks[next]))
            return next;
    }
    return index;
}

static u32 generation_read(u32 index) {
    const blockmap_t *maps = (const blockmap_t *)(blocks[index] + BLOCKMAP_OFFSET);
    const blockmap_t *map = NULL;

    if (!memcmp(&maps[0], &maps[1], sizeof(*maps)) || !memcmp(&maps[0], &maps[2], sizeof(*maps)))
        map = &maps[0];
    else if (!memcmp(&maps[1], &maps[2], sizeof(*maps)))
        map = &maps[1];
    if (!map || memcmp(map -> magic, BLOCKMAP_MAGIC, sizeof(map -> magic)))
        return 0;
    return map -> generation;
}

static const char *signature_name(signature_t signature) {
    return signature == SIGNATURE_REAL ? "realsigned" : signature == SIGNATURE_FAKE ? "fakesigned" : "no";
}

static void ticket_extract(boot2_ticket_t *copy, const ticket_t *ticket) {
    memcpy(copy -> issuer, ticket -> issuer, sizeof(copy -> issuer));
    copy -> format_version = ticket -> format_version;
    copy -> ca_crl_version = ticket -> ca_crl_version;
    copy -> signer_crl_version = ticket -> signer_crl_version;
    memcpy(copy -> ticket_id, ticket -> ticket_id, sizeof(copy -> ticket_id));
    copy -> console_id = ticket -> console_id;
    memcpy(copy -> title_id, ticket -> title_id, sizeof(copy -> title_id));
    copy -> system_access_mask = ticket -> system_access_mask;
    copy -> title_version = ticket -> title_version;
    copy -> access_title_id = ticket -> access_title_id;
    copy -> access_title_mask = ticket -> access_title_mask;
    copy -> license_type = ticket -> license_type;
    copy -> common_key_index = ticket -> common_key_index;
    memcpy(copy -> reserved, ticket -> reserved, sizeof(copy -> reserved));
    copy -> audit = ticket -> audit;
    memcpy(copy -> content_mask, ticket -> content_mask, sizeof(copy -> content_mask));
    memcpy(copy -> limits, ticket -> limits, sizeof(copy -> limits));
    for (u32 i = 0; i < BOOT2_LIMITS; i++) {
        if (ticket -> limits[i].code || ticket -> limits[i].maximum)
            copy -> limits_count = i + 1;
    }
}

static void tmd_extract(boot2_tmd_t *copy, const tmd_t *tmd) {
    memcpy(copy -> issuer, tmd -> issuer, sizeof(copy -> issuer));
    copy -> format_version = tmd -> format_version;
    copy -> ca_crl_version = tmd -> ca_crl_version;
    copy -> signer_crl_version = tmd -> signer_crl_version;
    memcpy(copy -> system_version, tmd -> system_version, sizeof(copy -> system_version));
    memcpy(copy -> title_id, tmd -> title_id, sizeof(copy -> title_id));
    copy -> title_type = tmd -> title_type;
    copy -> group_id = tmd -> group_id;
    copy -> region = tmd -> region;
    memcpy(copy -> ratings, tmd -> ratings, sizeof(copy -> ratings));
    memcpy(copy -> reserved_1, tmd -> reserved_1, sizeof(copy -> reserved_1));
    memcpy(copy -> ipc_mask, tmd -> ipc_mask, sizeof(copy -> ipc_mask));
    memcpy(copy -> reserved_2, tmd -> reserved_2, sizeof(copy -> reserved_2));
    copy -> access_rights = tmd -> access_rights;
    copy -> title_version = tmd -> title_version;
    copy -> content_count = tmd -> content_count;
    copy -> boot_index = tmd -> boot_index;
    copy -> minor_version = tmd -> minor_version;
    copy -> content_id = tmd -> content_id;
    copy -> content_index = tmd -> content_index;
    copy -> content_type = tmd -> content_type;
    copy -> content_size = tmd -> content_size;
    memcpy(copy -> content_hash, tmd -> content_hash, sizeof(copy -> content_hash));
}

static bool copy_read(boot2_copy_t *copy, u32 index) {
    const header_t *header = (const header_t *)blocks[index];

    if (header -> header_size != HEADER_SIZE
        || header -> data_offset >= BLOCK_SIZE || header -> data_offset % KEY_SIZE
        || header -> certificates_size >= BLOCK_SIZE || header -> certificates_size % 4
        || header -> ticket_size != sizeof(ticket_t)
        || header -> tmd_size != sizeof(tmd_t)
        || HEADER_SIZE + header -> certificates_size + sizeof(ticket_t) + sizeof(tmd_t) > header -> data_offset)
        return false;

    const u8 *certificates = blocks[index] + HEADER_SIZE;
    u32 certificates_size = header -> certificates_size;
    const ticket_t *ticket = (const ticket_t *)(certificates + certificates_size);
    const tmd_t *tmd = (const tmd_t *)(ticket + 1);
    signature_t ticket_signature = issuer_check(certificates, certificates_size, ticket -> issuer, ticket, sizeof(*ticket));
    signature_t tmd_signature = issuer_check(certificates, certificates_size, tmd -> issuer, tmd, sizeof(*tmd));

    copy -> block = index + 1;
    copy -> generation = generation_read(last_find(index, header -> data_offset, ticket, tmd));
    ticket_extract(&copy -> ticket, ticket);
    tmd_extract(&copy -> tmd, tmd);
    sha1(ticket, sizeof(*ticket), copy -> ticket.hash);
    sha1(tmd, sizeof(*tmd), copy -> tmd.hash);
    strcpy(copy -> ticket.valid, signature_name(ticket_signature));
    strcpy(copy -> tmd.valid, signature_name(tmd_signature));
    return true;
}

s32 boot2_read(boot2_t *boot2) {
    memset(boot2, 0, sizeof(*boot2));
    for (u32 i = 0; i < BOOT2_BLOCKS; i++) {
        s32 result = block_load(i);
        if (result < 0)
            return result;
    }
    s32 result = SHA_Init();
    if (result < 0)
        return result;
    result = AES_Init();
    if (result < 0) {
        SHA_Close();
        return result;
    }
    for (u32 i = 0; i < BOOT2_BLOCKS; i++) {
        if (copy_read(&boot2 -> copies[boot2 -> copies_count], i))
            boot2 -> copies_count++;
    }
    AES_Close();
    SHA_Close();
    return 0;
}
