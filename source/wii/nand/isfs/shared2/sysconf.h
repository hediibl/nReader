#ifndef SYSCONF_H
#define SYSCONF_H

#include <gctypes.h>

#define SYSCONF_ITEMS       64
#define SYSCONF_REGISTERED  10
#define SYSCONF_ACTIVE      6
#define SYSCONF_GUESTS      6
#define SYSCONF_LANGUAGES   16
#define SYSCONF_NAME        64

typedef struct {
    u8 mac_address[6];
    char name[64];
} sysconf_remote_t;

typedef struct {
    u32 counter_bias;
    u16 nickname[10];
    u16 nickname_length;
    u8 language;
    u8 aspect_ratio;
    s8 display_offset;
    u8 progressive_scan;
    u8 pal60;
    u8 sound;
    u8 screen_saver;
    struct {
        u8 connection;
        u8 slot_light;
    } standby;
    u32 auto_power_down;
    u8 auto_run;
    u8 update_type;
    u32 installed_channels;
    u32 free_channels;
    u8 temporary_title_id[8];
    bool setup_done;
    bool network_setup_done;
    bool eula_accepted;
    struct {
        u8 enabled;
        u8 organization;
        u8 rating;
        u8 question;
    } parental_control;
    struct {
        u8 country;
        u8 region;
        u16 city;
        u16 country_names[SYSCONF_LANGUAGES][SYSCONF_NAME];
        u16 region_names[SYSCONF_LANGUAGES][SYSCONF_NAME];
        s16 latitude;
        s16 longitude;
    } address;
    u8 sensor_bar;
    u32 sensitivity;
    u8 speaker_volume;
    u8 rumble;
    u32 registered_remotes_count;
    sysconf_remote_t registered_remotes[SYSCONF_REGISTERED];
    u32 active_remotes_count;
    sysconf_remote_t active_remotes[SYSCONF_ACTIVE];
    u32 guest_remotes_count;
    sysconf_remote_t guest_remotes[SYSCONF_GUESTS];
    u32 wiiconnect24;
    bool wiiconnect24_restricted;
    u32 network_restrictions;
    bool internet_channel_restricted;
    bool motion_plus_video_watched;
    u8 dvd_config[4];
    u8 boot_mode;
    u8 boot_region;
    u8 boot_video_mode;
    u8 drive_saving;
    u32 items_count;
    struct {
        char name[32];
        u8 type;
        u16 size;
    } items[SYSCONF_ITEMS];
} sysconf_t;

s32 sysconf_read(sysconf_t *sysconf);

#endif
