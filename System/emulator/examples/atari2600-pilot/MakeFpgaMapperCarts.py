# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate original cartridges that reach Joystick Check only if the mapper works."""

from argparse import ArgumentParser
from pathlib import Path
from struct import pack

from MakeJoystickCart import Cartridge, joystick_cart


def expect_byte(code, address, value):
    code.emit(0xAD, address & 0xFF, address >> 8, 0xC9, value)  # LDA abs; CMP #
    code.emit(0xF0, 3)  # BEQ over the failure jump.
    code.absolute(0x4C, "failed")


def write_byte(code, address, value):
    code.emit(0xA9, value, 0x8D, address & 0xFF, address >> 8)  # LDA #; STA abs


def set_entry(data, code, mirror_size):
    offset = code.origin & (mirror_size - 1)
    code_length = len(code.code)
    assert offset + code_length <= mirror_size - 6
    data[offset:offset + code_length] = code.binary()[:code_length]
    data[-6:] = pack("<HHH", code.origin, code.origin, code.origin)


def finish(code, joystick_address):
    code.emit(0x4C, joystick_address & 0xFF, joystick_address >> 8)
    code.place("failed")
    code.emit(0xA9, 0x46, 0x85, 0x09, 0xA9, 0, 0x85, 0x01)  # Red background.
    code.place("stop")
    code.absolute(0x4C, "stop")


def flat_cart():
    data = bytearray(joystick_cart()[:1024])
    code = Cartridge()
    code.origin = 0xF300
    for address in (0xF3E0, 0xF7E0, 0xFBE0, 0xFFE0):
        expect_byte(code, address, 0xA7)
    finish(code, 0xF000)
    data[0x3E0] = 0xA7
    set_entry(data, code, 1024)
    return data


def ram_cart(banks, entry_bank, hotspot, ram_size):
    code = Cartridge()
    code.origin = 0xF800
    rhs = 0xF000 + ram_size
    last_byte = ram_size - 1
    expect_byte(code, 0xF700, 0xA0 + entry_bank)
    expect_byte(code, rhs, 0)
    expect_byte(code, rhs + last_byte, 0)
    write_byte(code, 0xF000, 0xA5)
    write_byte(code, 0xF000 + last_byte, 0x5A)
    write_byte(code, rhs + last_byte, 0xCC)  # Writes to the read port leave RAM unchanged.
    expect_byte(code, rhs + last_byte, 0x5A)
    expect_byte(code, 0xF000 + last_byte, 0xF0)  # The high operand byte was last on the bus.
    expect_byte(code, rhs + last_byte, 0xF0)
    for bank in range(banks):
        address = hotspot + bank
        code.emit(0xAD, address & 0xFF, address >> 8)
        expect_byte(code, 0xF700, 0xA0 + bank)
        expect_byte(code, rhs, 0xA5)
    for bank in reversed(range(banks)):
        write_byte(code, hotspot + bank, 0xFF)
        expect_byte(code, 0xF700, 0xA0 + bank)
    finish(code, 0xF200)

    program = joystick_cart(0xF200)
    image = bytearray()
    for bank in range(banks):
        data = bytearray(4096)
        data[0x200:0x700] = program[:0x500]
        data[0x700] = 0xA0 + bank
        set_entry(data, code, 4096)
        image += data
    return image


def e0_cart():
    code = Cartridge()
    code.origin = 0xFF00
    for window, read_bank, write_bank in ((0, 2, 7), (1, 3, 0), (2, 1, 4)):
        probe = 0xF2D0 + window * 1024
        hotspot = 0xFFE0 + window * 8
        expect_byte(code, probe, 0xA4 + window)
        code.emit(0xAD, (hotspot + read_bank) & 0xFF, 0xFF)
        expect_byte(code, probe, 0xA0 + read_bank)
        write_byte(code, hotspot + write_bank, 0xFF)
        expect_byte(code, probe, 0xA0 + write_bank)
    expect_byte(code, 0xFED0, 0xA7)
    finish(code, 0xFC00)

    image = bytearray(8192)
    fixed = bytearray(joystick_cart(0xFC00)[:1024])
    set_entry(fixed, code, 1024)
    image[-1024:] = fixed
    for bank in range(8):
        image[bank * 1024 + 0x2D0] = 0xA0 + bank
    return image


