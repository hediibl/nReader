#include "seeprom.h"

#include <unistd.h>

#include <gctypes.h>

#define GPIO_OUT        (*(vu32 *)0xCD8000E0)
#define GPIO_IN         (*(vu32 *)0xCD8000E8)

#define SEEPROM_CS      0x0400
#define SEEPROM_CLOCK   0x0800
#define SEEPROM_MOSI    0x1000
#define SEEPROM_MISO    0x2000

#define SEEPROM_READ    0x600
#define SEEPROM_DELAY   5

static void seeprom_clock(void) {
    GPIO_OUT |= SEEPROM_CLOCK;
    usleep(SEEPROM_DELAY);
    GPIO_OUT &= ~SEEPROM_CLOCK;
    usleep(SEEPROM_DELAY);
}

static void seeprom_send(u32 value, u32 bits) {
    while (bits--) {
        if (value >> bits & 1)
            GPIO_OUT |= SEEPROM_MOSI;
        else
            GPIO_OUT &= ~SEEPROM_MOSI;
        usleep(SEEPROM_DELAY);
        seeprom_clock();
    }
}

static u16 seeprom_receive(void) {
    u16 value = 0;
    for (u32 i = 0; i < 16; i++) {
        seeprom_clock();
        value = value << 1 | !!(GPIO_IN & SEEPROM_MISO);
    }
    return value;
}

void seeprom_read(seeprom_t *seeprom) {
    GPIO_OUT &= ~(SEEPROM_CLOCK | SEEPROM_CS);
    usleep(SEEPROM_DELAY);
    for (u32 i = 0; i < 128; i++) {
        GPIO_OUT |= SEEPROM_CS;
        usleep(SEEPROM_DELAY);
        seeprom_send(SEEPROM_READ | i, 11);
        seeprom -> data[i] = seeprom_receive();
        GPIO_OUT &= ~SEEPROM_CS;
        usleep(SEEPROM_DELAY);
    }
}
