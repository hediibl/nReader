#ifndef NANDERR_H
#define NANDERR_H

#include <gctypes.h>

#define NANDERR_ERRORS      128

typedef struct {
    u32 number;
    char date[20];
    u8 title_id[8];
    char message[216];
} nanderr_error_t;

typedef struct {
    u32 errors_count;
    nanderr_error_t errors[NANDERR_ERRORS];
} nanderr_t;

s32 nanderr_read(nanderr_t *nanderr);

#endif
