#include "drive.h"

#include <gctypes.h>
#include <gcutil.h>
#include <ogc/ipc.h>

#define DI_PATH         "/dev/di"
#define DI_INQUIRY      0x12
#define DI_SUCCESS      1

static u32 command[8] ATTRIBUTE_ALIGN(32) = {DI_INQUIRY << 24};
static u32 reply[8] ATTRIBUTE_ALIGN(32);

s32 drive_read(drive_t *drive) {
    s32 fd = IOS_Open(DI_PATH, 0);
    if (fd < 0)
        return fd;

    s32 result = IOS_Ioctl(fd, DI_INQUIRY, command, sizeof(command), reply, sizeof(reply));
    if (result == DI_SUCCESS) {
        drive -> revision = reply[0] >> 16;
        drive -> device_code = reply[0] & 0xFFFF;
        drive -> release_date = reply[1];
        drive -> version = reply[2] >> 24;
    }
    IOS_Close(fd);
    return result == DI_SUCCESS ? 0 : result;
}
