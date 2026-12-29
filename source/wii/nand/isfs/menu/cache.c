#include "cache.h"

#include <malloc.h>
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

#define ERROR_MEMORY        -22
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

#define RSA_4096            0x00010000
#define RSA_2048            0x00010001
#define RSA_EXPONENT        0x00010001

#define HASH_SIZE           20
#define KEY_SIZE            16

#define CACHE_FILE          "cache.dat"
#define CACHE_SIZE          0xB00000
#define CACHE_ALIGNMENT     32

#define REGION_MAGIC        0xC3F81A8E
#define TMD_SIZE            0x4A00
#define BOOT_SIZE           0x2040
#define DOL_SECTIONS        18
#define FST_ROOT            0x01000000
#define BANNER_MAGIC        "IMET"
#define BANNER_ALIGNMENT    0x1000

#define ALIGN(offset)       (((offset) + CACHE_ALIGNMENT - 1) & ~(CACHE_ALIGNMENT - 1))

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
    u32 id;
    u16 index;
    u16 type;
    u8 size[8];
    u8 hash[HASH_SIZE];
} stored_content_t;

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
    stored_content_t contents[];
} stored_tmd_t;

typedef struct {
    u16 drive_revision;
    u16 drive_device_code;
    u32 drive_release_date;
    u8 drive_version;
    u8 _pad1[23];
    char game_id[6];
    u8 number;
    u8 version;
    u8 _pad2[24];
    struct {
        u32 count;
        u32 offset;
    } tables[4];
    cache_partition_t partitions[];
} header_t;

typedef struct {
    u32 code;
    u8 _pad1[12];
    u8 ratings[16];
    u8 _pad2[8156];
    u32 magic;
} region_t;

typedef struct {
    char date[16];
    u32 entry_point;
    u32 size;
    u32 trailer_size;
    u8 _pad1[4];
} apploader_t;

typedef struct {
    u32 dol_offset;
    u32 fst_offset;
    u32 fst_size;
    u32 fst_max_size;
    u32 fst_address;
    u32 user_offset;
    u32 user_size;
    u8 _pad1[4];
    u32 debug_monitor_size;
    u32 simulated_memory_size;
    u32 argument_offset;
    u32 debug_flag;
    u32 track_location;
    u32 track_size;
    u32 country_code;
    u8 reserved[52];
} boot_t;

typedef struct {
    u32 offsets[DOL_SECTIONS];
    u32 addresses[DOL_SECTIONS];
    u32 sizes[DOL_SECTIONS];
    u32 bss_address;
    u32 bss_size;
    u32 entry_point;
    u8 _pad1[28];
} dol_t;

typedef struct {
    u32 type;
    u32 offset;
    u32 entry_count;
} fst_t;

typedef struct {
    u8 _pad1[64];
    char magic[4];
    u8 _pad2[24];
    u16 names[CACHE_LANGUAGES][CACHE_NAME];
    u8 _pad3[604];
} __attribute__((packed, aligned(4))) banner_t;

_Static_assert(offsetof(superblock_t, files) == 0x1000C && sizeof(file_t) == 0x20, "superblock_t must match the layout stored in the NAND");
_Static_assert(offsetof(header_t, partitions) == 0x60 && sizeof(boot_t) == 0x70 && sizeof(dol_t) == 0x100, "the headers must match the layout stored in cache.dat");
_Static_assert(sizeof(region_t) == 0x2000, "region_t must match the layout stored in cache.dat");
_Static_assert(offsetof(banner_t, names) == 0x5C && sizeof(banner_t) == 0x600, "banner_t must match the layout stored in cache.dat");
_Static_assert(sizeof(certificate_t) == 0x1C0, "certificate_t must match the layout stored in the NAND");
_Static_assert(sizeof(stored_content_t) == 0x24, "stored_content_t must match the layout stored in the NAND");
_Static_assert(offsetof(stored_tmd_t, access_rights) == 0x1D8 && sizeof(stored_tmd_t) == 0x1E4, "stored_tmd_t must match the layout stored in the NAND");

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
static u8 *image;
static u32 image_size;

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

