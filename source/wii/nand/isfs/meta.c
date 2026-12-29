#include "meta.h"

#include <stdio.h>
#include <string.h>

#include <gccore.h>

#define META_PATH           "/meta"
#define META_FILE           "title.met"
#define META_TYPES          64
#define META_NAME_SIZE      13

#define ERROR_MISSING       -106
#define ERROR_SHORT         -118

typedef struct {
    char build_tag[32];
    u8 title_id[8];
    u16 title_version;
    u8 _pad[22];
} header_t;

static char types[META_TYPES * META_NAME_SIZE] __attribute__((aligned(32)));
static char names[META_TITLES * META_NAME_SIZE] __attribute__((aligned(32)));
static header_t header __attribute__((aligned(32)));

static s32 directory_read(const char *path, char *list, u32 max) {
    u32 count = max;

    memset(list, 0, max * META_NAME_SIZE);
    s32 result = ISFS_ReadDir(path, list, &count);
    if (result < 0)
        return result;
    return count < max ? count : max;
}

static s32 title_read(meta_title_t *title, const char *type, const char *name) {
    char path[ISFS_MAXPATH];

    snprintf(path, sizeof(path), META_PATH "/%s/%s/" META_FILE, type, name);
    s32 file = ISFS_Open(path, ISFS_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = ISFS_Read(file, &header, sizeof(header));
    ISFS_Close(file);
    if (size != sizeof(header))
        return size < 0 ? size : ERROR_SHORT;
    memcpy(title -> build_tag, header.build_tag, sizeof(title -> build_tag));
    memcpy(title -> title_id, header.title_id, sizeof(title -> title_id));
    title -> title_version = header.title_version;
    return 0;
}

static s32 type_read(meta_t *meta, const char *type) {
    char path[ISFS_MAXPATH];
    s32 result = 0;

    snprintf(path, sizeof(path), META_PATH "/%s", type);
    s32 count = directory_read(path, names, META_TITLES);
    if (count < 0)
        return count;
    const char *name = names;
    for (s32 i = 0; i < count && meta -> titles_count < META_TITLES; i++) {
        s32 extracted = title_read(&meta -> titles[meta -> titles_count], type, name);
        if (extracted >= 0)
            meta -> titles_count++;
        else if (extracted != ERROR_MISSING && result >= 0)
            result = extracted;
        name += strlen(name) + 1;
    }
    return result;
}

s32 meta_read(meta_t *meta) {
    memset(meta, 0, sizeof(*meta));
    s32 result = ISFS_Initialize();
    if (result < 0)
        return result;
    s32 count = directory_read(META_PATH, types, META_TYPES);
    if (count < 0)
        result = count;
    const char *type = types;
    for (s32 i = 0; i < count && meta -> titles_count < META_TITLES; i++) {
        s32 extracted = type_read(meta, type);
        if (result >= 0)
            result = extracted;
        type += strlen(type) + 1;
    }
    ISFS_Deinitialize();
    return result;
}
