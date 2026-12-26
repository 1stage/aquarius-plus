# Atari 2600 FPGA pilot

The pilot boots the original **Joystick Check** cartridge shared with the [Windows pilot](../../emulator/examples/atari2600-pilot/README.md). It displays its 160×192 NTSC raster in a centered 480×384 window on fixed 640×480 VGA. The first board check covers both mirrored markers, cursor keys, Space or X, controller 1, warm reset, and return to built-in Aquarius+. Cartridge loading, banking, and audio are later work.

The controller and Ctrl+Tab overlay use the stock Aquarius+ ESP SPI protocol. The original 4 KiB ROM and two video buffers use FPGA memory. The Z80 bus is undriven, SRAM and cartridge selects stay inactive, and the ESP memory-master outputs are disconnected from the physical bus. Two synchronized flags transfer framebuffer ownership between the TIA and VGA clocks. The VGA side changes banks during vertical blanking.

## Reproduce the simulation

With Python 3, GHDL, and Icarus Verilog on `PATH`, run `python build.py sim` from this directory.

- The VHDL console boots the original cartridge, draws 160×192 active pixels, moves both markers to the right, and changes their color when fire is pressed.
- The Verilog framebuffer produces integer 3× horizontal and 2× vertical scaling, drops incomplete frames, and swaps complete banks during blanking.
- The Verilog board interface responds to the stock ESP core-info, keyboard, controller, and reset transactions. The test also issues an ESP memory write and observes inactive external memory selects and a high-impedance shared bus. The test substitutes clock primitives and the VHDL endpoints for this part.

The GHDL 5.1.1 synthesized console also passed a combined simulation with the Aquarius+ framebuffer. ISE 14.7 placed, routed, and generated the hardware image with zero timing errors and zero bitstream DRC errors. The routed design uses 1,434 of 5,720 slice LUTs and 30 of 32 block RAMs. The 99 routed pad positions and LVTTL settings match stock AQMS, and all 39 shared bus and expansion lines are input-only. The routed netlist confirms that external memory selects stay inactive, the controller return pins stay low, and SPI chip select controls the MISO output enable.

The [first test on the Aquarius+ board](../../docs/CORE_HARDWARE_SMOKE_TESTS.md#atari-2600-hardware-bring-up) passed. The SD launcher started the joystick cartridge, VGA showed both mirrored markers, the arrow keys moved them, and Space changed their color. Ctrl+Esc restarted the diagnostic, and the overlay returned the board to built-in BASIC.

## Build and package for hardware

1. Use AMD ISE 14.7 with Spartan-6 support. Run `python build.py build` with its command-line tools on `PATH`. The target is `XC6SLX9-2TQG144`. [AMD ISE documentation](https://docs.amd.com/r/en-US/ug1227-ise-vm-windows10/Introduction)
2. Review `build/atari.syr`, `atari_map.mrp`, `atari.par`, `atari.twr`, and `atari_pad.csv`. The checked-in I/O locations and levels follow stock AQMS. Verify the specific board revision and its shared pins before loading. Each frame uses six 1024-word pages with two block RAMs per page. This keeps both buffers in block RAM when XST packs the design.
3. Run `python build.py package` after the implementation passes review. This creates `build/sd/cores/2600`. It pairs `a26p.core` with the stock AQMS temporary loader retargeted to the same-length filename, plus `CONTROLS.TXT`.
4. Copy the folder onto the test SD card. From built-in Aquarius+ BASIC, use `CD "/cores/2600"` followed by `RUN "goa26p.aqx"`. The loader calls `ESPCMD_LOADFPGA` (`$40`). Leave the built-in core available for recovery and keep stock ESP firmware.

The Windows `a26d.core` marker cannot configure a physical FPGA. Keep it on the emulator SD mount.

## Source

The console uses Retromaster's A2601, the T65 CPU, and the upstream TIA palette from [the MiSTer port at 59411dc](https://github.com/MiSTer-devel/Atari2600_MiSTer/tree/59411dc51e6fa489688f4a921489c48a1777d7de). The included source and license are under [`vendor/a2601`](vendor/a2601). The port uses VHDL-93-compatible instantiations and an explicit ROM, RIOT, and TIA read multiplexer for the internal bus. The Atari hardware wrapper is GPL-3.0-or-later. The [AQMS files](../aqms) are reused in place under the repository's MIT license.
