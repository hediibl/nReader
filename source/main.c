#include <stdio.h>
#include <unistd.h>

#include <gccore.h>

#include "config.h"
#include "nreader.h"
#include "outputs/outputs.h"
#include "readings.h"
#include "utils/ahb.h"
#include "utils/json.h"
#include "utils/platform.h"
#include "utils/video.h"

static void extract(void) {
    printf("Extract\n");
    for (u32 i = 0; readings[i]; i++) {
        printf("  %s: ", readings[i]->path);
        s32 code = readings[i]->extract();
        if (code) {
            nreader_error(readings[i]->path, code);
            printf("failed (%d).\n", code);
        } else {
            printf("done.\n");
        }
    }
}

static bool transform(json_t *json) {
    printf("Transform\n  JSON: ");
    json_begin_object(json, NULL);
    readings_transform(json);
    json_end_object(json);
    json_finish(json);
    if (json->failed) {
        printf("failed (out of memory).\n");
        return false;
    }
    printf("%u bytes.\n", json->length);
    return true;
}

static void load(const document_t *document) {
    printf("Load\n");
    for (u32 i = 0; i < outputs_count; i++) {
        printf("  %s: ", outputs[i].name);
        outputs[i].write(document, outputs[i].slot);
        printf(".\n");
    }
}

int main(void) {
    int cols, rows;
    static json_t json;
    static document_t document = {.console_id = "unknown"};

    video_init();
    printf(
        "nReader v" VERSION "\n"
        "\x1b[96m" "https://nreader.eu" "\x1b[0m" "\n"
        "\n"
        "Copyright (c) 2026 hediibl." "\n"
        "Licensed under the MIT License, see \"LICENSE\" for details." "\n"
        "\n"
    );
    CON_GetMetrics(&cols, &rows);
    consoleSetWindow(NULL, 1, 7, cols, rows - 7);

    if (platform_supported()) {

        u32 device_id;
        if (ES_GetDeviceID(&device_id) >= 0)
            snprintf(document.console_id, sizeof(document.console_id), "%08x", device_id);

        disable_ahbprot();
        
        extract();

        sleep(PAUSE_DELAY);
        printf("\x1b[2J\x1b[3J\x1b[H");

        if (transform(&json)) {
            document.data = json.text;
            document.size = json.length;
            load(&document);
        }
        json_free(&json);

    } else {

        printf(
            "It looks like you're running nReader on an unsupported platform, either:" "\n"
            "- Wii U's vWii, which may be supported in the future;" "\n"
            "- Dolphin Emulator, which won't ever be supported." "\n"
            "\n"
            "If you would like to help on supporting new platforms, or in the" "\n"
            "very unlikely case your console would display this message while not" "\n"
            "being listed above, feel free to reach out to me via our website." "\n"
        );
        sleep(EXIT_DELAY);

    }

    printf("\nThis program will exit in %d seconds.\n", EXIT_DELAY);
    sleep(EXIT_DELAY);
    video_shutdown();
}
