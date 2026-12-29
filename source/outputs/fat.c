#include "outputs.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <dvm.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/usbstorage.h>
#include <sdcard/gcsd.h>
#include <sdcard/wiisd_io.h>

#include "config.h"

#define CACHE_PAGES            4
#define CACHE_SECTORS_PER_PAGE 64

static bool wait_inserted(const DISC_INTERFACE *interface, u32 timeout) {
    u64 start = gettime();
    if (!interface->startup())
        return false;
    while (!interface->isInserted()) {
        if (diff_sec(start, gettime()) >= timeout)
            return false;
        usleep(100 * 1000);
    }
    return true;
}

static bool mount_volume(const char *volume, const DISC_INTERFACE *interface) {
    DvmPartInfo partitions[4];
    DvmDisc *disc = dvmDiscCreate(interface);
    if (!disc)
        return false;
    disc = dvmDiscCacheCreate(disc, CACHE_PAGES, CACHE_SECTORS_PER_PAGE);

    u32 count = dvmReadPartitionTable(disc, partitions, 4, DVM_IDENT_FSTYPE);
    for (u32 i = 0; i < count; i++) {
        if (partitions[i].fstype && strcmp(partitions[i].fstype, "vfat") == 0
            && dvmMountVolume(volume, disc, partitions[i].start_sector, "vfat"))
            return true;
    }
    disc->vt->destroy(disc);
    return false;
}

static bool write_all(int file, const char *data, size_t size) {
    while (size > 0) {
        ssize_t written = write(file, data, size);
        if (written < 0)
            return false;
        if (written == 0) {
            errno = ENOSPC;
            return false;
        }
        data += written;
        size -= written;
    }
    return true;
}

static void write_file(const document_t *document, const char *volume) {
    char name[FILE_NAME_SIZE];
    char path[64];
    int file;

    snprintf(path, sizeof(path), "%s:/" OUTPUT_FOLDER, volume);
    if (mkdir(path, 0777) < 0 && errno != EEXIST) {
        printf("failed (folder: %s)", strerror(errno));
        return;
    }

    u32 copy = 0;
    do {
        document_file_name(document, copy++, name);
        snprintf(path, sizeof(path), "%s:/" OUTPUT_FOLDER "/%s", volume, name);
        file = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    } while (file < 0 && errno == EEXIST);
    if (file < 0) {
        printf("failed (open: %s)", strerror(errno));
        return;
    }

    bool written = write_all(file, document->data, document->size);
    int error = errno;
    if (close(file) < 0 && written) {
        written = false;
        error = errno;
    }
    if (written)
        printf("/" OUTPUT_FOLDER "/%s", name);
    else
        printf("failed (/" OUTPUT_FOLDER "/%s is incomplete: %s)", name, strerror(error));
}

static void write_volume(const document_t *document, const char *volume,
                         const DISC_INTERFACE *interface, u32 timeout) {
    if (!wait_inserted(interface, timeout)) {
        printf("not found");
        return;
    }
    if (!mount_volume(volume, interface)) {
        printf("failed (no FAT partition)");
        return;
    }
    write_file(document, volume);
    dvmUnmountVolume(volume);
}

void sd_gecko_write(const document_t *document, s32 slot) {
    if (slot == 0)
        write_volume(document, "gcsda", &__io_gcsda, 0);
    else
        write_volume(document, "gcsdb", &__io_gcsdb, 0);
}

void sd_write(const document_t *document, s32 slot) {
    write_volume(document, "sd", &__io_wiisd, 0);
}

void usb_write(const document_t *document, s32 slot) {
    write_volume(document, "usb", &__io_usbstorage, USB_TIMEOUT);
}
