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

static void write_value(uint8_t **program, unsigned address, uint8_t value) {
    const uint8_t code[] = {0xa9, value, 0x8d, (uint8_t)address, (uint8_t)(address >> 8)};
    memcpy(*program, code, sizeof(code));
    *program += sizeof(code);
}

static void test_joystick_ports(void) {
    uint8_t rom[vcsCartSize] = {0};
    uint8_t *program = rom;
    // Copy a RAM flag to VBLANK, then sample the direction and trigger registers.
    const uint8_t latch[] = {0xa5, 0x83, 0x85, 0x01};
    memcpy(program, latch, sizeof(latch));
    program += sizeof(latch);
    read_into(&program, 0x0280, 0x80); // SWCHA
    read_into(&program, 0x000c, 0x81); // INPT4, left fire
    read_into(&program, 0x000d, 0x82); // INPT5, right fire
    const unsigned loop = (unsigned)(program - rom);
    finish_program(rom, program, sizeof(rom));
    rom[loop + 1] = 0; // Repeat the register reads.

    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsFlat4K);
    vcsRunCycles(&vcs, 0, 100);
    require(vcs.ram[0] == 0xff && (vcs.ram[1] & vcs.ram[2] & 0x80),
            "Both ports start neutral.");

    vcs.joystick2 = vcsDown | vcsLeft | vcsFire;
    vcsRunCycles(&vcs, vcsUp | vcsRight, 100);
    require(vcs.ram[0] == 0x69 && (vcs.ram[1] & 0x80) && !(vcs.ram[2] & 0x80),
            "Both direction nibbles and the right trigger read independently.");

    vcs.joystick2 = 0;
    vcsRunCycles(&vcs, vcsFire, 100);
    require(vcs.ram[0] == 0xff && !(vcs.ram[1] & 0x80) && (vcs.ram[2] & 0x80),
            "Left fire leaves the right trigger released.");

    vcs.ram[3] = 0x40;
    vcs.joystick2 = vcsFire;
    vcsRunCycles(&vcs, 0, 100);
    vcs.joystick2 = 0;
    vcsRunCycles(&vcs, 0, 100);
    require((vcs.ram[1] & 0x80) && !(vcs.ram[2] & 0x80),
            "Right fire latches without latching left fire.");
    vcsRunCycles(&vcs, vcsFire, 100);
    vcsRunCycles(&vcs, 0, 100);
    require(!((vcs.ram[1] | vcs.ram[2]) & 0x80), "Each trigger can latch independently.");
    vcs.ram[3] = 0;
    vcsRunCycles(&vcs, 0, 100);
    require((vcs.ram[1] & vcs.ram[2] & 0x80) != 0, "Clearing VBLANK latch mode releases both triggers.");
    puts("PASS: both joystick direction nibbles and independent trigger latches");
}

static void test_driving_controllers(void) {
    uint8_t rom[vcsCartSize] = {0};
    uint8_t *program = rom;
    read_into(&program, 0x0280, 0x80); // SWCHA
    read_into(&program, 0x000c, 0x81); // INPT4, left accelerator
    read_into(&program, 0x000d, 0x82); // INPT5, right accelerator
    finish_program(rom, program, sizeof(rom));
    program[1] = 0; // Repeat the register reads.

    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsFlat4K);
    vcs.drivingControllers = true;
    vcsRunCycles(&vcs, 0, 100);
    require(vcs.ram[0] == 0xff, "Both encoders start at phase 11.");

    vcs.joystick2 = vcsLeft | vcsFire;
    vcsUpdateDriving(&vcs, vcsRight);
    vcsRunCycles(&vcs, vcsRight, 100);
    require(vcs.ram[0] == 0xde && (vcs.ram[1] & 0x80) && !(vcs.ram[2] & 0x80),
            "Clockwise and counterclockwise emit adjacent, independent phases and right fire.");

    for (unsigned hostFrame = 0; hostFrame < 3; ++hostFrame)
        vcsUpdateDriving(&vcs, vcsRight);
    vcsRunCycles(&vcs, vcsRight, 100);
    require(vcs.ram[0] == 0xde, "A held turn keeps each phase readable for four host frames.");

    vcsUpdateDriving(&vcs, vcsRight);
    vcsRunCycles(&vcs, vcsRight, 100);
    require(vcs.ram[0] == 0xcc, "Both encoders advance to phase 00.");

    vcs.joystick2 = 0;
    vcsUpdateDriving(&vcs, vcsLeft);
    vcsRunCycles(&vcs, vcsLeft | vcsFire, 100);
    require(vcs.ram[0] == 0xdc && !(vcs.ram[1] & 0x80) && (vcs.ram[2] & 0x80),
            "An immediate reversal steps back while the other encoder holds and right fire releases.");

    vcsUpdateDriving(&vcs, vcsRight | vcsLeft);
    vcsRunCycles(&vcs, 0, 100);
    require(vcs.ram[0] == 0xdc, "Opposing turns cancel without recentering either encoder.");
    puts("PASS: independent driving encoders, quadrature step order, reversal, hold and acceleration");
}

static void test_mapper(unsigned count, unsigned hotspot, unsigned startup, VcsMapper mapper, const char *name) {
    uint8_t rom[vcsMaxCartSize] = {0};
    uint8_t *program = rom + 0x300;
    read_into(&program, 0xf500, 0x80);
    for (unsigned bank = 0; bank < count; ++bank) {
        read_into(&program, 0xf000 | (hotspot + bank), (uint8_t)(0x81 + bank));
        read_into(&program, 0xf500, (uint8_t)(0x91 + bank));
    }
    for (unsigned bank = 0; bank < count; ++bank) {
        const uint8_t select[] = {0x8d, (uint8_t)(hotspot + bank), 0x1f};  // STA mirrors the $FFxx hotspot.
        memcpy(program, select, sizeof(select));
        program += sizeof(select);
        read_into(&program, 0xf500, (uint8_t)(0xa1 + bank));
    }
    finish_program(rom, program, vcsCartSize);
    rom[vcsCartSize - 3] = 0xf3;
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
    require(vcsMapperSize(mapper) == count * vcsCartSize, "Mapper requires the correct size.");
    require(vcsValidResetVector(rom, mapper), "Reset vector comes from the mapper's startup bank.");
    vcsResetCart(&vcs, rom, mapper);
    require(vcs.bank == startup, "Reset selects the startup bank.");
    vcsFrame(&vcs, 0);
    require(vcs.ram[0] == 0xa0 + startup, "CPU fetches from the startup bank.");
    for (unsigned bank = 0; bank < count; ++bank) {
        require(vcs.ram[1 + bank] == 0xb0 + bank, "Hotspot read returns data from the newly selected bank.");
        require(vcs.ram[17 + bank] == 0xa0 + bank, "Reads can reach every bank.");
        require(vcs.ram[33 + bank] == 0xa0 + bank, "Writes can reach every bank via mirrored addresses.");
    }
    vcsResetCart(&vcs, rom, mapper);
    require(vcs.bank == startup, "Reset restores the startup bank after switching.");
    printf("PASS: %s startup and all read/write hotspots\n", name);
}

