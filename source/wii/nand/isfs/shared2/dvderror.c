#include "dvderror.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define DVDERROR_PATH       "/shared2/test2/dvderror.dat"

_Static_assert(sizeof(dvderror_error_t) == 128, "dvderror_error_t must match the layout stored in dvderror.dat");

static u8 buffer[DVDERROR_ERRORS * sizeof(dvderror_error_t)] __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

s32 dvderror_read(dvderror_t *dvderror) {
    memset(dvderror, 0, sizeof(*dvderror));
    s32 size = file_read(DVDERROR_PATH, buffer, sizeof(buffer));
    if (size < 0)
        return size;
    dvderror -> errors_count = size / sizeof(*dvderror -> errors);
    memcpy(dvderror -> errors, buffer, dvderror -> errors_count * sizeof(*dvderror -> errors));
    return 0;
}
