#include "Vcs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void require(bool pass, const char *message) {
    if (!pass) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void finish_program(uint8_t *rom, uint8_t *end, unsigned size) {
    const unsigned offset = (unsigned)(end - rom);
    end[0] = 0x4c;
    end[1] = (uint8_t)offset;
    end[2] = (uint8_t)(0xf0 | (offset >> 8));
    rom[size - 4] = 0x00;
    rom[size - 3] = 0xf0;
}

static void read_into(uint8_t **program, unsigned address, uint8_t slot) {
    const uint8_t code[] = {0xad, (uint8_t)address, (uint8_t)(address >> 8), 0x85, slot};
    memcpy(*program, code, sizeof(code));
    *program += sizeof(code);
}

static void test_mapper(unsigned count, unsigned hotspot, unsigned startup, VcsMapper mapper, const char *name) {
    uint8_t rom[vcsMaxCartSize] = {0};
    uint8_t *program = rom;
    read_into(&program, 0xf500, 0x80);
    for (unsigned bank = 0; bank < count; ++bank) {
        read_into(&program, 0xf000 | (hotspot + bank), (uint8_t)(0x81 + bank));
        read_into(&program, 0xf500, (uint8_t)(0x89 + bank));
    }
    for (unsigned bank = 0; bank < count; ++bank) {
        const uint8_t select[] = {0x8d, (uint8_t)(hotspot + bank), 0x1f};  // STA mirrors the $FFxx hotspot.
        memcpy(program, select, sizeof(select));
        program += sizeof(select);
        read_into(&program, 0xf500, (uint8_t)(0x91 + bank));
    }
    finish_program(rom, program, vcsCartSize);
    for (unsigned bank = 1; bank < count; ++bank)
        memcpy(rom + bank * vcsCartSize, rom, vcsCartSize);
    for (unsigned bank = 0; bank < count; ++bank) {
        rom[bank * vcsCartSize + 0x500] = (uint8_t)(0xa0 + bank);
        rom[bank * vcsCartSize + hotspot + bank] = (uint8_t)(0xb0 + bank);
    }
    for (unsigned bank = 0; bank < count; ++bank)
        if (bank != startup)
            rom[bank * vcsCartSize + 0xffd] = 0;

    Vcs vcs;
    require(vcsMapperForSize(count * vcsCartSize) == mapper, "Size identifies the standard mapper.");
    require(vcsValidResetVector(rom, mapper), "Reset vector comes from the mapper's startup bank.");
    vcsResetCart(&vcs, rom, mapper);
    require(vcs.bank == startup, "Reset selects the startup bank.");
    vcsFrame(&vcs, 0);
    require(vcs.ram[0] == 0xa0 + startup, "CPU fetches from the startup bank.");
    for (unsigned bank = 0; bank < count; ++bank) {
        require(vcs.ram[1 + bank] == 0xb0 + bank, "Hotspot read returns data from the newly selected bank.");
        require(vcs.ram[9 + bank] == 0xa0 + bank, "Reads can reach every bank.");
        require(vcs.ram[17 + bank] == 0xa0 + bank, "Writes can reach every bank via mirrored addresses.");
    }
    vcsResetCart(&vcs, rom, mapper);
    require(vcs.bank == startup, "Reset restores the startup bank after switching.");
    printf("PASS: %s startup and all read/write hotspots\n", name);
}

static void test_switches_and_mirror(void) {
    uint8_t rom[2048] = {0};
    uint8_t *program = rom;
    read_into(&program, 0x0282, 0x80);
    read_into(&program, 0xf500, 0x81);
    read_into(&program, 0xfd00, 0x82);
    finish_program(rom, program, sizeof(rom));
    rom[0x500] = 0x5a;
    Vcs vcs;
    require(vcsValidResetVector(rom, vcsFlat2K), "Reset validates the 2 KiB vector.");
    vcsResetCart(&vcs, rom, vcsFlat2K);
    vcsFrame(&vcs, 0);
    require(vcs.ram[0] == 0x3f, "Console boots in color with both switches on B.");
    require(vcs.ram[1] == 0x5a && vcs.ram[2] == 0x5a, "The two 2 KiB halves mirror without copying.");

    vcsResetCart(&vcs, rom, vcsFlat2K);
    vcs.consoleSwitches = vcsLeftExpert;
    vcsFrame(&vcs, vcsSelect);
    require(vcs.ram[0] == 0x75, "B/W, left difficulty A, and active-low Select reach SWCHB.");
    vcsResetCart(&vcs, rom, vcsFlat2K);
    vcs.consoleSwitches = vcsColor | vcsRightExpert;
    vcsFrame(&vcs, vcsConsoleReset);
    require(vcs.ram[0] == 0xbe, "Right difficulty A and active-low Reset reach SWCHB.");
    puts("PASS: console switches and both 2 KiB mirrors");
}

