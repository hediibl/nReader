#include "boot1.h"

#include <string.h>
#include <unistd.h>

#include <gctypes.h>
#include <ogc/aes.h>
#include <ogc/cache.h>
#include <ogc/system.h>

#define NAND_CONTROL        (*(vu32 *)0xCD010000)
#define NAND_COLUMN         (*(vu32 *)0xCD010008)
#define NAND_PAGE           (*(vu32 *)0xCD01000C)
#define NAND_DATA           (*(vu32 *)0xCD010010)
#define NAND_SPARE          (*(vu32 *)0xCD010014)

#define MEMORY_FLUSH        (*(vu16 *)0xCD8B4228)
#define MEMORY_FLUSH_DONE   (*(vu16 *)0xCD8B422A)
#define MEMORY_FLUSH_NAND   0x0008

#define NAND_BUSY           0x80000000
#define NAND_ERROR          0x20000000
#define NAND_READ_ADDRESS   0x9F000000
#define NAND_READ_DATA      0x8030B840

#define NAND_TIMEOUT        1000
#define NAND_DELAY          10

#define ERROR_ECC           -114
#define ERROR_UNKNOWN       -117

#define PAGE_SIZE           0x800
#define SPARE_SIZE          0x80
#define SECTOR_SIZE         0x200

#define BOOT1_PAGES         47
#define BOOT1_SIZE          (BOOT1_PAGES * PAGE_SIZE)

static const u32 key[4] ATTRIBUTE_ALIGN(32) = {0x9258A752, 0x64960D82, 0x676F9044, 0x56882A73};

static u8 data[BOOT1_SIZE] ATTRIBUTE_ALIGN(64);
static u8 spare[SPARE_SIZE] ATTRIBUTE_ALIGN(128);

static s32 nand_command(u32 command) {
    NAND_CONTROL = command;
    for (u32 i = 0; i < NAND_TIMEOUT; i++) {
        u32 status = NAND_CONTROL;
        if (!(status & NAND_BUSY))
            return status & NAND_ERROR ? ERROR_UNKNOWN : 0;
        usleep(NAND_DELAY);
    }
    return ERROR_UNKNOWN;
}

static void nand_flush(void) {
    MEMORY_FLUSH = MEMORY_FLUSH_NAND;
    for (u32 i = 0; i < NAND_TIMEOUT && MEMORY_FLUSH_DONE != MEMORY_FLUSH_NAND; i++)
        usleep(NAND_DELAY);
    MEMORY_FLUSH = 0;
}

static s32 nand_correct(u8 *page) {
    const u32 *stored = (const u32 *)(spare + 0x30);
    const u32 *computed = (const u32 *)(spare + 0x40);

    for (u32 i = 0; i < PAGE_SIZE / SECTOR_SIZE; i++) {
        u32 difference = __builtin_bswap32(stored[i] ^ computed[i]);
        if (!(difference & (difference - 1)))
            continue;
        u32 even = difference & 0xFFF;
        u32 odd = difference >> 16;
        if ((even ^ odd) != 0xFFF)
            return ERROR_ECC;
        page[i * SECTOR_SIZE + (odd >> 3)] ^= 1 << (odd & 7);
    }
    return 0;
}

static s32 nand_read(u32 number, u8 *page) {
    memset(spare, 0, SPARE_SIZE / 2);
    memset(spare + SPARE_SIZE / 2, 0xFF, SPARE_SIZE / 2);
    DCFlushRange(page, PAGE_SIZE);
    DCFlushRange(spare, SPARE_SIZE);

    NAND_CONTROL = 0;
    NAND_COLUMN = 0;
    NAND_PAGE = number;
    s32 result = nand_command(NAND_READ_ADDRESS);
    if (result < 0)
        return result;
    NAND_DATA = MEM_VIRTUAL_TO_PHYSICAL(page);
    NAND_SPARE = MEM_VIRTUAL_TO_PHYSICAL(spare);
    result = nand_command(NAND_READ_DATA);
    if (result < 0)
        return result;
    nand_flush();

    DCInvalidateRange(page, PAGE_SIZE);
    DCInvalidateRange(spare, SPARE_SIZE);
    return nand_correct(page);
}

static s32 boot1_load(void) {
    for (u32 i = 0; i < BOOT1_PAGES; i++) {
        s32 result = nand_read(i, data + i * PAGE_SIZE);
        if (result < 0)
            return result;
    }
    return 0;
}

static s32 boot1_decrypt(void) {
    static u8 iv[32] ATTRIBUTE_ALIGN(32);
    memset(iv, 0, sizeof(iv));
    s32 result = AES_Init();
    if (result < 0)
        return result;
    result = AES_Decrypt(key, 16, iv, 16, data, data, BOOT1_SIZE);
    AES_Close();
    return result;
}

static u32 rotate(u32 value, u32 bits) {
    return value << bits | value >> (32 - bits);
}

static void sha1_update(u32 *state, const u8 *block) {
    u32 words[80];
    u32 a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];

    memcpy(words, block, 64);
    for (u32 i = 16; i < 80; i++)
        words[i] = rotate(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
    for (u32 i = 0; i < 80; i++) {
        u32 sum = rotate(a, 5) + e + words[i];
        if (i < 20)
            sum += ((b & c) | (~b & d)) + 0x5A827999;
        else if (i < 40)
            sum += (b ^ c ^ d) + 0x6ED9EBA1;
        else if (i < 60)
            sum += ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC;
        else
            sum += (b ^ c ^ d) + 0xCA62C1D6;
        e = d;
        d = c;
        c = rotate(b, 30);
        b = a;
        a = sum;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

static void boot1_hash(u8 *hash) {
    u32 state[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    for (u32 i = 0; i < BOOT1_SIZE; i += 64)
        sha1_update(state, data + i);
    memcpy(hash, state, 20);
}

s32 boot1_read(boot1_t *boot1) {
    memset(boot1, 0, sizeof(*boot1));
    s32 result = boot1_load();
    if (result >= 0)
        result = boot1_decrypt();
    if (result < 0)
        return result;
    boot1_hash(boot1 -> hash);
    return 0;
}