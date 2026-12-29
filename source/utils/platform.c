#include "platform.h"

#include <ogc/ipc.h>

#define IS_CAFE (*(vu16*)0xcd8005a0 == 0xCAFE)

static bool is_dolphin(void) {
    s32 fd = IOS_Open("/dev/dolphin", 0);
    if (fd >= 0) {
        IOS_Close(fd);
        return true;
    }
    return false;
}

bool platform_supported(void) { return (!IS_CAFE && !is_dolphin()); } 