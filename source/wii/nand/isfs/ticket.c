#include "ticket.h"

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
#define EFUSE_NAND_KEY      22

#define MEMORY_FLUSH        (*(vu16 *)0xCD8B4228)
#define MEMORY_FLUSH_DONE   (*(vu16 *)0xCD8B422A)
#define MEMORY_FLUSH_NAND   0x0008

#define NAND_BUSY           0x80000000
#define NAND_ERROR          0x20000000
#define NAND_READ_ADDRESS   0x9F000000
#define NAND_READ_DATA      0x8030B840

#define NAND_TIMEOUT        1000
#define NAND_DELAY          10

#define ERROR_SUPERBLOCK    -104
#define ERROR_MISSING       -106
#define ERROR_ECC           -114
#define ERROR_CHECK         -116
#define ERROR_UNKNOWN       -117

#define PAGE_SIZE           0x800
#define SPARE_SIZE          0x80
#define SECTOR_SIZE         0x200

#define SUPERBLOCK_START    0x3F800
#define SUPERBLOCK_PAGES    128
#define SUPERBLOCK_COUNT    16
#define SUPERBLOCK_MAGIC    "SFFS"

#define CLUSTER_COUNT       0x8000
#define CLUSTER_PAGES       8
#define CLUSTER_SIZE        (CLUSTER_PAGES * PAGE_SIZE)

#define FILES_COUNT         6143
#define FILE_TYPE           0x03
#define FILE_REGULAR        0x01
#define FILE_DIRECTORY      0x02
#define FILE_CLUSTERS       16

#define RSA_4096            0x00010000
#define RSA_2048            0x00010001
#define RSA_EXPONENT        0x00010001

#define HASH_SIZE           20
#define KEY_SIZE            16

typedef enum {
    SIGNATURE_NONE,
    SIGNATURE_FAKE,
    SIGNATURE_REAL
} signature_t;

typedef struct {
    char name[12];
    u8 mode;
    u8 attributes;
    u16 child;
    u16 sibling;
    u32 size;
    u32 uid;
    u16 gid;
    u32 unknown;
} __attribute__((packed)) file_t;

typedef struct {
    char magic[4];
    u32 generation;
    u32 unknown;
    u16 clusters[CLUSTER_COUNT];
    file_t files[FILES_COUNT];
} superblock_t;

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
    u8 _pad2[17];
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
    ticket_limit_t limits[TICKET_LIMITS];
} stored_ticket_t;

_Static_assert(offsetof(superblock_t, files) == 0x1000C && sizeof(file_t) == 0x20, "superblock_t must match the layout stored in the NAND");
_Static_assert(sizeof(certificate_t) == 0x1C0, "certificate_t must match the layout stored in the NAND");
_Static_assert(offsetof(stored_ticket_t, title_id) == 0x1DC && offsetof(stored_ticket_t, limits) == 0x264 && sizeof(stored_ticket_t) == 0x2A4, "stored_ticket_t must match the layout stored in the NAND");

#define LOADED_PAGES        ((sizeof(superblock_t) + PAGE_SIZE - 1) / PAGE_SIZE)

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

static union {
    superblock_t superblock;
    u8 pages[LOADED_PAGES][PAGE_SIZE];
} metadata ATTRIBUTE_ALIGN(64);

static u8 spare[SPARE_SIZE] ATTRIBUTE_ALIGN(128);
static u8 certificates[CLUSTER_SIZE] ATTRIBUTE_ALIGN(64);
static u8 tickets[FILE_CLUSTERS * CLUSTER_SIZE] ATTRIBUTE_ALIGN(64);

