#include "video.h"

#include <gccore.h>

#define FONT_WIDTH  8
#define FONT_HEIGHT 16

static void *xfb = NULL;
static GXRModeObj *rmode = NULL;

void video_init(void) {
    VIDEO_Init();
    rmode = VIDEO_GetPreferredMode(NULL);
    xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    VIDEO_ClearFrameBuffer(rmode, xfb, COLOR_BLACK);
    int w = ((rmode->fbWidth - 2 * ((rmode->fbWidth * 5) / 100)) / FONT_WIDTH) * FONT_WIDTH;
    int h = ((rmode->xfbHeight - 2 * ((rmode->xfbHeight * 10) / 100)) / FONT_HEIGHT) * FONT_HEIGHT;
    int x = (rmode->fbWidth - w) / 2;
    int y = (rmode->xfbHeight - h) / 2;
    CON_Init(xfb, x, y, x + w, y + h, rmode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(rmode);
    VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(false);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE)
        VIDEO_WaitVSync();
}

void video_shutdown(void) {
    VIDEO_SetBlack(true);
    VIDEO_Flush();
    VIDEO_WaitVSync();
}
