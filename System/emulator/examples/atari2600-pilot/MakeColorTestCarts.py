"""Build flat 4 KiB Atari 2600 color charts for NTSC and PAL."""

from argparse import ArgumentParser
from pathlib import Path

from MakeJoystickCart import Cartridge


GLYPHS = {
    '0': (7, 5, 5, 5, 7), '1': (2, 6, 2, 2, 7),
    '2': (7, 1, 7, 4, 7), '3': (7, 1, 7, 1, 7),
    '4': (5, 5, 7, 1, 1), '5': (7, 4, 7, 1, 7),
    '6': (7, 4, 7, 5, 7), '7': (7, 1, 2, 2, 2),
    '8': (7, 5, 7, 5, 7), '9': (7, 5, 7, 1, 7),
    'A': (2, 5, 7, 5, 5), 'B': (6, 5, 6, 5, 6),
    'C': (7, 4, 4, 4, 7), 'D': (6, 5, 5, 5, 6),
    'E': (7, 4, 6, 4, 7), 'F': (7, 4, 6, 4, 4),
    'L': (4, 4, 4, 4, 7), 'N': (5, 7, 7, 7, 5),
    'O': (7, 5, 5, 5, 7), 'P': (7, 5, 7, 4, 4),
    'R': (6, 5, 6, 5, 5), 'S': (7, 4, 7, 1, 7),
    'T': (7, 2, 2, 2, 2), ' ': (0, 0, 0, 0, 0),
}

VSYNC, VBLANK, WSYNC = 0, 1, 2
NUSIZ0, COLUP0, COLUPF, COLUBK, CTRLPF = 4, 6, 8, 9, 10
PF0, PF1, PF2, RESP0, GRP0 = 13, 14, 15, 16, 27


def playfield(cells):
    values = []
    for positions in ((4, 5, 6, 7), tuple(range(7, -1, -1)), tuple(range(8))):
        values.append(sum(cells.pop(0) << bit for bit in positions))
    return tuple(values)


def lettering(labels, row):
    cells = [0] * 40
    for first, letter in labels:
        for column in range(3):
            cells[first + column] = (GLYPHS[letter][row] >> (2 - column)) & 1
    return playfield(cells[:20]), playfield(cells[20:])


def color_chart(standard):
    """Arrange 16 hue codes top to bottom and 8 luminance codes left to right."""
    if standard == 'NTSC':
        blank, visible, overscan, top, cell_height = 37, 192, 30, 4, 9
    elif standard == 'PAL':
        blank, visible, overscan, top, cell_height = 50, 228, 31, 8, 11
    else:
        raise ValueError(f'Unsupported color chart standard {standard!r}')

    cart = Cartridge()

    def store(value, *registers):
        cart.emit(0xA9, value)
        for register in registers:
            cart.emit(0x85, register)

    def wait(scanlines, name):
        cart.emit(0xA2, scanlines)
        cart.place(name)
        cart.emit(0x85, WSYNC, 0xCA)
        cart.branch(0xD0, name)

    def text_line(labels, row):
        left, right = lettering(labels, row)
        cart.emit(0x85, WSYNC)
        for value, register in zip(left, (PF0, PF1, PF2), strict=True):
            store(value, register)
        # The 21-cycle delay leaves the left playfield intact while its
        # registers are rewritten in time for the right half of the line.
        cart.emit(0x24, 0x80, *([0xEA] * 9))
        for value, register in zip(right, (PF0, PF1, PF2), strict=True):
            store(value, register)

    def clear_text():
        cart.emit(0x85, WSYNC)
        store(0, PF0, PF1, PF2)

    cart.emit(0x78, 0xD8, 0xA2, 0xFF, 0x9A, 0xA0, 0)  # Initialize the stack and keep Y at zero.
    store(0, NUSIZ0, CTRLPF, PF0, PF1, PF2, GRP0, COLUBK)
    store(0x0E, COLUPF)
    store(0x0C, COLUP0)

    cart.place('frame')
    store(2, VBLANK, VSYNC)
    wait(3, 'sync')
    store(0, VSYNC, RESP0)
    wait(blank, 'blank')
    store(0, VBLANK)
    wait(top, 'top')

    title = f'{standard} COLOR'
    first_cell = (40 - (4 * len(title) - 1)) // 2
    title_labels = tuple((first_cell + column * 4, letter) for column, letter in enumerate(title))
    for row in range(5):
        text_line(title_labels, row)
        text_line(title_labels, row)
    clear_text()
    wait(1, 'title_gap')

    # The swatches are 15 color clocks apart, with a margin for the hue labels.
    columns = tuple(((26 + 15 * index - 6 + 2) // 4, digit) for index, digit in enumerate('02468ACE'))
    for row in range(5):
        text_line(columns, row)
        text_line(columns, row)
    clear_text()
    wait(1, 'column_gap')

    for hue in range(16):
        cart.emit(0xA2, cell_height - 1)
        cart.place(f'row_{hue}')
        cart.emit(0x85, WSYNC)
        cart.absolute(0xBD, f'glyph_{hue}')
        cart.emit(0x85, GRP0, *([0xEA] * 8))
        # An immediate load and a zero-page store take five CPU cycles
        # together, so each color is visible for 15 TIA color clocks.
        for luminance in range(0, 16, 2):
            store(hue * 16 + luminance, COLUBK)
        cart.emit(0xCA)
        # DEX plus STY leaves the final swatch visible for five cycles too.
        cart.emit(0x84, COLUBK)
        cart.branch(0x10, f'row_{hue}')  # DEX and BPL repeat this scanline.
        cart.emit(0x85, WSYNC)
        store(0, GRP0)

    visible_lines_used = top + 24 + 16 * (cell_height + 1)
    wait(visible - visible_lines_used, 'bottom')
    store(2, VBLANK)
    wait(overscan, 'overscan')
    cart.absolute(0x4C, 'frame')

    # The label data fits in one page so LDA absolute,X takes a fixed time.
    cart.emit(*([0] * (-len(cart.code) % 256)))
    for hue in range(16):
        cart.place(f'glyph_{hue}')
        glyph = [0] * cell_height
        first = (cell_height - 5) // 2
        for row, bits in enumerate(GLYPHS[f'{hue:X}']):
            glyph[first + row] = sum(0xC0 >> (2 * column) for column in range(3) if bits & (4 >> column))
        cart.emit(*reversed(glyph))
    return bytes(cart.binary())


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--standard', choices=('NTSC', 'PAL'), help='Build only the selected chart')
    args = parser.parse_args()
    output = args.directory
    output.mkdir(parents=True, exist_ok=True)
    standards = (args.standard,) if args.standard else ('NTSC', 'PAL')
    for region in standards:
        (output / f'Color Test ({region}).a26').write_bytes(color_chart(region))
