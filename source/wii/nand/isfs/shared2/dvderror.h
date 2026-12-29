#ifndef DVDERROR_H
#define DVDERROR_H

#include <gctypes.h>

#define DVDERROR_ERRORS     8
#define DVDERROR_COMMANDS   5

typedef struct {
    u32 command;
    u32 parameter_1;
    u32 parameter_2;
    u32 result;
    u32 tick;
} dvderror_command_t;

typedef struct {
    char game_id[4];
    u8 number;
    u8 version;
    u8 _pad1[2];
    u32 code;
    u32 date;
    u32 status;
    u32 control;
    u32 next;
    dvderror_command_t commands[DVDERROR_COMMANDS];
} dvderror_error_t;

typedef struct {
    u32 errors_count;
    dvderror_error_t errors[DVDERROR_ERRORS];
} dvderror_t;

s32 dvderror_read(dvderror_t *dvderror);

#endif
