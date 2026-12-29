#include "outputs.h"

#include <stdio.h>
#include <unistd.h>

#include <ogc/exi.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/usbgecko.h>

#include "config.h"

#define ATTEMPTS 1024

void usb_gecko_write(const document_t *document, s32 slot) {
    while (EXI_ProbeEx(slot) == 0)
        usleep(10 * 1000);
    if (!usb_isgeckoalive(slot)) {
        printf("not found");
        return;
    }

    size_t sent = 0;
    u64 last_progress = gettime();
    while (sent < document->size) {
        int ret = usb_sendbuffer_safe_ex(slot, document->data + sent, document->size - sent, ATTEMPTS);
        if (ret > 0) {
            sent += ret;
            last_progress = gettime();
        } else if (diff_sec(last_progress, gettime()) >= USB_GECKO_TIMEOUT) {
            printf("failed (timeout after %u of %u bytes)", sent, document->size);
            return;
        }
    }
    printf("sent");
}
