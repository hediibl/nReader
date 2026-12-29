#ifndef NREADER_H
#define NREADER_H

#include <gctypes.h>

#define NREADER_ERRORS      64

typedef struct {
    char version[16];
    u8 schema[20];
    u8 ios;
    u16 ios_revision;
    u32 errors_count;
    struct {
        char reading[64];
        s32 code;
    } errors[NREADER_ERRORS];
} nreader_t;

s32 nreader_read(nreader_t *nreader);
void nreader_error(const char *reading, s32 code);

#endif
