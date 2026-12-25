# Alternate core hardware smoke tests

These results were reported by a tester on a physical Aquarius+ running Aquarius+ OS V1.8 with stock ESP firmware. The PCB revision and ESP firmware version were not recorded.

| Core | Check | Result |
| --- | --- | --- |
| Stock AQMS | Launch from SD, play the test game, and warm-reset | Passed |
| Stock AQMS | Change active core through Ctrl+Tab and power-cycle | The stock overlay switched immediately. The board powered up in built-in Aquarius+. |
| ZX128 | Load a 128K BASIC snapshot and a 48K keyboard test | Both passed. Disable **Keyboard to hand ctrl mapping** if it intercepts **F1**, the snapshot browser shortcut. |
| C64 | BASIC keyboard input and D64 program load | `PRINT 6` printed `6`. `DISKCHK.D64` → `CHECK` ran and printed `314`. |
| C64 | F10 restart in either direction | Both presses returned to `READY.`. The output video standard was not measured independently. |
| C64 | F12 browser and snapshot save/restore | The restored BASIC program printed `73`. |
| C64 | F11 joystick port selection | The held direction moved to the other port after switching. |
| C64 | Load and run a standard cassette image through F12 | `TAPCHECK.TAP` ran and printed `271`. The fixture is an original BASIC program recorded through the C64 KERNAL `SAVE` routine. |

## Open display findings

- **ZX128:** Static vertical edges shimmered with the VGA monitor reporting 640×480, 31.5 kHz horizontal, 60 Hz vertical, and a 25.2 MHz pixel clock. Monitor Auto Adjust did not clear it. The stock Aquarius+ vertical-stripe pattern was steady on the same monitor and cable. The ZX128 video implementation is unknown from the compiled hardware package.
- **C64:** The Ctrl+Tab overlay remains usable in the 800×600 build. Its right vertical border sits inside the ends of the horizontal borders and the selected row extends beyond it. Compare the left and right overlay boundaries, text and font memory latency, and pixel addressing against the stock 40-column overlay in [`aqp_overlay.v`](../fpga_cores/aqplus/src/aqp_shared/aqp_overlay.v) when the C64 RTL is available.

## Atari 2600 hardware bring-up

Use an original embedded 4 KiB joystick diagnostic first. Once implemented, verify stable VGA, keyboard cursor directions and fire, then return to built-in Aquarius+ through the overlay and check power-on recovery. Add the scanline and banking cartridges as the corresponding FPGA features become available. The [Windows pilot](../emulator/examples/atari2600-pilot/README.md) provides those reference cartridges. Its `a26d.core` text marker is for the Windows emulator and must stay off the physical SD card.

Before putting an Atari bitstream on a physical card, match the FPGA target and pin constraints to the board revision. Review pin idle states and direction, especially shared ESP and SRAM signals, and review the Spartan-6 implementation and timing reports. Use temporary FPGA loading through the existing `ESPCMD_LOADFPGA` (`$40`) path, as [AQMS](../fpga_cores/aqms/README.md) does. Preserve stock ESP firmware and built-in core recovery.
