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

The [Atari FPGA pilot](../fpga_cores/atari2600/README.md) uses the same original 4 KiB joystick diagnostic as the [Windows pilot](../emulator/examples/atari2600-pilot/README.md). Verify stable VGA, keyboard cursor directions and fire, then return to built-in Aquarius+ through the overlay and check power-on recovery. Add the scanline and banking cartridges as the corresponding FPGA features become available. The `a26d.core` text marker is for the Windows emulator and must stay off the physical SD card.

The first FPGA image passed ISE timing and pin review. From built-in Aquarius+, run `goa26p.aqx` in `/cores/2600`. The cartridge shows two mirrored markers. Move them with the cursor keys and press **Space** to change their color. Check that **Ctrl+Esc** restarts the diagnostic and that **Ctrl+Tab → Change active core → Aquarius+ (built-in)** returns to BASIC.

**Reported on the board:** SD launch, VGA, cursor-key movement, Space fire, warm reset, and return to built-in BASIC all passed. Controller input and power-cycle recovery for this core are still open checks.

### SD cartridge and Help test

The second [Atari FPGA pilot](../fpga_cores/atari2600/README.md) uses the AQMS SRAM bus-grant convention. It stages a flat cartridge in external SRAM before selecting it and restarting the Atari CPU. ISE timing and the routed pin review passed.

1. From built-in BASIC, enter `CD "/cores/2600sd"` and `RUN "go2600.aqx"`. With the original green-background test cartridge as `CART.BIN`, the two mirrored markers should appear on green after startup.
2. Press **Tab** to see **SD CARTRIDGE ACTIVE**. Press **Tab** again to close Help. The arrows and **Space** should still move and change the markers.
3. Press **Ctrl+Esc** to restart the green test, then use **Ctrl+Tab → Change active core → Aquarius+ (built-in)** to return to BASIC.

The physical SD cartridge and Help checks are pending.

Before putting an Atari bitstream on a physical card, match the FPGA target and pin constraints to the board revision. Review pin idle states and direction, especially shared ESP and SRAM signals, and review the Spartan-6 implementation and timing reports. Use temporary FPGA loading through the existing `ESPCMD_LOADFPGA` (`$40`) path, as [AQMS](../fpga_cores/aqms/README.md) does. Preserve stock ESP firmware and built-in core recovery.
