#include "Model3.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void press(Model3 *machine, unsigned row, uint8_t bit) {
    machine->keyboard[row] = bit;
    model3Frame(machine);
    machine->keyboard[row] = 0;
    model3Frame(machine);
}

static void frames(Model3 *machine, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        model3Frame(machine);
}

static void basic_key(Model3 *machine, unsigned row, uint8_t bit, int shift) {
    machine->keyboard[row] = bit;
    machine->keyboard[7] = shift ? 1 : 0;
    frames(machine, 6);
    memset(machine->keyboard, 0, sizeof(machine->keyboard));
    frames(machine, 6);
}

static int has_screen_text(const Model3 *machine, const char *text) {
    const size_t length = strlen(text);
    for (int row = 0; row < model3Rows; ++row) {
        for (size_t col = 0; col + length <= model3Columns; ++col) {
            if (!memcmp(machine->screen + row * model3Columns + col, text, length))
                return 1;
        }
    }
    return 0;
}

static int run_basic(const char *filename) {
    uint8_t rom[model3RomSize];
    FILE *file = fopen(filename, "rb");
    if (!file) {
        fputs("Cannot open the Model III ROM window image.\n", stderr);
        return EXIT_FAILURE;
    }
    const int valid = fread(rom, 1, sizeof(rom), file) == sizeof(rom) && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!valid) {
        fputs("Expected a 14 KiB Model III ROM window image.\n", stderr);
        return EXIT_FAILURE;
    }

    Model3 machine;
    model3BootRom(&machine, rom, sizeof(rom));
    frames(&machine, 180);
    if (has_screen_text(&machine, "Cass") || has_screen_text(&machine, "CASS")) {
        basic_key(&machine, 6, 1, 0);
        frames(&machine, 120);
    }
    if (has_screen_text(&machine, "Memory Size") || has_screen_text(&machine, "MEMORY SIZE"))
        basic_key(&machine, 6, 1, 0);
    frames(&machine, 600);
    if (has_screen_text(&machine, "Ready") || has_screen_text(&machine, "READY")) {
        puts("PASS: the compatibility firmware reached the Model III BASIC prompt.");
        basic_key(&machine, 2, 0x01, 0); // P
        basic_key(&machine, 2, 0x04, 0); // R
        basic_key(&machine, 1, 0x02, 0); // I
        basic_key(&machine, 1, 0x40, 0); // N
        basic_key(&machine, 2, 0x10, 0); // T
        basic_key(&machine, 6, 0x80, 0); // Space
        basic_key(&machine, 4, 0x40, 0); // 6
        basic_key(&machine, 5, 0x04, 1); // Shift plus colon gives *.
        basic_key(&machine, 4, 0x80, 0); // 7
        basic_key(&machine, 6, 0x01, 0); // Enter
        if (has_screen_text(&machine, " 42")) {
            puts("PASS: BASIC evaluated PRINT 6*7 and wrote 42 to the text screen.");
            return EXIT_SUCCESS;
        }
    }
    fprintf(stderr, "BASIC arithmetic was not verified (PC=%04X). Screen:\n", machine.cpu.PC);
    for (int i = 0; i < model3Columns * model3Rows; ++i) {
        const uint8_t ch = machine.screen[i];
        fputc(ch >= 32 && ch < 127 ? ch : '.', stderr);
        if ((i + 1) % model3Columns == 0)
            fputc('\n', stderr);
    }
    return EXIT_FAILURE;
}

int main(int argc, char **argv) {
    if (argc == 2)
        return run_basic(argv[1]);
    if (argc != 1)
        return EXIT_FAILURE;
    const char banner[] = "TRS-80 MODEL III DIAGNOSTIC";
    const int inputLine = 5 * model3Columns;
    Model3 machine;
    model3Reset(&machine);
    model3Frame(&machine);
    if (memcmp(machine.screen + 2, banner, sizeof(banner) - 1) ||
        machine.screen[0] != 0xbf || machine.screen[1022] != 0x95 ||
        machine.screen[1023] != 'Z' || machine.ram[0] != 'Z') {
        fputs("FAIL: the guest did not draw its text, semigraphics, and memory-check markers.\n", stderr);
        return EXIT_FAILURE;
    }
    puts("PASS: the guest drew text and semigraphics at the Model III video addresses.");

    machine.keyboard[0] = 0x02; // A at row 0, bit 1.
    for (int i = 0; i < 10; ++i)
        model3Frame(&machine);
    machine.keyboard[0] = 0;
    model3Frame(&machine);
    press(&machine, 5, 0x02); // 9 at row 5, bit 1.
    press(&machine, 6, 0x01); // Enter at row 6, bit 0.
    press(&machine, 3, 0x04); // Z at row 3, bit 2.
    if (memcmp(machine.screen + inputLine + 2, "> A9 ", 5) ||
        memcmp(machine.screen + inputLine + model3Columns + 2, "Z_", 2)) {
        fputs("FAIL: key echo, hold handling, or new-line behavior differs.\n", stderr);
        return EXIT_FAILURE;
    }
    puts("PASS: A, 9, Enter and Z reached the guest. Holding A produced a single character.");

    model3Reset(&machine);
    model3Frame(&machine);
    if (memcmp(machine.screen + inputLine + 2, "> _ ", 4)) {
        fputs("FAIL: reset did not restore the initial diagnostic prompt.\n", stderr);
        return EXIT_FAILURE;
    }
    puts("PASS: reset restored the initial diagnostic prompt.");

    // A CMD load record at $5200, writing 'C' at $3E80 before halting.
    const uint8_t program[] = {1, 8, 0x00, 0x52, 0x3e, 'C', 0x32, 0x80, 0x3e, 0x76,
                               2, 2, 0x00, 0x52};
    const uint16_t before = machine.cpu.PC;
    if (model3LoadProgram(&machine, program, sizeof(program) - 1) ||
        machine.cpu.PC != before || machine.ram[0x1200] != 0) {
        fputs("FAIL: the truncated CMD modified the running machine.\n", stderr);
        return EXIT_FAILURE;
    }
    if (!model3LoadProgram(&machine, program, sizeof(program))) {
        fputs("FAIL: could not load the valid CMD.\n", stderr);
        return EXIT_FAILURE;
    }
    model3Frame(&machine);
    if (machine.screen[10 * model3Columns] != 'C' || !machine.cpu.halted) {
        fputs("FAIL: the CMD did not execute from its transfer address.\n", stderr);
        return EXIT_FAILURE;
    }
    puts("PASS: the CMD ran at its transfer address and a truncated file left guest state intact.");
    return EXIT_SUCCESS;
}
