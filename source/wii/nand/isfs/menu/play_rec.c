#include "play_rec.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define PLAY_REC_PATH       "/title/00000001/00000002/data/play_rec.dat"

#define ERROR_SHORT         -118

_Static_assert(sizeof(play_rec_t) == 128, "play_rec_t must match the layout stored in play_rec.dat");

static u8 buffer[sizeof(play_rec_t)] __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

s32 play_rec_read(play_rec_t *play_rec) {
    memset(play_rec, 0, sizeof(*play_rec));
    s32 size = file_read(PLAY_REC_PATH, buffer, sizeof(buffer));
    if (size != sizeof(buffer))
        return size < 0 ? size : ERROR_SHORT;
    memcpy(play_rec, buffer, sizeof(*play_rec));
    return 0;
}
