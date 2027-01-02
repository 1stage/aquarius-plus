from argparse import ArgumentParser
from pathlib import Path
from struct import pack

from MakeJoystickCart import Cartridge, joystick_cart


def test_cartridge(banks, hotspot):
    """Produce an original picture only after exercising every cartridge bank."""
    stub = Cartridge()
    stub.origin = 0xF400
    for bank in range(banks):
        stub.emit(0xAD, (hotspot + bank) & 0xFF, 0xFF)  # LDA $FFFx (select on read).
        stub.emit(0xAD, 0x00, 0xF8, 0xC9, 0xA0 + bank)  # Compare the new bank's marker.
        stub.emit(0xF0, 3)  # BEQ skips the absolute jump on success.
        stub.absolute(0x4C, "failed")
    for bank in reversed(range(banks)):
        stub.emit(0x8D, (hotspot + bank) & 0xFF, 0x1F)  # STA $1FFx (select on write).
        stub.emit(0xAD, 0x00, 0xF8, 0xC9, 0xA0 + bank)
        stub.emit(0xF0, 3)
        stub.absolute(0x4C, "failed")
    stub.emit(0x4C, 0x00, 0xF0)  # Start Joystick Check in bank zero.
    stub.place("failed")
    stub.absolute(0x4C, "failed")
    code_length = len(stub.code)
    code = stub.binary()[:code_length]

    program = joystick_cart()
    cartridge = bytearray()
    for bank in range(banks):
        data = bytearray(program)
        data[0x400:0x400 + code_length] = code
        data[0x800] = 0xA0 + bank
        data[-4:-2] = pack("<H", stub.origin)
        cartridge += data
    return cartridge


if __name__ == "__main__":
    parser = ArgumentParser(description="Build the original Atari banking test cartridges.")
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    args.directory.mkdir(parents=True, exist_ok=True)
    for name, banks, hotspot in (("f8", 2, 0xFF8), ("f6", 4, 0xFF6), ("f4", 8, 0xFF4)):
        (args.directory / f"Bank Switching Check.{name}").write_bytes(test_cartridge(banks, hotspot))
