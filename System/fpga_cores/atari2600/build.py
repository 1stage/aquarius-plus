#!/usr/bin/env python3
"""Simulate the Atari hardware pilot or implement it with ISE 14.7."""

import argparse
from pathlib import Path
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parent
ATARI = ROOT / 'vendor/a2601'
SHARED = ROOT.parent / 'aqms/src/aqp_shared'
PILOT = ROOT.parent.parent / 'emulator/examples/atari2600-pilot'
BUILD = ROOT / 'build'
PART = 'xc6slx9-2-tqg144'

VHDL = [ATARI / name for name in (
    'T65_Pack.vhd', 'T65_ALU.vhd', 'T65_MCode.vhd', 'T65.vhd', 'A6507.vhd', 'A6532.vhd',
    'Common.vhd', 'NTSCLookups.vhd', 'VGAColorTable.vhd', 'audio_argh2600.vhd',
    'TIA.vhd', 'A2601Core.vhd',
)] + [BUILD / 'joystick_rom.vhd', ROOT / 'src/atari_console.vhd']

SHARED_LOGIC = [SHARED / f'{name}.v' for name in (
    'aqp_clkctrl', 'aqp_esp_spi', 'aqp_spislave', 'aqp_overlay', 'aqp_ovl_text_ram',
    'aqp_ovl_font_ram', 'aqp_ovl_palette', 'aqp_video_timing', 'reset_sync',
)]
FRAMEBUFFER = ROOT / 'src/atari_framebuffer.v'
TOP = ROOT / 'src/atari_top.v'


def tool(name):
    executable = shutil.which(name)
    if not executable:
        raise SystemExit(f'{name} is missing from PATH')
    return executable


def run(*args):
    print(' '.join(map(str, args)), flush=True)
    subprocess.run(args, cwd=BUILD, check=True)


def generate_rom():
    cartridge = BUILD / 'joystick.a26'
    run(sys.executable, PILOT / 'MakeJoystickCart.py', cartridge)
    data = cartridge.read_bytes()
    if len(data) != 4096:
        raise ValueError('Expected a 4 KiB cartridge')
    # Indexed aggregate entries keep the generated source readable in ISE.
    words = [f'{address} => x"{value:02X}"' for address, value in enumerate(data) if value]
    rows = [', '.join(words[i:i + 8]) for i in range(0, len(words), 8)]
    VHDL[-2].write_text(
        'library ieee;\nuse ieee.std_logic_1164.all;\npackage joystick_rom is\n'
        '    type rom_t is array (0 to 4095) of std_logic_vector(7 downto 0);\n'
        '    constant cartridge : rom_t := (\n        ' + ',\n        '.join(rows) +
        ',\n        others => x"00");\nend package;\n', encoding='ascii',
    )


def simulate(ghdl, iverilog, vvp):
    options = ('--std=93', '-fsynopsys', '-fexplicit')
    run(ghdl, '-a', *options, *VHDL, ROOT / 'sim/console_tb.vhd')
    run(ghdl, '-r', *options, 'console_tb', '--ieee-asserts=disable', '--stop-time=171ms')
    run(iverilog, '-g2012', '-s', 'framebuffer_tb', '-o', 'framebuffer_tb.vvp',
        SHARED / 'aqp_video_timing.v', FRAMEBUFFER, ROOT / 'sim/framebuffer_tb.v')
    run(vvp, 'framebuffer_tb.vvp')
    run(iverilog, '-g2012', '-s', 'board_tb', '-o', 'board_tb.vvp', *SHARED_LOGIC[1:],
        FRAMEBUFFER, TOP, ROOT / 'sim/board_tb.v')
    run(vvp, 'board_tb.vvp')


def implement():
    xst, ngdbuild, mapper, par, trce, bitgen = map(tool, ('xst', 'ngdbuild', 'map', 'par', 'trce', 'bitgen'))
    (BUILD / 'atari.bit').unlink(missing_ok=True)
    (BUILD / 'atari.prj').write_text(
        ''.join(f'vhdl work "{path.as_posix()}"\n' for path in VHDL) +
        ''.join(f'verilog work "{path.as_posix()}"\n' for path in [*SHARED_LOGIC, FRAMEBUFFER, TOP]),
        encoding='ascii',
    )
    (BUILD / 'atari.xst').write_text(
        'run\n-ifn atari.prj\n-ifmt mixed\n-ofn atari.ngc\n-ofmt NGC\n'
        f'-top atari_top\n-p {PART}\n-opt_mode Speed\n-opt_level 2\n', encoding='ascii',
    )
    run(xst, '-ifn', 'atari.xst', '-ofn', 'atari.syr')
    run(ngdbuild, '-p', PART, '-uc', ROOT / 'src/atari_top.ucf', 'atari.ngc', 'atari.ngd')
    run(mapper, '-p', PART, '-w', '-ol', 'high', '-convert_bram8', '-o', 'atari_map.ncd', 'atari.ngd', 'atari.pcf')
    run(par, '-w', '-ol', 'high', 'atari_map.ncd', 'atari.ncd', 'atari.pcf')
    run(trce, '-v', '10', '-u', '10', '-o', 'atari.twr', 'atari.ncd', 'atari.pcf')
    timing = (BUILD / 'atari.twr').read_text(encoding='ascii', errors='replace')
    if 'All constraints were met.' not in timing:
        raise SystemExit('Timing is unverified. Review build/atari.twr before building a bitstream.')
    run(bitgen, '-w', '-g', 'StartupClk:CCLK', '-g', 'UnusedPin:Pullnone', 'atari.ncd', 'atari.bit', 'atari.pcf')
    print('Review atari.syr, atari_map.mrp, atari.par, atari.twr and the target pinout before staging atari.bit.')


def package():
    bitstream = (BUILD / 'atari.bit').read_bytes()
    if len(bitstream) < 100_000 or b'6slx9tqg144\0' not in bitstream[:256] or b'\xaa\x99\x55\x66' not in bitstream[:512]:
        raise SystemExit('Expected an ISE bitstream for the XC6SLX9 TQG144')
    if 'All constraints were met.' not in (BUILD / 'atari.twr').read_text(encoding='ascii', errors='replace'):
        raise SystemExit('The implementation timing report is not passing.')

    root = ROOT.parents[2]
    launcher = (root / 'EndUser/sdcard/cores/aqms/goaqms.aqx').read_bytes()
    old_name, new_name = b'aqms.core\0', b'a26p.core\0'
    if launcher.count(old_name) != 1 or len(old_name) != len(new_name):
        raise SystemExit('The stock temporary loader changed. Review it before packaging.')

    folder = BUILD / 'sd/cores/2600'
    folder.mkdir(parents=True, exist_ok=True)
    (folder / 'a26p.core').write_bytes(bitstream)
    (folder / 'goa26p.aqx').write_bytes(launcher.replace(old_name, new_name))
    shutil.copyfile(ROOT / 'CONTROLS.TXT', folder / 'CONTROLS.TXT')
    print(folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=('sim', 'build', 'package'))
    parser.add_argument('--ghdl', default='ghdl')
    parser.add_argument('--iverilog', default='iverilog')
    parser.add_argument('--vvp', default='vvp')
    args = parser.parse_args()
    BUILD.mkdir(exist_ok=True)
    if args.command == 'sim':
        generate_rom()
        simulate(tool(args.ghdl), tool(args.iverilog), tool(args.vvp))
    elif args.command == 'build':
        generate_rom()
        implement()
    else:
        package()


if __name__ == '__main__':
    main()
