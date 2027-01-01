"""Build the native 2600 joystick diagnostic from the indexed joytest artwork."""

from pathlib import Path
from struct import unpack_from
import sys
from zlib import decompress

from MakeJoystickCart import Cartridge


ARTWORK = Path(__file__).with_name('joytest.png')
PANEL_ARTWORK = Path(__file__).with_name('joytest-panels.png')
VSYNC, VBLANK, WSYNC = 0x00, 0x01, 0x02
NUSIZ0, NUSIZ1, COLUP0, COLUP1, COLUPF, COLUBK = range(0x04, 0x0A)
CTRLPF, PF1, PF2, RESP0, GRP0, GRP1 = 0x0A, 0x0E, 0x0F, 0x10, 0x1B, 0x1C
ENAM0, ENAM1, HMP0, HMOVE = 0x1D, 0x1E, 0x20, 0x2A
SWCHA, SWCHB, INPT4, INPT5 = 0x0280, 0x0282, 0x0C, 0x0D
PORTS, SWITCHES, FIRE0, FIRE1 = range(0x80, 0x84)
ARROW0, ARROW1 = 0x84, 0x86  # Two zero-page pointers, each two bytes.
X0, X1, UPPER, LOWER = 0x88, 0x89, 0x8A, 0x8F
PANEL_TOP, PANEL_END = 56, 144


