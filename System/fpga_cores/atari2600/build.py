#!/usr/bin/env python3
"""Simulate the Atari hardware pilot or implement it with ISE 14.7."""

import argparse
from pathlib import Path
import re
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
)] + [BUILD / 'joystick_rom.vhd', ROOT / 'src/atari_cart_map.vhd', ROOT / 'src/atari_dpc.vhd',
      ROOT / 'src/atari_console.vhd']

SHARED_LOGIC = [SHARED / f'{name}.v' for name in (
    'aqp_clkctrl', 'aqp_esp_spi', 'aqp_spislave', 'aqp_overlay', 'aqp_ovl_text_ram',
    'aqp_ovl_font_ram', 'aqp_ovl_palette', 'aqp_video_timing', 'reset_sync',
    'aqp_pwm_dac',
)]
UART_LOGIC = [SHARED / f'aqp_esp_uart{suffix}.v' for suffix in ('', '_fifo', '_rx', '_tx')]
SRAM_MODELS = [SHARED.parent / 'sim' / f'{name}.v' for name in ('is61c5128as', 'is61lv5128al')]
FRAMEBUFFER = ROOT / 'src/atari_framebuffer.v'
AUDIO = ROOT / 'src/atari_audio.v'
TOP = ROOT / 'src/atari_top.v'
HAND_CONTROLLER = ROOT / 'src/atari_hand_controller.v'
SRAM = ROOT / 'src/atari_cart_sram.v'
DETECTOR = ROOT / 'src/atari_cart_detect.v'
LOADER = ROOT / 'src/atari_sd_loader.v'
BROWSER = ROOT / 'src/atari_cart_browser.v'
MENU = ROOT / 'src/atari_cart_menu.v'
HELP = ROOT / 'src/atari_help.v'
HELP_FONT = BUILD / 'atari_help_font.v'


def generate_help_font():
    font = (ROOT.parents[1] / 'esp32/main/assets/ovl_font.chr').read_bytes()
    words = []
    for character in range(32, 127):
        for row, bits in enumerate(font[character * 8:character * 8 + 8]):
            if bits:
                words.append(f"    11'd{character * 8 + row}: bits = 8'h{bits:02x};")
    HELP_FONT.write_text(
        'module atari_help_font(input [7:0] character, input [2:0] row, output reg [7:0] bits);\n'
        'always @* begin\n  case ({character, row})\n' + '\n'.join(words) +
        "\n    default: bits = 8'h00;\n  endcase\nend\nendmodule\n", encoding='ascii',
    )


def generate_ntsc_palette():
    # The board uses only NTSC and the upper four bits of each VGA channel.
    # Keep the same colors and one-cycle lookup without reserving a block RAM.
    table = (ATARI / 'VGAColorTable.vhd').read_text(encoding='ascii')
    colors = {}
    for index, rgb in re.findall(r'when x"([0-9a-f]{4})" => outColor <= x"([0-9a-f]{6})";', table, re.I):
        address = int(index, 16)
        if address < 128:
            colors[address] = rgb[::2]
    if set(colors) != set(range(128)):
        raise ValueError('Expected 128 NTSC colors in the vendor palette')
    palette = BUILD / 'atari_ntsc_palette.v'
    palette.write_text(
        'module atari_ntsc_palette(input clk, input [6:0] color, output reg [11:0] rgb);\n'
        '(* rom_style = "distributed", ram_style = "distributed" *) reg [11:0] ntsc [0:127];\n'
        'initial begin\n' +
        ''.join(f"    ntsc[{index}] = 12'h{colors[index]};\n" for index in range(128)) +
        'end\nalways @(posedge clk) rgb <= ntsc[color];\nendmodule\n',
        encoding='ascii',
    )
    return palette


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
    run(sys.executable, '-B', PILOT / 'MakeJoystickPortsCheckCart.py', cartridge)
    data = cartridge.read_bytes()
    if len(data) != 4096:
        raise ValueError('Expected a 4 KiB cartridge')
    # Indexed aggregate entries keep the generated source readable in ISE.
    words = [f'{address} => x"{value:02X}"' for address, value in enumerate(data) if value]
    rows = [', '.join(words[i:i + 8]) for i in range(0, len(words), 8)]
    (BUILD / 'joystick_rom.vhd').write_text(
        'library ieee;\nuse ieee.std_logic_1164.all;\npackage joystick_rom is\n'
        '    type rom_t is array (0 to 4095) of std_logic_vector(7 downto 0);\n'
        '    constant cartridge : rom_t := (\n        ' + ',\n        '.join(rows) +
        ',\n        others => x"00");\nend package;\n', encoding='ascii',
    )


