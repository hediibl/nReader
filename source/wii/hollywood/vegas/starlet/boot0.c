#include "boot0.h"

#include <string.h>

#include <gctypes.h>
#include <gcutil.h>
#include <ogc/machine/processor.h>
#include <ogc/sha.h>

#define SRAM_PROTECTION         (*(vu32 *)0xCD800060)
#define SRAM_PROTECTION_PPC     0x00000008
#define SRAM_PROTECTION_SWAP    0x00000020

#define BOOT0_CONTROL           (*(vu32 *)0xCD80018C)
#define BOOT0_CONTROL_HIDE      0x00001000

#define BOOT0_ROM               ((vu32 *)0xCD400000)
#define BOOT0_SIZE              0x2000
#define BOOT0_WORDS             (BOOT0_SIZE / sizeof(u32))

static u32 rom[BOOT0_WORDS] ATTRIBUTE_ALIGN(64);

static void rom_copy(void) {
    u32 level;
    _CPU_ISR_Disable(level);

    u32 protection = SRAM_PROTECTION;
    u32 control = BOOT0_CONTROL;
    SRAM_PROTECTION = protection | SRAM_PROTECTION_PPC | SRAM_PROTECTION_SWAP;
    (void)SRAM_PROTECTION;
    BOOT0_CONTROL = control & ~BOOT0_CONTROL_HIDE;
    (void)BOOT0_CONTROL;

    for (u32 i = 0; i < BOOT0_WORDS; i++)
        rom[i] = BOOT0_ROM[i];

    BOOT0_CONTROL = control;
    (void)BOOT0_CONTROL;
    SRAM_PROTECTION = protection;
    (void)SRAM_PROTECTION;

    _CPU_ISR_Restore(level);
}

static s32 rom_hash(u8 *hash) {
    static u8 digest[32] ATTRIBUTE_ALIGN(32);
    s32 result = SHA_Init();
    if (result < 0)
        return result;
    result = SHA_Calculate(rom, BOOT0_SIZE, digest);
    if (result >= 0)
        memcpy(hash, digest, 20);
    SHA_Close();
    return result;
}

s32 boot0_read(boot0_t *boot0) {
    memset(boot0, 0, sizeof(*boot0));
    rom_copy();
    boot0 -> version = rom[BOOT0_WORDS - 1];
    return rom_hash(boot0 -> hash);
}
