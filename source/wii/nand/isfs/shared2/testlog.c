#include "testlog.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define TESTLOG_PATH        "/shared2/test/testlog.txt"
#define TESTLOG_SIZE        0x4000

static char text[TESTLOG_SIZE + 32] __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

static void line_extract(testlog_step_t *step, char *line) {
    char *status = strchr(line, '=');
    char *version = status ? strrchr(status, ',') : NULL;

    if (version) {
        *version++ = '\0';
        strncpy(step -> version, version, sizeof(step -> version));
    }
    if (status) {
        *status++ = '\0';
        strncpy(step -> status, status, sizeof(step -> status));
    }
    strncpy(step -> name, line, sizeof(step -> name));
}

s32 testlog_read(testlog_t *testlog) {
    memset(testlog, 0, sizeof(*testlog));
    s32 size = file_read(TESTLOG_PATH, text, TESTLOG_SIZE);
    if (size < 0)
        return size;
    text[size] = '\0';
    for (char *line = strtok(text, "\r\n"); line && testlog -> steps_count < TESTLOG_STEPS; line = strtok(NULL, "\r\n"))
        line_extract(&testlog -> steps[testlog -> steps_count++], line);
    return 0;
}
