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

The first FPGA image passed ISE timing and pin review. Its cartridge showed two mirrored markers. The test moved them with the cursor keys, changed their color with **Space**, and confirmed that **Ctrl+Esc** restarted the diagnostic. The current launcher is `/cores/2600/go2600.aqx`.

**Reported on the board:** SD launch, VGA, cursor-key movement, Space fire, warm reset, and return to built-in BASIC all passed. Controller input and power-cycle recovery for this core are still open checks.

### SD cartridge and Help test

The second [Atari FPGA pilot](../fpga_cores/atari2600/README.md) uses the AQMS SRAM bus-grant convention. It stages a flat cartridge in external SRAM before selecting it and restarting the Atari CPU. ISE timing and the routed pin review passed.

1. From built-in BASIC, enter `CD "/cores/2600"` and `RUN "go2600.aqx"`. With the original green-background test cartridge as `roms/CART.BIN`, the two mirrored markers should appear on green after startup.
2. Press **Tab** to see **SD CARTRIDGE ACTIVE**. Press **Tab** again to close Help. The arrows and **Space** should still move and change the markers.
3. Press **Ctrl+Esc** to restart the green test, then use **Ctrl+Tab → Change active core → Aquarius+ (built-in)** to return to BASIC.

The subsequent banked build passed the original 32 KiB F4 diagnostic on the board. Use `/cores/2600` for the consolidated package. `go2600.aqx` loads the FPGA core, which reads the selected hardware cartridge from `roms/CART.BIN`.

The consolidated build passed hardware selector navigation through five nested folders, rejection of a bad ROM, and loading and resuming Joystick Check and *Princess Rescue*. The selector and **Z** resume passed with the 32 KiB *Princess Rescue* cartridge active.

### FPGA audio test

1. Connect speakers or headphones to the Aquarius+ audio jack. Load **Atari 2600** from built-in Aquarius+ and press **R** to open the Cartridge Selector.
2. Load **TIA Audio Check.a26**. **Left** and **Right** play different tones, **Up** plays both, and **Down** plays noise. Hold **Space** with a direction for quieter sound, then release the direction and check for silence.
3. Use **Ctrl+Esc** to restart the diagnostic. Confirm that it starts silent. Open the Cartridge Selector with **R** and select *Princess Rescue*. Start play and check for the jump sound.
4. Use **R** to reopen the selector and **Z** to resume. Confirm game sound returns after resuming and that the core can still return to built-in Aquarius+ through **Ctrl+Tab**.

The board passed the tone, mix, noise, volume and game audio checks. A short pip was heard in **TIA Audio Check.a26** after resetting with **Up** held and while idle without a reset. The first input trace did not reproduce the pip on the board. That trace moved the audio writes within the frame, so use **TIA Idle Watch.a26** for the timing comparison. Generate it with `python MakeTiaAudioCheckCart.py "TIA Idle Watch.a26" --trace-input` from the [Atari emulator example](../emulator/examples/atari2600-pilot) and place it in `roms/Hardware Checks`.

The idle watch retains the last direction read by the cartridge and clears the marker on **Ctrl+Esc**. Its input reads and audio writes stay in the original scanline positions. The original and the watch produced identical audio samples in the simulated idle, input, release and warm-reset check. In a separate cold-start simulation, the original produced zero audio for eight seconds with the inputs idle and a 25 ns SRAM model. On hardware, wait on the black screen with the controls released. If a pip is heard, record whether the background changed color. Reload the cartridge through **R** to run the same test in the other SRAM slot.

On the board, the idle watch recorded a light green **Right** marker with the pip at about 45 seconds and again at about 24 seconds after reloading into the other SRAM slot. A Logitech keyboard and a wired Aquarius hand controller on port 1 were connected. The 0.06 source diagnostic stayed quiet during the later idle check and reported zero events from all four sources. A deliberate Right press then lit the keyboard and combined indicators. The intermittent input remains unclassified.

Before putting an Atari bitstream on a physical card, match the FPGA target and pin constraints to the board revision. Review pin idle states and direction, especially shared ESP and SRAM signals, and review the Spartan-6 implementation and timing reports. Use temporary FPGA loading through the existing `ESPCMD_LOADFPGA` (`$40`) path, as [AQMS](../fpga_cores/aqms/README.md) does. Preserve stock ESP firmware and built-in core recovery.

### Cartridge compatibility and two-controller test

