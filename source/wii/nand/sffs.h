#ifndef SFFS_H
#define SFFS_H

#include <gctypes.h>

#define SFFS_BLOCKS         4096
#define SFFS_FILES          6143
#define SFFS_PATH_SIZE      128

typedef struct {
    u32 generation;
    char blocks[SFFS_BLOCKS];
    u32 files_count;
    struct {
        char path[SFFS_PATH_SIZE];
        u8 mode;
        u32 size;
        u32 uid;
        u16 gid;
    } files[SFFS_FILES];
} sffs_t;

s32 sffs_read(sffs_t *sffs);

#endif
