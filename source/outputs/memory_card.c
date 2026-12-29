#include "outputs.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <ogc/card.h>
#include <ogc/lwp_watchdog.h>

#include "config.h"

static u8 work_area[CARD_WORKAREA_SIZE] __attribute__((aligned(32)));

static s32 wait_ready(s32 slot, s32 *sector_size) {
    u64 start = gettime();
    s32 ret;
    while ((ret = CARD_ProbeEx(slot, NULL, sector_size)) == CARD_ERROR_BUSY) {
        if (diff_sec(start, gettime()) >= MEMORY_CARD_TIMEOUT)
            break;
        usleep(10 * 1000);
    }
    return ret;
}

static void write_file(const document_t *document, s32 slot, u32 sector_size) {
    char name[FILE_NAME_SIZE];
    card_file file;
    s32 ret;

    u32 size = (document->size + sector_size - 1) / sector_size * sector_size;
    char *buffer = memalign(32, size);
    if (!buffer) {
        printf("failed (out of memory)");
        return;
    }
    memset(buffer, ' ', size);
    memcpy(buffer, document->data, document->size);

    u32 copy = 0;
    do {
        memset(name, 0, sizeof(name));
        document_file_name(document, copy++, name);
        ret = CARD_Create(slot, name, size, &file);
    } while (ret == CARD_ERROR_EXIST);
    if (ret < 0) {
        printf("failed (create: %d)", ret);
        free(buffer);
        return;
    }

    for (u32 offset = 0; offset < size && ret >= 0; offset += sector_size)
        ret = CARD_Write(&file, buffer + offset, sector_size, offset);
    s32 closed = CARD_Close(&file);
    if (ret >= 0)
        ret = closed;
    if (ret >= 0)
        printf("%s", name);
    else
        printf("failed (%s is incomplete: %d)", name, ret);
    free(buffer);
}

void memory_card_write(const document_t *document, s32 slot) {
    static bool initialized = false;
    s32 sector_size;

    if (!initialized) {
        CARD_Init(MEMORY_CARD_GAME_CODE, MEMORY_CARD_COMPANY);
        initialized = true;
    }

    s32 ret = wait_ready(slot, &sector_size);
    if (ret == CARD_ERROR_NOCARD || ret == CARD_ERROR_WRONGDEVICE) {
        printf("not found");
        return;
    }
    if (ret >= 0)
        ret = CARD_Mount(slot, work_area, NULL);
    if (ret < 0) {
        printf("failed (mount: %d)", ret);
        return;
    }
    write_file(document, slot, sector_size);
    CARD_Unmount(slot);
}
