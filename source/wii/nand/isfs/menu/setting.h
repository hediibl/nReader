#ifndef SETTING_H
#define SETTING_H

#include <gctypes.h>

#define SETTING_VALUE       32
#define SETTING_OTHERS      16

typedef struct {
    char area[SETTING_VALUE];
    char model[SETTING_VALUE];
    char dvd[SETTING_VALUE];
    char mpch[SETTING_VALUE];
    char code[SETTING_VALUE];
    char serno[SETTING_VALUE];
    char video[SETTING_VALUE];
    char game[SETTING_VALUE];
    u32 others_count;
    char others[SETTING_OTHERS][2 * SETTING_VALUE];
} setting_t;

s32 setting_read(setting_t *setting);

#endif
