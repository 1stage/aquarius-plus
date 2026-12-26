# Atari 2600 FPGA pilot

The pilot reads one flat 2 KiB or 4 KiB NTSC `CART.BIN` from `/cores/2600sd` at startup. A 2 KiB image is mirrored over the cartridge address window. The original **Joystick Check** cartridge shared with the [Windows pilot](../../emulator/examples/atari2600-pilot/README.md) is the startup and error fallback. The core displays a 160×192 NTSC crop in a centered 480×384 window on fixed 640×480 VGA. The directory picker, bank switching, and audio are later work.

The controller and Ctrl+Tab overlay use the stock Aquarius+ ESP SPI protocol. **Tab** opens the Atari controls panel and reports the cartridge load state. The stock ESP UART file protocol reads the SD image, and the FPGA writes it into the first 4 KiB of external SRAM page 31. The SRAM controller uses the AQMS bus-grant convention. It waits for BUSACK on boards with an external Z80 and disables its shared bus drivers and memory strobes if ownership is lost. The original diagnostic and two VGA buffers use FPGA memory. VGA changes buffers during vertical blanking.

## Reproduce the simulation

With Python 3, GHDL, and Icarus Verilog on `PATH`, run `python build.py sim` from this directory.

- The VHDL console boots the original cartridge and a green-background variant through a 25 ns SRAM read model. It draws 160×192 active pixels, moves both markers to the right, and changes their color when fire is pressed.
- The Verilog framebuffer produces integer 3× horizontal and 2× vertical scaling, drops incomplete frames, and swaps complete banks during blanking.
- The SD test uses the stock serial framing and checks the 10 ns and 25 ns SRAM models for 2 KiB and 4 KiB transfers. It also exercises missing and oversized cartridges, including bus release before and after a hardware grant.
- The Verilog board interface checks stock ESP core-info, keyboard, controller and reset transactions, Tab Help, and bus isolation without a grant. It substitutes clock primitives and the VHDL endpoints for this part.

The [first FPGA pilot passed on the Aquarius+ board](../../docs/CORE_HARDWARE_SMOKE_TESTS.md#atari-2600-hardware-bring-up), including the built-in diagnostic, keyboard controls, reset, and return to Aquarius+. The simulations above cover the new SD and SRAM paths.

ISE 14.7 routed the SD-loader build with zero timing errors and zero bitstream DRC errors. It uses 2,314 of 5,720 LUTs and 28 of 32 block RAMs. All 99 package pins match the stock AQMS locations and I/O levels. The routed netlist shows output-enable controls for the shared SRAM address and data, open-drain BUSREQ, and an inactive expansion-cartridge select. The SD-loader build is awaiting its first physical test.

## Build and package for hardware

1. Use AMD ISE 14.7 with Spartan-6 support. Run `python build.py build` with its command-line tools on `PATH`. The target is `XC6SLX9-2TQG144`. [AMD ISE documentation](https://docs.amd.com/r/en-US/ug1227-ise-vm-windows10/Introduction)
2. Review `build/atari.syr`, `atari_map.mrp`, `atari.par`, `atari.twr`, and `atari_pad.csv`. The checked-in I/O locations and levels follow stock AQMS. Verify the specific board revision and its shared pins before loading. Each frame uses six 1024-word pages with two block RAMs per page. This keeps both buffers in block RAM when XST packs the design.
3. Run `python build.py package` after the implementation passes review. This creates `build/sd/cores/2600sd` with `2600.core`, `go2600.aqx`, and `CONTROLS.TXT`. Add a cartridge as `CART.BIN`, or supply `--cartridge path/to/cart.bin` when packaging.
4. Copy the folder onto the test SD card. From built-in Aquarius+ BASIC, use `CD "/cores/2600sd"` followed by `RUN "go2600.aqx"`. The launcher calls `ESPCMD_LOADFPGA` (`$40`). Press **Tab** to check the load status. Use the stock Ctrl+Tab menu to return to built-in Aquarius+.

The Windows `a26d.core` marker cannot configure a physical FPGA. Keep it on the emulator SD mount.

## Source

The console uses Retromaster's A2601, the T65 CPU, and the upstream TIA palette from [the MiSTer port at 59411dc](https://github.com/MiSTer-devel/Atari2600_MiSTer/tree/59411dc51e6fa489688f4a921489c48a1777d7de). The included source and license are under [`vendor/a2601`](vendor/a2601). The port uses VHDL-93-compatible instantiations and an explicit ROM, RIOT, and TIA read multiplexer for the internal bus. The Atari hardware wrapper is GPL-3.0-or-later. The [AQMS files](../aqms) are reused in place under the repository's MIT license.