static signature_t tmd_check(const stored_tmd_t *stored, u32 size, u32 certificates_size) {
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

static const file_t *menu_find(const char *name) {
    static const char *const folders[] = {"title", "00000001", "00000002", "data"};
    const file_t *directory = metadata.superblock.files;
    for (u32 i = 0; i < sizeof(folders) / sizeof(*folders); i++)
        directory = file_find(directory, folders[i], FILE_DIRECTORY);
    return file_find(directory, name, FILE_REGULAR);
}

static const void *image_at(u32 offset, u32 size) {
    return offset <= image_size && size <= image_size - offset ? image + offset : NULL;
}

static u32 header_extract(cache_t *cache) {
    const header_t *header = image_at(0, sizeof(*header) + CACHE_PARTITIONS * sizeof(cache_partition_t));
    const region_t *region = NULL;
    u32 offset = sizeof(*header);
    u32 count = 0;

    if (!header)
        return 0;
    cache -> drive.revision = header -> drive_revision;
    cache -> drive.device_code = header -> drive_device_code;
    cache -> drive.release_date = header -> drive_release_date;
    cache -> drive.version = header -> drive_version;
    memcpy(cache -> disc.game_id, header -> game_id, sizeof(cache -> disc.game_id));
    cache -> disc.number = header -> number;
    cache -> disc.version = header -> version;
    for (; offset <= sizeof(*header) + CACHE_PARTITIONS * sizeof(cache_partition_t); offset += CACHE_ALIGNMENT) {
        region = image_at(offset, sizeof(*region));
        if (!region || region -> magic == REGION_MAGIC)
            break;
        region = NULL;
    }
    if (!region)
        return 0;
    cache -> disc.region = region -> code;
    memcpy(cache -> disc.ratings, region -> ratings, sizeof(cache -> disc.ratings));
    for (u32 i = 0; i < 4; i++)
        count += header -> tables[i].count;
    if (count > (offset - sizeof(*header)) / sizeof(cache_partition_t))
        count = (offset - sizeof(*header)) / sizeof(cache_partition_t);
    memcpy(cache -> partitions, header -> partitions, count * sizeof(cache_partition_t));
    cache -> partitions_count = count;
    return offset + sizeof(*region);
}

static void tmd_extract(cache_tmd_t *tmd, const stored_tmd_t *stored, u32 certificates_size) {
    u32 size = sizeof(*stored) + stored -> content_count * sizeof(stored_content_t);
    signature_t signature = size <= TMD_SIZE ? tmd_check(stored, size, certificates_size) : SIGNATURE_NONE;

    memcpy(tmd -> issuer, stored -> issuer, sizeof(tmd -> issuer));
    tmd -> format_version = stored -> format_version;
    tmd -> ca_crl_version = stored -> ca_crl_version;
    tmd -> signer_crl_version = stored -> signer_crl_version;
    memcpy(tmd -> system_version, stored -> system_version, sizeof(tmd -> system_version));
    memcpy(tmd -> title_id, stored -> title_id, sizeof(tmd -> title_id));
    tmd -> title_type = stored -> title_type;
    tmd -> group_id = stored -> group_id;
    tmd -> region = stored -> region;
    memcpy(tmd -> ratings, stored -> ratings, sizeof(tmd -> ratings));
    memcpy(tmd -> reserved_1, stored -> reserved_1, sizeof(tmd -> reserved_1));
    memcpy(tmd -> ipc_mask, stored -> ipc_mask, sizeof(tmd -> ipc_mask));
    memcpy(tmd -> reserved_2, stored -> reserved_2, sizeof(tmd -> reserved_2));
    tmd -> access_rights = stored -> access_rights;
    tmd -> title_version = stored -> title_version;
    tmd -> content_count = stored -> content_count;
    tmd -> boot_index = stored -> boot_index;
    tmd -> minor_version = stored -> minor_version;
    if (size <= TMD_SIZE)
        sha1(stored, size, tmd -> hash);
    strcpy(tmd -> valid, signature == SIGNATURE_REAL ? "realsigned" : signature == SIGNATURE_FAKE ? "fakesigned" : "no");
    for (u32 i = 0; i < CACHE_CONTENTS && i < stored -> content_count; i++) {
        cache_content_t *content = &tmd -> contents[tmd -> contents_count++];
        content -> id = stored -> contents[i].id;
        content -> index = stored -> contents[i].index;
        content -> type = stored -> contents[i].type;
        memcpy(content -> size, stored -> contents[i].size, sizeof(content -> size));
        memcpy(content -> hash, stored -> contents[i].hash, sizeof(content -> hash));
    }
}

static u32 apploader_extract(cache_apploader_t *apploader, u32 offset) {
    const apploader_t *stored = image_at(offset, sizeof(*stored));

    if (!stored)
        return 0;
    memcpy(apploader -> date, stored -> date, sizeof(apploader -> date));
    apploader -> entry_point = stored -> entry_point;
    apploader -> size = stored -> size;
    apploader -> trailer_size = stored -> trailer_size;
    offset += sizeof(*stored);
    if (!image_at(offset, stored -> size))
        return 0;
    sha1(stored + 1, stored -> size, apploader -> hash);
    return ALIGN(offset + stored -> size);
}

static u32 boot_extract(cache_boot_t *boot, u32 offset) {
    const boot_t *stored = image_at(offset, sizeof(*stored));

    if (!stored)
        return 0;
    boot -> dol_offset = stored -> dol_offset;
    boot -> fst_offset = stored -> fst_offset;
    boot -> fst_size = stored -> fst_size;
    boot -> fst_max_size = stored -> fst_max_size;
    boot -> fst_address = stored -> fst_address;
    boot -> user_offset = stored -> user_offset;
    boot -> user_size = stored -> user_size;
    boot -> debug_monitor_size = stored -> debug_monitor_size;
    boot -> simulated_memory_size = stored -> simulated_memory_size;
    boot -> argument_offset = stored -> argument_offset;
    boot -> debug_flag = stored -> debug_flag;
    boot -> track_location = stored -> track_location;
    boot -> track_size = stored -> track_size;
    boot -> country_code = stored -> country_code;
    memcpy(boot -> reserved, stored -> reserved, sizeof(boot -> reserved));
    return offset + BOOT_SIZE;
}

static u32 dol_extract(cache_dol_t *dol, u32 offset) {
    const dol_t *stored = image_at(offset, sizeof(*stored));
    u32 size = sizeof(*stored);

    if (!stored)
        return 0;
    for (u32 i = 0; i < DOL_SECTIONS; i++) {
        if (!stored -> sizes[i])
            continue;
        if (stored -> offsets[i] > image_size || !image_at(offset + stored -> offsets[i], stored -> sizes[i]))
            return 0;
        if (stored -> offsets[i] + stored -> sizes[i] > size)
            size = stored -> offsets[i] + stored -> sizes[i];
    }
    dol -> entry_point = stored -> entry_point;
    dol -> bss_address = stored -> bss_address;
    dol -> bss_size = stored -> bss_size;
    dol -> size = size;
    sha1(stored, size, dol -> hash);
    return ALIGN(offset + size);
}

static u32 fst_extract(cache_fst_t *fst, u32 offset, u32 size) {
    const fst_t *stored = image_at(offset, size);

    if (!stored || size < sizeof(*stored) || stored -> type != FST_ROOT)
        return 0;
    fst -> entry_count = stored -> entry_count;
    fst -> size = size;
    sha1(stored, size, fst -> hash);
    return ALIGN(offset + size);
}

static void banner_extract(cache_banner_t *banner, u32 offset) {
    for (u32 end = offset + BANNER_ALIGNMENT; offset < end; offset += CACHE_ALIGNMENT) {
        const banner_t *stored = image_at(offset, sizeof(*stored));
        if (!stored)
            return;
        if (memcmp(stored -> magic, BANNER_MAGIC, sizeof(stored -> magic)))
            continue;
        memcpy(banner -> names, stored -> names, sizeof(banner -> names));
        sha1(stored, sizeof(*stored), banner -> hash);
        return;
    }
}

static void file_extract(cache_t *cache, u32 certificates_size) {
    u32 offset = header_extract(cache);
    const stored_tmd_t *tmd = offset ? image_at(offset, TMD_SIZE) : NULL;

    if (!tmd)
        return;
    tmd_extract(&cache -> tmd, tmd, certificates_size);
    offset = apploader_extract(&cache -> apploader, offset + TMD_SIZE);
    if (offset)
        offset = boot_extract(&cache -> boot, offset);
    if (offset)
        offset = dol_extract(&cache -> dol, offset);
    if (offset)
        offset = fst_extract(&cache -> fst, offset, cache -> boot.fst_size << 2);
    if (offset)
        banner_extract(&cache -> banner, offset);
}

s32 cache_read(cache_t *cache) {
    u32 certificates_size = 0;

    memset(cache, 0, sizeof(*cache));
    s32 result = superblock_find();
    if (result < 0)
        return result;
    const file_t *file = menu_find(CACHE_FILE);
    if (!file)
        return ERROR_MISSING;
    image = memalign(64, CACHE_SIZE);
    if (!image)
        return ERROR_MEMORY;
    result = SHA_Init();
    if (result >= 0)
        result = AES_Init();
    if (result >= 0) {
        const file_t *store = file_find(file_find(metadata.superblock.files, "sys", FILE_DIRECTORY), "cert.sys", FILE_REGULAR);
        s32 loaded = store ? file_read(store, certificates, sizeof(certificates), &certificates_size) : ERROR_MISSING;
        result = file_read(file, image, CACHE_SIZE, &image_size);
        file_extract(cache, certificates_size);
        if (result >= 0)
            result = loaded;
        AES_Close();
    }
    SHA_Close();
    free(image);
    return result;
}
