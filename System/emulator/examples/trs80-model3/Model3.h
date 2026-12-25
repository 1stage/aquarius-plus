#pragma once

#include "z80.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { model3Columns = 64, model3Rows = 16, model3KeyboardRows = 8, model3RomSize = 0x3800, model3MaxCmdSize = 128 * 1024 };

typedef struct {
    Z80Context cpu;
    uint8_t keyboard[model3KeyboardRows];
    uint8_t screen[model3Columns * model3Rows];
    uint8_t ram[48 * 1024];
    unsigned cycleDebt;
    const uint8_t *rom;
    size_t romSize;
} Model3;

void model3Reset(Model3 *machine);
void model3BootRom(Model3 *machine, const uint8_t *rom, size_t romSize);
void model3Frame(Model3 *machine);
int model3LoadProgram(Model3 *machine, const uint8_t *data, size_t length);

#ifdef __cplusplus
}
#endif