static s32 nand_command(u32 command) {
    NAND_CONTROL = command;
    for (u32 i = 0; i < NAND_TIMEOUT; i++) {
        u32 status = NAND_CONTROL;
        if (!(status & NAND_BUSY))
            return status & NAND_ERROR ? ERROR_UNKNOWN : 0;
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

static s32 nand_correct(u8 *page) {
    const u32 *stored = (const u32 *)(spare + 0x30);
    const u32 *computed = (const u32 *)(spare + 0x40);

    for (u32 i = 0; i < PAGE_SIZE / SECTOR_SIZE; i++) {
        u32 difference = __builtin_bswap32(stored[i] ^ computed[i]);
        if (!(difference & (difference - 1)))
            continue;
        u32 even = difference & 0xFFF;
        u32 odd = difference >> 16;
        if ((even ^ odd) != 0xFFF)
            return ERROR_ECC;
        page[i * SECTOR_SIZE + (odd >> 3)] ^= 1 << (odd & 7);
    }
    return 0;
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
    return nand_correct(page);
}

static s32 superblock_load(u32 index, u32 count) {
    for (u32 i = 0; i < count; i++) {
        s32 result = nand_read(SUPERBLOCK_START + index * SUPERBLOCK_PAGES + i, metadata.pages[i]);
        if (result < 0)
            return result;
    }
    return memcmp(metadata.superblock.magic, SUPERBLOCK_MAGIC, sizeof(metadata.superblock.magic)) ? ERROR_SUPERBLOCK : 0;
}

static s32 superblock_find(void) {
    u32 generations[SUPERBLOCK_COUNT];
    s32 results[SUPERBLOCK_COUNT];

    for (u32 i = 0; i < SUPERBLOCK_COUNT; i++) {
        results[i] = superblock_load(i, 1);
        generations[i] = metadata.superblock.generation;
    }
    while (true) {
        s32 latest = -1;
        for (u32 i = 0; i < SUPERBLOCK_COUNT; i++) {
            if (results[i] >= 0 && (latest < 0 || generations[i] > generations[latest]))
                latest = i;
        }
        if (latest < 0)
            return results[0];
        results[latest] = superblock_load(latest, LOADED_PAGES);
        if (results[latest] >= 0)
            return 0;
    }
}

static s32 cluster_read(u32 cluster, u8 *data) {
    static u32 key[KEY_SIZE / sizeof(u32)] ATTRIBUTE_ALIGN(32);
    static u8 iv[32] ATTRIBUTE_ALIGN(32);

    for (u32 i = 0; i < CLUSTER_PAGES; i++) {
        s32 result = nand_read(cluster * CLUSTER_PAGES + i, data + i * PAGE_SIZE);
        if (result < 0)
            return result;
    }
    for (u32 i = 0; i < KEY_SIZE / sizeof(u32); i++) {
        EFUSE_COMMAND = EFUSE_READ | (EFUSE_NAND_KEY + i);
        key[i] = EFUSE_DATA;
    }
    memset(iv, 0, sizeof(iv));
    return AES_Decrypt(key, KEY_SIZE, iv, KEY_SIZE, data, data, CLUSTER_SIZE);
}

static s32 file_read(const file_t *file, u8 *data, u32 max, u32 *size) {
    u32 cluster = file -> child;

    for (*size = 0; *size < file -> size && *size < max; *size += CLUSTER_SIZE) {
        s32 result = cluster < CLUSTER_COUNT ? cluster_read(cluster, data + *size) : ERROR_CHECK;
        if (result < 0)
            return result;
        cluster = metadata.superblock.clusters[cluster];
    }
    *size = file -> size < max ? file -> size : max;
    return 0;
}

static const file_t *file_next(u32 index, u32 type) {
    for (u32 i = 0; i < FILES_COUNT && index < FILES_COUNT; i++) {
        const file_t *file = &metadata.superblock.files[index];
        if ((file -> mode & FILE_TYPE) == type)
            return file;
        index = file -> sibling;
    }
    return NULL;
}

static const file_t *file_find(const file_t *directory, const char *name, u32 type) {
    const file_t *file = directory ? file_next(directory -> child, type) : NULL;
    for (u32 i = 0; i < FILES_COUNT && file; i++) {
        if (!strncmp(file -> name, name, sizeof(file -> name)))
            return file;
        file = file_next(file -> sibling, type);
    }
    return NULL;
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

static signature_t ticket_check(const stored_ticket_t *stored, u32 size, u32 certificates_size) {
    static char issuer[64];
    static bool issuer_valid;
    const u8 *start;
    const certificate_t *certificate = certificate_find(certificates, certificates_size, stored -> issuer, &start);

    if (!certificate)
        return SIGNATURE_NONE;
    if (memcmp(issuer, stored -> issuer, sizeof(issuer))) {
        memcpy(issuer, stored -> issuer, sizeof(issuer));
        issuer_valid = certificate_check(certificates, certificates_size, issuer);
    }
    if (!issuer_valid)
        return SIGNATURE_NONE;
    return signature_check(stored, size, certificate -> key, certificate -> exponent, 64);
}

static s32 file_extract(ticket_t *ticket, const file_t *file, u32 certificates_size) {
    u32 size;
    u32 offset = 0;
    s32 result = file_read(file, tickets, sizeof(tickets), &size);

    while (offset + sizeof(stored_ticket_t) <= size && ticket -> tickets_count < TICKET_TICKETS) {
        const stored_ticket_t *stored = (const stored_ticket_t *)(tickets + offset);
        ticket_entry_t *entry = &ticket -> tickets[ticket -> tickets_count++];
        u32 stored_size = stored -> format_version ? size - offset : sizeof(*stored);
        signature_t signature = ticket_check(stored, stored_size, certificates_size);

        memcpy(entry -> issuer, stored -> issuer, sizeof(entry -> issuer));
        entry -> format_version = stored -> format_version;
        entry -> ca_crl_version = stored -> ca_crl_version;
        entry -> signer_crl_version = stored -> signer_crl_version;
        memcpy(entry -> ticket_id, stored -> ticket_id, sizeof(entry -> ticket_id));
        entry -> console_id = stored -> console_id;
        memcpy(entry -> title_id, stored -> title_id, sizeof(entry -> title_id));
        entry -> system_access_mask = stored -> system_access_mask;
        entry -> title_version = stored -> title_version;
        entry -> access_title_id = stored -> access_title_id;
        entry -> access_title_mask = stored -> access_title_mask;
        entry -> license_type = stored -> license_type;
        entry -> common_key_index = stored -> common_key_index;
        memcpy(entry -> reserved, stored -> reserved, sizeof(entry -> reserved));
        entry -> audit = stored -> audit;
        memcpy(entry -> content_mask, stored -> content_mask, sizeof(entry -> content_mask));
        memcpy(entry -> limits, stored -> limits, sizeof(entry -> limits));
        for (u32 i = 0; i < TICKET_LIMITS; i++) {
            if (stored -> limits[i].code || stored -> limits[i].maximum)
                entry -> limits_count = i + 1;
        }
        sha1(stored, stored_size, entry -> hash);
        strcpy(entry -> valid, signature == SIGNATURE_REAL ? "realsigned" : signature == SIGNATURE_FAKE ? "fakesigned" : "no");
        offset += stored_size;
    }
    return result;
}

s32 ticket_read(ticket_t *ticket) {
    u32 certificates_size = 0;

    memset(ticket, 0, sizeof(*ticket));
    s32 result = superblock_find();
    if (result < 0)
        return result;
    result = SHA_Init();
    if (result < 0)
        return result;
    result = AES_Init();
    if (result < 0) {
        SHA_Close();
        return result;
    }
    const file_t *root = metadata.superblock.files;
    const file_t *store = file_find(file_find(root, "sys", FILE_DIRECTORY), "cert.sys", FILE_REGULAR);
    result = store ? file_read(store, certificates, sizeof(certificates), &certificates_size) : ERROR_MISSING;
    const file_t *directory = file_find(root, "ticket", FILE_DIRECTORY);
    const file_t *type = directory ? file_next(directory -> child, FILE_DIRECTORY) : NULL;
    for (u32 i = 0; i < FILES_COUNT && type; i++) {
        const file_t *file = file_next(type -> child, FILE_REGULAR);
        for (u32 j = 0; j < FILES_COUNT && file && ticket -> tickets_count < TICKET_TICKETS; j++) {
            s32 extracted = file_extract(ticket, file, certificates_size);
            if (result >= 0)
                result = extracted;
            file = file_next(file -> sibling, FILE_REGULAR);
        }
        type = file_next(type -> sibling, FILE_DIRECTORY);
    }
    AES_Close();
    SHA_Close();
    return result;
}
