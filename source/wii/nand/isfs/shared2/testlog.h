#ifndef TESTLOG_H
#define TESTLOG_H

#include <gctypes.h>

#define TESTLOG_STEPS       256

typedef struct {
    char name[32];
    char status[48];
    char version[16];
} testlog_step_t;

typedef struct {
    u32 steps_count;
    testlog_step_t steps[TESTLOG_STEPS];
} testlog_t;

s32 testlog_read(testlog_t *testlog);

#endif