FPGA build 0.08 adds native 1 KiB, Superchip, FA, E0, FE, Tigervision 3F, and E7. The 1,946 files within supported sizes in the local ROM library matched the Windows mapper decisions. All 89 files in the NTSC startup sweep for the added mappers produced active video and frame sync in the FPGA console simulation. ISE met timing with zero bitstream design-rule errors and matching assignments and electrical settings on all 99 pins. The build uses 5,374 LUTs and 31 block RAMs.

Press **Ctrl+Tab → Change active core → Atari 2600**. The overlay saves the selected core for the next power-on. Open **Hardware Checks** under `roms` through the Cartridge Selector.

1. Move **Down** beyond the eighth entry. The list should advance one row at a time, with the path and **Up one level** staying in place. Watch the **^** and **v** indicators on the right as you move through the list.
2. Select **M Network E7 Check**. Move the two markers and press fire after the diagnostic comes up blue.
3. Select **Invalid Cartridge.a26**. Verify the rejection message and use **Z** to resume the E7 diagnostic in place.
4. Select **Joystick Ports Check**. Each player's directions and fire should light the corresponding side of the graphic.
5. Return to **Aquarius+ (built-in)** and run `PRINT 6*7`.

**Passed on hardware with 0.09.** The path and **Up one level** held their positions during scrolling. All three E7 diagnostic sizes passed, and **Z** resumed the running cartridge after the selector rejected the invalid file.

**Two-player input and return to BASIC passed on hardware.** The Player 1 keyboard and the hand controller on port 2 lit their respective sides, worked together, and cleared when released. Built-in Aquarius+ BASIC printed `42` after switching back.

### Atari 2600 hand-controller keypad

On build 0.10, load **Joystick Ports Check** from **Hardware Checks** inside `roms`. Open **Tab** Help to see the hand-controller layout.

1. On each port, use **K1** and **K4** with a diagonal. Only the matching joystick should light, and both inputs should clear on release.
2. Hold **K2** on either controller. The **SL** lever should go down while held. Hold **K3** on either controller while moving the other player with the disc or keyboard. The joystick indicators should clear during Game Reset and return on release.
3. Tap **K6** on controller 1 to toggle **LD**, then on controller 2 to toggle **RD**. Each press should flip its own switch once, even when held. The keyboard's **C** key should flip **TV**.
4. Use **K5** on either controller to open the Cartridge Selector. Use controller 1 to enter a folder and **K5** on either port to resume the cartridge. Reopen with **K5** and check that the path starts at `roms` again. With both controllers available, press and hold both **K5** buttons together and check for one selector action.
5. Return to **Aquarius+ (built-in)** through **Ctrl+Tab → Change active core** and verify that `PRINT 6*7` displays **42**.

### Atari 2600 Indy 500

Use FPGA build 0.11 and the verified NTSC **Indy 500.bin** at the root of `roms`. One Aquarius+ hand controller and the keyboard cover both ports.

1. Plug the hand controller into port 2. From built-in BASIC, use `CD "/cores/2600"` and `RUN "go2600.aqx"` to load **Atari 2600** temporarily.
2. Press **R**, select **Indy 500.bin**, and press **Enter**. Leave the game on **Game 1** and press **1** to start.
3. Turn and accelerate the green car with **Left/Right** and **Space** on the keyboard. Then turn and accelerate the orange car with the controller disc and **K1** or **K4**. Check that the other car stays still and listen for the engine. Release steering and check that the car holds its heading.
4. Hold both accelerators and steer the cars in opposite directions. Press **R** and then **Z** to check that play resumes with both headings intact.

**Passed on hardware with 0.11.** Both cars steered and accelerated independently, held their headings when steering was released, and had engine sound.

### Atari 2600 Kaboom! paddle

Use FPGA build 0.12 and the original Activision NTSC **Kaboom!.bin** at the root of `roms`.

1. From built-in BASIC, enter `CD "/cores/2600"` and `RUN "go2600.aqx"`. Press **R** to open the Cartridge Selector, then select **Kaboom!.bin**.
2. Press **1** to set up the game. Hold **Left** and **Right** in turn. Check that the buckets reach both sides and stay put when you release the key.
3. Press **Space** to begin a round. Check that catching a bomb raises the score and a missed bomb makes an explosion sound.
4. With the buckets off-center, press **R**, then **Z**. Confirm that they stay at the same position. Use **Ctrl+Esc** to restart and check that they center again before starting another round.