static void test_cart_ram(VcsMapper mapper, unsigned ramSize, unsigned hotspot) {
    uint8_t rom[vcsMaxCartSize] = {0};
    uint8_t *program = rom + 0x300;
    const uint8_t write[] = {0xa9, 0x5a, 0x8d, 0x04, 0xf0}; // LDA #$5A; STA $F004
    memcpy(program, write, sizeof(write));
    program += sizeof(write);
    read_into(&program, 0xf000 + ramSize + 4, 0x80);
    read_into(&program, hotspot, 0x81); // Select bank zero via its hotspot.
    read_into(&program, 0xf000 + ramSize + 4, 0x82);
    finish_program(rom, program, vcsCartSize);
    rom[vcsCartSize - 3] = 0xf3;
    for (size_t bank = vcsCartSize; bank < vcsMapperSize(mapper); bank += vcsCartSize)
        memcpy(rom + bank, rom, vcsCartSize);
    if (mapper == vcsEFSC) {
        memcpy(rom + vcsMapperSize(mapper) - 8, "EFSC", 4);
        require(vcsDetectMapper(rom, vcsMapperSize(mapper)) == vcsEFSC, "An EFSC tag selects EF with RAM.");
    } else {
        require(vcsDetectMapper(rom, vcsMapperSize(mapper)) == mapper, "The cartridge mapper is detected.");
    }
    Vcs vcs;
    vcsResetCart(&vcs, rom, mapper);
    vcsFrame(&vcs, 0);
    require(vcs.ram[0] == 0x5a && vcs.ram[2] == 0x5a && vcs.bank == 0,
            "Separate RAM read and write ports access the same RAM across bank changes.");
}

static void test_e0(void) {
    uint8_t rom[8192] = {0};
    uint8_t *fixed = rom + 7 * 1024;
    uint8_t *program = fixed;
    read_into(&program, 0xf100, 0x80);
    read_into(&program, 0xffe1, 0x81); // Window 0 selects page 1.
    read_into(&program, 0xf100, 0x82);
    read_into(&program, 0xffea, 0x83); // Window 1 selects page 2.
    read_into(&program, 0xf500, 0x84);
    read_into(&program, 0xfff3, 0x85); // Window 2 selects page 3.
    read_into(&program, 0xf900, 0x86);
    const unsigned end = (unsigned)(program - fixed);
    program[0] = 0x4c;
    program[1] = (uint8_t)end;
    program[2] = 0xfc;
    rom[8192 - 3] = 0xfc;
    for (unsigned bank = 0; bank < 7; ++bank)
        rom[bank * 1024 + 0x100] = (uint8_t)(0x30 + bank);
    Vcs vcs;
    require(vcsDetectMapper(rom, sizeof(rom)) == vcsE0, "An 8 KiB image using all three E0 windows is detected.");
    require(vcsValidResetVector(rom, vcsE0), "E0 validates reset in the fixed last window.");
    vcsResetCart(&vcs, rom, vcsE0);
    vcsFrame(&vcs, 0);
    require(vcs.ram[0] == 0x34 && vcs.ram[2] == 0x31 && vcs.ram[4] == 0x32 && vcs.ram[6] == 0x33,
            "E0 changes each window independently while executing in the fixed last window.");
    puts("PASS: E0 fixed reset and three independent read hotspots");
}

static void test_fe(void) {
    uint8_t rom[8192] = {0};
    uint8_t *program = rom;
    const uint8_t selectBank1[] = {0xa9, 0x57, 0x8d, 0xfe, 0x01, 0xca};
    memcpy(program, selectBank1, sizeof(selectBank1));
    program += sizeof(selectBank1);
    read_into(&program, 0xf500, 0x80);
    const uint8_t selectBank0[] = {0x8d, 0xfe, 0x01, 0xea};
    memcpy(program, selectBank0, sizeof(selectBank0));
    program += sizeof(selectBank0);
    read_into(&program, 0xf500, 0x81);
    finish_program(rom, program, vcsCartSize);
    memcpy(rom + vcsCartSize, rom, vcsCartSize);
    rom[0x500] = 0xda;
    rom[vcsCartSize + 0x500] = 0xbd;
    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsFE);
    vcsFrame(&vcs, 0);
    require(vcs.ram[0] == 0xbd && vcs.ram[1] == 0xda && vcs.bank == 0,
            "FE switches the bank using the bus data after the stack access.");
    puts("PASS: FE uses the following CPU bus cycle to select the bank");
}

static void test_fe_detection(void) {
    enum { entry = 0xa0 };
    uint8_t rom[2 * vcsCartSize] = {0};
    const uint8_t program[] = {
        0xa2, 0xff, 0x9a,  // Start with the stack at $01FF.
        0x20, 0x60, 0xf0,  // Call in bank 0.
        0x20, 0x10, 0xd0,  // Call through the bank 1 mirror.
        0x20, 0x20, 0xd0,
    };
    memcpy(rom + entry, program, sizeof(program));
    finish_program(rom, rom + entry + sizeof(program), vcsCartSize);
    // The reset stack reads reach $01FE. D5 of the following vector byte
    // keeps this fixture in bank 0 before the program makes its first call.
    rom[vcsCartSize - 4] = entry;
    rom[0x60] = 0x60;  // RTS.
    uint8_t *bank1 = rom + vcsCartSize;
    const uint8_t first[] = {0x20, 0x30, 0xd0, 0x85, 0x80, 0x60};
    const uint8_t second[] = {0x20, 0x40, 0xd0, 0x85, 0x81, 0x60};
    const uint8_t firstValue[] = {0xa9, 0x5a, 0x60};
    const uint8_t secondValue[] = {0xa9, 0xa5, 0x60};
    memcpy(bank1 + 0x10, first, sizeof(first));
    memcpy(bank1 + 0x20, second, sizeof(second));
    memcpy(bank1 + 0x30, firstValue, sizeof(firstValue));
    memcpy(bank1 + 0x40, secondValue, sizeof(secondValue));

    const VcsMapper mapper = vcsDetectMapper(rom, sizeof(rom));
    require(mapper == vcsFE, "FE is detected from mirrored calls in both banks.");
    Vcs vcs;
    vcsResetCart(&vcs, rom, mapper);
    vcsRunCycles(&vcs, 0, 200);
    require(vcs.ram[0] == 0x5a && vcs.ram[1] == 0xa5 && vcs.bank == 0,
            "Detected FE executes the mirrored bank calls and returns to bank 0.");

    const uint8_t f8Hotspots[] = {0xad, 0xf8, 0xff, 0x8d, 0xf9, 0x1f};
    memcpy(rom + 0x100, f8Hotspots, sizeof(f8Hotspots));
    require(vcsDetectMapper(rom, sizeof(rom)) == vcsF8, "A pair of F8 hotspots takes precedence over FE call patterns.");
    puts("PASS: FE automatic detection, mirrored calls, and F8 fallback");
}

