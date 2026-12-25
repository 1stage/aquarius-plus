from pathlib import Path
from struct import unpack_from
import sys


def read_modela(source: Path) -> bytes:
    data = source.read_bytes()
    if not data.startswith(b'\x05\x06MODELA'):
        raise ValueError('Expected the MODELA/III load-module header.')

    rom = bytearray(b'\xff' * 0x3800)
    offset = 8
    has_reset_vector = False
    while offset + 2 <= len(data):
        block, length = data[offset:offset + 2]
        offset += 2
        if block == 2 and length == 2 and offset + length == len(data) and has_reset_vector:
            return bytes(rom)
        if block != 1 or offset + 2 > len(data):
            break
        address = unpack_from('<H', data, offset)[0]
        offset += 2
        # The count includes the address bytes and wraps at 256.
        payload = (length - 2) % 256 or 256
        if address + payload > len(rom) or offset + payload > len(data):
            break
        has_reset_vector |= address == 0
        rom[address:address + payload] = data[offset:offset + payload]
        offset += payload
    raise ValueError('The load module has a missing or out-of-range ROM record.')


if __name__ == '__main__':
    source, output = map(Path, sys.argv[1:])
    rom = read_modela(source)
    with output.open('xb') as file:
        file.write(rom)
    print(f'Wrote {len(rom)} bytes to the local Model III ROM window image.')