**Passed on hardware with 0.12.** The wired Aquarius+ hand controller on port 1 felt harder to steer with than the Windows emulator input. The player reported that the keyboard on the board felt closer to the emulator. Both builds reached the same bucket positions at center and at the two limits in replay.

For the 0.13 wired-disc check, tap Left and Right on the port 1 disc before starting a round. Each tap that clears the disc's contact filter should give one small adjustment. Hold a direction and release it to check the travel speed and position hold, then start a round with **K1** or **K4**. Compare the wired feel against 0.12 and the keyboard.

**Short taps passed on hardware with 0.13.** During a round, the player saw the buckets briefly twitch left and return, even with the wired controller disconnected. It happened more often in the left half while bombs were dropping. The simulated paddle timer held a constant charge interval. Fixed-input replays reproduced the twitch in both the Windows core and Stella 8.0 pre-release build 8005. At one left-side position in Stella, the buckets moved from source column 27 to 26 for two frames and returned, repeating every 18 frames with the paddle held fixed.

### Atari 2600 Night Driver paddle

Use FPGA build 0.15 and the original Atari NTSC **Night Driver.bin** at the root of `roms`. Use the keyboard or the wired Aquarius+ hand controller on port 1.

1. From built-in BASIC, enter `CD "/cores/2600"` and `RUN "go2600.aqx"`. Use **R** to open the Cartridge Selector and select **Night Driver.bin**.
2. Press **1** or **K3** for a new race. Hold **Space** or **K1/K4** to accelerate. Listen for the engine and watch the roadside markers approach.
3. Steer left and right with the arrows or disc. Briefly release steering after a turn and check that the steering position holds. Press **Ctrl+Esc** and confirm that steering centers again.

On hardware with 0.14 the roadside posts and the blue player car were missing at different times. The original ROM alternates them across TIA frames, which the single-frame VGA capture could repeatedly sample on the same frame parity. Build 0.15 combines the two Night Driver frames before the VGA swap. In the hardware retest, watch for the blue car at the bottom and both sides of the marked road while accelerating.

**Passed on hardware with 0.15.** The red roadside posts and blue player car were visible at the same time.

### Atari 2600 diagnostic set

Launch `/cores/2600/go2600.aqx` from built-in BASIC to see the current two-panel **Joystick Ports Check** immediately. It is also available through **R**, then **Hardware Checks**. Use the keyboard for Player 1 and a wired pad on port 2 for Player 2. Check each side’s directions and Fire, then use **C**, **2**, and **3** to check the console switches.

**Passed on hardware with 0.15.** The current Joytest artwork displayed correctly, and the keyboard and wired controller lit their own panels.

Use **Playfield Timing Check** and **Color Test (NTSC)** in **Hardware Checks** for the VGA checks. **TIA Audio Check** remains at the root of `roms`, and **TIA Idle Watch** and the mapper checks are under **Hardware Checks**.

**Playfield Timing Check passed on hardware with 0.15.**

### Cartridge Selector paging

On build 0.16, press **R** and enter **Hardware Checks**. Note the bottom file and press **PgDn**. That file should be the first entry on the next page. Press **PgUp** to bring it back to the bottom. The path and **Up one level** stay in place. Continue to the end and check that **PgDn** stops there, then use **Left** to return to `roms`.

**Passed on hardware with 0.16.** Each jump kept one entry in common, the path and **Up one level** stayed pinned, and **PgDn** stopped on the last page.

### Atari 2600 NTSC Color Test

On build 0.16, press **R**, open **Hardware Checks**, and load **Color Test (NTSC).a26**. Check that the chart is steady, all 16 rows are visible, and each row has eight swatches from dark to light. The top row should be grayscale. Look for clipped edges or flickering bands.

The chart was generally readable on the VGA monitor with build 0.16. Two blue vertical bars were reported. One was just past halfway down the third swatch column from the right, and the other was in the bottom quarter of the rightmost swatch column.

The exact SD-card cartridge produced four identical TIA frames in simulation. The VGA replay matched all 368,640 RGB pixels across both framebuffer banks. Stella also showed uniform swatches. The source of the bars on hardware remains open.

The monitor photo (`IMG_6657.jpeg`) shows both bars crossing the title, dark gaps, and all 16 swatch rows at roughly the middle of column **A** and near the right edge of column **E**. The bars stop near the top and bottom of the Atari picture.