static void test_dpc_fetchers(void) {
    enum { displayStart = 2 * vcsCartSize, payloadSize = displayStart + 2048, maxSize = payloadSize + 256 };
    uint8_t rom[maxSize + 1] = {0};
    uint8_t *program = rom + 0x300;
    read_into(&program, 0xf500, 0x80);
    read_into(&program, 0x1ff8, 0x81);
    read_into(&program, 0xf500, 0x82);
    write_value(&program, 0xfff9, 0x00);
    read_into(&program, 0xf500, 0x83);
    read_into(&program, 0xf008, 0x84); // The reset counter is zero.
    read_into(&program, 0xf008, 0x85); // It wraps from $000 to $7FF.
    for (unsigned fetcher = 0; fetcher < 8; ++fetcher) {
        const uint8_t top = (uint8_t)(0xa0 + 8 * fetcher);
        const unsigned displayByte = payloadSize - 1 - (fetcher * 256 + top);
        const uint8_t slot = (uint8_t)(0x90 + 5 * fetcher);
        rom[displayByte] = (uint8_t)(0x40 + fetcher);
        rom[displayByte + 1] = (uint8_t)(0x60 + fetcher);
        rom[displayByte + 3] = 0xff;
        rom[displayByte + 4] = (uint8_t)(0x20 + fetcher);
        write_value(&program, 0xf040 + fetcher, top);
        write_value(&program, 0xf048 + fetcher, top - 2);
        write_value(&program, 0xf050 + fetcher, top);
        write_value(&program, 0xf058 + fetcher, (uint8_t)(0xe0 | fetcher));
        read_into(&program, 0xf008 + fetcher, slot);
        read_into(&program, 0xf010 + fetcher, slot + 1);
        read_into(&program, 0xf038 + fetcher, slot + 2);
        read_into(&program, 0xf010 + fetcher, slot + 3);
        read_into(&program, 0xf008 + fetcher, slot + 4);
    }
    read_into(&program, 0xf048, 0x86);
    write_value(&program, 0xfff8, 0);
    finish_program(rom, program, vcsCartSize);
    rom[vcsCartSize - 3] = 0xf3;
    memcpy(rom + vcsCartSize, rom, vcsCartSize);
    rom[vcsCartSize - 3] = 0;
    rom[0x500] = 0x92;
    rom[vcsCartSize + 0x500] = 0x91;
    rom[0xff8] = 0xa8;
    rom[vcsCartSize + 0x48] = 0xc7;
    rom[displayStart] = 0x66;
    rom[payloadSize - 1] = 0x77;
    memset(rom + payloadSize, 0xce, maxSize - payloadSize);

    require(vcsMapperSize(vcsDPC) == payloadSize &&
            vcsMapperAcceptsSize(vcsDPC, payloadSize) && vcsMapperAcceptsSize(vcsDPC, maxSize) &&
            !vcsMapperAcceptsSize(vcsDPC, payloadSize - 1) && !vcsMapperAcceptsSize(vcsDPC, maxSize + 1),
            "DPC accepts its graphics ROM and up to 256 trailing bytes.");
    require(vcsDetectMapper(rom, payloadSize + 19) == vcsDPC, "A DPC image is detected with trailing bytes.");
    require(vcsValidResetVector(rom, vcsDPC), "DPC validates the reset vector in the second program bank.");
    rom[displayStart - 3] = 0xe3;
    require(!vcsValidResetVector(rom, vcsDPC), "DPC rejects an invalid startup-bank reset address.");
    rom[displayStart - 3] = 0xf3;

    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsDPC);
    vcsRunCycles(&vcs, 0, 4000);
    require(vcs.ram[0] == 0x91 && vcs.ram[1] == 0xa8 && vcs.ram[2] == 0x92 && vcs.ram[3] == 0x91,
            "DPC starts in bank one and both read and write hotspots switch banks.");
    require(vcs.ram[4] == 0x77 && vcs.ram[5] == 0x66,
            "The DPC counter wraps within the display ROM and ignores trailing bytes.");
    require(vcs.ram[6] == 0xc7, "A read in the DPC write window returns the mapped ROM byte.");
    for (unsigned fetcher = 0; fetcher < 8; ++fetcher) {
        const uint8_t *result = vcs.ram + 0x10 + 5 * fetcher;
        require(result[0] == 0x40 + fetcher && result[1] == 0x60 + fetcher &&
                result[2] == 0 && result[3] == 0 && result[4] == 0x20 + fetcher,
                "Each 11-bit data fetcher decrements on reads and applies its top and bottom flag.");
    }
    require(vcs.bank == 0, "The last DPC write hotspot selected bank zero.");
    vcsResetCart(&vcs, rom, vcsDPC);
    require(vcs.bank == 1, "DPC reset returns to bank one.");
    puts("PASS: DPC program banks, display ROM boundaries, and eight gated data fetchers");
}

static void test_dpc_random(void) {
    uint8_t rom[2 * vcsCartSize + 2048] = {0};
    uint8_t *startup = rom + vcsCartSize + 0x300;
    startup[0] = 0x4c; // JMP $0080 so fetching opcodes cannot clock the cartridge RNG.
    startup[1] = 0x80;
    rom[2 * vcsCartSize - 3] = 0xf3;

    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsDPC);
    uint8_t *program = vcs.ram;
    for (unsigned run = 0; run < 2; ++run) {
        write_value(&program, 0xf070, 0);
        for (unsigned sample = 0; sample < 4; ++sample)
            read_into(&program, 0xf000 + sample, (uint8_t)(0xc0 + 4 * run + sample));
    }
    const uint8_t stop = (uint8_t)(0x80 + (program - vcs.ram));
    program[0] = 0x4c;
    program[1] = stop;
    vcsRunCycles(&vcs, 0, 200);
    const uint8_t expected[] = {3, 7, 15, 30};
    require(!memcmp(vcs.ram + 0x40, expected, sizeof(expected)) &&
            !memcmp(vcs.ram + 0x44, expected, sizeof(expected)),
            "The DPC random register advances from the same starting state after a reseed.");
    puts("PASS: DPC random sequence and reseed");
}

