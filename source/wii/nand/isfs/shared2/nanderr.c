#include "nanderr.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define NANDERR_PATH        "/shared2/test2/nanderr.log"
#define NANDERR_SIZE        0x4000

static char text[NANDERR_SIZE + 32] __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

static void line_extract(nanderr_error_t *error, const char *line) {
    char day[11];
    char time[9];
    u32 number;
    u32 title_id[2];
    int offset = 0;

    if (sscanf(line, "%" SCNu32 " %10s %8s %8" SCNx32 "-%8" SCNx32 " %n", &number, day, time, &title_id[0], &title_id[1], &offset) == 5 && offset) {
        error -> number = number;
        snprintf(error -> date, sizeof(error -> date), "%s %s", day, time);
        memcpy(error -> title_id, title_id, sizeof(error -> title_id));
        line += offset;
    }
    strncpy(error -> message, line, sizeof(error -> message));
}

s32 nanderr_read(nanderr_t *nanderr) {
    memset(nanderr, 0, sizeof(*nanderr));
    s32 size = file_read(NANDERR_PATH, text, NANDERR_SIZE);
    if (size < 0)
        return size;
    text[size] = '\0';
    for (char *line = strtok(text, "\r\n"); line && nanderr -> errors_count < NANDERR_ERRORS; line = strtok(NULL, "\r\n")) {
        u32 length = strlen(line);
        while (length && line[length - 1] == ' ')
            line[--length] = '\0';
        if (length)
            line_extract(&nanderr -> errors[nanderr -> errors_count++], line);
    }
    return 0;
}
