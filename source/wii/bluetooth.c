#include "bluetooth.h"

#include <unistd.h>

#include <gctypes.h>
#include <ogc/usb.h>

#define BLUETOOTH_VENDOR        0x057E
#define BLUETOOTH_PRODUCT       0x0305
#define BLUETOOTH_EVENTS        0x81

#define HCI_REQUEST             0x20
#define HCI_COMMAND_COMPLETE    0x0E
#define HCI_READ_VERSION        0x1001
#define HCI_READ_ADDRESS        0x1009

#define BLUETOOTH_TIMEOUT       100
#define BLUETOOTH_DELAY         10000

#define ERROR_UNKNOWN           -117

static u8 command[0x20] ATTRIBUTE_ALIGN(32);
static u8 event[0x120] ATTRIBUTE_ALIGN(32);
static volatile bool event_received;
static volatile s32 event_result;

static s32 event_callback(s32 result, void *data) {
    event_result = result;
    event_received = true;
    return 0;
}

static u16 read_u16(const u8 *data) {
    return data[0] | data[1] << 8;
}

static s32 bluetooth_command(s32 fd, u16 opcode) {
    command[0] = opcode & 0xFF;
    command[1] = opcode >> 8;
    command[2] = 0;
    s32 result = USB_WriteCtrlMsg(fd, HCI_REQUEST, 0, 0, 0, 3, command);
    if (result < 0)
        return result;

    event_received = true;
    event_result = 0;
    event[0] = 0;
    for (u32 i = 0; i < BLUETOOTH_TIMEOUT; i++) {
        if (event_received) {
            if (event_result < 0)
                return event_result;
            if (event[0] == HCI_COMMAND_COMPLETE && read_u16(event + 3) == opcode)
                return event[5];
            event_received = false;
            result = USB_ReadIntrMsgAsync(fd, BLUETOOTH_EVENTS, sizeof(event), event, event_callback, NULL);
            if (result < 0)
                return result;
        }
        usleep(BLUETOOTH_DELAY);
    }
    return ERROR_UNKNOWN;
}

s32 bluetooth_read(bluetooth_t *bluetooth) {
    const u8 *reply = event + 6;
    s32 fd;

    s32 result = USB_Initialize();
    if (result < 0)
        return result;
    result = USB_OpenDevice(USB_OH1_DEVICE_ID, BLUETOOTH_VENDOR, BLUETOOTH_PRODUCT, &fd);
    if (result < 0)
        return result;

    result = bluetooth_command(fd, HCI_READ_ADDRESS);
    if (!result) {
        for (u32 i = 0; i < sizeof(bluetooth -> mac_address); i++)
            bluetooth -> mac_address[i] = reply[5 - i];
        result = bluetooth_command(fd, HCI_READ_VERSION);
    }
    if (!result) {
        bluetooth -> version = reply[0];
        bluetooth -> revision = read_u16(reply + 1);
        bluetooth -> manufacturer = read_u16(reply + 4);
        bluetooth -> subversion = read_u16(reply + 6);
    }
    USB_CloseDevice(&fd);
    return result;
}
