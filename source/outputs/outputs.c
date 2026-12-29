#include "outputs.h"

#include <stdio.h>

#include <ogc/exi.h>

const output_t outputs[] = {
    {"USB Gecko (slot A)",   usb_gecko_write,   EXI_CHANNEL_0},
    {"USB Gecko (slot B)",   usb_gecko_write,   EXI_CHANNEL_1},
    {"SD Gecko (slot A)",    sd_gecko_write,    EXI_CHANNEL_0},
    {"SD Gecko (slot B)",    sd_gecko_write,    EXI_CHANNEL_1},
    {"Memory card (slot A)", memory_card_write, EXI_CHANNEL_0},
    {"Memory card (slot B)", memory_card_write, EXI_CHANNEL_1},
    {"SD card",              sd_write,          0},
    {"USB drive",            usb_write,         0},
    {"HTTP",                 http_write,        0},
};
const u32 outputs_count = sizeof(outputs) / sizeof(outputs[0]);

void document_file_name(const document_t *document, u32 copy, char name[FILE_NAME_SIZE]) {
    if (copy == 0)
        snprintf(name, FILE_NAME_SIZE, "%s.json", document->console_id);
    else
        snprintf(name, FILE_NAME_SIZE, "%s (%u).json", document->console_id, copy);
}