static void test_dpc_music(void) {
    uint8_t rom[2 * vcsCartSize + 2048] = {0};
    uint8_t *bank = rom + vcsCartSize;
    uint8_t *program = bank + 0x300;
    read_into(&program, 0xf004, 0x80);
    read_into(&program, 0xf009, 0x81);
    write_value(&program, 0xf045, 1);
    write_value(&program, 0xf04d, 0);
    write_value(&program, 0xf05d, 0x10);
    write_value(&program, 0xf055, 0);
    for (unsigned sample = 0; sample < 64; ++sample)
        read_into(&program, 0xf004, (uint8_t)(0xa0 + sample));
    for (unsigned fetcher = 5; fetcher < 8; ++fetcher) {
        write_value(&program, 0xf040 + fetcher, 0xff);
        write_value(&program, 0xf058 + fetcher, 0x10);
        write_value(&program, 0xf050 + fetcher, 0);
    }
    memset(program, 0xea, 40); // Run the oscillator for at least one tick.
    program += 40;
    read_into(&program, 0xf007, 0x82);
    for (unsigned fetcher = 5; fetcher < 8; ++fetcher) {
        write_value(&program, 0xf058 + fetcher, 0);
        read_into(&program, 0xf007, (uint8_t)(0x83 + fetcher - 5));
    }
    write_value(&program, 0xf047, 0);
    write_value(&program, 0xf05f, 0x10);
    write_value(&program, 0xf057, 0);
    for (unsigned sample = 0; sample < 8; ++sample)
        read_into(&program, 0xf00f, (uint8_t)(0x88 + sample));
    finish_program(bank, program, vcsCartSize);
    bank[vcsCartSize - 3] = 0xf3;
    rom[sizeof(rom) - 1] = 0x9a;

    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsDPC);
    vcsRunCycles(&vcs, 0, 1800);
    require(vcs.ram[0] == 0 && vcs.ram[1] == 0x9a, "DPC starts silent with cleared data-fetcher counters.");
    unsigned previousRise = 0;
    unsigned rises = 0;
    uint8_t previous = 0;
    for (unsigned sample = 0; sample < 64; ++sample) {
        const uint8_t level = vcs.ram[0x20 + sample];
        require(level == 0 || level == 4, "Fetcher 5 contributes its four-level amplitude.");
        if (sample && !previous && level) {
            if (rises)
                require(sample - previousRise >= 16 && sample - previousRise <= 18,
                        "A top count of one changes phase on the 20 kHz DPC oscillator.");
            previousRise = sample;
            ++rises;
        }
        previous = level;
    }
    require(rises >= 2, "The DPC oscillator continues to advance during CPU execution.");
    require(vcs.ram[2] == 15 && vcs.ram[3] == 11 && vcs.ram[4] == 6 && vcs.ram[5] == 0,
            "Oscillator fetchers mix with weights four, five, and six.");
    for (unsigned sample = 0; sample < 8; ++sample)
        require(vcs.ram[8 + sample] == 0x9a, "CPU reads do not decrement an oscillator-clocked fetcher.");
    vcsResetCart(&vcs, rom, vcsDPC);
    vcsRunCycles(&vcs, 0, 30);
    require(vcs.ram[0] == 0 && vcs.ram[1] == 0x9a, "Reset clears the previous DPC music and counter state.");
    puts("PASS: DPC oscillator rate, weighted amplitude, fetcher clock source, and reset");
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

static void test_1k_mirror(void) {
    enum { smallRomSize = 1024 };
    uint8_t rom[smallRomSize] = {0};
    uint8_t *program = rom;
    for (unsigned mirror = 0; mirror < 4; ++mirror)
        read_into(&program, 0xf220 + mirror * smallRomSize, (uint8_t)(0x80 + mirror));
    finish_program(rom, program, sizeof(rom));
    rom[sizeof(rom) - 3] = 0xfc; // Reset into the highest mirror of the program.
    rom[0x220] = 0x5a;

    const VcsMapper mapper = vcsDetectMapper(rom, sizeof(rom));
    require(mapper == vcsFlat1K && vcsMapperSize(mapper) == sizeof(rom),
            "A raw 1 KiB image is detected at its original size.");
    require(vcsValidResetVector(rom, mapper), "The 1 KiB vector is read from the end of the image.");
    Vcs vcs;
    vcsResetCart(&vcs, rom, mapper);
    vcsRunCycles(&vcs, 0, 100);
    for (unsigned mirror = 0; mirror < 4; ++mirror)
        require(vcs.ram[mirror] == 0x5a, "All four cartridge windows mirror the same 1 KiB image.");

    rom[sizeof(rom) - 3] = 0x00;
    require(!vcsValidResetVector(rom, mapper), "The 1 KiB mapper rejects a vector outside the cartridge.");
    puts("PASS: native 1 KiB ROM size, reset vector, and four mirrors");
}

static void test_tigervision_banks(unsigned bankCount) {
    enum { bankSize = 2048, markerOffset = 0x600, markerBase = 0xa0 };
    uint8_t rom[vcsMaxCartSize] = {0};
    const size_t size = bankCount * bankSize;
    uint8_t *fixed = rom + size - bankSize;
    uint8_t *program = fixed;
    for (unsigned bank = 0; bank < bankCount; ++bank)
        rom[bank * bankSize + markerOffset] = (uint8_t)(markerBase + bank);

    read_into(&program, 0xf600, 0x80);
    for (unsigned bank = 0; bank < bankCount; ++bank) {
        const uint8_t select[] = {0xa9, (uint8_t)bank, 0x85, 0x3f};
        memcpy(program, select, sizeof(select));
        program += sizeof(select);
        read_into(&program, 0xf600, (uint8_t)(0x81 + bank));
    }
    read_into(&program, 0xfe00, 0xc0);
    write_value(&program, 0x0009, 0x42); // COLUBK also selects bank 2.
    read_into(&program, 0xf600, 0xc1);
    write_value(&program, 0x007f, 0x00); // A TIA mirror outside the decoded range.
    read_into(&program, 0xf600, 0xc2);
    write_value(&program, 0xf03f, 0x00); // A cartridge write is outside the decoded range too.
    read_into(&program, 0xf600, 0xc3);
    read_into(&program, 0x003f, 0xc4); // The hotspot does not respond to a read.
    read_into(&program, 0xf600, 0xc5);
    write_value(&program, 0x003f, 0xff);
    read_into(&program, 0xf600, 0xc6);
    const unsigned end = 0xf800 + (unsigned)(program - fixed);
    program[0] = 0x4c;
    program[1] = (uint8_t)end;
    program[2] = (uint8_t)(end >> 8);
    rom[size - 4] = 0x00;
    rom[size - 3] = 0xf8;

    require(vcsDetectMapper(rom, size) == vcs3F && vcsValidCartImage(rom, size, vcs3F),
            "Detect Tigervision banking and use the fixed window's reset vector.");
    require(!vcsValidCartImage(rom, size - 1, vcs3F), "Reject a truncated 3F image.");
    Vcs vcs;
    vcsResetCartImage(&vcs, rom, size, vcs3F);
    vcsRunCycles(&vcs, 0, 900);
    require(vcs.ram[0] == markerBase, "3F starts in bank zero in the lower window.");
    for (unsigned bank = 0; bank < bankCount; ++bank)
        require(vcs.ram[bank + 1] == markerBase + bank, "3F can select every lower bank.");
    require(vcs.ram[0x40] == markerBase + bankCount - 1, "The upper window stays fixed on the last bank.");
    require(vcs.tia[0x09] == 0x42 && vcs.ram[0x41] == markerBase + 2,
            "TIA writes in the decoded range both update their register and select a bank.");
    require(vcs.ram[0x42] == markerBase + 2 && vcs.ram[0x43] == markerBase + 2 && vcs.ram[0x45] == markerBase + 2,
            "Reads and accesses outside the decoded write range leave the bank alone.");
    require(vcs.ram[0x46] == markerBase + bankCount - 1, "The installed bank count masks the bank register.");
    printf("PASS: %u KiB Tigervision 3F detection, fixed window, TIA writes, and bank selection\n", (unsigned)(size / 1024));
}

