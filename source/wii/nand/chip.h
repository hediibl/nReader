#ifndef CHIP_H
#define CHIP_H

#include <gctypes.h>

typedef struct {
    u8 manufacturer;
    u8 device;
    u8 details[3];
} chip_t;

s32 chip_read(chip_t *chip);

#endif
