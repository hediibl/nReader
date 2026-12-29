#include "sffs.h"

#include <stddef.h>
#include <string.h>
#include <unistd.h>

#include <gctypes.h>
#include <ogc/cache.h>
#include <ogc/system.h>

#define NAND_CONTROL        (*(vu32 *)0xCD010000)
#define NAND_COLUMN         (*(vu32 *)0xCD010008)
#define NAND_PAGE           (*(vu32 *)0xCD01000C)
#define NAND_DATA           (*(vu32 *)0xCD010010)
#define NAND_SPARE          (*(vu32 *)0xCD010014)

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
#define ERROR_ECC           -114
#define ERROR_UNKNOWN       -117

#define PAGE_SIZE           0x800
#define SPARE_SIZE          0x80
#define SECTOR_SIZE         0x200

#define SUPERBLOCK_START    0x3F800
#define SUPERBLOCK_PAGES    128
#define SUPERBLOCK_COUNT    16
#define SUPERBLOCK_MAGIC    "SFFS"

#define CLUSTER_RESERVED    0xFFFC
#define CLUSTER_BAD         0xFFFD
#define CLUSTER_FREE        0xFFFE

#define BLOCK_CLUSTERS      8
#define BLOCK_PAGES         64
#define BLOCK_MARKED_PAGES  2
#define BLOCK_GOOD          0xFF
#define BLOCK_RESERVED      'r'
#define BLOCK_BAD           'b'
#define BLOCK_FACTORY_BAD   'f'

#define FILE_TYPE           0x03
#define FILE_DIRECTORY      0x02
#define FILE_NONE           0xFFFF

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
    u16 clusters[SFFS_BLOCKS][BLOCK_CLUSTERS];
    file_t files[SFFS_FILES];
} superblock_t;

_Static_assert(offsetof(superblock_t, files) == 0x1000C && sizeof(file_t) == 0x20, "superblock_t must match the layout stored in the NAND");

#define LOADED_PAGES        ((sizeof(superblock_t) + PAGE_SIZE - 1) / PAGE_SIZE)

static union {
    superblock_t superblock;
    u8 pages[LOADED_PAGES][PAGE_SIZE];
} data ATTRIBUTE_ALIGN(64);

static u8 spare[SPARE_SIZE] ATTRIBUTE_ALIGN(128);
static u16 parents[SFFS_FILES];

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

static s32 nand_load(u32 number, u8 *page) {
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
    return 0;
}

static s32 nand_read(u32 number, u8 *page) {
    s32 result = nand_load(number, page);
    return result < 0 ? result : nand_correct(page);
}

static s32 superblock_load(u32 index, u32 count) {
    for (u32 i = 0; i < count; i++) {
        s32 result = nand_read(SUPERBLOCK_START + index * SUPERBLOCK_PAGES + i, data.pages[i]);
        if (result < 0)
            return result;
    }
    return memcmp(data.superblock.magic, SUPERBLOCK_MAGIC, sizeof(data.superblock.magic)) ? ERROR_SUPERBLOCK : 0;
}

static s32 superblock_find(void) {
    u32 generations[SUPERBLOCK_COUNT];
    s32 results[SUPERBLOCK_COUNT];

    for (u32 i = 0; i < SUPERBLOCK_COUNT; i++) {
        results[i] = superblock_load(i, 1);
        generations[i] = data.superblock.generation;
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

static char block_state(const u16 *clusters) {
    u32 used = 0;
    bool reserved = false;

    for (u32 i = 0; i < BLOCK_CLUSTERS; i++) {
        if (clusters[i] == CLUSTER_BAD)
            return BLOCK_BAD;
        if (clusters[i] == CLUSTER_RESERVED)
            reserved = true;
        else if (clusters[i] != CLUSTER_FREE)
            used++;
    }
    return reserved ? BLOCK_RESERVED : '0' + used;
}

static bool block_marked(u32 block) {
    static u8 page[PAGE_SIZE] ATTRIBUTE_ALIGN(64);

    for (u32 i = 0; i < BLOCK_MARKED_PAGES; i++) {
        if (nand_load(block * BLOCK_PAGES + i, page) >= 0 && spare[0] != BLOCK_GOOD)
            return true;
    }
    return false;
}

static void blocks_read(sffs_t *sffs) {
    for (u32 i = 0; i < SFFS_BLOCKS; i++) {
        char state = block_state(data.superblock.clusters[i]);
        bool unusable = state == BLOCK_BAD || state == BLOCK_RESERVED;
        sffs -> blocks[i] = unusable && block_marked(i) ? BLOCK_FACTORY_BAD : state;
    }
}

static bool is_directory(u32 index) {
    return (data.superblock.files[index].mode & FILE_TYPE) == FILE_DIRECTORY;
}

static void parents_find(void) {
    static u16 queue[SFFS_FILES];

    memset(parents, 0xFF, sizeof(parents));
    for (u32 root = 0; root < SFFS_FILES; root++) {
        u32 count = 0;
        if (is_directory(root) && parents[root] == FILE_NONE)
            queue[count++] = root;
        for (u32 i = 0; i < count; i++) {
            u32 child = data.superblock.files[queue[i]].child;
            while (child && child < SFFS_FILES && child != root && parents[child] == FILE_NONE) {
                parents[child] = queue[i];
                if (is_directory(child))
                    queue[count++] = child;
                child = data.superblock.files[child].sibling;
            }
        }
    }
}

static void path_build(u32 index, char *path) {
    char text[SFFS_PATH_SIZE];
    u32 start = SFFS_PATH_SIZE - 1;

    text[start] = '\0';
    while (index) {
        const char *name = data.superblock.files[index].name;
        u32 length = strnlen(name, sizeof(data.superblock.files[index].name));
        if (length + 1 > start)
            break;
        start -= length;
        memcpy(text + start, name, length);
        if (parents[index] == FILE_NONE)
            break;
        text[--start] = '/';
        index = parents[index];
    }
    strcpy(path, text + start);
}

static void files_read(sffs_t *sffs) {
    parents_find();
    for (u32 i = 0; i < SFFS_FILES; i++) {
        const file_t *file = &data.superblock.files[i];
        if (!(file -> mode & FILE_TYPE))
            continue;
        u32 index = sffs -> files_count++;
        if (i)
            path_build(i, sffs -> files[index].path);
        else
            strcpy(sffs -> files[index].path, "/");
        sffs -> files[index].mode = file -> mode;
        sffs -> files[index].size = file -> size;
        sffs -> files[index].uid = file -> uid;
        sffs -> files[index].gid = file -> gid;
    }
}

s32 sffs_read(sffs_t *sffs) {
    memset(sffs, 0, sizeof(*sffs));
    s32 result = superblock_find();
    if (result < 0)
        return result;
    sffs -> generation = data.superblock.generation;
    blocks_read(sffs);
    files_read(sffs);
    return 0;
}