static void test_e7_banks(unsigned bankCount, const uint8_t expected[7]) {
    enum { bankSize = 2048, markerOffset = 0x700, markerBase = 0x60 };
    uint8_t rom[8 * bankSize] = {0};
    const size_t size = bankCount * bankSize;
    uint8_t *fixed = rom + size - bankSize;
    uint8_t *program = fixed + 0x200;
    for (unsigned bank = 0; bank < bankCount; ++bank)
        rom[bank * bankSize + markerOffset] = (uint8_t)(markerBase + bank);

    read_into(&program, 0xf700, 0x80);
    write_value(&program, 0xffe5, 0); // Writes switch ROM banks just like reads.
    read_into(&program, 0xf700, 0x88);
    for (unsigned hotspot = 0; hotspot < 7; ++hotspot) {
        read_into(&program, 0xffe0 + hotspot, 0xb7);
        read_into(&program, 0xf700, (uint8_t)(0x81 + hotspot));
    }

    read_into(&program, 0xffe7, 0xb7); // Select 1 KiB RAM in the lower window.
    write_value(&program, 0xf012, 0x5a);
    read_into(&program, 0xf412, 0x90);
    write_value(&program, 0xf412, 0xee); // Read ports ignore writes.
    read_into(&program, 0xf412, 0x91);
    read_into(&program, 0xf013, 0x92); // The operand's high byte was last on the bus.
    read_into(&program, 0xf413, 0x93);

    for (unsigned bank = 0; bank < 4; ++bank) {
        read_into(&program, 0xffe8 + bank, 0xb7);
        write_value(&program, 0xf8ff, (uint8_t)(0x30 + bank));
    }
    for (unsigned bank = 0; bank < 4; ++bank) {
        write_value(&program, 0xffe8 + bank, 0);
        write_value(&program, 0xf9ff, 0xee);
        read_into(&program, 0xf9ff, (uint8_t)(0x98 + bank));
    }
    read_into(&program, 0xf862, 0x9c);
    read_into(&program, 0xf962, 0x9d);
    read_into(&program, 0xffe4, 0xb7); // Switch the lower window back to ROM.
    read_into(&program, 0xf9ff, 0x9e);
    read_into(&program, 0xffe7, 0xb7);
    read_into(&program, 0xf412, 0x9f);
    read_into(&program, 0xff00, 0xa0);

    const unsigned end = 0xf800 + (unsigned)(program - fixed);
    program[0] = 0x4c;
    program[1] = (uint8_t)end;
    program[2] = (uint8_t)(end >> 8);
    rom[size - 4] = 0x00;
    rom[size - 3] = 0xfa;

    require(vcsDetectMapper(rom, size) == vcsE7 && vcsValidCartImage(rom, size, vcsE7),
            "Detect E7 with the reset vector in the fixed ROM.");
    require(!vcsValidCartImage(rom, size - 1, vcsE7), "Reject a truncated E7 image.");
    Vcs vcs;
    vcsResetCartImage(&vcs, rom, size, vcsE7);
    vcsRunCycles(&vcs, 0, 800);
    require(vcs.ram[0] == markerBase && vcs.ram[8] == markerBase + expected[5],
            "E7 starts with lower ROM bank zero and responds to writes to the bank hotspot.");
    for (unsigned hotspot = 0; hotspot < 7; ++hotspot)
        require(vcs.ram[1 + hotspot] == markerBase + expected[hotspot],
                "Each E7 address selects the correct ROM bank for the image size.");
    require(vcs.ram[0x10] == 0x5a && vcs.ram[0x11] == 0x5a && vcs.ram[0x12] == 0xf0 && vcs.ram[0x13] == 0xf0,
            "E7 lower RAM honors the separate read and write ports and the open bus.");
    for (unsigned bank = 0; bank < 4; ++bank)
        require(vcs.ram[0x18 + bank] == 0x30 + bank, "Each bank of E7 upper RAM retains its own data.");
    require(vcs.ram[0x1c] == 0xf8 && vcs.ram[0x1d] == 0xf8, "E7 upper write-port reads store open bus data.");
    require(vcs.ram[0x1e] == 0x33 && vcs.ram[0x1f] == 0x5a && vcs.ram[0x20] == markerBase + bankCount - 1,
            "E7 keeps both RAM regions and the fixed ROM intact when the lower window switches.");
    printf("PASS: %u KiB E7 banking, fixed ROM, and both RAM windows\n", (unsigned)(size / 1024));
}

static void make_ar_header(uint8_t *block, unsigned entry, uint8_t config, uint8_t loadId,
                           const uint8_t *pages, uint8_t pageCount) {
    uint8_t *header = block + vcsArHeaderOffset;
    header[0] = (uint8_t)entry;
    header[1] = (uint8_t)(entry >> 8);
    header[2] = config;
    header[3] = pageCount;
    header[5] = loadId;
    header[4] = (uint8_t)(0x55 - header[0] - header[1] - config - pageCount - loadId);
    for (unsigned i = 0; i < pageCount; ++i) {
        unsigned sum = pages[i];
        for (unsigned n = 0; n < vcsArPageSize; ++n)
            sum += block[i * vcsArPageSize + n];
        header[vcsArPageMapOffset + i] = pages[i];
        header[vcsArPageChecksumOffset + i] = (uint8_t)(0x55 - sum);
    }
}

