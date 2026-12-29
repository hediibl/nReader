#include "sysconf.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ipc.h>

#define SYSCONF_PATH        "/shared2/sys/SYSCONF"
#define SYSCONF_SIZE        0x4000
#define SYSCONF_MAGIC       "SCv0"

#define ERROR_CHECK         -116
#define ERROR_SHORT         -118

typedef enum {
    TYPE_BIG_ARRAY = 1,
    TYPE_SMALL_ARRAY,
    TYPE_BYTE,
    TYPE_SHORT,
    TYPE_LONG,
    TYPE_LONG_LONG,
    TYPE_BOOL
} type_t;

typedef struct {
    char magic[4];
    u16 count;
    u16 offsets[];
} header_t;

typedef struct {
    u16 text[10];
    u16 length;
} nickname_t;

typedef struct {
    u8 enabled;
    u8 organization;
    u8 rating;
    u8 _pin[4];
    u8 question;
    u8 _answer[66];
} parental_control_t;

typedef struct {
    u8 registered_count;
    sysconf_remote_t registered[SYSCONF_REGISTERED];
    sysconf_remote_t active[SYSCONF_ACTIVE];
} remotes_t;

typedef struct {
    u8 count;
    struct {
        sysconf_remote_t remote;
        u8 _link_key[16];
    } remotes[SYSCONF_GUESTS];
} guests_t;

_Static_assert(sizeof(nickname_t) == 0x16, "nickname_t must match the layout stored in SYSCONF");
_Static_assert(sizeof(parental_control_t) == 0x4A, "parental_control_t must match the layout stored in SYSCONF");
_Static_assert(sizeof(remotes_t) == 0x461, "remotes_t must match the layout stored in SYSCONF");
_Static_assert(sizeof(guests_t) == 0x205, "guests_t must match the layout stored in SYSCONF");
_Static_assert(sizeof(((sysconf_t *)0) -> address) == 0x1008, "address must match the layout stored in SYSCONF");

static union {
    header_t header;
    u8 data[SYSCONF_SIZE];
} file __attribute__((aligned(32)));

static nickname_t nickname;
static parental_control_t parental_control;
static remotes_t remotes;
static guests_t guests;

static s32 file_read(const char *path, void *data, u32 max) {
    s32 file = IOS_Open(path, IPC_OPEN_READ);
    if (file < 0)
        return file;
    s32 size = IOS_Read(file, data, max);
    IOS_Close(file);
    return size;
}

static void value_extract(sysconf_t *sysconf, const char *name, const u8 *value, u32 size) {
    const struct {
        const char *name;
        void *value;
        u32 size;
    } fields[] = {
        {"IPL.CB", &sysconf -> counter_bias, sizeof(sysconf -> counter_bias)},
        {"IPL.NIK", &nickname, sizeof(nickname)},
        {"IPL.LNG", &sysconf -> language, sizeof(sysconf -> language)},
        {"IPL.AR", &sysconf -> aspect_ratio, sizeof(sysconf -> aspect_ratio)},
        {"IPL.DH", &sysconf -> display_offset, sizeof(sysconf -> display_offset)},
        {"IPL.PGS", &sysconf -> progressive_scan, sizeof(sysconf -> progressive_scan)},
        {"IPL.E60", &sysconf -> pal60, sizeof(sysconf -> pal60)},
        {"IPL.SND", &sysconf -> sound, sizeof(sysconf -> sound)},
        {"IPL.SSV", &sysconf -> screen_saver, sizeof(sysconf -> screen_saver)},
        {"IPL.IDL", &sysconf -> standby, sizeof(sysconf -> standby)},
        {"IPL.APD", &sysconf -> auto_power_down, sizeof(sysconf -> auto_power_down)},
        {"IPL.ARN", &sysconf -> auto_run, sizeof(sysconf -> auto_run)},
        {"IPL.UPT", &sysconf -> update_type, sizeof(sysconf -> update_type)},
        {"IPL.INC", &sysconf -> installed_channels, sizeof(sysconf -> installed_channels)},
        {"IPL.FRC", &sysconf -> free_channels, sizeof(sysconf -> free_channels)},
        {"IPL.TID", &sysconf -> temporary_title_id, sizeof(sysconf -> temporary_title_id)},
        {"IPL.CD", &sysconf -> setup_done, sizeof(sysconf -> setup_done)},
        {"IPL.CD2", &sysconf -> network_setup_done, sizeof(sysconf -> network_setup_done)},
        {"IPL.EULA", &sysconf -> eula_accepted, sizeof(sysconf -> eula_accepted)},
        {"IPL.PC", &parental_control, sizeof(parental_control)},
        {"IPL.SADR", &sysconf -> address, sizeof(sysconf -> address)},
        {"BT.BAR", &sysconf -> sensor_bar, sizeof(sysconf -> sensor_bar)},
        {"BT.SENS", &sysconf -> sensitivity, sizeof(sysconf -> sensitivity)},
        {"BT.SPKV", &sysconf -> speaker_volume, sizeof(sysconf -> speaker_volume)},
        {"BT.MOT", &sysconf -> rumble, sizeof(sysconf -> rumble)},
        {"BT.DINF", &remotes, sizeof(remotes)},
        {"BT.CDIF", &guests, sizeof(guests)},
        {"NET.WCFG", &sysconf -> wiiconnect24, sizeof(sysconf -> wiiconnect24)},
        {"NET.WCPC", &sysconf -> wiiconnect24_restricted, sizeof(sysconf -> wiiconnect24_restricted)},
        {"NET.CTPC", &sysconf -> network_restrictions, sizeof(sysconf -> network_restrictions)},
        {"WWW.RST", &sysconf -> internet_channel_restricted, sizeof(sysconf -> internet_channel_restricted)},
        {"MPLS.MOVIE", &sysconf -> motion_plus_video_watched, sizeof(sysconf -> motion_plus_video_watched)},
        {"DVD.CNF", &sysconf -> dvd_config, sizeof(sysconf -> dvd_config)},
        {"DEV.BTM", &sysconf -> boot_mode, sizeof(sysconf -> boot_mode)},
        {"DEV.CTC", &sysconf -> boot_region, sizeof(sysconf -> boot_region)},
        {"DEV.VIM", &sysconf -> boot_video_mode, sizeof(sysconf -> boot_video_mode)},
        {"DEV.DSM", &sysconf -> drive_saving, sizeof(sysconf -> drive_saving)},
    };

    for (u32 i = 0; i < sizeof(fields) / sizeof(*fields); i++) {
        if (strcmp(name, fields[i].name) || size != fields[i].size)
            continue;
        memcpy(fields[i].value, value, size);
        return;
    }
}

