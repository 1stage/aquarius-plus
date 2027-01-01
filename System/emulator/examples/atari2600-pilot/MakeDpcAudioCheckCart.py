#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the original three-tone Atari 2600 DPC diagnostic cartridge."""

from argparse import ArgumentParser
from pathlib import Path
from struct import pack

from MakeJoystickCart import Cartridge


def fixture():
    cart = Cartridge()
    cart.origin = 0xF100
    put, label, branch, absolute = cart.emit, cart.place, cart.branch, cart.absolute
    vsync, vblank, wsync, background = 0, 1, 2, 9
    audc0, audv0, audv1 = 0x15, 0x19, 0x1A
    directions, previous = 0x80, 0x81

    put(0x78, 0xD8, 0xA2, 0xFF, 0x9A)  # SEI, CLD, TXS.
    put(0xA9, 0, 0x85, audc0, 0x85, audv0, 0x85, audv1)
    put(0xA9, 0xFF, 0x85, previous)
    # The DPC oscillator runs at 20 kHz. A period is the top value plus one.
    for fetcher, top, bottom in ((5, 79, 39), (6, 49, 24), (7, 31, 15)):
        put(0xA9, top, 0x8D, 0x40 + fetcher, 0xF0)
        put(0xA9, bottom, 0x8D, 0x48 + fetcher, 0xF0)

    label('frame')
    put(0xA9, 2, 0x85, vblank, 0x85, vsync, 0x85, wsync, 0x85, wsync, 0x85, wsync)
    put(0xA9, 0, 0x85, vsync, 0xAD, 0x80, 0x02, 0x85, directions, 0xA0, 0)
    for key, mask, mode in (('up', 0x10, 3), ('down', 0x20, 4), ('left', 0x40, 1), ('right', 0x80, 2)):
        put(0xA5, directions, 0x29, mask)
        branch(0xD0, 'skip_' + key)
        put(0xA0, mode)
        absolute(0x4C, 'selected')
        label('skip_' + key)
    label('selected')
    put(0x85, wsync)

    put(0xC4, previous)  # Keep the counters running between frames with the same input.
    branch(0xF0, 'mode_ready')
    put(0x84, previous)
    for fetcher in (5, 6, 7):
        absolute(0xB9, f'music{fetcher}')
        put(0x8D, 0x58 + fetcher, 0xF0)
        put(0xA9, 0, 0x8D, 0x50 + fetcher, 0xF0)
    absolute(0xB9, 'colors')
    put(0x85, background)
    label('mode_ready')
    put(0x85, wsync)

    for name, lines, blank in (('top', 34, 2), ('display', 192, 0), ('overscan', 31, 2)):
        put(0xA9, blank, 0x85, vblank, 0xA2, lines)
        label(name)
        put(0xAD, 0x04, 0xF0, 0x85, audv0, 0x85, wsync, 0xCA)
        branch(0xD0, name)
    absolute(0x4C, 'frame')

    for fetcher in (5, 6, 7):
        label(f'music{fetcher}')
        put(*(0x10 if mode in (fetcher - 4, 4) else 0 for mode in range(5)))
    label('colors')
    put(0, 0x86, 0xC8, 0x2A, 0x5A)

    image = bytearray(10240)
    program = cart.binary()[:len(cart.code)]
    image[0x1100:0x1100 + len(program)] = program
    image[0x1FFA:0x2000] = pack('<HHH', cart.origin, cart.origin, cart.origin)
    return bytes(image)


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--bad-reset-vector', action='store_true',
                        help='Use a reset address in the DPC register window for the rejection test.')
    args = parser.parse_args()
    image = bytearray(fixture())
    if args.bad_reset_vector:
        image[0x1FFC:0x1FFE] = pack('<H', 0xF020)
    args.output.write_bytes(image)