static void test_supercharger_load(void) {
    uint8_t image[2 * vcsArBlockSize] = {0};
    const uint8_t first[] = {
        0xad, 0x5a, 0xf0, // Latch $5A for a cartridge RAM write.
        0xea, 0xad, 0x81, 0xf1, 0x85, 0xa0, // Read the written value after five distinct accesses.
        0xa9, 9, 0x85, 0xfa, 0x4c, 0x00, 0xf8, // Request tape load 9 at the BIOS entry.
    };
    const uint8_t second[] = {
        0xa9, 0x71, 0x85, 0xa1, // The second load runs from the upper window with the BIOS unmapped.
        0xad, 0x74, 0xf1, 0x85, 0xa2, // Read a page retained from the first load.
        0x4c, 0x09, 0xf9,
    };
    uint8_t *later = image + vcsArBlockSize;
    memcpy(image, first, sizeof(first));
    image[vcsArPageSize + 0x74] = 0x33;
    memcpy(later, second, sizeof(second));
    make_ar_header(image, 0xf100, 0x06, 0, (const uint8_t[]){4, 6}, 2);
    make_ar_header(later, 0xf900, 0x18, 9, (const uint8_t[]){5}, 1);

    require(vcsDetectMapper(image, sizeof(image)) == vcsAR && vcsDetectMapper(later, vcsArBlockSize) == vcsAR &&
            vcsValidSuperchargerImage(image, sizeof(image)), "Recognize single- and multi-load Supercharger tapes.");
    require(!vcsValidSuperchargerImage(image, sizeof(image) - 1), "Reject a partial tape block.");
    later[3] ^= 1;
    require(!vcsValidSuperchargerImage(image, sizeof(image)), "Check page checksums in later blocks.");
    later[3] ^= 1;
    make_ar_header(later, 0xf900, 0x18, 9, (const uint8_t[]){7}, 1);
    require(!vcsValidSuperchargerImage(image, sizeof(image)), "Reject a page with a BIOS bank destination.");
    make_ar_header(later, 0xf900, 0x18, 9, (const uint8_t[]){5}, 1);

    Vcs vcs;
    vcsResetCartImage(&vcs, image, sizeof(image), vcsAR);
    vcsRunCycles(&vcs, 0, 120);
    require(!vcs.supercharger.loadFailed && vcs.supercharger.loadId == 9 && vcs.ram[0x20] == 0x5a &&
            vcs.ram[0x21] == 0x71 && vcs.ram[0x22] == 0x33,
            "Boot load zero, write cartridge RAM, then load the requested part while preserving untouched pages.");

    vcsResetCartImage(&vcs, image, vcsArBlockSize, vcsAR);
    vcsRunCycles(&vcs, 0, 120);
    require(vcs.supercharger.loadFailed && vcs.supercharger.loadId == 9 && vcs.ram[0x20] == 0x5a &&
            vcs.supercharger.ram[vcsArBankSize * 2 + 0x174] == 0x33,
            "An absent second load stops the machine and leaves the loaded pages intact.");

    vcsResetCartImage(&vcs, later, vcsArBlockSize, vcsAR);
    vcsRunCycles(&vcs, 0, 120);
    require(!vcs.supercharger.loadFailed && vcs.supercharger.loadId == 9 && vcs.ram[0x21] == 0x71 &&
            vcs.ram[0x22] == 0, "A standalone later part starts with clean cartridge RAM.");
    puts("PASS: Supercharger tape sizes, checksum validation, cold boot, and requested loads");
}

static void test_supercharger_bus(void) {
    VcsSupercharger ar = {0};
    static const uint8_t lower[] = {2, 0, 2, 0, 2, 1, 2, 1};
    static const uint8_t upper[] = {3, 3, 0, 2, 3, 3, 1, 2};
    for (unsigned mode = 0; mode < 8; ++mode) {
        const unsigned config = mode << 2;
        vcsSuperchargerAccess(&ar, 0x1000 | config);
        vcsSuperchargerAccess(&ar, 0x1ff8);
        require(ar.config == config && vcsSuperchargerBank(ar.config, 0x1000) == lower[mode] &&
                vcsSuperchargerBank(ar.config, 0x1800) == upper[mode], "Supercharger maps both windows.");
    }
    vcsSuperchargerAccess(&ar, 0x1006);
    vcsSuperchargerAccess(&ar, 0x1ff8);
    vcsSuperchargerAccess(&ar, 0x10a3);
    for (unsigned i = 0; i < 24; ++i)
        vcsSuperchargerAccess(&ar, 0x0080);
    for (unsigned i = 1; i < 4; ++i)
        vcsSuperchargerAccess(&ar, 0x0080 + i);
    vcsSuperchargerAccess(&ar, 0x1145);
    require(ar.ram[0x145] == 0xa3, "A held address does not advance the Supercharger write delay.");

    vcsSuperchargerAccess(&ar, 0x10b4);
    for (unsigned i = 0; i < 5; ++i)
        vcsSuperchargerAccess(&ar, 0x0080 + i);
    vcsSuperchargerAccess(&ar, 0x1146);
    require(ar.ram[0x146] == 0, "A pending write expires if the fifth access is outside cartridge RAM.");
    puts("PASS: Supercharger bank configurations, held addresses, and write delay");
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
    require(vcsFrame(&vcs, 0), "Raster diagnostic publishes a picture.");
    require(vcs.pictureHeight == 2, "The raster diagnostic captures its setup line and its test line.");
    const uint8_t *pixels = vcsPicture(&vcs) + vcsWidth;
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
    require(vcsFrame(&vcs, 0), "Score-priority diagnostic publishes a picture.");
    require(vcs.pictureHeight == 3, "The score diagnostic captures its setup line and both test lines.");
    const uint8_t *pixels = vcsPicture(&vcs) + vcsWidth;
    require(pixels[0] == 0x3e && pixels[80] == 0xae, "The score playfield takes priority over player 1.");
    require(pixels[vcsWidth] == 0x64 && pixels[vcsWidth + 80] == 0x64, "Playfield priority overrides score colors.");
    puts("PASS: score mode and priority select the correct colors");
}

static void test_hmove_blank_collisions(void) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t code[] = {
        0xa9, 0x84, 0x85, 0x09,    // Background color makes the blank bar visible.
        0xa9, 2, 0x85, 0x1d, 0x85, 0x1e, 0x85, 0x1f, // Both missiles and the ball at x=0.
        0x85, 0x02,                // Enter the test line with vertical blank still set.
        0xa9, 0, 0x85, 0x2c, 0x85, 0x01, 0x85, 0x2a, // Clear collisions, VBLANK off, HMOVE.
        0x85, 0x02,                // Finish the line before reading the collision latches.
        0xa5, 0x07, 0x85, 0x80,    // Missile 0 with missile 1.
        0xa5, 0x05, 0x85, 0x81,    // Missile 1 with the ball.
        0xa9, 2, 0x85, 0x00,
    };
    memcpy(rom, code, sizeof(code));
    finish_program(rom, rom + sizeof(code), sizeof(rom));
    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.hasSync = true;
    require(vcsFrame(&vcs, 0) && vcs.pictureHeight == 1, "The blanking collision diagnostic publishes one line.");
    const uint8_t *pixels = vcsPicture(&vcs);
    for (unsigned x = 0; x < 8; ++x)
        require(pixels[x] == 0, "The first eight pixels are still hidden by HMOVE.");
    require(pixels[8] == 0x84, "The background starts after the HMOVE bar.");
    require((vcs.ram[0] & 0x40) && (vcs.ram[1] & 0x40), "Hidden missile and ball overlaps latch collisions.");
    puts("PASS: HMOVE blanking hides pixels while retaining missile and ball collisions");
}