static bool item_extract(sysconf_t *sysconf, u32 offset) {
    char name[33] = {0};
    const u8 *item = file.data + offset;
    u32 size;

    if (offset < sizeof(header_t) || offset + sizeof(name) + 2 > SYSCONF_SIZE)
        return false;
    type_t type = item[0] >> 5;
    u32 length = (item[0] & 0x1F) + 1;
    memcpy(name, item + 1, length);
    const u8 *value = item + 1 + length;
    switch (type) {
        case TYPE_BIG_ARRAY:
            size = (value[0] << 8 | value[1]) + 1;
            value += 2;
            break;
        case TYPE_SMALL_ARRAY:
            size = value[0] + 1;
            value += 1;
            break;
        case TYPE_BYTE:
        case TYPE_BOOL:
            size = 1;
            break;
        case TYPE_SHORT:
            size = 2;
            break;
        case TYPE_LONG:
            size = 4;
            break;
        case TYPE_LONG_LONG:
            size = 8;
            break;
        default:
            return false;
    }
    if (value + size > file.data + SYSCONF_SIZE)
        return false;

    u32 index = sysconf -> items_count++;
    memcpy(sysconf -> items[index].name, name, sizeof(sysconf -> items[index].name));
    sysconf -> items[index].type = type;
    sysconf -> items[index].size = size;
    value_extract(sysconf, name, value, size);
    return true;
}

static void structures_extract(sysconf_t *sysconf) {
    static const sysconf_remote_t none;

    memcpy(sysconf -> nickname, nickname.text, sizeof(sysconf -> nickname));
    sysconf -> nickname_length = nickname.length;
    sysconf -> parental_control.enabled = parental_control.enabled;
    sysconf -> parental_control.organization = parental_control.organization;
    sysconf -> parental_control.rating = parental_control.rating;
    sysconf -> parental_control.question = parental_control.question;

    for (u32 i = 0; i < remotes.registered_count && i < SYSCONF_REGISTERED; i++)
        sysconf -> registered_remotes[sysconf -> registered_remotes_count++] = remotes.registered[i];
    for (u32 i = 0; i < SYSCONF_ACTIVE; i++) {
        sysconf -> active_remotes[i] = remotes.active[i];
        if (memcmp(&remotes.active[i], &none, sizeof(none)))
            sysconf -> active_remotes_count = i + 1;
    }
    for (u32 i = 0; i < guests.count && i < SYSCONF_GUESTS; i++)
        sysconf -> guest_remotes[sysconf -> guest_remotes_count++] = guests.remotes[i].remote;
}

s32 sysconf_read(sysconf_t *sysconf) {
    s32 result = 0;

    memset(sysconf, 0, sizeof(*sysconf));
    s32 size = file_read(SYSCONF_PATH, &file, sizeof(file));
    if (size != sizeof(file))
        return size < 0 ? size : ERROR_SHORT;
    if (memcmp(file.header.magic, SYSCONF_MAGIC, sizeof(file.header.magic)))
        return ERROR_CHECK;
    for (u32 i = 0; i < file.header.count && i < SYSCONF_ITEMS; i++) {
        if (!item_extract(sysconf, file.header.offsets[i]))
            result = ERROR_CHECK;
    }
    structures_extract(sysconf);
    return result;
}