def fe_cart():
    code = Cartridge()
    code.origin = 0xF800
    expect_byte(code, 0xF700, 0xA0)
    code.emit(0xAD, 0xFE, 0x01, 0x49, 0)  # Next opcode drives D5 low to select bank 1.
    expect_byte(code, 0xF700, 0xA1)
    code.emit(0x8D, 0xFE, 0x01, 0xA9, 0)  # A write also arms FE. LDA # drives D5 high.
    expect_byte(code, 0xF700, 0xA0)
    finish(code, 0xF000)
    image = bytearray()
    for bank in range(2):
        data = bytearray(joystick_cart())
        # Example mirrored JSR operands used by the automatic detector.
        data[0x500:0x509] = bytes((0x20, 0, 0xD4, 0x20, 0x10, 0xD4, 0x20, 0, 0xF0))
        data[0x700] = 0xA0 + bank
        set_entry(data, code, 4096)
        image += data
    return image


def tigervision_cart(banks):
    code = Cartridge()
    code.origin = 0xFD00
    expect_byte(code, 0xF680, 0xA0)
    for bank in reversed(range(banks)):
        code.emit(0xA9, bank, 0x85, 0x3F)  # LDA #bank; STA $3F.
        expect_byte(code, 0xF680, 0xA0 + bank)
    # Mirrored bank number and a write to another TIA register in the aperture.
    code.emit(0xA9, 0xF1, 0x85, 0x3E)
    expect_byte(code, 0xF680, 0xA1)
    expect_byte(code, 0xFE80, 0xA0 + banks - 1)
    finish(code, 0xF800)
    data = bytearray(banks * 2048)
    fixed = bytearray(joystick_cart(0xF800)[:2048])
    set_entry(fixed, code, 2048)
    data[-2048:] = fixed
    for bank in range(banks):
        data[bank * 2048 + 0x680] = 0xA0 + bank
    return data


def e7_cart(banks):
    code = Cartridge()
    code.origin = 0xFC00
    expect_byte(code, 0xF680, 0xA0)
    for hotspot in range(4 if banks == 4 else 0, 7):
        bank = hotspot - 4 if banks == 4 else hotspot - 2 if banks == 6 and hotspot >= 2 else hotspot
        code.emit(0xAD, 0xE0 + hotspot, 0xFF)
        expect_byte(code, 0xF680, 0xA0 + bank)
    code.emit(0x2C, 0xE7, 0xFF)  # BIT selects the 1 KiB lower RAM.
    expect_byte(code, 0xF7FF, 0)
    write_byte(code, 0xF3FF, 0x41)
    expect_byte(code, 0xF7FF, 0x41)
    for bank in range(4):
        write_byte(code, 0xFFE8 + bank, 0xFF)
        expect_byte(code, 0xF9FF, 0)
        write_byte(code, 0xF8FF, 0x50 + bank)
    for bank in reversed(range(4)):
        write_byte(code, 0xFFE8 + bank, 0xFF)
        expect_byte(code, 0xF9FF, 0x50 + bank)
    write_byte(code, 0xFFE4, 0xFF)
    expect_byte(code, 0xF680, 0xA0 + (0 if banks == 4 else 2 if banks == 6 else 4))
    write_byte(code, 0xFFE7, 0xFF)
    expect_byte(code, 0xF7FF, 0x41)
    expect_byte(code, 0xFE80, 0xA0 + banks - 1)
    finish(code, 0xFA00)
    data = bytearray(banks * 2048)
    fixed = bytearray(2048)
    fixed[0x200:0x400] = joystick_cart(0xFA00)[:0x200]
    set_entry(fixed, code, 2048)
    data[-2048:] = fixed
    for bank in range(banks):
        data[bank * 2048 + 0x680] = 0xA0 + bank
    return data


def write_carts(directory):
    directory.mkdir(parents=True, exist_ok=True)
    carts = (
        ("1 KiB Mirror Check.a26", flat_cart()),
        ("F8 Superchip Check.a26", ram_cart(2, 1, 0xFFF8, 128)),
        ("F6 Superchip Check.a26", ram_cart(4, 0, 0xFFF6, 128)),
        ("F4 Superchip Check.a26", ram_cart(8, 0, 0xFFF4, 128)),
        ("CBS RAM Plus Check.a26", ram_cart(3, 2, 0xFFF8, 256)),
        ("Parker Brothers E0 Check.a26", e0_cart()),
        ("Activision FE Check.a26", fe_cart()),
        ("Tigervision 3F 4 KiB Check.3f", tigervision_cart(2)),
        ("Tigervision 3F Check.a26", tigervision_cart(4)),
        ("Tigervision 3F 32 KiB Check.a26", tigervision_cart(16)),
        ("M Network E7 8 KiB Check.a26", e7_cart(4)),
        ("M Network E7 12 KiB Check.a26", e7_cart(6)),
        ("M Network E7 Check.a26", e7_cart(8)),
    )
    for name, data in carts:
        (directory / name).write_bytes(data)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    write_carts(parser.parse_args().directory)
