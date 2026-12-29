#ifndef BLUETOOTH_H
#define BLUETOOTH_H

#include <gctypes.h>

typedef struct {
    u8 mac_address[6];
    u16 manufacturer;
    u8 version;
    u16 revision;
    u16 subversion;
} bluetooth_t;

s32 bluetooth_read(bluetooth_t *bluetooth);

#endif
