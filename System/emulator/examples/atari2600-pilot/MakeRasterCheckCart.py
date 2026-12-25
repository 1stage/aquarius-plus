from argparse import ArgumentParser
from pathlib import Path

from MakeJoystickCart import Cartridge


def raster_check():
    """Draw four bands with different mid-scanline PF1 write times."""
    cart = Cartridge()
    put = cart.emit
    place = cart.place
    loop = cart.branch
    vsync, vblank, wsync, field, background, ctrl, pf1 = 0x00, 0x01, 0x02, 0x08, 0x09, 0x0A, 0x0E

    put(0x78, 0xD8, 0xA2, 0xFF, 0x9A)  # SEI, CLD, LDX #$FF, TXS
    put(0xA9, 0, 0x85, background, 0x85, ctrl)
    put(0xA9, 0x9E, 0x85, field)

    place("frame")
    put(0xA9, 2, 0x85, vsync, 0x85, vblank)
    put(0x85, wsync, 0x85, wsync, 0x85, wsync)
    put(0xA9, 0, 0x85, vsync)
    put(0xA2, 36)
    place("blank")
    put(0x85, wsync, 0xCA)
    loop(0xD0, "blank")

    for nops in (8, 10, 12, 14):
        put(0xA2, 48)
        place(f"band_{nops}")
        put(0xA9, 0, 0x85, wsync, 0x85, vblank, 0x85, pf1)
        put(0xA9, 0xFF)
        put(*([0xEA] * nops))
        put(0x85, pf1, 0xCA)
        loop(0xD0, f"band_{nops}")

    put(0x85, wsync, 0xA9, 2, 0x85, vblank, 0xA2, 30)
    place("overscan")
    put(0x85, wsync, 0xCA)
    loop(0xD0, "overscan")
    cart.absolute(0x4C, "frame")
    return cart.binary()


if __name__ == "__main__":
    parser = ArgumentParser(description="Build the original Atari playfield timing test.")
    parser.add_argument("rom", type=Path)
    args = parser.parse_args()
    args.rom.write_bytes(raster_check())