With the chart running, press **Tab** to open Atari Help. Check whether the bars continue across the opaque Help panel or stop at its edge. Press **Tab** again to return to the chart.

On hardware, both bars stopped at the edge of the Help panel. Help replaces the cartridge pixels before the shared VGA output, so this points toward the cartridge picture path.

Load **VGA Field Check.a26** from **Hardware Checks** to look for the same columns with a simpler picture. It displays four fields from top to bottom in black, medium gray, black, and light gray. The FPGA console simulation verified the four fields in each of four successive frames.

No blue bars appeared on **VGA Field Check** on hardware.

Reload **Color Test (NTSC)** and check whether the bars recur in the same positions. Then load **Color Shift Check** from the same folder. In simulation all 128 swatches moved six Atari pixels left, or 18 pixels at VGA output, with the title and labels fixed. Compare the position of any bars against the fixed title to see whether the bars also move left.

The blue bars disappeared on the shifted chart in the hardware test.

Load **Color A-B Check** for an in-place comparison. It starts with the original chart. Hold **S** (Game Select) to shift the swatches left, then release it to restore the original chart. Note whether the bars are visible in each of the three states. In simulation the two layouts matched the earlier diagnostic frames pixel for pixel and kept the 262-line NTSC cadence.

**Bars did not recur on hardware with 0.16.** Both layouts were clean before, during, and after holding **S**. The original photo remains recorded. The cause of the earlier bars is undetermined.

### Atari 2600 standard cartridge banking

On build 0.16, load **Bank Switching Check.f8**, **Bank Switching Check.f6**, and **Bank Switching Check.f4** from **R → Hardware Checks**. Each should show two mirrored markers only after checking every bank by read and write. Use the arrows to move the markers and **Space** to change their color. Warm-reset the 32 KiB **Bank Switching Check.f4** with **Ctrl+Esc** and check that its markers return.

**Passed on hardware with 0.16.** The mirrored markers appeared on F8, F6, and F4, moved with the arrows, and changed color with **Space**. A warm reset restored the F4 markers.

### Atari 2600 cartridge RAM

Use **R → Hardware Checks** to load **F8 Superchip Check**, **F6 Superchip Check**, **F4 Superchip Check**, and **CBS RAM Plus Check**. Each diagnostic shows the joystick markers after testing its bank switching and cartridge RAM. Test the arrows and **Space** for each. Select **F8 Superchip Check** again through **R** and confirm that the markers return. This checks that loading a cartridge clears the RAM of the incoming slot. The diagnostics expect cleared RAM on entry, while the core preserves cartridge RAM during warm reset.

**Passed on hardware with 0.16.** All three Superchip sizes and CBS RAM Plus showed the mirrored markers and responded to the arrows and **Space**. F8 passed again after reloading it through the selector.

### Atari 2600 ROM mirroring and cartridge mappers

Use **R → Hardware Checks** to load the following diagnostics. Each draws two mirrored markers after its mapper checks succeed. Use the arrows to move the markers and **Space** to change their color.

- **1 KiB Mirror Check.a26**
- **Parker Brothers E0 Check.a26**
- **Activision FE Check.a26**
- **Tigervision 3F Check.a26**
- **Tigervision 3F 4 KiB Check.3f**
- **Tigervision 3F 32 KiB Check.a26**

**Passed on hardware with 0.16.** All six diagnostics showed the mirrored markers, moved them with the arrows, and changed their color with **Space**.

### Atari 2600 power-cycle recovery

1. Use **Ctrl+Tab → Change active core → Aquarius+ (built-in)** to select the built-in core as the boot default.
2. From BASIC, run `CD "/cores/2600"` and then `RUN "go2600.aqx"`. Confirm that the two-panel Joystick Ports Check opens and the arrows and **Space** affect the left panel.
3. With the joystick diagnostic running, turn the Aquarius+ off and back on. It should start in the built-in Aquarius+ core.
4. At the BASIC prompt, enter `PRINT 6*7` and confirm it displays `42`.

**Passed on hardware with 0.16.** The temporary launcher booted the two-panel Joytest and the keyboard lit the left panel. After a power cycle the built-in core booted and BASIC printed `42`.

### Atari 2600 Joytest keypad regression

