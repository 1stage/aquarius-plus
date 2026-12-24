#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ChipsModel.h"

static c64_t c64;

static void load_rom(const char *name, uint8_t *bytes, size_t size) {
    FILE *file = fopen(name, "rb");
    if (!file || fread(bytes, 1, size, file) != size || fgetc(file) != EOF || ferror(file)) {
        fprintf(stderr, "Could not read %zu bytes from %s\n", size, name);
        exit(EXIT_FAILURE);
    }
    fclose(file);
}

static void run_frames(int count) {
    for (int i = 0; i < count; ++i) {
        c64_exec(&c64, 20000);
    }
}

static int has_screen_text(const char *text) {
    const size_t length = strlen(text);
    for (int row = 0; row < 25; ++row) {
        const uint8_t *line = c64.ram + 0x0400 + row * 40;
        size_t column = 0;
        for (; column < length; ++column) {
            const uint8_t expected = text[column] >= 'A' && text[column] <= 'Z'
                ? (uint8_t)(text[column] - 'A' + 1) : (uint8_t)text[column];
            if (line[column] != expected) {
                break;
            }
        }
        if (column == length) {
            return 1;
        }
    }
    return 0;
}

static void type_text(const char *text) {
    for (; *text; ++text) {
        c64_key_down(&c64, *text);
        run_frames(2);
        c64_key_up(&c64, *text);
        run_frames(3);
    }
}

int main(void) {
    uint8_t chars[4096], basic[8192], kernal[8192];
    load_rom("chargen.rom", chars, sizeof(chars));
    load_rom("basic.rom", basic, sizeof(basic));
    load_rom("kernal.rom", kernal, sizeof(kernal));

    c64_desc_t desc = {0};
    desc.roms.chars = (chips_range_t){chars, sizeof(chars)};
    desc.roms.basic = (chips_range_t){basic, sizeof(basic)};
    desc.roms.kernal = (chips_range_t){kernal, sizeof(kernal)};
    c64_init(&c64, &desc);
    run_frames(160);
    if (!has_screen_text("READY.")) {
        fprintf(stderr, "BASIC did not reach READY.\n");
        return EXIT_FAILURE;
    }
    puts("PASS: local ROMs booted to BASIC READY.");

    type_text("PRINT 6*7\r");
    run_frames(12);
    if (!has_screen_text(" 42")) {
        fprintf(stderr, "BASIC did not print 42 after CPU-driven keyboard input.\n");
        return EXIT_FAILURE;
    }
    puts("PASS: keyboard input reached BASIC and PRINT 6*7 returned 42.");

    // PRG starting at $C000: LDA #$05; STA $D020; RTS.
    uint8_t prg[] = {0x00, 0xc0, 0xa9, 0x05, 0x8d, 0x20, 0xd0, 0x60};
    if (!c64_quickload(&c64, (chips_range_t){prg, sizeof(prg)})) {
        fprintf(stderr, "Could not load the VIC-II border test.\n");
        return EXIT_FAILURE;
    }
    c64_basic_syscall(&c64, 0xc000);
    run_frames(15);
    if (c64.vic.brd.bc != 5) {
        fprintf(stderr, "The VIC-II border test did not set color 5.\n");
        return EXIT_FAILURE;
    }
    puts("PASS: a synthetic PRG ran on the 6510 and changed the VIC-II border color.");
    c64_discard(&c64);
    return EXIT_SUCCESS;
}
