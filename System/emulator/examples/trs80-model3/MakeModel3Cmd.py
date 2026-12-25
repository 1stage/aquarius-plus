from pathlib import Path
from struct import pack
import sys


def program() -> bytes:
    address = 0x5200
    screen = 0x3E82
    message = b'MODEL III CMD LOADED'
    # LD HL,message; LD DE,screen; LD BC,length; LDIR; HALT.
    code = (b'\x21' + pack('<H', address + 12) + b'\x11' + pack('<H', screen)
            + b'\x01' + pack('<H', len(message)) + b'\xed\xb0\x76' + message)
    return b'\x05\x07AQCHECK' + bytes((1, len(code) + 2)) + pack('<H', address) + code + pack('<BBH', 2, 2, address)


if __name__ == '__main__':
    with Path(sys.argv[1]).open('xb') as target:
        target.write(program())