static void raster_test(bool motion) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t setup[] = {
        0xa9, 0x00, 0x85, 0x01,  // VBLANK off.
        0xa9, 0x84, 0x85, 0x09,  // Background color.
        0xa9, 0x3e, 0x85, 0x08, 0x85, 0x06,  // Playfield and player colors.
        0xa9, 0xff, 0x85, 0x1b,  // Fill the first player for the motion case.
        0xa9, 0x80, 0x85, 0x20,  // Move the player 8 clocks right.
        0xa9, 0xff, 0x85, 0x02,  // WSYNC into the visible line.
    };
    memcpy(rom, setup, sizeof(setup));
    uint8_t *program = rom + sizeof(setup);
    if (motion) {
        const uint8_t strobes[] = {0x85, 0x10, 0x85, 0x2a};  // RESP0 and HMOVE, both in HBLANK.
        memcpy(program, strobes, sizeof(strobes));
        program += sizeof(strobes);
    } else {
        *program++ = 0x24;  // BIT $80 adds one CPU cycle compared with a NOP.
        *program++ = 0x80;
        memset(program, 0xea, 15);
        program += 15;
        const uint8_t field[] = {0x85, 0x0e};  // Mid-scanline PF1 write.
        memcpy(program, field, sizeof(field));
        program += sizeof(field);
    }
    const uint8_t sync[] = {0x85, 0x02, 0xa9, 0x02, 0x85, 0x00};  // Finish this line, then publish the frame.
    memcpy(program, sync, sizeof(sync));
    finish_program(rom, program + sizeof(sync), sizeof(rom));

    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.hasSync = true;
    vcs.scanlines = 39;  // Position the synthetic reset just before the first visible line.
    require(vcsFrame(&vcs, 0), "Raster diagnostic publishes a picture.");
    const uint8_t *pixels = vcsPicture(&vcs);
    if (motion) {
        for (unsigned x = 0; x < 8; ++x)
            require(pixels[x] == 0, "An HBLANK HMOVE blanks the first eight clocks.");
        require(pixels[10] == 0x84 && pixels[11] == 0x3e && pixels[18] == 0x3e && pixels[19] == 0x84,
                "RESP0 and HMOVE position an eight-clock sprite.");
        puts("PASS: HMOVE blanking and 8-clock player shift");
    } else {
        require(pixels[43] == 0x84 && pixels[44] == 0x3e && pixels[47] == 0x3e && pixels[48] == 0x84,
                "A mid-line PF1 write takes effect on the next four-clock cell after its register delay.");
        puts("PASS: delayed PF1 and four-clock playfield cells");
    }
}

static void test_score_priority(void) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t code[] = {
        0xa9, 0, 0x85, 0x01,        // VBLANK off.
        0xa9, 0x3e, 0x85, 0x06,     // Color of player 0 and the left score field.
        0xa9, 0xae, 0x85, 0x07,     // Color of player 1 and the right score field.
        0xa9, 0x64, 0x85, 0x08,     // Normal playfield color.
        0xa9, 0xf0, 0x85, 0x0d,     // PF0 at X 0 and 80.
        0xa9, 0xff, 0x85, 0x1c,     // Player 1 overlaps the left field.
        0xa9, 2, 0x85, 0x0a,        // Score mode.
        0x85, 0x02, 0x85, 0x02,     // Show one line.
        0xa9, 6, 0x85, 0x0a,        // High-priority field suppresses score mode.
        0x85, 0x02, 0xa9, 2, 0x85, 0x00,
    };
    memcpy(rom, code, sizeof(code));
    finish_program(rom, rom + sizeof(code), sizeof(rom));
    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.hasSync = true;
    vcs.scanlines = 39;
    require(vcsFrame(&vcs, 0), "Score-priority diagnostic publishes a picture.");
    const uint8_t *pixels = vcsPicture(&vcs);
    require(pixels[0] == 0x3e && pixels[80] == 0xae, "The score playfield takes priority over player 1.");
    require(pixels[vcsWidth] == 0x64 && pixels[vcsWidth + 80] == 0x64, "Playfield priority overrides score colors.");
    puts("PASS: score mode and priority select the correct colors");
}

int main(void) {
    test_mapper(2, 0xff8, 1, vcsF8, "F8");
    test_mapper(4, 0xff6, 0, vcsF6, "F6");
    test_mapper(8, 0xff4, 0, vcsF4, "F4");
    test_switches_and_mirror();
    raster_test(false);
    raster_test(true);
    test_score_priority();
    return EXIT_SUCCESS;
}
