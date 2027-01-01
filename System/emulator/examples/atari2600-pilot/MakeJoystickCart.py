from pathlib import Path
from struct import pack
import sys


class Cartridge:
    """Assemble the original test cartridge using a small set of byte encodings."""

    origin = 0xF000

    def __init__(self):
        self.code = bytearray()
        self.labels = {}
        self.references = []

    def place(self, name):
        self.labels[name] = self.origin + len(self.code)

    def emit(self, *values):
        self.code.extend(values)

    def branch(self, opcode, target):
        self.references.append((len(self.code) + 1, target, True))
        self.emit(opcode, 0)

    def absolute(self, opcode, target):
        self.references.append((len(self.code) + 1, target, False))
        self.emit(opcode, 0, 0)

    def binary(self):
        for offset, label, relative in self.references:
            address = self.labels[label]
            if relative:
                delta = address - (self.origin + offset + 1)
                self.code[offset:offset + 1] = pack('b', delta)
            else:
                self.code[offset:offset + 2] = pack('<H', address)
        assert len(self.code) <= 0xFFA
        return self.code + bytes(0xFFA - len(self.code)) + pack('<HHH', self.origin, self.origin, self.origin)


def joystick_cart(origin=0xF000):
    rom = Cartridge()
    rom.origin = origin
    put = rom.emit
    jump = rom.branch
    label = rom.place

    VSYNC, VBLANK, WSYNC = 0x00, 0x01, 0x02
    COLUPF, COLUBK, CTRLPF = 0x08, 0x09, 0x0A
    PF0, PF1, PF2, INPT4 = 0x0D, 0x0E, 0x0F, 0x0C
    XPOS, YPOS, JOY, MASK0, MASK1, MASK2, NEXT2 = range(0x80, 0x87)

    put(0x78, 0xD8, 0xA2, 0xFF, 0x9A)  # SEI; CLD; LDX #$FF; TXS
    put(0xA9, 8, 0x85, XPOS, 0xA9, 72, 0x85, YPOS)
    put(0xA9, 1, 0x85, CTRLPF)  # Reflect the right half of the playfield.
    put(0xA9, 0x82, 0x85, COLUBK)

    label('frame')
    put(0xA9, 2, 0x85, VBLANK, 0x85, VSYNC)
    put(0x85, WSYNC, 0x85, WSYNC, 0x85, WSYNC)
    put(0xA9, 0, 0x85, VSYNC)

    # Horizontal input fits in one of the vertical-blank scanlines.
    put(0xAD, 0x80, 0x02, 0x85, JOY)  # LDA SWCHA; STA JOY
    put(0x29, 0x40)  # Left, active low.
    jump(0xD0, 'try_right')
    put(0xA6, XPOS)
    jump(0xF0, 'try_right')
    put(0xCA, 0x86, XPOS)
    label('try_right')
    put(0xA5, JOY, 0x29, 0x80)
    jump(0xD0, 'end_x')
    put(0xA6, XPOS, 0xE0, 19)
    jump(0xB0, 'end_x')
    put(0xE8, 0x86, XPOS)
    label('end_x')
    put(0x85, WSYNC)

    # Move two scanlines per frame and keep the marker inside the active area.
    put(0xA5, JOY, 0x29, 0x10)  # Up.
    jump(0xD0, 'try_down')
    put(0xA6, YPOS, 0xE0, 12)
    jump(0x90, 'try_down')
    jump(0xF0, 'try_down')
    put(0xCA, 0xCA, 0x86, YPOS)
    label('try_down')
    put(0xA5, JOY, 0x29, 0x20)
    jump(0xD0, 'end_y')
    put(0xA6, YPOS, 0xE0, 172)
    jump(0xB0, 'end_y')
    put(0xE8, 0xE8, 0x86, YPOS)
    label('end_y')
    put(0x85, WSYNC)

    put(0xA6, XPOS)
    for table, address in (('mask0', MASK0), ('mask1', MASK1), ('mask2', MASK2)):
        rom.absolute(0xBD, table)  # LDA table,X
        put(0x85, address)
    put(0xA2, 0x3E, 0x24, INPT4)
    jump(0x30, 'set_color')
    put(0xA2, 0xAE)  # Fire changes the marker color.
    label('set_color')
    put(0x86, COLUPF, 0x85, WSYNC)

    put(0xA2, 33)
    label('blank_line')
    put(0x85, WSYNC, 0xCA)
    jump(0xD0, 'blank_line')
    put(0xA0, 0)
    label('prepare_line')
    put(0x98, 0x38, 0xE5, YPOS, 0xC9, 8)  # TYA; SEC; SBC YPOS; CMP #8
    jump(0xB0, 'empty_line')
    put(0xA6, MASK0, 0xA5, MASK2, 0x85, NEXT2, 0xA5, MASK1)
    rom.absolute(0x4C, 'draw_line')
    label('empty_line')
    put(0xA2, 0, 0xA9, 0, 0x85, NEXT2)

    # The next line begins after WSYNC. These writes finish before its visible clocks.
    label('draw_line')
    put(0x85, WSYNC, 0x86, PF0, 0x85, PF1, 0xA5, NEXT2, 0x85, PF2)
    put(0xA9, 0, 0x85, VBLANK, 0xC8, 0xC0, 192)
    jump(0xD0, 'prepare_line')
    put(0x85, WSYNC, 0xA9, 2, 0x85, VBLANK)

    put(0xA2, 30)
    label('overscan')
    put(0x85, WSYNC, 0xCA)
    jump(0xD0, 'overscan')
    rom.absolute(0x4C, 'frame')

    label('mask0')
    put(*(1 << (4 + x) if x < 4 else 0 for x in range(20)))
    label('mask1')
    put(*(1 << (11 - x) if 4 <= x < 12 else 0 for x in range(20)))
    label('mask2')
    put(*(1 << (x - 12) if x >= 12 else 0 for x in range(20)))
    return rom.binary()


if __name__ == '__main__':
    output = Path(sys.argv[1])
    data = joystick_cart()
    output.write_bytes(data)
    if len(sys.argv) == 3:
        lines = ['    ' + ', '.join(f'0x{value:02x}' for value in data[i:i + 16]) + ','
                 for i in range(0, len(data), 16)]
        header = '#pragma once\n#include <stdint.h>\nstatic const uint8_t joystickCart[] = {\n'
        Path(sys.argv[2]).write_text(header + '\n'.join(lines) + '\n};\n', encoding='ascii')
