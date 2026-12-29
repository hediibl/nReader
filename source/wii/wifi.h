#ifndef WIFI_H
#define WIFI_H

#include <gctypes.h>

typedef struct {
    u8 mac_address[6];
    char country_code[4];
    u16 channels;
} wifi_t;

s32 wifi_read(wifi_t *wifi);

#endif
