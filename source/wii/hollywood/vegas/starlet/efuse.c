#include "efuse.h"

#include <gctypes.h>

#define EFUSE_COMMAND   (*(vu32 *)0xCD8001EC)
#define EFUSE_DATA      (*(vu32 *)0xCD8001F0)

void efuse_read(efuse_t *efuse) {
    for (u32 i = 0; i < 32; i++) {
        EFUSE_COMMAND = 0x80000000 | i;
        efuse -> data[i] = EFUSE_DATA;
    }
}