static void test_late_motion(void) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t setup[] = {
        0xa9, 0, 0x85, 0x01,      // VBLANK off.
        0xa9, 0x84, 0x85, 0x09,  // Background color.
        0xa9, 0x3e, 0x85, 0x06,  // Player color.
        0xa9, 0xff, 0x85, 0x1b,  // Solid player.
        0xa9, 0xe0, 0x85, 0x20,  // Six extra motion clocks.
        0x85, 0x02, 0x24, 0x80,  // WSYNC, then a three-cycle BIT.
    };
    memcpy(rom, setup, sizeof(setup));
    uint8_t *program = rom + sizeof(setup);
    memset(program, 0xea, 18);
    program += 18;
    *program++ = 0x85;
    *program++ = 0x10; // RESP0 at color clock 126.
    memset(program, 0xea, 14);
    program += 14;
    const uint8_t finish[] = {0x85, 0x2a, 0x85, 0x02, 0x85, 0x02, 0xa9, 2, 0x85, 0x00}; // HMOVE at 219.
    memcpy(program, finish, sizeof(finish));
    finish_program(rom, program + sizeof(finish), sizeof(rom));

    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.hasSync = true;
    require(vcsFrame(&vcs, 0) && vcs.pictureHeight == 3, "The late HMOVE diagnostic publishes three lines.");
    const uint8_t *pixels = vcsPicture(&vcs) + 2 * vcsWidth;
    require(pixels[0] == 0x84 && pixels[56] == 0x84 && pixels[57] == 0x3e &&
            pixels[64] == 0x3e && pixels[65] == 0x84,
            "Late HMOVE advances the player during the next HBLANK without extending that blank.");
    puts("PASS: late HMOVE carries six motion clocks into the next scanline");
}

static void test_hmove_at_line_start(void) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t setup[] = {
        0xa9, 0, 0x85, 0x01,      // VBLANK off.
        0xa9, 0x84, 0x85, 0x09,  // Background color.
        0xa9, 0x3e, 0x85, 0x06,  // Player color.
        0xa9, 0xff, 0x85, 0x1b,  // Solid player.
        0xa9, 0xd0, 0x85, 0x20,  // Five extra player clocks.
        0x85, 0x02,                // Start the positioning line.
    };
    memcpy(rom, setup, sizeof(setup));
    uint8_t *program = rom + sizeof(setup);
    memset(program, 0xea, 19);
    program += 19;
    *program++ = 0x85;
    *program++ = 0x10;  // RESP0 at color clock 123, positioning it at x=60.
    memset(program, 0xea, 15);
    program += 15;
    const uint8_t finish[] = {0x85, 0x2a, 0x85, 0x02, 0xa9, 2, 0x85, 0x00}; // HMOVE at 222.
    memcpy(program, finish, sizeof(finish));
    finish_program(rom, program + sizeof(finish), sizeof(rom));

    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.hasSync = true;
    require(vcsFrame(&vcs, 0) && vcs.pictureHeight == 3, "The line-start HMOVE diagnostic publishes three lines.");
    const uint8_t *pixels = vcsPicture(&vcs) + 2 * vcsWidth;
    require(pixels[0] == 0x84 && pixels[54] == 0x84 && pixels[55] == 0x3e &&
            pixels[62] == 0x3e && pixels[63] == 0x84,
            "HMOVE reaching clock zero moves the player five clocks left without a blanking bar.");
    puts("PASS: HMOVE at clock zero moves objects without extending blanking");
}

static void test_clear_during_hmove(void) {
    uint8_t rom[vcsCartSize] = {
        0xa9, 0x70, 0x85, 0x20,  // P0 would receive 15 extra clocks.
        0xa9, 0x80, 0x85, 0x21,  // P1 stops at the first clock.
        0x85, 0x02,              // Start a fresh line.
        0x85, 0x2a, 0x85, 0x2b,  // HMOVE, followed one store later by HMCLR.
    };
    finish_program(rom, rom + 14, sizeof(rom));
    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.position[0] = vcs.position[1] = 60;
    vcsRunCycles(&vcs, 0, 300);
    require(vcs.position[0] == 60, "HMCLR gives the moving player eight extra clocks.");
    require(vcs.position[1] == 68, "HMCLR leaves a player that has stopped alone.");
    puts("PASS: HMCLR updates a move in progress without restarting a stopped player");
}

static void test_player_reset_during_display(void) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t setup[] = {
        0xa9, 0, 0x85, 0x01,      // VBLANK off.
        0xa9, 0x84, 0x85, 0x09,  // Background color.
        0xa9, 0x3e, 0x85, 0x06,  // Player color.
        0xa9, 0xff, 0x85, 0x1b,  // Solid player.
        0xa9, 0x03, 0x85, 0x04,  // Three closely spaced copies.
        0x85, 0x02,
    };
    memcpy(rom, setup, sizeof(setup));
    uint8_t *program = rom + sizeof(setup);
    memset(program, 0xea, 19);
    program += 19;
    *program++ = 0x85;
    *program++ = 0x10; // RESP0 at x=55. The primary at x=60 has not decoded.
    memset(program, 0xea, 4);
    program += 4;
    const uint8_t finish[] = {
        0x85, 0x10,  // RESP0 at x=88, just after the third copy's decode.
        0x85, 0x02,
        0x85, 0x02,
        0xa9, 2, 0x85, 0x00,
    };
    memcpy(program, finish, sizeof(finish));
    finish_program(rom, program + sizeof(finish), sizeof(rom));

    Vcs vcs;
    vcsReset(&vcs, rom);
    vcs.hasSync = true;
    require(vcsFrame(&vcs, 0) && vcs.pictureHeight == 3, "The player reset diagnostic publishes three lines.");
    const uint8_t *pixels = vcsPicture(&vcs) + vcsWidth;
    for (int x = 55; x < 105; ++x) {
        const bool visible = (x >= 76 && x < 84) || (x >= 93 && x < 101);
        require(pixels[x] == (visible ? 0x3e : 0x84), "RESP skips an undecoded copy and delays a pending copy.");
    }
    require(pixels[vcsWidth + 93] == 0x3e, "The primary copy draws again on the next line.");
    puts("PASS: active-display player reset preserves a pending copy without starting an extra one");
}

static void test_power_on_timer(void) {
    uint8_t rom[vcsCartSize] = {0};
    const uint8_t code[] = {
        0xad, 0x85, 0x02,  // Read TIMINT before any timer write.
        0x10, 0xfb,        // Wait for bit 7 to signal underflow.
        0xad, 0x84, 0x02,  // Read INTIM in the underflow interval.
        0x85, 0x80,
    };
    memcpy(rom, code, sizeof(code));
    finish_program(rom, rom + sizeof(code), sizeof(rom));
    Vcs vcs;
    vcsReset(&vcs, rom);
    vcsFrame(&vcs, 0);
    require((vcs.ram[0] & 0x80) != 0, "A cartridge waiting for power-on timer underflow starts without a timer write.");
    puts("PASS: the RIOT timer is already counting at power-on");
}

