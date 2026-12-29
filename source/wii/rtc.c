#include "rtc.h"

#include <string.h>

#include <gctypes.h>
#include <gcutil.h>
#include <ogc/exi.h>
#include <ogc/sha.h>

#define COUNTER_COMMAND     0x20000000
#define COUNTER_ATTEMPTS    16

#define SRAM_COMMAND        0x20000100
#define SRAM_SIZE           64

#define FONTS_ADDRESS       0x1AFF00
#define FONTS_SIZE          0x50100
#define FONTS_BLOCK_SIZE    0x100

#define ERROR_UNKNOWN       -117

typedef struct {
    u16 checksum;
    u16 checksum_inverse;
    u32 ead0;
    u32 ead1;
    u32 counter_bias;
    s8 display_offset;
    u8 ntd;
    u8 language;
    u8 flags;
    u8 flash_id[2][12];
    u32 keyboard_id;
    u16 controller_id[4];
    u8 drive_error;
    u8 unused_1;
    u8 flash_id_checksum[2];
    u16 gbs_mode;
    u8 unused_2[2];
} sram_t;

_Static_assert(sizeof(sram_t) == SRAM_SIZE, "sram_t must match the layout stored in the chip");

static u8 fonts[FONTS_SIZE] ATTRIBUTE_ALIGN(64);

static s32 chip_read(u32 command, void *data, u32 size) {
    if (!EXI_Lock(EXI_CHANNEL_0, EXI_DEVICE_1, NULL))
        return ERROR_UNKNOWN;
    if (!EXI_Select(EXI_CHANNEL_0, EXI_DEVICE_1, EXI_SPEED8MHZ)) {
        EXI_Unlock(EXI_CHANNEL_0);
        return ERROR_UNKNOWN;
    }
    bool success = EXI_ImmEx(EXI_CHANNEL_0, &command, sizeof(command), EXI_WRITE)
        && EXI_ImmEx(EXI_CHANNEL_0, data, size, EXI_READ);
    EXI_Deselect(EXI_CHANNEL_0);
    EXI_Unlock(EXI_CHANNEL_0);
    return success ? 0 : ERROR_UNKNOWN;
}

static s32 counter_read(u32 *counter) {
    for (u32 i = 0; i < COUNTER_ATTEMPTS; i++) {
        u32 previous;
        s32 result = chip_read(COUNTER_COMMAND, &previous, sizeof(previous));
        if (result >= 0)
            result = chip_read(COUNTER_COMMAND, counter, sizeof(*counter));
        if (result < 0)
            return result;
        if (*counter == previous)
            return 0;
    }
    return ERROR_UNKNOWN;
}

static s32 sram_read(rtc_t *rtc) {
    static sram_t sram ATTRIBUTE_ALIGN(32);
    u32 counter;

    s32 result = chip_read(SRAM_COMMAND, &sram, sizeof(sram));
    if (result < 0)
        return result;
    rtc -> start_date = sram.counter_bias;
    rtc -> sram.checksum = sram.checksum;
    rtc -> sram.checksum_inverse = sram.checksum_inverse;
    rtc -> sram.ead0 = sram.ead0;
    rtc -> sram.ead1 = sram.ead1;
    rtc -> sram.display_offset = sram.display_offset;
    rtc -> sram.ntd = sram.ntd;
    rtc -> sram.language = sram.language;
    rtc -> sram.flags = sram.flags;
    memcpy(rtc -> sram.flash_id, sram.flash_id, sizeof(sram.flash_id));
    rtc -> sram.keyboard_id = sram.keyboard_id;
    memcpy(rtc -> sram.controller_id, sram.controller_id, sizeof(sram.controller_id));
    rtc -> sram.drive_error = sram.drive_error;
    memcpy(rtc -> sram.flash_id_checksum, sram.flash_id_checksum, sizeof(sram.flash_id_checksum));
    rtc -> sram.gbs_mode = sram.gbs_mode;

    result = counter_read(&counter);
    if (result < 0)
        return result;
    rtc -> date = sram.counter_bias + counter;
    return 0;
}

static s32 fonts_load(void) {
    for (u32 i = 0; i < FONTS_SIZE; i += FONTS_BLOCK_SIZE) {
        s32 result = chip_read((FONTS_ADDRESS + i) << 6, fonts + i, FONTS_BLOCK_SIZE);
        if (result < 0)
            return result;
    }
    return 0;
}

static s32 fonts_hash(u8 *hash) {
    static u8 digest[32] ATTRIBUTE_ALIGN(32);
    s32 result = SHA_Init();
    if (result < 0)
        return result;
    result = SHA_Calculate(fonts, FONTS_SIZE, digest);
    if (result >= 0)
        memcpy(hash, digest, 20);
    SHA_Close();
    return result;
}

s32 rtc_read(rtc_t *rtc) {
    memset(rtc, 0, sizeof(*rtc));
    s32 sram_result = sram_read(rtc);
    s32 fonts_result = fonts_load();
    if (fonts_result >= 0)
        fonts_result = fonts_hash(rtc -> rom_hash);
    return sram_result < 0 ? sram_result : fonts_result;
}
