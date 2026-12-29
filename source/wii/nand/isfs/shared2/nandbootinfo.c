#include "nandbootinfo.h"

#include <stddef.h>
#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define NANDBOOTINFO_PATH   "/shared2/sys/NANDBOOTINFO"

#define ERROR_SHORT         -118

#define ARGUMENTS_BASE      0x1000
#define ARGUMENTS_SIZE      0x1000

typedef struct {
    u32 checksum;
    u32 arguments_offset;
    u8 unknown_1[2];
    u8 app_type;
    u8 title_type;
    u32 launch_code;
    u8 unknown_2[8];
    u8 launcher_id[8];
    char arguments[ARGUMENTS_SIZE];
} stored_t;

_Static_assert(offsetof(stored_t, arguments) == 0x20 && sizeof(stored_t) == 0x1020, "stored_t must match the layout stored in NANDBOOTINFO");

static stored_t stored __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

static u32 word_get(u32 offset) {
    u32 word = 0;
    if (offset <= ARGUMENTS_SIZE - sizeof(word))
        memcpy(&word, stored.arguments + offset, sizeof(word));
    return word;
}

static void arguments_extract(nandbootinfo_t *nandbootinfo) {
    u32 offset = stored.arguments_offset - ARGUMENTS_BASE;
    u32 count = word_get(offset);

    for (u32 i = 0; i < count && i < NANDBOOTINFO_ARGUMENTS; i++) {
        u32 start = word_get(offset + (i + 1) * sizeof(u32)) - ARGUMENTS_BASE;
        if (start >= ARGUMENTS_SIZE)
            return;
        u32 length = strnlen(stored.arguments + start, ARGUMENTS_SIZE - start);
        if (length > sizeof(*nandbootinfo -> arguments))
            length = sizeof(*nandbootinfo -> arguments);
        memcpy(nandbootinfo -> arguments[nandbootinfo -> arguments_count++], stored.arguments + start, length);
    }
}

s32 nandbootinfo_read(nandbootinfo_t *nandbootinfo) {
    memset(nandbootinfo, 0, sizeof(*nandbootinfo));
    s32 size = file_read(NANDBOOTINFO_PATH, &stored, sizeof(stored));
    if (size != sizeof(stored))
        return size < 0 ? size : ERROR_SHORT;
    nandbootinfo -> checksum = stored.checksum;
    memcpy(nandbootinfo -> unknown_1, stored.unknown_1, sizeof(nandbootinfo -> unknown_1));
    nandbootinfo -> app_type = stored.app_type;
    nandbootinfo -> title_type = stored.title_type;
    nandbootinfo -> launch_code = stored.launch_code;
    memcpy(nandbootinfo -> unknown_2, stored.unknown_2, sizeof(nandbootinfo -> unknown_2));
    memcpy(nandbootinfo -> launcher_id, stored.launcher_id, sizeof(nandbootinfo -> launcher_id));
    arguments_extract(nandbootinfo);
    return 0;
}
