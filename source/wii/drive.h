#ifndef DRIVE_H
#define DRIVE_H

#include <gctypes.h>

typedef struct {
    u16 revision;
    u16 device_code;
    u32 release_date;
    u8 version;
} drive_t;

s32 drive_read(drive_t *drive);

#endif
