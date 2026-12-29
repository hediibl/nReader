#include "wifi.h"

#include <string.h>

#include <gctypes.h>
#include <network.h>
#include <ogc/ipc.h>
#include <ogc/wd.h>

#define NCD_PATH        "/dev/net/ncd/manage"
#define NCD_LOCK        1
#define NCD_UNLOCK      2
#define WD_PATH         "/dev/net/wd/command"
#define WD_MODE         (0x10000 | AOSSAPScan)

typedef struct {
    s32 result;
    u32 lock;
    u32 unknown[6];
} ncd_reply_t;

static WDInfo info ATTRIBUTE_ALIGN(32);

static s32 driver_lock(s32 ncd, u32 *lock) {
    static ncd_reply_t reply ATTRIBUTE_ALIGN(32);
    ioctlv vector = {&reply, sizeof(reply)};

    s32 result = IOS_Ioctlv(ncd, NCD_LOCK, 0, 1, &vector);
    if (result >= 0)
        result = reply.result;
    *lock = reply.lock;
    return result;
}

static s32 driver_unlock(s32 ncd, u32 lock) {
    static ncd_reply_t reply ATTRIBUTE_ALIGN(32);
    static u32 request[8] ATTRIBUTE_ALIGN(32);
    ioctlv vectors[] = {{request, sizeof(lock)}, {&reply, sizeof(reply)}};

    request[0] = lock;
    s32 result = IOS_Ioctlv(ncd, NCD_UNLOCK, 1, 1, vectors);
    return result < 0 ? result : reply.result;
}

static s32 wifi_get_info(void) {
    u32 lock;

    s32 ncd = IOS_Open(NCD_PATH, 0);
    if (ncd < 0)
        return ncd;
    s32 result = driver_lock(ncd, &lock);
    if (result >= 0) {
        s32 fd = IOS_Open(WD_PATH, WD_MODE);
        result = fd;
        if (fd >= 0) {
            ioctlv vector = {&info, sizeof(info)};
            result = IOS_Ioctlv(fd, IOCTLV_WD_GET_INFO, 0, 1, &vector);
            IOS_Close(fd);
        }
        driver_unlock(ncd, lock);
    }
    IOS_Close(ncd);
    return result;
}

s32 wifi_read(wifi_t *wifi) {
    u8 mac_address[6];

    s32 address_result = net_get_mac_address(mac_address);
    if (address_result >= 0)
        memcpy(wifi -> mac_address, mac_address, sizeof(mac_address));
    s32 info_result = wifi_get_info();
    if (info_result >= 0) {
        memcpy(wifi -> country_code, info.CountryCode, sizeof(info.CountryCode));
        wifi -> channels = info.EnableChannelsMask;
    }
    return address_result < 0 ? address_result : info_result < 0 ? info_result : 0;
}