static void test_brk_startup(VcsMapper mapper) {
    uint8_t rom[2 * vcsCartSize] = {0};
    const size_t size = vcsMapperSize(mapper);
    uint8_t *bank = rom + size - vcsCartSize;
    uint8_t *program = bank;
    write_value(&program, 0x80, 0x5a);
    finish_program(bank, program, vcsCartSize);
    bank[vcsCartSize - 3] = 0;
    require(!vcsValidResetVector(rom, mapper), "A zero reset vector also requires a cartridge BRK vector.");

    bank[vcsCartSize - 1] = 0xf0;
    require(vcsValidResetVector(rom, mapper), "A zero reset vector can start a cartridge through BRK.");
    Vcs vcs;
    vcsResetCart(&vcs, rom, mapper);
    vcsRunCycles(&vcs, 0, 100);
    require(vcs.ram[0] == 0x5a, "The CPU executes the cartridge's BRK handler after reset.");

    bank[vcsCartSize - 4] = 0x80;
    require(!vcsValidResetVector(rom, mapper), "A reset to another non-cartridge address is invalid.");
}

static void test_ua(void) {
    uint8_t rom[2 * vcsCartSize] = {0};
    uint8_t *program = rom;
    read_into(&program, 0xf300, 0x80);
    write_value(&program, 0x0ac0, 0x42); // Mirrored bank 1 hotspot and RIOT port A.
    read_into(&program, 0xf300, 0x81);
    read_into(&program, 0xfff8, 0x82); // Ordinary ROM on UA.
    read_into(&program, 0xf300, 0x83);
    read_into(&program, 0x0f20, 0x84); // Mirrored bank 0 hotspot and TIA collision read.
    read_into(&program, 0xf300, 0x85);
    finish_program(rom, program, vcsCartSize);
    memcpy(rom + vcsCartSize, rom, vcsCartSize);
    rom[0x300] = 0xa0;
    rom[vcsCartSize + 0x300] = 0xa1;
    rom[vcsCartSize + 0xff8] = 0x77;

    Vcs vcs;
    require(vcsValidResetVector(rom, vcsUA), "UA uses the reset vector in bank 0.");
    vcsResetCart(&vcs, rom, vcsUA);
    vcs.collisions[0] = 0x80;
    vcsRunCycles(&vcs, 0, 165);
    require(vcs.ram[0] == 0xa0 && vcs.ram[1] == 0xa1 && vcs.ram[5] == 0xa0,
            "UA selects each ROM bank through the mirrored console address.");
    require(vcs.ram[2] == 0x77 && vcs.ram[3] == 0xa1, "The F8 hotspot is ordinary ROM on UA.");
    require(vcs.riotPort[0] == 0x42 && (vcs.ram[4] & 0xc0) == 0x80,
            "UA hotspot accesses still reach the RIOT and TIA.");
    puts("PASS: UA startup, mirrored read and write hotspots, and console bus forwarding");
}

static void test_f0(void) {
    uint8_t rom[vcsMaxCartSize] = {0};
    uint8_t *program = rom;
    read_into(&program, 0xf300, 0x80);
    for (unsigned step = 1; step <= 16; ++step) {
        if (step & 1)
            read_into(&program, 0xfff0, 0xa0 + step);
        else
            write_value(&program, 0xdff0, 0);
        read_into(&program, 0xf300, 0x80 + step);
    }
    read_into(&program, 0xfff1, 0x91);
    read_into(&program, 0xf300, 0x92);
    finish_program(rom, program, vcsCartSize);
    for (unsigned bank = 0; bank < 16; ++bank) {
        uint8_t *code = rom + bank * vcsCartSize;
        if (bank != 0)
            memcpy(code, rom, vcsCartSize);
        code[0x300] = (uint8_t)(0x40 + bank);
        code[0xff0] = (uint8_t)(0x60 + bank);
        code[0xff1] = (uint8_t)(0x80 + bank);
    }
    require(vcsValidResetVector(rom, vcsF0), "F0 validates the bank 0 reset vector.");
    Vcs vcs;
    vcsResetCart(&vcs, rom, vcsF0);
    vcsRunCycles(&vcs, 0, 370);
    for (unsigned step = 0; step <= 16; ++step) {
        require(vcs.ram[step] == 0x40 + (step & 15), "F0 advances through all 16 banks and wraps.");
        if (step & 1)
            require(vcs.ram[0x20 + step] == 0x60 + step, "An F0 hotspot read returns the new bank's byte.");
    }
    require(vcs.ram[0x11] == 0x80 && vcs.ram[0x12] == 0x40 && vcs.bank == 0,
            "The address next to the F0 hotspot leaves the bank untouched.");
    puts("PASS: F0 bank 0 startup, all 16 banks, mirrored writes, and wraparound");
}

int main(void) {
    test_joystick_ports();
    test_driving_controllers();
    test_mapper(2, 0xff8, 1, vcsF8, "F8");
    test_mapper(4, 0xff6, 0, vcsF6, "F6");
    test_mapper(8, 0xff4, 0, vcsF4, "F4");
    test_mapper(3, 0xff8, 2, vcsFA, "FA");
    test_mapper(16, 0xfe0, 1, vcsEF, "EF");
    test_cart_ram(vcsF8SC, 128, 0x1ff8);
    test_cart_ram(vcsF6SC, 128, 0x1ff6);
    test_cart_ram(vcsF4SC, 128, 0x1ff4);
    test_cart_ram(vcsFA, 256, 0x1ff8);
    test_cart_ram(vcsEFSC, 128, 0x1fe0);
    puts("PASS: Superchip and CBS cartridge RAM ports persist across bank switches");
    test_e0();
    test_fe();
    test_fe_detection();
    test_ua();
    test_f0();
    test_tigervision_banks(4);
    test_tigervision_banks(32);
    test_e7_banks(4, (const uint8_t[]){1, 1, 1, 1, 0, 1, 2});
    test_e7_banks(6, (const uint8_t[]){0, 1, 0, 1, 2, 3, 4});
    test_e7_banks(8, (const uint8_t[]){0, 1, 2, 3, 4, 5, 6});
    test_dpc_fetchers();
    test_dpc_random();
    test_dpc_music();
    test_supercharger_load();
    test_supercharger_bus();
    test_switches_and_mirror();
    test_1k_mirror();
    test_brk_startup(vcsFlat4K);
    test_brk_startup(vcsF8);
    puts("PASS: zero reset vectors on 4 KiB and F8 cartridges use a valid BRK vector");
    test_power_on_timer();
    raster_test(false);
    raster_test(true);
    test_score_priority();
    test_hmove_blank_collisions();
    test_late_motion();
    test_hmove_at_line_start();
    test_clear_during_hmove();
    test_player_reset_during_display();
    return EXIT_SUCCESS;
}
