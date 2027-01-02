#include <stdio.h>
#include <stdlib.h>

#define CHIPS_IMPL
#include "chips/m6502.h"

// Original test cartridge: write $2A to RIOT RAM, read it back, write COLUBK.
static const uint8_t cart[4096] = {
    0xa9, 0x2a, 0x85, 0x80, 0xa5, 0x80, 0x85, 0x09, 0x4c, 0x08, 0xf0,
    [0xffc] = 0x00, [0xffd] = 0xf0,
};

int main(void) {
    m6502_t cpu;
    const m6502_desc_t config = {0};
    uint64_t pins = m6502_init(&cpu, &config);
    uint8_t riot[128] = {0};
    uint8_t background = 0;
    unsigned backgroundWrites = 0;

    for (unsigned cycle = 0; cycle < 128; ++cycle) {
        pins = m6502_tick(&cpu, pins);
        const uint16_t address = M6502_GET_ADDR(pins) & 0x1fff;
        const bool read = (pins & M6502_RW) != 0;
        if (address & 0x1000) {
            if (read) {
                M6502_SET_DATA(pins, cart[address & 0xfff]);
            }
        } else if ((address & 0x0280) == 0x0080) {
            if (read) {
                M6502_SET_DATA(pins, riot[address & 0x7f]);
            } else {
                riot[address & 0x7f] = M6502_GET_DATA(pins);
            }
        } else if (!read && (address & 0xbf) == 0x09) {
            background = M6502_GET_DATA(pins);
            ++backgroundWrites;
        }
    }

    if (backgroundWrites != 1 || riot[0] != 0x2a || background != riot[0]) {
        fputs("The cartridge did not complete its reset and mapped I/O test.\n", stderr);
        return EXIT_FAILURE;
    }
    puts("PASS: the C64 pilot's 6502 implementation booted a synthetic 4 KiB cartridge through the 6507 address mask.");
    puts("PASS: the guest wrote RIOT RAM and sent the expected byte to a mock TIA background register.");
    return EXIT_SUCCESS;
}