With 0.16 running the two-panel Joytest, use the wired controller on the port already connected. Use a diagonal and **K1** or **K4** to check that the matching panel responds. Center the disc for the keypad checks.

1. Hold **K2** and check that the **SL** lever moves down and returns on release.
2. Hold **Space** on the keyboard and press **K3** on the controller. The Fire indicator should clear while Game Reset is held and return when you release **K3**.
3. Tap **K6**. Only **LD** should toggle on port 1, or only **RD** on port 2.
4. Press **K5** to open the selector. Use the keyboard to enter **Hardware Checks**, then press **K5** again. The running Joytest should resume.

**Passed on hardware with 0.16.** K1 and K4 lit the controller panel, K2 and K3 behaved as expected, K6 toggled the difficulty switch for that port, and K5 opened the selector and resumed Joytest.

### Atari 2600 gameplay continuity after cartridge rejection

1. Load **Princess Rescue.f4** from `roms` and start World 1-1. Confirm the ground and score are visible and listen for the jump sound.
2. Collect a coin or move to a recognizable spot. Note the score and where the player is standing.
3. Press **R**, open **Hardware Checks**, and load **Invalid Cartridge.a26**. The selector should report **INVALID OR UNSUPPORTED CARTRIDGE**.
4. Press **Z**. Confirm the same location and score, then move and jump again to verify controls and sound.

**Passed on hardware with 0.16.** The ground and score were visible and the jump sound played. After the invalid cartridge was rejected, **Z** restored the same location and score, and controls and sound worked.

### Atari 2600 idle audio regression

1. Load **TIA Idle Watch.a26** from **R → Hardware Checks**. Tap **Right** to check for a tone and a green direction marker.
2. Release **Right** and press **Ctrl+Esc**. The screen should return to black.
3. Leave the keyboard and controller idle for two minutes. Check for silence and a black screen. If there is a pip or the screen changes color, note the time and color.

On hardware with 0.16, Idle Watch opened with a white center. The sides changed color for each direction and played the corresponding sound. **Ctrl+Esc** restored the white screen.

In simulation, switching from **Playfield Timing Check** to **TIA Idle Watch** on 0.16 left 12,288 foreground pixels in a frame that should be black. The console restarted the CPU and cleared TIA audio, while TIA graphics registers kept their contents. On 0.17 the graphics registers clear on cartridge replacement and warm reset. The color trace can then show the last direction across the picture.

On 0.17, load **Playfield Timing Check**, then **TIA Idle Watch** through the selector. The Idle Watch should come up black. Tap **Right** for a tone and a green picture. Press **Ctrl+Esc** to clear the picture to black, then repeat the two-minute idle check.

**Passed on hardware with 0.17.** Idle Watch started black, **Right** turned the whole picture green, and **Ctrl+Esc** cleared it. The board stayed silent and black for two minutes.

### Atari 2600 game reset and color-chart regression

On 0.17, load **Princess Rescue.f4**, start World 1-1, and press **Ctrl+Esc**. Check that the game restarts cleanly and that movement and the jump sound work after starting a fresh run. While the game is running, press **R** and load the original **Color Test (NTSC)** from **Hardware Checks**. Check for a clean title and swatches, especially around columns **A** and **E** where the earlier blue bars crossed the chart.

In the 0.17 console simulation, all pixels in three successive frames of the original chart matched the clean reference after switching from two-panel Joytest.

**Passed on hardware with 0.17.** Princess Rescue restarted cleanly, movement and jump sound worked, and the original NTSC color chart showed no blue bars.

### Atari 2600 switching between controller types

On 0.17, use the keyboard to play the following cartridges in order. Use **R** to select each cartridge.

1. In **Night Driver.bin**, use **1** to start a race. Steer with **Left/Right** and hold **Space** to accelerate. Check for engine sound and for the red posts and blue car to be visible together.
2. In **Indy 500.bin**, use **1** to start. Steer the green car with **Left/Right**, release to check that the heading holds, and use **Space** to accelerate.
3. In **Hardware Checks → Joystick Ports Check**, press and release **Left** and **Space**. The left-panel direction and Fire indicators should light while held and clear on release.

**Passed on hardware with 0.17.** Night Driver played engine sound and drew the red posts and blue car together. Indy 500 held its heading, and the Joytest indicators cleared on release after switching carts.

**Open audio finding on 0.17.** The tester heard a sustained sound immediately after loading **Night Driver.bin**, before pressing any controls. The sound continued while the game sat idle.

