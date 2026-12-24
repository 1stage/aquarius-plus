from pathlib import Path
from struct import pack
import sys


def make_fixtures(folder: Path) -> None:
    folder.mkdir(parents=True, exist_ok=True)
    # Deliberate load-address overflow exercises rejection before RAM is written.
    (folder / '0 - Damaged.prg').write_bytes(bytes((0xff, 0xff, 0xea)))

    # Commodore BASIC tokens for 10 PRINT 314 followed by the program terminator.
    address = 0x0801
    line = pack('<H', 10) + b'\x99 314\x00'
    program = pack('<HH', address, address + 2 + len(line)) + line + b'\x00\x00'
    (folder / '1 - BASIC check.PRG').write_bytes(program)

    # $C000: LDA #5; STA $D020; RTS.
    (folder / '2 - VIC border.prg').write_bytes(bytes((0x00, 0xc0, 0xa9, 0x05, 0x8d, 0x20, 0xd0, 0x60)))


if __name__ == '__main__':
    make_fixtures(Path(sys.argv[1]))
