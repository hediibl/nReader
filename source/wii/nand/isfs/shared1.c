#include "shared1.h"

#include <stddef.h>
#include <string.h>
#include <unistd.h>

#include <gctypes.h>
#include <ogc/aes.h>
#include <ogc/cache.h>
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

#define SHARED1_CLUSTERS    4

#define KEY_SIZE            16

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

_Static_assert(offsetof(superblock_t, files) == 0x1000C && sizeof(file_t) == 0x20, "superblock_t must match the layout stored in the NAND");
_Static_assert(sizeof(shared1_content_t) == 28, "shared1_content_t must match the layout stored in content.map");
_Static_assert(SHARED1_CONTENTS * sizeof(shared1_content_t) <= SHARED1_CLUSTERS * CLUSTER_SIZE, "SHARED1_CLUSTERS must match SHARED1_CONTENTS");

#define LOADED_PAGES        ((sizeof(superblock_t) + PAGE_SIZE - 1) / PAGE_SIZE)

static union {
    superblock_t superblock;
    u8 pages[LOADED_PAGES][PAGE_SIZE];
} metadata ATTRIBUTE_ALIGN(64);

static u8 spare[SPARE_SIZE] ATTRIBUTE_ALIGN(128);
static u8 buffer[SHARED1_CLUSTERS * CLUSTER_SIZE] ATTRIBUTE_ALIGN(64);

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

s32 shared1_read(shared1_t *shared1) {
    u32 size;

    memset(shared1, 0, sizeof(*shared1));
    s32 result = superblock_find();
    if (result < 0)
        return result;
    const file_t *directory = file_find(metadata.superblock.files, "shared1", FILE_DIRECTORY);
    const file_t *file = file_find(directory, "content.map", FILE_REGULAR);
    if (!file)
        return ERROR_MISSING;
    result = AES_Init();
    if (result < 0)
        return result;
    result = file_read(file, buffer, sizeof(shared1 -> contents), &size);
    shared1 -> contents_count = size / sizeof(*shared1 -> contents);
    memcpy(shared1 -> contents, buffer, shared1 -> contents_count * sizeof(*shared1 -> contents));
    AES_Close();
    return result;
}
