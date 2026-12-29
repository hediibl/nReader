#include "state.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define STATE_PATH          "/title/00000001/00000002/data/state.dat"

#define ERROR_SHORT         -118

_Static_assert(sizeof(state_t) == 32, "state_t must match the layout stored in state.dat");

static u8 buffer[sizeof(state_t)] __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

s32 state_read(state_t *state) {
    memset(state, 0, sizeof(*state));
    s32 size = file_read(STATE_PATH, buffer, sizeof(buffer));
    if (size != sizeof(buffer))
        return size < 0 ? size : ERROR_SHORT;
    memcpy(state, buffer, sizeof(*state));
    return 0;
}