With the same NTSC cartridge, the 0.16 and 0.17 console simulations had identical audio measurements for direct boot and for a switch from the original NTSC color chart. Both were silent during startup and after Game Reset. Both produced engine audio after acceleration. Stella also produced silence while idle and engine audio after acceleration. The sound on the physical board is still unexplained.

The LifeCam captured the steady buzz from about 18 to 24 seconds, while the Night Driver screen was visible. It stopped when the Cartridge Selector returned. The measured fundamental was about 580.7 Hz, with a stronger second harmonic near 1,161.4 Hz. The simulated idle register trace held both TIA volumes at zero. The running internal oscillator was about 67 Hz in that simulation, so the recording is evidence of a physical audio discrepancy and the source remains open.

The JBL is the audio output for this setup. Compare 0.16 and 0.17 on the same board with the same JBL connection and volume. For each build, temporarily launch **Atari 2600** from BASIC using **go2600.aqx**, load **Color Test (NTSC)**, then switch to **Night Driver.bin** through the selector. Leave the controls idle for five seconds and note whether the buzz is audible. Press **R** to return to the selector. Stage each verified bitstream in the same `/cores/2600` folder and keep the backups on the laptop.

**0.16 hardware result.** Night Driver stayed quiet while idle on the board with the JBL.

**0.17 hardware retest.** On the same board and JBL, the same cartridge sequence also stayed quiet. The paired test did not reproduce a regression. Keep the earlier 581 Hz LifeCam recording as evidence of an intermittent hardware audio issue. Build 0.17 was restored to the test card.

### Atari 2600 F12 Help

On build 0.18, press **F12** during Joytest. The Atari controls panel should open. Press **F12** again to close it, and check that input responds. Tap **Tab**, then press **Ctrl+Tab** to check the regular Aquarius+ overlay. The core receives F12 through the ESP keyboard-buffer packet (command $12, character $93).

**Passed on hardware with 0.18.** F12 opened and closed Atari Help.

### Atari 2600 shared Help and built-in Joytest

1. Launch FPGA build 0.19. Press **F12** during **Joystick Ports Check**. Check the keyboard, Aquarius+ hand controller, and system sections and the bottom **F12 Close Help** line.
2. Close Help. Press **C**, **2**, or **3** and open Help again to compare the displayed switch positions with the diagnostic artwork.
3. Load **Kaboom** or **Indy 500** and check that the Help labels change to paddle or driving controls.
4. On a test card without a usable `roms/CART.BIN`, start the core and press **Z** in the selector. Verify that the two-panel tester opens and both controllers and console switches update the artwork.

Compare with Windows using **Joystick Ports Check (built in)**. Both panels use the same layout. Windows shows the gamepad and emulator menu controls.

### Atari 2600 classic DPC

1. Reload the **Atari 2600** 0.20 core. Use **R** to open the selector, then load the NTSC **Pitfall II.bin** from `roms`.
2. Press **1** to start a fresh game. Walk right with **Right**, jump with **Space**, and check that the score, ground, and player remain visible. Listen for music while moving. Open **F12** to check the audio mutes, then close Help to hear it again.
3. For an isolated audio check, load **Hardware Checks → DPC Audio Check.dpc**. Hold **Left**, **Right**, and **Up** in turn to hear different tones. **Down** plays all three. Release the keys for silence.
4. Return to Pitfall II, walk to a recognizable spot, and press **Ctrl+Esc**. Confirm a fresh start, then press **1** and check movement and music. Use **R** to load **Hardware Checks → Joystick Ports Check.a26**, test input, then load Pitfall II again and check the score and music.
5. Walk to a recognizable spot and note the score. Press **R** and select **Hardware Checks → DPC Bad Vector.dpc**. This 10 KiB diagnostic has a reset vector pointing into the DPC register window. The selector should report **INVALID OR UNSUPPORTED CARTRIDGE**. Press **Z** and verify the location, score, controls, and music.

**Passed on hardware with 0.20.** NTSC Pitfall II played with a readable score, and music returned after closing F12 Help. The diagnostic played three distinct tones, combined all three with **Down**, and went silent on release. Warm reset restarted Pitfall II. Joystick Ports Check worked after switching cartridges, and Pitfall II played music again when reloaded. The bad DPC image was rejected. **Z** resumed Pitfall II at the same spot with the same score and music.
