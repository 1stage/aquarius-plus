#include "Model3.h"
#include "DiagnosticRom.h"

#include <string.h>

enum { keyboardStart = 0x3800, videoStart = 0x3c00, ramStart = 0x4000 };

static uint8_t read_memory(uintptr_t context, uint16_t address) {
    Model3 *machine = (Model3 *)context;
    if (address >= ramStart)
        return machine->ram[address - ramStart];
    if (address >= videoStart)
        return machine->screen[address - videoStart];
    if (address >= keyboardStart) {
        uint8_t selected = 0;
        for (unsigned row = 0; row < model3KeyboardRows; ++row) {
            if (address & (1u << row))
                selected |= machine->keyboard[row];
        }
        return selected;
    }
    return address < machine->romSize ? machine->rom[address] : UINT8_MAX;
}

static void write_memory(uintptr_t context, uint16_t address, uint8_t value) {
    Model3 *machine = (Model3 *)context;
    if (address >= ramStart)
        machine->ram[address - ramStart] = value;
    else if (address >= videoStart)
        machine->screen[address - videoStart] = value;
}

static uint8_t read_port(uintptr_t context, uint16_t address) {
    (void)context;
    (void)address;
    return UINT8_MAX; // No external peripherals in this boot model.
}

static void write_port(uintptr_t context, uint16_t address, uint8_t value) {
    (void)context;
    (void)address;
    (void)value;
}

void model3BootRom(Model3 *machine, const uint8_t *rom, size_t romSize) {
    memset(machine, 0, sizeof(*machine));
    memset(machine->screen, ' ', sizeof(machine->screen));
    machine->rom = rom;
    machine->romSize = romSize;
    machine->cpu.instrRead = machine->cpu.memRead = read_memory;
    machine->cpu.memWrite = write_memory;
    machine->cpu.memParam = (uintptr_t)machine;
    machine->cpu.ioRead = read_port;
    machine->cpu.ioWrite = write_port;
    Z80RESET(&machine->cpu);
}

void model3Reset(Model3 *machine) {
    model3BootRom(machine, model3DiagnosticRom, sizeof(model3DiagnosticRom));
}

void model3Frame(Model3 *machine) {
    // The diagnostic runs at the Model III CPU rate in a 60 Hz host.
    const unsigned cycles = 2027520 / 60 - machine->cycleDebt;
    machine->cycleDebt = Z80ExecuteTStates(&machine->cpu, cycles) - cycles;
}

int model3LoadProgram(Model3 *machine, const uint8_t *data, size_t length) {
    uint8_t staged[sizeof(machine->ram)];
    uint8_t loaded[sizeof(machine->ram)] = {0};
    memcpy(staged, machine->ram, sizeof(staged));

    size_t offset = 0;
    while (length - offset >= 2) {
        const uint8_t type = data[offset++];
        const unsigned count = data[offset++];
        if (type == 1) {
            // The encoded count includes the two address bytes, modulo 256.
            const size_t size = ((count - 3u) & 255u) + 1u;
            if (length - offset < 2 + size)
                return 0;
            const unsigned address = data[offset] | ((unsigned)data[offset + 1] << 8);
            offset += 2;
            if (address < ramStart || size > 0x10000u - address)
                return 0;
            memcpy(staged + address - ramStart, data + offset, size);
            memset(loaded + address - ramStart, 1, size);
            offset += size;
        } else if (type == 2) {
            if (count != 2 || length - offset != 2)
                return 0;
            const unsigned start = data[offset] | ((unsigned)data[offset + 1] << 8);
            if (start < ramStart || !loaded[start - ramStart])
                return 0;
            memcpy(machine->ram, staged, sizeof(staged));
            machine->cpu.PC = (uint16_t)start;
            machine->cpu.halted = 0;
            return 1;
        } else if (type == 5) {
            const unsigned size = count == 0 ? 256 : count;
            if (length - offset < size)
                return 0;
            offset += size;
        } else {
            return 0;
        }
    }
    return 0;
}
