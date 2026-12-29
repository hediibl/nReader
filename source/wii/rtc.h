#ifndef RTC_H
#define RTC_H

#include <gctypes.h>

typedef struct {
    u32 date;
    u32 start_date;
    struct {
        u16 checksum;
        u16 checksum_inverse;
        u32 ead0;
        u32 ead1;
        s8 display_offset;
        u8 ntd;
        u8 language;
        u8 flags;
        u8 flash_id[2][12];
        u32 keyboard_id;
        u16 controller_id[4];
        u8 drive_error;
        u8 flash_id_checksum[2];
        u16 gbs_mode;
    } sram;
    u8 rom_hash[20];
} rtc_t;

s32 rtc_read(rtc_t *rtc);

#endif