def artwork_rows(path):
    png = path.read_bytes()
    if png[:8] != b'\x89PNG\r\n\x1a\n' or unpack_from('>IIBBBBB', png, 16) != (160, 192, 8, 3, 0, 0, 0):
        raise ValueError('Use a 160 x 192 indexed PNG with the NTSC template palette.')
    compressed = bytearray()
    position = 8
    while position < len(png):
        size, kind = unpack_from('>I4s', png, position)
        if kind == b'IDAT':
            compressed.extend(png[position + 8:position + 8 + size])
        position += size + 12

    def paeth(left, above, corner):
        prediction = left + above - corner
        return min((left, above, corner), key=lambda neighbor: abs(prediction - neighbor))

    scanlines = decompress(compressed)
    rows = []
    previous = bytes(160)
    for y in range(192):
        start = 161 * y
        filter_type = scanlines[start]
        row = bytearray(scanlines[start + 1:start + 161])
        if filter_type:
            for x, value in enumerate(row):
                left, corner = (row[x - 1], previous[x - 1]) if x else (0, 0)
                predictors = (0, left, previous[x], (left + previous[x]) // 2, paeth(left, previous[x], corner))
                row[x] = (value + predictors[filter_type]) & 0xFF
        rows.append(row)
        previous = row
    return rows


def bitmap(bits):
    return sum(0x80 >> x for x, on in enumerate(bits) if on)


def direction_art(rows, tint):
    # The right half of joytest.png contains the eight lit examples. Each
    # rectangle isolates one arrow and fits a single native 8-pixel sprite.
    boxes = ((116, 124, 72, 85), (116, 124, 115, 127), (104, 112, 93, 105), (128, 136, 93, 105),
             (108, 116, 83, 90), (124, 132, 83, 90), (108, 116, 111, 118), (124, 132, 111, 118))
    sprites = [(40, [0] * (PANEL_END - PANEL_TOP))]
    for left, right, top, bottom in boxes:
        # Keep all nine templates the same height for the scanline kernel.
        sprite = [bitmap(pixel == tint for pixel in row[left:right]) if top <= y < bottom else 0
                  for y, row in enumerate(rows[PANEL_TOP:PANEL_END], PANEL_TOP)]
        assert any(sprite)
        sprites.append((left - 80, sprite))
    return sprites


def joystick_ports_cart():
    rows = artwork_rows(ARTWORK)
    black, wood, blue, gold, red, legend = (rows[y][x] * 2 for x, y in
                                          ((1, 4), (0, 0), (5, 5), (5, 6), (103, 70), (10, 6)))
    assert len({black, wood, blue, gold, red, legend}) == 6
    sprites = direction_art(rows, red // 2)
    panels = artwork_rows(PANEL_ARTWORK)
    case_color = 0xa2
    case_ink = case_color & 0xf0
    guide_ink = gold - 4
    field = []
    inner_inks = []
    for y in range(PANEL_TOP, PANEL_END):
        row = panels[69 if 70 <= y < 72 else y]
        # Background cells are four pixels wide. The left panel is repeated.
        # The inner region uses one ink per line, gold for the guide or blue
        # for the stick. The shell uses blue throughout.
        has_blue_stick = 72 <= y < 131 and case_color // 2 in row[24:56:4]
        inner_color, inner_ink = (case_color, case_ink) if has_blue_stick else (gold, guide_ink)
        inner_inks.append(inner_ink)
        cells = [row[x] == case_color // 2 if x in (16, 60) or y < 60 or y >= 131
                 else row[x] == inner_color // 2 for x in range(0, 80, 4)]
        field.append((bitmap(cells[4:12]), bitmap(reversed(cells[12:20]))))

    # Draw the buttons pixel for pixel using the normal and pressed examples.
    button_up, button_down = [0, 0, 0], [0, 0, 0]
    for row in panels[59:70]:
        for table, offset, color in ((button_up, 0, case_color), (button_down, 80, red)):
            table.append(bitmap(pixel == color // 2 for pixel in row[offset + 21:offset + 29]))

    cart = Cartridge()
    emit, mark, branch, absolute = cart.emit, cart.place, cart.branch, cart.absolute

    def store(value, *registers):
        emit(0xA9, value)
        for register in registers:
            emit(0x85, register)

    def wait(lines, name):
        emit(0xA2, lines)
        mark(name)
        emit(0x85, WSYNC, 0xCA)
        branch(0xD0, name)

    def position(x, object_index, from_ram=False):
        emit(0xA5 if from_ram else 0xA9, x, 0xA2, object_index)
        absolute(0x20, 'position')

    def fine_motion():
        emit(0x85, WSYNC, 0x85, HMOVE)

    def page_table(name, values):
        space = 256 - (len(cart.code) & 255)
        if len(values) > space:
            emit(*([0] * space))
        mark(name)
        emit(*values)

    # Start with a blank TIA and a well-defined stack on real hardware.
    emit(0x78, 0xD8, 0xA2, 0xFF, 0x9A, 0xA9, 0, 0xA2, 0x2C)
    mark('clear_tia')
    emit(0x95, 0, 0xCA)
    branch(0x10, 'clear_tia')
    mark('frame')
    store(2, VBLANK, VSYNC)
    wait(3, 'sync')
    store(0, VSYNC)
    for address, slot in ((SWCHA, PORTS), (SWCHB, SWITCHES)):
        emit(0xAD, address & 0xFF, address >> 8, 0x85, slot)
    for trigger, slot in ((INPT4, FIRE0), (INPT5, FIRE1)):
        emit(0xA2, 0x00, 0x24, trigger)  # LDX #0; BIT trigger
        branch(0x30, f'fire_{slot}')
        emit(0xA2, 0x02)
        mark(f'fire_{slot}')
        emit(0x86, slot)
    emit(0x85, WSYNC)

    # The three latching switches come directly from SWCHB. Select is
    # active-low, so its lever is up while released. Reset stays drawn up.
    for i, mask in enumerate((0x08, 0x40, 0x80, 0x02, 0)):
        emit(0xA2, gold, 0xA0, blue)
        if mask:
            emit(0xA9, mask, 0x24, SWITCHES)
            branch(0xD0, f'up_{i}')
            emit(0xA2, blue, 0xA0, gold)
            mark(f'up_{i}')
        emit(0x86, UPPER + i, 0x84, LOWER + i, 0x85, WSYNC)

    for port, pointer, x_slot, fire in ((0, ARROW0, X0, FIRE0), (1, ARROW1, X1, FIRE1)):
        emit(0xA9, 1, 0x24, SWITCHES)  # RESET is active-low and suppresses live indicators while held.
        branch(0xD0, f'joystick_{port}')
        emit(0xA2, 0, 0x86, fire)
        branch(0xF0, f'arrow_{port}')
        mark(f'joystick_{port}')
        emit(0xA5, PORTS)
        if port == 0:
            emit(0x4A, 0x4A, 0x4A, 0x4A)
        emit(0x49, 0xFF, 0x29, 0x0F, 0xAA)
        absolute(0xBD, 'directions')
        emit(0xAA)
        mark(f'arrow_{port}')
        for table, slot in (('arrow_lo', pointer), ('arrow_hi', pointer + 1), ('arrow_x', x_slot)):
            absolute(0xBD, table)
            if port == 1 and slot == x_slot:
                emit(0x18, 0x69, 80)  # The same source arrow in the right panel.
            emit(0x85, slot)
        emit(0x85, WSYNC)

    store(6, NUSIZ0)  # Three 32-pixel-spaced copies for the first three switches.
    store(2, NUSIZ1)  # Two copies in the right half, with no wrap onto the first switch.
    position(5, 0)
    position(101, 1)
    fine_motion()
    wait(26, 'vertical_blank')

    def switch_line(graphics, ink, positions):
        # At entry the scanline has just begun. Rewrite each player's color
        # or graphics after its previous copy and before its next one.
        if positions is not None:
            store(graphics[0], GRP0, GRP1)
            emit(0xA5, positions, 0x85, COLUP0, 0xA5, positions + 3, 0x85, COLUP1)
            cycle = 20
        else:
            store(graphics[0], GRP0)
            store(graphics[3], GRP1)
            store(ink, COLUP0, COLUP1)
            cycle = 18
        for i, start, player in ((1, 27, 0), (2, 38, 0), (4, 60, 1)):
            delay = start - cycle
            if delay % 2:
                emit(0x24, PORTS)  # Three bus cycles, keeping A intact.
                delay -= 3
            emit(*([0xEA] * (delay // 2)))
            if positions is not None:
                emit(0xA5, positions + i, 0x85, COLUP0 + player)
                cycle = start + 6
            else:
                store(graphics[i], GRP0 + player)
                cycle = start + 5
        emit(0x85, WSYNC)

    letters = {
        'T': (7, 2, 2, 2, 2), 'V': (5, 5, 5, 5, 2), 'L': (4, 4, 4, 4, 7),
        'D': (6, 5, 5, 5, 6), 'R': (6, 5, 6, 5, 5), 'S': (7, 4, 7, 1, 7),
        'P': (6, 5, 6, 4, 4), '1': (2, 6, 2, 2, 7), '2': (7, 1, 7, 4, 7),
        'C': (7, 4, 4, 4, 7), '3': (7, 1, 7, 1, 7),
    }

    def word(value, row):
        return (letters[value[0]][row] << 5) | (letters[value[1]][row] << 1)

    # The header keeps the source's 32-pixel slots, brown bezel, and up/down
    # lever geometry. Condensed legends fit the five multiplexed TIA sprites.
    for y in range(32):
        if y == 0:
            store(0, VBLANK)
        if y in (0, 3, 29):
            store(black if y == 3 else wood, COLUBK)
        if 5 <= y <= 17:
            moving = UPPER if 6 <= y <= 8 else LOWER if 14 <= y <= 16 else None
            shape = 0x70 if moving is not None else bitmap(pixel == blue // 2 for pixel in rows[y][3:11])
            switch_line([shape] * 5, blue, moving)
        elif 18 <= y <= 22:
            switch_line([word(text, y - 18) for text in ('TV', 'LD', 'RD', 'SL', 'RS')], legend, None)
        elif 24 <= y <= 28:
            graphics = [letters[key][y - 24] << 5 for key in 'C23S1']
            switch_line(graphics, gold, None)
        else:
            store(0, GRP0, GRP1)
            emit(0x85, WSYNC)

    # The y=32..55 gap lets us reposition the same hardware sprites for the
    # player headings and then for the selected arrows. No sprite is visible
    # on a positioning line or on the line that applies HMOVE.
    store(black, COLUBK)
    store(5, NUSIZ0, NUSIZ1)
    position(32, 0)
    position(112, 1)
    fine_motion()
    wait(5, 'before_headings')
    for y in range(5):
        if y == 0:
            store(legend, COLUP0, COLUP1)
        store(word('P1', y), GRP0)
        store(word('P2', y), GRP1)
        emit(0x85, WSYNC)
    store(0, GRP0, GRP1)
    store(0, NUSIZ0, NUSIZ1)
    position(24, 0)
    position(104, 1)
    fine_motion()
    for i, fire in enumerate((FIRE0, FIRE1)):
        emit(0xA2, case_color, 0xA5, fire)
        branch(0xF0, f'button_color_{i}')
        emit(0xA2, red)
        mark(f'button_color_{i}')
        emit(0x86, COLUP0 + i)
    store(case_ink, COLUPF)
    wait(7, 'before_controllers')
    emit(0xA0, 0, 0x85, WSYNC)
    absolute(0x4C, 'buttons')

    def draw_button(port, fire):
        emit(0xA5, fire)
        branch(0xF0, f'unpressed_{port}')
        absolute(0xB9, 'button_down')
        absolute(0x4C, f'button_draw_{port}')
        mark(f'unpressed_{port}')
        absolute(0xB9, 'button_up')
        mark(f'button_draw_{port}')
        emit(0x85, GRP0 + port)

    mark('buttons')
    draw_button(0, FIRE0)
    absolute(0xB9, 'field1')  # LDA table,Y
    emit(0x85, PF1)
    absolute(0xB9, 'field2')
    emit(0x85, PF2)
    draw_button(1, FIRE1)
    emit(0xC8, 0xC0, len(button_up))
    branch(0xF0, 'after_buttons')
    emit(0x85, WSYNC)
    absolute(0x4C, 'buttons')
    mark('after_buttons')
    # Player 0 has finished drawing on the last button line. Start its
    # repositioning with that line's WSYNC, leaving player 1 visible to the right.
    store(0, GRP0)
    position(X0, 0, from_ram=True)
    store(0, GRP1)
    store(red, COLUP0, COLUP1)
    position(X1, 1, from_ram=True)
    emit(0xA2, case_ink, 0xA0, 72 - PANEL_TOP)
    # HMOVE takes the same three cycles as the branch into later ring lines.
    fine_motion()

    # The two field registers repeat for both cases. Select gold over the
    # guide or blue over the stick, with blue at the edges. Page-aligned
    # tables keep these writes on the same clocks for every row and arrow.
    mark('ring')
    emit(0x86, COLUPF)
    absolute(0xB9, 'field1')
    emit(0x85, PF1, 0xB1, ARROW0, 0x85, GRP0)
    absolute(0xB9, 'inner_inks')
    emit(0xEA, 0x85, COLUPF)
    absolute(0xB9, 'field2')
    emit(0x85, PF2, 0xEA, 0x86, COLUPF, 0xB1, ARROW1, 0x85, GRP1)
    absolute(0xB9, 'inner_inks')
    emit(0x85, COLUPF, 0xC8, 0xEA, 0x24, PORTS, 0xC0, 131 - PANEL_TOP, 0x86, COLUPF, 0x85, WSYNC)
    branch(0xD0, 'ring')

    mark('case_bottom')
    absolute(0xB9, 'field1')
    emit(0x85, PF1)
    absolute(0xB9, 'field2')
    emit(0x85, PF2, 0xC8, 0xC0, PANEL_END - PANEL_TOP, 0x85, WSYNC)
    branch(0xD0, 'case_bottom')

    store(0, PF1, PF2, GRP0, GRP1, ENAM0, ENAM1)
    wait(192 - PANEL_END, 'bottom')
    store(2, VBLANK)
    wait(30, 'overscan')
    absolute(0x4C, 'frame')

    # Coarse RESP timing in 15-pixel steps with a signed fine-motion offset.
    mark('position')
    emit(0x38, 0x85, WSYNC)
    mark('coarse')
    emit(0xE9, 15)
    branch(0xB0, 'coarse')
    emit(0x49, 7, 0x0A, 0x0A, 0x0A, 0x0A, 0x95, HMP0, 0x95, RESP0, 0x60)

    mark('directions')
    emit(0, 1, 2, 0, 3, 5, 7, 3, 4, 6, 8, 4, 0, 1, 2, 0)
    page_table('field1', [left for left, _ in field])
    page_table('field2', [right for _, right in field])
    page_table('button_up', button_up)
    page_table('button_down', button_down)
    page_table('inner_inks', inner_inks)
    for i, (_, sprite) in enumerate(sprites):
        page_table(f'sprite_{i}', sprite)
    for name, shift in (('arrow_lo', 0), ('arrow_hi', 8)):
        mark(name)
        emit(*((cart.labels[f'sprite_{i}'] >> shift) & 255 for i in range(len(sprites))))
    mark('arrow_x')
    emit(*(x + 3 for x, _ in sprites))
    return cart.binary()


if __name__ == '__main__':
    data = joystick_ports_cart()
    Path(sys.argv[1]).write_bytes(data)
    if len(sys.argv) == 3:
        lines = ['    ' + ', '.join(f'0x{value:02x}' for value in data[i:i + 16]) + ','
                 for i in range(0, len(data), 16)]
        header = '#pragma once\n#include <stdint.h>\nstatic const uint8_t joystickPortsCart[] = {\n'
        Path(sys.argv[2]).write_text(header + '\n'.join(lines) + '\n};\n', encoding='ascii')
