from argparse import ArgumentParser
from pathlib import Path

from MakeJoystickCart import Cartridge


def audio_check():
    """Build an original, silent-until-pressed TIA audio test cartridge."""
    cart = Cartridge()
    put, place, branch, absolute = cart.emit, cart.place, cart.branch, cart.absolute
    vsync, vblank, wsync, background = 0, 1, 2, 9
    audc0, audc1, audf0, audf1, audv0, audv1 = range(0x15, 0x1b)
    directions, volume = 0x80, 0x81

    put(0x78, 0xd8, 0xa2, 0xff, 0x9a)  # SEI, CLD, LDX #$FF, TXS.
    put(0xa9, 0, 0x85, audv0, 0x85, audv1)
    put(0xa9, 4, 0x85, audc0, 0xa9, 31, 0x85, audf0)
    place('frame')
    put(0xa9, 2, 0x85, vblank, 0x85, vsync, 0x85, wsync, 0x85, wsync, 0x85, wsync)
    put(0xa9, 0, 0x85, vsync, 0xad, 0x80, 0x02, 0x85, directions, 0xa0, 0)
    for key, mask, mode in (('up', 0x10, 3), ('down', 0x20, 4), ('left', 0x40, 1), ('right', 0x80, 2)):
        put(0xa5, directions, 0x29, mask)
        branch(0xd0, 'skip_' + key)
        put(0xa0, mode)
        absolute(0x4c, 'selected')
        place('skip_' + key)
    place('selected')
    put(0x85, wsync)

    put(0xa9, 12, 0x24, 0x0c)  # BIT INPT4. The fire button is active low.
    branch(0x30, 'normal_volume')
    put(0xa9, 3)
    place('normal_volume')
    put(0x85, volume)
    for table, target in (('control1', audc1), ('frequency1', audf1), ('color', background)):
        absolute(0xb9, table)  # LDA table,Y.
        put(0x85, target)
    for table, target in (('volume0', audv0), ('volume1', audv1)):
        absolute(0xb9, table)
        put(0x25, volume, 0x85, target)
    put(0x85, wsync)

    for label, lines, blank in (('top_blank', 35, 2), ('display', 192, 0), ('overscan', 30, 2)):
        put(0xa9, blank, 0x85, vblank, 0xa2, lines)
        place(label)
        put(0x85, wsync, 0xca)
        branch(0xd0, label)
    absolute(0x4c, 'frame')

    for label, values in (
        ('control1', (4, 4, 4, 4, 8)),
        ('frequency1', (20, 20, 20, 20, 3)),
        ('color', (0x00, 0x86, 0xc8, 0x2a, 0x5a)),
        ('volume0', (0, 255, 0, 255, 0)),
        ('volume1', (0, 0, 255, 255, 255)),
    ):
        place(label)
        put(*values)
    return cart.binary()


if __name__ == '__main__':
    parser = ArgumentParser(description='Build the original Atari 2600 TIA Audio Check cartridge.')
    parser.add_argument('rom', type=Path)
    args = parser.parse_args()
    args.rom.write_bytes(audio_check())
