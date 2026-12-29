#include "setting.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define SETTING_PATH        "/title/00000001/00000002/data/setting.txt"
#define SETTING_SIZE        256
#define SETTING_KEY         0x73B5DBFA

static u8 buffer[SETTING_SIZE] __attribute__((aligned(32)));

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

static void text_decrypt(char *text, const u8 *data, u32 size) {
    u32 key = SETTING_KEY;
    for (u32 i = 0; i < size; i++) {
        char character = data[i] ^ key;
        key = key << 1 | key >> 31;
        if (character != '\r' && character != '\n' && (character < ' ' || character > '~'))
            return;
        text[i] = character;
    }
}

static void line_extract(setting_t *setting, const char *line) {
    const struct {
        const char *key;
        char *value;
    } fields[] = {
        {"AREA=", setting -> area},
        {"MODEL=", setting -> model},
        {"DVD=", setting -> dvd},
        {"MPCH=", setting -> mpch},
        {"CODE=", setting -> code},
        {"SERNO=", setting -> serno},
        {"VIDEO=", setting -> video},
        {"GAME=", setting -> game},
    };

    for (u32 i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
        u32 length = strlen(fields[i].key);
        if (strncmp(line, fields[i].key, length) || strlen(line + length) > SETTING_VALUE || fields[i].value[0])
            continue;
        memcpy(fields[i].value, line + length, strlen(line + length));
        return;
    }
    if (setting -> others_count < SETTING_OTHERS)
        strncpy(setting -> others[setting -> others_count++], line, sizeof(setting -> others[0]));
}

s32 setting_read(setting_t *setting) {
    char text[SETTING_SIZE + 1] = {0};

    memset(setting, 0, sizeof(*setting));
    s32 size = file_read(SETTING_PATH, buffer, sizeof(buffer));
    if (size < 0)
        return size;
    text_decrypt(text, buffer, size);
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n"))
        line_extract(setting, line);
    return 0;
}