def write_cart_hex(cartridge, output):
    output.write_text(''.join(f'{byte:02X}\n' for byte in cartridge.read_bytes()), encoding='ascii')


def simulate(ghdl, iverilog, vvp):
    simple_cart = BUILD / 'joystick-simple.a26'
    run(sys.executable, '-B', PILOT / 'MakeJoystickCart.py', simple_cart)
    legacy_test = bytearray(simple_cart.read_bytes())
    if legacy_test[17:21] != bytes.fromhex('A9 82 85 09'):
        raise ValueError("The simple diagnostic's background initialization moved")
    legacy_test[18] = 0xC8
    simple_cart.write_bytes(legacy_test)
    write_cart_hex(simple_cart, BUILD / 'joystick-green.hex')
    run(iverilog, '-g2012', '-s', 'cart_browser_tb', '-o', 'cart_browser_tb.vvp',
        BROWSER, ROOT / 'sim/cart_browser_tb.v')
    run(vvp, 'cart_browser_tb.vvp')
    run(iverilog, '-g2012', '-s', 'cart_menu_tb', '-o', 'cart_menu_tb.vvp',
        MENU, HELP_FONT, ROOT / 'sim/cart_menu_tb.v')
    run(vvp, 'cart_menu_tb.vvp')
    options = ('--std=93', '-fsynopsys', '-fexplicit')
    audio_cart = BUILD / 'TIA Audio Check.a26'
    idle_cart = BUILD / 'TIA Idle Watch.a26'
    raster_cart = BUILD / 'Playfield Timing Check.a26'
    run(sys.executable, '-B', PILOT / 'MakeTiaAudioCheckCart.py', audio_cart)
    run(sys.executable, '-B', PILOT / 'MakeTiaAudioCheckCart.py', idle_cart, '--trace-input')
    run(sys.executable, '-B', PILOT / 'MakeRasterCheckCart.py', raster_cart)
    write_cart_hex(audio_cart, BUILD / 'tia-audio-check.hex')
    write_cart_hex(idle_cart, BUILD / 'tia-idle-watch.hex')
    write_cart_hex(raster_cart, BUILD / 'playfield-timing-check.hex')
    run(ghdl, '-a', *options, *VHDL, ROOT / 'sim/console_tb.vhd', ROOT / 'sim/audio_tb.vhd',
        ROOT / 'sim/raster_tb.vhd', ROOT / 'sim/video_reset_tb.vhd', ROOT / 'sim/dpc_tb.vhd')
    run(ghdl, '-r', *options, 'dpc_tb', '--ieee-asserts=disable', '--assert-level=error')
    run(ghdl, '-r', *options, 'audio_tb', '--ieee-asserts=disable', '--assert-level=error')
    run(ghdl, '-r', *options, 'raster_tb', '--ieee-asserts=disable', '--assert-level=error')
    run(ghdl, '-r', *options, 'video_reset_tb', '--ieee-asserts=disable', '--assert-level=error')
    run(iverilog, '-g2012', '-s', 'audio_dac_tb', '-o', 'audio_dac_tb.vvp',
        SHARED / 'aqp_pwm_dac.v', AUDIO, ROOT / 'sim/audio_dac_tb.v')
    run(vvp, 'audio_dac_tb.vvp')
    run(ghdl, '-r', *options, 'console_tb', '-gtest_ports=true',
        '--ieee-asserts=disable', '--stop-time=341ms')
    run(ghdl, '-r', *options, 'console_tb', '-gexternal_cart=true', '--ieee-asserts=disable', '--stop-time=171ms')
    run(sys.executable, '-B', PILOT / 'MakeBankingTestCarts.py', BUILD / 'banking')
    for mode, name in enumerate(('f8', 'f6', 'f4'), 2):
        banked = BUILD / f'banking-{name}.hex'
        write_cart_hex(BUILD / 'banking' / f'Bank Switching Check.{name}', banked)
        run(ghdl, '-r', *options, 'console_tb', '-gexternal_cart=true', f'-gcart_file={banked.name}',
            f'-gmapper={mode}', '--ieee-asserts=disable', '--stop-time=171ms')
    mapper_carts = BUILD / 'mapper-checks'
    run(sys.executable, '-B', PILOT / 'MakeFpgaMapperCarts.py', mapper_carts)
    for mode, name in (
        (5, '1 KiB Mirror Check'), (8, 'F8 Superchip Check'), (9, 'F6 Superchip Check'),
        (10, 'F4 Superchip Check'), (6, 'CBS RAM Plus Check'), (11, 'Parker Brothers E0 Check'),
        (12, 'Activision FE Check'), (13, 'Tigervision 3F 4 KiB Check.3f'),
        (13, 'Tigervision 3F Check'), (13, 'Tigervision 3F 32 KiB Check'),
        (14, 'M Network E7 8 KiB Check'), (14, 'M Network E7 12 KiB Check'), (14, 'M Network E7 Check'),
    ):
        source = mapper_carts / (name if name.endswith('.3f') else f'{name}.a26')
        mapped = BUILD / f'{source.stem}.hex'
        write_cart_hex(source, mapped)
        last_bank = max(0, source.stat().st_size // 2048 - 1)
        run(ghdl, '-r', *options, 'console_tb', '-gexternal_cart=true', f'-gcart_file={mapped.name}',
            f'-gmapper={mode}', f'-glast_bank={last_bank}', '--ieee-asserts=disable', '--stop-time=171ms')
    ports_cart = mapper_carts / 'Joystick Ports Check.a26'
    ports_hex = BUILD / 'joystick-ports.hex'
    run(sys.executable, '-B', PILOT / 'MakeJoystickPortsCheckCart.py', ports_cart)
    write_cart_hex(ports_cart, ports_hex)
    run(ghdl, '-r', *options, 'console_tb', '-gexternal_cart=true', '-gtest_ports=true',
        f'-gcart_file={ports_hex.name}', '--ieee-asserts=disable', '--stop-time=341ms')
    run(iverilog, '-g2012', '-s', 'framebuffer_tb', '-o', 'framebuffer_tb.vvp',
        SHARED / 'aqp_video_timing.v', FRAMEBUFFER, ROOT / 'sim/framebuffer_tb.v')
    run(vvp, 'framebuffer_tb.vvp')
    run(iverilog, '-g2012', '-s', 'framebuffer_pair_tb', '-o', 'framebuffer_pair_tb.vvp',
        SHARED / 'aqp_video_timing.v', FRAMEBUFFER, ROOT / 'sim/framebuffer_pair_tb.v')
    run(vvp, 'framebuffer_pair_tb.vvp')
    run(iverilog, '-g2012', '-s', 'sd_cart_tb', '-o', 'sd_cart_tb.vvp',
        *UART_LOGIC, *SRAM_MODELS, SRAM, DETECTOR, LOADER, ROOT / 'sim/sd_cart_tb.v')
    run(vvp, 'sd_cart_tb.vvp')
    run(iverilog, '-g2012', '-s', 'board_tb', '-o', 'board_tb.vvp', *SHARED_LOGIC[1:],
        *UART_LOGIC, SRAM, DETECTOR, LOADER, BROWSER, MENU, FRAMEBUFFER, HELP, HELP_FONT,
        BUILD / 'atari_help_layout.v',
        generate_ntsc_palette(), AUDIO, HAND_CONTROLLER, TOP, ROOT / 'sim/board_tb.v')
    run(vvp, 'board_tb.vvp')


def implement():
    xst, ngdbuild, mapper, par, trce, bitgen = map(tool, ('xst', 'ngdbuild', 'map', 'par', 'trce', 'bitgen'))
    (BUILD / 'atari.bit').unlink(missing_ok=True)
    (BUILD / 'atari.prj').write_text(
        ''.join(f'vhdl work "{path.as_posix()}"\n' for path in VHDL) +
        ''.join(f'verilog work "{path.as_posix()}"\n' for path in [
            *SHARED_LOGIC, *UART_LOGIC, SRAM, DETECTOR, LOADER, BROWSER, MENU, FRAMEBUFFER, HELP, HELP_FONT,
            BUILD / 'atari_help_layout.v', generate_ntsc_palette(), AUDIO, HAND_CONTROLLER, TOP,
        ]),
        encoding='ascii',
    )
    (BUILD / 'atari.xst').write_text(
        'run\n-ifn atari.prj\n-ifmt mixed\n-ofn atari.ngc\n-ofmt NGC\n'
        # Fit DPC and both framebuffer banks on the stock LX9.
        f'-top atari_top\n-p {PART}\n-opt_mode Area\n-opt_level 2\n-bram_utilization_ratio 100\n',
        encoding='ascii',
    )
    run(xst, '-ifn', 'atari.xst', '-ofn', 'atari.syr')
    run(ngdbuild, '-p', PART, '-uc', ROOT / 'src/atari_top.ucf', 'atari.ngc', 'atari.ngd')
    run(mapper, '-p', PART, '-w', '-ol', 'high', '-convert_bram8', '-lc', 'area',
        '-o', 'atari_map.ncd', 'atari.ngd', 'atari.pcf')
    run(par, '-w', '-ol', 'high', 'atari_map.ncd', 'atari.ncd', 'atari.pcf')
    run(trce, '-v', '10', '-u', '10', '-o', 'atari.twr', 'atari.ncd', 'atari.pcf')
    timing = (BUILD / 'atari.twr').read_text(encoding='ascii', errors='replace')
    if 'All constraints were met.' not in timing:
        raise SystemExit('Timing is unverified. Review build/atari.twr before building a bitstream.')
    run(bitgen, '-w', '-g', 'StartupClk:CCLK', '-g', 'UnusedPin:Pullnone', 'atari.ncd', 'atari.bit', 'atari.pcf')
    print('Review atari.syr, atari_map.mrp, atari.par, atari.twr and the target pinout before staging atari.bit.')


def package(cartridge):
    bitstream = (BUILD / 'atari.bit').read_bytes()
    if len(bitstream) < 100_000 or b'6slx9tqg144\0' not in bitstream[:256] or b'\xaa\x99\x55\x66' not in bitstream[:512]:
        raise SystemExit('Expected an ISE bitstream for the XC6SLX9 TQG144')
    if 'All constraints were met.' not in (BUILD / 'atari.twr').read_text(encoding='ascii', errors='replace'):
        raise SystemExit('The implementation timing report is not passing.')

    root = ROOT.parents[2]
    launcher = (root / 'EndUser/sdcard/cores/aqms/goaqms.aqx').read_bytes()
    old_name, new_name = b'aqms.core\0', b'2600.core\0'
    if launcher.count(old_name) != 1 or len(old_name) != len(new_name):
        raise SystemExit('The stock temporary loader changed. Review it before packaging.')

    if cartridge is not None:
        data = cartridge.read_bytes()
        if len(data) not in (1024, 2048, 4096, 8192, 12288, 16384, 32768) and not 10240 <= len(data) <= 10496:
            raise SystemExit('The startup cartridge size is unsupported. See README.md for supported NTSC formats.')
    folder = BUILD / 'sd/cores/2600'
    roms = folder / 'roms'
    roms.mkdir(parents=True, exist_ok=True)
    (folder / '2600.core').write_bytes(bitstream)
    # The stock hardware overlay draws a trailing LF as an arrow glyph.
    (folder / '2600.coreinfo').write_bytes(b'Atari 2600')
    (folder / 'go2600.aqx').write_bytes(launcher.replace(old_name, new_name))
    shutil.copyfile(ROOT / 'CONTROLS.TXT', folder / 'CONTROLS.TXT')
    hardware_checks = roms / 'Hardware Checks'
    hardware_checks.mkdir(exist_ok=True)
    joytest = hardware_checks / 'Joystick Ports Check.a26'
    python = sys.executable
    run(python, '-B', PILOT / 'MakeJoystickPortsCheckCart.py', joytest)
    run(python, '-B', PILOT / 'MakeDpcAudioCheckCart.py', hardware_checks / 'DPC Audio Check.dpc')
    run(python, '-B', PILOT / 'MakeDpcAudioCheckCart.py', hardware_checks / 'DPC Bad Vector.dpc', '--bad-reset-vector')
    run(python, '-B', PILOT / 'MakeTiaAudioCheckCart.py', roms / 'TIA Audio Check.a26')
    run(python, '-B', PILOT / 'MakeTiaAudioCheckCart.py', hardware_checks / 'TIA Idle Watch.a26', '--trace-input')
    run(python, '-B', PILOT / 'MakeRasterCheckCart.py', hardware_checks / 'Playfield Timing Check.a26')
    run(python, '-B', PILOT / 'MakeColorTestCarts.py', hardware_checks, '--standard', 'NTSC')
    run(python, '-B', PILOT / 'MakeBankingTestCarts.py', hardware_checks)
    run(python, '-B', PILOT / 'MakeFpgaMapperCarts.py', hardware_checks)
    (hardware_checks / 'Invalid Cartridge.a26').write_bytes(bytes(1024))

    startup = roms / 'CART.BIN'
    if cartridge is not None:
        startup.write_bytes(data)
    elif not startup.exists():
        shutil.copyfile(joytest, startup)
    print(folder)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=('sim', 'build', 'package'))
    parser.add_argument('--ghdl', default='ghdl')
    parser.add_argument('--iverilog', default='iverilog')
    parser.add_argument('--vvp', default='vvp')
    parser.add_argument('--cartridge', type=Path, help='Optional cartridge image for the local SD package')
    args = parser.parse_args()
    BUILD.mkdir(exist_ok=True)
    if args.command in ('sim', 'build'):
        run(sys.executable, '-B', PILOT / 'GenerateAtariHelp.py', 'verilog', BUILD / 'atari_help_layout.v')
    if args.command == 'sim':
        generate_rom()
        generate_help_font()
        simulate(tool(args.ghdl), tool(args.iverilog), tool(args.vvp))
    elif args.command == 'build':
        generate_rom()
        generate_help_font()
        implement()
    else:
        package(args.cartridge)


if __name__ == '__main__':
    main()
