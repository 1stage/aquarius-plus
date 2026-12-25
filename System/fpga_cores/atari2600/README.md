# Atari 2600 FPGA pilot

The pilot boots the original **Joystick Check** cartridge shared with the [Windows pilot](../../emulator/examples/atari2600-pilot/README.md). It displays its 160×192 NTSC raster in a centered 480×384 window on fixed 640×480 VGA. The first board check covers both mirrored markers, cursor keys, Space or X, controller 1, warm reset, and return to built-in Aquarius+. Cartridge loading, banking, and audio are later work.

The controller and Ctrl+Tab overlay use the stock Aquarius+ ESP SPI protocol. The original 4 KiB ROM and two video buffers use FPGA memory. The Z80 bus is undriven, SRAM and cartridge selects stay inactive, and the ESP memory-master outputs are disconnected from the physical bus. Two synchronized flags transfer framebuffer ownership between the TIA and VGA clocks. The VGA side changes banks during vertical blanking.

## Reproduce the simulation

With Python 3, GHDL, and Icarus Verilog on `PATH`, run `python build.py sim` from this directory.

- The VHDL console boots the original cartridge, draws 160×192 active pixels, moves both markers to the right, and changes their color when fire is pressed.
- The Verilog framebuffer produces integer 3× horizontal and 2× vertical scaling, drops incomplete frames, and swaps complete banks during blanking.
- The Verilog board interface responds to the stock ESP core-info, keyboard, controller, and reset transactions. The test also issues an ESP memory write and observes inactive external memory selects and a high-impedance shared bus. The test substitutes clock primitives and the VHDL endpoints for this part.

The GHDL 5.1.1 synthesized console also passed a combined simulation with the Aquarius+ framebuffer. Yosys 0.72 with `synth_xilinx -family xc6s` mapped the board design to 1,953 LUT primitives and 28 `RAMB16BWER` blocks. Its structural check passed, and the mapped shared bus buffers, memory select levels, and controller return levels matched the simulated idle states. These are synthesis estimates. ISE placement, routing, and timing closure are still required for a usable bitstream.

## Build and package for hardware

1. Use AMD ISE 14.7 with Spartan-6 support. Run `python build.py build` with its command-line tools on `PATH`. The target is `XC6SLX9-2TQG144`. [AMD ISE documentation](https://docs.amd.com/r/en-US/ug1227-ise-vm-windows10/Introduction)
2. Review `build/atari.syr`, `atari_map.mrp`, `atari.par`, `atari.twr`, and the implemented I/O report. The checked-in package locations and I/O levels follow stock AQMS. Verify the specific board revision and its shared pins before loading. The two framebanks are designed for 24 block RAMs at 512×36; check the actual inference and utilization in the map report.
3. Run `python build.py package` after the implementation passes review. This creates `build/sd/cores/2600`. It pairs `a26p.core` with the stock AQMS temporary loader retargeted to the same-length filename, plus `CONTROLS.TXT`.
4. Copy the folder onto the test SD card. From built-in Aquarius+ BASIC, use `CD "/cores/2600"` followed by `RUN "goa26p.aqx"`. The loader calls `ESPCMD_LOADFPGA` (`$40`). Leave the built-in core available for recovery and keep stock ESP firmware.

The Windows `a26d.core` marker cannot configure a physical FPGA. Keep it on the emulator SD mount.

## Source

The console uses Retromaster's A2601, the T65 CPU, and the upstream TIA palette from [the MiSTer port at 59411dc](https://github.com/MiSTer-devel/Atari2600_MiSTer/tree/59411dc51e6fa489688f4a921489c48a1777d7de). The included source and license are under [`vendor/a2601`](vendor/a2601). The port uses VHDL-93-compatible instantiations and an explicit ROM, RIOT, and TIA read multiplexer for the internal bus. The Atari hardware wrapper is GPL-3.0-or-later. The [AQMS files](../aqms) are reused in place under the repository's MIT license.
