#include "chip.h"

#include <string.h>
#include <unistd.h>

#include <gctypes.h>
#include <ogc/cache.h>
#include <ogc/system.h>

#define NAND_CONTROL        (*(vu32 *)0xCD010000)
#define NAND_COLUMN         (*(vu32 *)0xCD010008)
#define NAND_DATA           (*(vu32 *)0xCD010010)

#define MEMORY_FLUSH        (*(vu16 *)0xCD8B4228)
#define MEMORY_FLUSH_DONE   (*(vu16 *)0xCD8B422A)
#define MEMORY_FLUSH_NAND   0x0008

#define NAND_BUSY           0x80000000
#define NAND_ERROR          0x20000000
#define NAND_READ_ID        0x81902040

#define NAND_TIMEOUT        1000
#define NAND_DELAY          10

#define ERROR_UNKNOWN       -117

#define ID_SIZE             0x40

static u8 id[ID_SIZE] ATTRIBUTE_ALIGN(64);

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

s32 chip_read(chip_t *chip) {
    memset(id, 0, ID_SIZE);
    DCFlushRange(id, ID_SIZE);

    NAND_CONTROL = 0;
    NAND_COLUMN = 0;
    NAND_DATA = MEM_VIRTUAL_TO_PHYSICAL(id);
    s32 result = nand_command(NAND_READ_ID);
    if (result < 0)
        return result;
    nand_flush();
    DCInvalidateRange(id, ID_SIZE);

    chip -> manufacturer = id[0];
    chip -> device = id[1];
    memcpy(chip -> details, id + 2, sizeof(chip -> details));
    return 0;
}
