# Atari 2600 emulator pilot

The Aquarius+ Windows x64 plug-in starts with a cartridge picker and includes the original 4 KiB **Joystick Ports Check** cartridge. It reads raw Atari 2600 cartridges with the sizes and mappers below. The standalone program runs the built-in cartridge. The machines share a 6507 CPU implementation. The plug-in scales each 160-pixel-wide picture into a 640×480 canvas using four-bit VGA color levels. NTSC capture starts at the first unblanked scanline and retains up to 264 lines, including blank lines between visible sections.

This uses the same `floooh/chips` CPU implementation as the C64 pilot. The 6507 address mask is applied on every bus access. The CPU dependency and license are from [floooh/chips at 7ef8776](https://github.com/floooh/chips/tree/7ef8776f637a6424ac615da64de6b968b06de791). [Atari Stella Programmer’s Guide](https://www.atarihq.com/danb/files/stella.pdf) · [Stella emulator documentation](https://stella-emu.github.io/docs/)

For a native Mac build and Alice playtest, see [Atari 2600 on macOS](MACOS.md).

## Reproduce on Windows x64

From `System/emulator/examples/atari2600-pilot`, use Python 3.10 or later, CMake 3.21 or later, and Visual Studio 2022 with the C++ tools. The build generates `Joystick Ports Check.a26` from `MakeJoystickPortsCheckCart.py` and embeds it in both Windows targets. The FPGA build uses the same cartridge and artwork.

```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
cmake --build build --config Release
& ./build/Release/atari2600-probe.exe
& ./build/Release/vcs-video-probe.exe
& ./build/Release/vcs-hardware-probe.exe
& ./build/Release/atari2600-laptop.exe --smoke "$PWD/joystick-test.png"
& ./build/Release/atari2600-laptop.exe
```

Use the arrow keys to move the mirrored markers. Hold **Space** to change their color and release it to restore the default. **F5** resets the standalone test. **Esc** closes it.

The probes check the original cartridge, 262-line cadence, joystick input, console switch reads, the RIOT timer at power-on, timed playfield and player pixels, and all read and write hotspots for F8, F6, and F4. The standalone smoke test exercises the joystick controls through SDL events and saves a rendered frame.

## Try it in Aquarius+ Emulator

```powershell
pwsh -NoProfile -File ./New-Atari2600TestPackage.ps1 `
    -TestDirectory 'C:\atari2600-emulator-test' `
    -WindowsX64Plugin "$PWD/build/Release/2600.dll"
```

Follow the developer or signing steps in `System/emulator/CORE_PLUGINS.md`. Mount the test directory’s `sd` folder in an isolated emulator profile. Run `go2600.aqx` in `/cores/2600` or select **Atari 2600** through **Change active core**. Supply `-HardwareCore path/to/2600.core` to build a shared package with the Aquarius+ FPGA bitstream and the Windows DLL. Without that option the packager creates an emulator-only test fixture with a text marker.

Put raw cartridge files in `roms`, beside the core's `.aqx` and `.core` files. The worker accesses files through the emulator's UART broker. The manifest starts the worker in the selected core's folder, so the picker follows the package if you rename the folder. You can nest subfolders under `roms`. **Up one folder** aligns with the current path and stops at `roms`. Folders and cartridges are indented one character from the path. On long paths, the picker abbreviates earlier levels to show as many complete folder names as fit. The ROM files are data and can be added after the plug-in is signed.

The packager generates **TIA Audio Check.a26**, **Joystick Ports Check.a26**, **Playfield Timing Check.a26**, and both [COLOR test cartridges](#ntsc-and-pal-color-charts) in `roms`. Choose **Joystick Ports Check (built in)** in the selector to use the tester without loading a cartridge file. The packager puts [CONTROLS.TXT](CONTROLS.TXT) beside `go2600.aqx` for quick reference.

- Use **Up/Down** or **Page Up/Page Down** to browse and **X** or **Enter** to load a cartridge or open a folder.
- Press **R** during play to reopen the picker or **Z** in the picker to resume the current cartridge.
- The Windows emulator assigns the first two SDL gamepads to the left and right joystick ports. Use the D-pad or left stick for directions and **A** for fire. Player 1 can open the Cartridge Selector with **View/Back**, move with **Up/Down**, open with **A**, and resume with **B**. Disconnecting a gamepad releases its inputs and leaves the other player in their original port.
- Use the arrows and **Space** for the first joystick. **S** and **1** are momentary Game Select and Game Reset. **C** toggles Color/B&W, and **2** and **3** toggle the left and right difficulty switches. The picker shows the current switches in gold beside `C=`, `2=L Diff`, and `3=R Diff`. They start at Color and B/B and stay set while switching cartridges or resetting within the core session.
- Press **F12** during play to pause and show the controls, including the current Color/B&W and difficulty positions. Windows and FPGA use the same Help layout, font, and colors. Labels follow the platform and the active cartridge's joystick, paddle, or driving mode. Press **F12** again to resume. **Ctrl+Tab** opens the Aquarius+ overlay.
- In the tested NTSC and PAL *Night Driver* ROMs, **Left/Right** turn the emulated first paddle and **Space** is the accelerator. The paddle holds its position when you release the arrow keys. A warm reset centers it again. These controls also apply to the *Night Driver* slot in the Atari 4-in-1 prototype. [Atari Night Driver controls](https://atari.com/pages/nightdriver)
- For the tested Activision NTSC and PAL and CCE *Kaboom!* ROMs, **Left/Right** move the buckets and **Space** is the paddle button. Press **1** to set up a new game, then press **Space** to start the round. The buckets stay in position when you release the direction keys. [Activision’s Kaboom! manual](https://www.atariage.com/manual_html_page.php?SoftwareLabelID=257)
- The tested NTSC and PAL *Indy 500* ROMs use two independent driving controllers. **Left/Right** turn the first wheel and **Space** accelerates. The two emulator gamepad ports can steer their own cars with Left/Right on the D-pad or stick and accelerate with **A**. To start the one-player Grand Prix time trial, select Game 2 with **S**, then press **1**. [Atari’s Indy 500 manual](https://atariage.com/manual_html_page.php?SoftwareID=1087)
- In the Windows emulator, choose **System → Reset Aquarius+ (warm)** or **System → Reset Aquarius+ (cold)** to restart the selected cartridge. A reset while the picker is open leaves it open. Press **Z** to see the restarted cartridge. A fresh launch of the core opens the picker. After a rejected load, **Z** returns to the previous cartridge.

| ROM size | Behavior | Files |
| --- | --- | --- |
| 1 KiB | Repeated four times across the 4 KiB cartridge window | `.a26`, `.bin` |
| 2 KiB | Repeated twice across the 4 KiB cartridge window | `.a26`, `.bin` |
| 4 KiB | Flat ROM | `.a26`, `.bin` |
| 8 KiB | Atari F8 and F8SC, Parker Brothers E0, Activision FE | `.a26`, `.bin`, `.f8`, `.f8sc`, `.e0`, `.fe` |
| 8 KiB | UA Limited UA | `.a26`, `.bin`, `.ua` |
| 8, 12, or 16 KiB | M Network E7 | `.a26`, `.bin`, `.e7` |
| 4, 8, 16, 32, or 64 KiB | Tigervision 3F | `.3f`, or `.a26` and `.bin` with automatic detection from 8 KiB |
| One to seven 8,448-byte tape blocks | Starpath Supercharger (AR) | `.a26`, `.bin`, `.ar` |
| 10 KiB plus up to 256 trailing bytes | Activision DPC | `.a26`, `.bin`, `.dpc` |
| 12 KiB | CBS RAM Plus FA | `.a26`, `.bin`, `.fa` |
| 16 KiB | Atari F6 and F6SC | `.f6`, `.f6sc` |
| 32 KiB | Atari F4 and F4SC | `.f4`, `.f4sc` |
| 64 KiB | EF and EFSC | `.ef`, `.efsc` |
| 64 KiB | Dynacom F0 | `.a26`, `.bin`, `.f0` |
| 64 KiB | Atari 32 in 1 | `.a26`, `.bin`, `.32n`, `.32n1` |
| 64 KiB | Atari 8 in 1 | `.a26`, `.bin`, `.8n1` |
| 8 or 16 KiB | 4 in 1 | `.a26`, `.bin`, `.4n1` |

The picker uses the size and contents of a raw `.a26` or `.bin` file to select a mapper. For 8 KiB images, it checks for E0 hotspot accesses across multiple windows before looking for Superchip RAM ports and the common mirrored-call pattern used by FE. The FE check gives precedence to strong F8 hotspot evidence. The picker uses the `EFEF` or `EFSC` tag for 64 KiB images. Mapper-specific extensions select a mapper explicitly and require a matching size. Use `.e0` or `.fe` to select the mapper for an image with an unusual banking pattern. F8, EF, and DPC start in bank 1, FA starts in bank 2, and F6 and F4 start in bank 0. [Stella mapper documentation](https://stella-emu.github.io/docs/index.html)

For a 4 KiB or F8 image with a reset vector of `$0000`, the picker accepts a BRK vector that points into the cartridge. The CPU runs the original image by executing BRK from its power-on TIA read at `$0000`. The picker still waits for a usable picture before replacing the current cartridge.

The 1982 *Racer* prototype starts in bank 0, selected by the checksum of the 8 KiB image. The picker and CPU use the same startup bank for this cartridge, including after a reset. Other F8 cartridges start in bank 1. [Stella cartridge preset](https://github.com/stella-emu/stella/blob/master/src/emucore/DefProps.hxx)

UA starts in bank 0. Reads and writes at `$0220` and `$0240` and their mirrors select banks 0 and 1 while still reaching the TIA or RIOT. The picker recognizes the tested *Funky Fish* and *Pleiades* images by checksum, and `.ua` selects the mapper explicitly. Both images matched the explicit selection through warm and cold resets. [Stella UA implementation](https://github.com/stella-emu/stella/blob/master/src/emucore/CartUA.cxx)

F0 starts in bank 0. Each read or write at `$1FF0` advances one 4 KiB bank and wraps from bank 15 to bank 0. The picker recognizes the tested *MegaBoy* image by checksum, and `.f0` selects the mapper explicitly. The native probe verifies reads, mirrored writes, and wraparound. [Stella F0 implementation](https://github.com/stella-emu/stella/blob/master/src/emucore/CartF0.cxx)

Atari 32 in 1 contains 32 independent 2 KiB games. The picker recognizes the Atari cartridge and console prototype by checksum. Use `.32n` or `.32n1` to select this layout explicitly. Opening the file starts at game 1. Choose **System → Reset Aquarius+ (cold)** to advance to the next game. **Reset Aquarius+ (warm)** restarts the current game, and the Atari **1** key still operates the in-game reset switch. The next game after slot 32 is game 1. [Stella multicart format](https://github.com/stella-emu/stella/blob/master/src/emucore/CartCreator.cxx)

Atari 8 in 1 starts each 8 KiB game in its first 4 KiB bank and permits F8 bank switching within that game. The picker recognizes the tested Supergames prototype by checksum. The cold and warm reset controls use the same multicart behavior as 32 in 1. Cold reset skips a slot whose first bank has a missing or erased reset vector. In the prototype, that takes you from Asteroids to Battlezone because the Centipede slot is corrupt. [MAME 8-in-1 mapper](https://github.com/mamedev/mame/blob/master/src/devices/bus/vcs/rom.cpp#L677) · [MAME prototype entry](https://github.com/mamedev/mame/blob/master/hash/a2600.xml#L355)

The 4-in-1 mapper uses four 2 KiB slots in an 8 KiB image or four 4 KiB slots in a 16 KiB image. The picker automatically recognizes the Atari prototype and both tested Bitcorp releases. Opening the cartridge selects the first slot. Cold reset advances by one slot and wraps after the fourth, while warm reset keeps the current slot. [MAME cartridge entries](https://github.com/mamedev/mame/blob/master/hash/a2600.xml#L317)

During HMOVE, each moving object compares the motion counter against its current motion register. A write such as HMCLR can change the stopping point for an active object. A stopped object waits for the next HMOVE. In the *Racer* steering retest, this removed the brief backwards jumps caused by clearing the registers during the second HMOVE. [Stella's motion counter](https://github.com/stella-emu/stella/blob/master/src/emucore/tia/Player.hxx#L320)

### E0, FE, and 1 KiB retests

The headless Windows x64 retest opened all 38 previously rejected files through the Cartridge Selector at their original names and sizes. It selected E0 automatically for 22 files and FE for 10, and loaded six 1 KiB images directly. Sampled video frames and PCM audio blocks matched the `e91d646` baseline through scripted controls and warm and cold resets. The baseline used explicit mapper suffixes for E0 and FE and a 2 KiB mirror of each 1 KiB image.

The compiled mapper check covered 433 local 8 KiB files. It selected E0 for 24 and FE for 10. The other 399 selected the same mapper as the baseline. Playback also matched for the two additional E0 images and all 12 F8SC images. Run `vcs-hardware-probe.exe` to verify E0 detection across its switching windows, FE mirrored calls and F8 precedence, and the reset vector and four mirrors of a native 1 KiB image.

### Tigervision 3F

Open a Tigervision image from `roms` in the Cartridge Selector. Automatic detection looks for two different bank numbers loaded with `LDA #bank` and written to `$3F` from the fixed upper 2 KiB window. Use `.3f` to select the mapper explicitly for an image that uses another instruction sequence.

The upper window always holds the last bank and supplies the reset vector. Writes to `$0000` through `$003F` select the lower bank and still reach the TIA. [Stella Tigervision mapper](https://github.com/stella-emu/stella/blob/master/src/emucore/Cart3F.hxx)

#### Tigervision retest

The Windows x64 plug-in and Stella 8.0 pre-release build 8005 ran the same images at their original filenames and sizes. All 11 files rejected by the `d2cdee9` Windows build opened and produced changing video and audio in the scripted retest. The script sampled startup and short sequences of joystick and console inputs.

| Previously rejected title | NTSC | PAL |
| --- | ---: | ---: |
| *Espial* | 1 | 1 |
| *Miner 2049er* | 3 | 1 |
| *Miner 2049er Volume II* | 1 | 1 |
| *River Patrol* | 1 | 0 |
| *Springer* | 1 | 1 |
| **Total** | **7** | **4** |

Three *Polaris* variants that already opened also passed with 3F banking. All 14 images produced matching video and audio samples between automatic detection and explicit `.3f` selection through warm and cold resets. The other 2,020 files in the local sweep kept their previous mapper. Another 43 playback regression checks covered E0, FE, 1 KiB, DPC, and Supercharger images and matched the prior build through both resets.

Run `vcs-hardware-probe.exe` for synthetic 8 KiB and 64 KiB tests of the fixed window, reset vector, and lower-bank selection.

### M Network E7

The Cartridge Selector detects E7 from a reset into the fixed ROM and at least three distinct ROM bank accesses in that window. Use `.e7` to select E7 explicitly for an image with a different access pattern. Supported sizes are 8, 12, and 16 KiB.

The lower 2 KiB window can select ROM or 1 KiB of RAM. The lower RAM writes at `$1000–$13FF` and reads at `$1400–$17FF`. The upper window exposes one of four 256-byte RAM banks at a time, with writes at `$1800–$18FF` and reads at `$1900–$19FF`. The last ROM bank supplies `$1A00–$1FFF`, including the reset vector. [Stella E7 mapper](https://github.com/stella-emu/stella/blob/master/src/emucore/CartE7.hxx)

#### E7 retest

The Windows x64 plug-in and Stella 8.0 pre-release build 8005 ran the four NTSC images at their original filenames and sizes. All four had been rejected by the `10e6438` Windows build. They booted in the retest and produced changing video and audio during 12 scripted phases covering startup, joystick input, Game Reset, and Game Select.

| Image | Size | Right difficulty | Phases with video changes | Phases with audio |
| --- | ---: | --- | ---: | ---: |
| *Bump ’n’ Jump*, original M Network dump | 8 KiB | B | 10 | 12 |
| `Bump n jump.bin` | 16 KiB | B | 10 | 12 |
| `Burgertime.bin` | 16 KiB | B | 10 | 12 |
| *Masters of the Universe – The Power of He-Man* | 16 KiB | A | 9 | 5 |

For *Masters of the Universe*, use **3** to set Right Difficulty to **A**. The game uses **B** to pause the action. The core selects phosphor blending for the tested *BurgerTime* and *Masters of the Universe* images. [M Network manual](https://www.atariage.com/manual_html_page.php?SoftwareLabelID=288) · [Stella cartridge presets](https://github.com/stella-emu/stella/blob/master/src/emucore/DefProps.hxx)

Automatic selection and the `.e7` suffix produced the same sampled video and audio through warm and cold resets. The other 2,030 files retained their previous mapper selection. Playback samples from 70 earlier Superchip and CBS RAM Plus files matched the previous build through both resets. Run `vcs-hardware-probe.exe` to check all three E7 sizes, the ROM switches, and both RAM regions with synthetic images.

### Classic Activision DPC

Original DPC uses two 4 KiB program banks and 2 KiB of display data. The Windows x64 core supports both bank-switch hotspots, all eight data fetchers and their display and flag reads, the cartridge-clocked random generator, and three music-mode counters. Their 20 kHz oscillator advances during WSYNC. The cartridge program can read the mixed amplitude and write it to the TIA. The picker validates the reset vector in bank 1 and ignores up to 256 trailing bytes after the 10 KiB payload, following Stella's size detection. Use `.a26` or `.bin` for size detection, or `.dpc` to select the mapper explicitly. [DPC hardware patent](https://patents.google.com/patent/US4644495A/en) · [Stella cartridge detector](https://github.com/stella-emu/stella/blob/master/src/emucore/CartDetector.cxx)

Run `vcs-hardware-probe.exe` to exercise the DPC banks, fetchers, random sequence, and oscillator without a game ROM. The Windows tests also checked warm and cold resets, return from the picker, and rejection of invalid DPC files. For a gameplay comparison, place your NTSC or PAL copy of *Pitfall II: Lost Caverns* in `roms`, load it, and press **1** for Game Reset. Compare the same ROM in Stella. The score stayed readable and the music continued during movement and jumping in both emulators.

### Starpath Supercharger

Put a binary Supercharger `.a26`, `.bin`, or `.ar` image in `roms` and open it in the Windows Cartridge Selector. Use the complete image for games with multiple tape loads. The built-in fast loader checks each block’s header and page checksums, loads the pages into the three Supercharger RAM banks, and preserves pages that a later block leaves untouched. For each later request, the search starts after the current block and wraps to the beginning of the tape. A warm or cold reset starts the selected image again. If the selector rejects a damaged image, press **Z** to resume the previous cartridge. If a game reports a missing load, select the complete tape.

The Supercharger mapper uses two 2 KiB windows and an address latch for RAM writes. The write delay counts five distinct bus accesses. [Stella Supercharger implementation](https://github.com/stella-emu/stella/blob/master/src/emucore/CartAR.cxx)

#### Supercharger retest

The Windows x64 plug-in and Stella 8.0 pre-release build 8005 ran the same 80 images at their original names and sizes. The set included 49 NTSC and 31 PAL images, with 72 single-block files and eight complete multi-load files. The script sampled video and audio at startup and during joystick and console input. Testing paddle titles covered startup and sampled output.

| Files | Windows result |
| --- | --- |
| 73 | Completed the scripted playback check, including 45 NTSC and 28 PAL images. |
| 4 | Standalone parts 2 and 3 of *Escape from the Mindmaster* needed pages from earlier loads, in both NTSC and PAL. |
| 2 | Standalone part 3 of *Survival Island* produced a partial picture in NTSC and PAL. The complete images produced a usable picture at this load. |
| 1 | *Sweat! The Decathlon Game*, part 1 of the prototype, started and later requested load 1. The file contained only load 0, so the selector reported the missing load. |

All 26 blocks across the eight complete images produced video when the loader diagnostic requested their blocks in sequence. Both complete *Dragonstomper* images were silent in Windows during the script. Stella produced audio intermittently in the batch and was silent in three follow-up checks per region.

Run `vcs-hardware-probe.exe` to test all eight bank configurations, the RAM write delay, block validation, and the later-load handoff with synthetic images. The Windows selector checks exercised warm and cold reset, recovery after rejecting an invalid block, and the missing-load message. All 38 E0, FE, and 1 KiB regression files matched the `40b7cd8` build for sampled frames and PCM audio through gameplay inputs and both resets.

### NTSC and PAL color charts

Select **Color Test (NTSC).a26** or **Color Test (PAL).a26** to display the chart. Each is an original 4 KiB cartridge that draws 16 hue rows labeled `0–F` and eight luminance columns labeled `0, 2, 4, 6, 8, A, C, E`. The NTSC cart draws 262 scanlines per frame and the PAL cart draws 312. To generate just the two carts for use in either emulator, run this from the pilot source directory.

```powershell
python -B ./MakeColorTestCarts.py ./build/color-tests
```

Load the same cart in Stella with the standard palette and display filters disabled. Compare the centers of corresponding swatches after the display settles. The Windows palettes in `VcsVideo.cpp` round each measured Stella RGB channel to the nearest of 16 levels, spaced 17 apart on the 0–255 scale. All 128 color codes per standard were measured in both emulators. The largest difference for any channel was 8 for both NTSC and PAL.

The updated PAL palette made the bat on the second screen of PAL *Pitfall II* easier to distinguish from the green and brown backgrounds. Windows retests with the calibrated NTSC palette covered the *Pitfall II* bat, the *Princess Rescue* score and coin display, and *Thrust*.

### Other diagnostic cartridges

To build original bank-switch tests, run `python -B ./MakeBankingTestCarts.py ./build/bank-tests` and copy the generated files into the test SD card's `/cores/2600/roms` directory. Each test checks every bank on both read and write before drawing the joystick pattern.

Load **TIA Audio Check.a26** from the Cartridge Selector. Hold **Left** for the lower tone, **Right** for the higher tone, **Up** for both tones, or **Down** for noise. Hold **Space** with an arrow to reduce its volume. The Windows plug-in mixes the two TIA voices to mono and outputs that mix on both speakers. The diagnostic goes quiet when the arrows are released and after a reset.

**Joystick Ports Check.a26** shows all eight directions and fire independently on each controller. The top switch bank shows Color/B&W, both difficulty switches, and the momentary Game Select switch. Game Reset redraws the resting display. The 4 KiB ROM uses TIA playfield cells for the cases and sprites for the individual buttons, arrows, and switches. [joytest.png](joytest.png) supplies the colors, switches, and arrows.

Open [joytest-panels.png](joytest-panels.png) to edit the cases and fire buttons. Keep the original 160 × 192 canvas and indexed palette. Coordinates below start at zero.

- The left case repeats on the right. Paint the case, guide, and stick in four-pixel columns aligned to x=0, 4, 8, and so on. The case uses template blue (palette index 81) at x=16–19 and x=60–63, and along the top and bottom. Use either blue for the stick or gold (index 12) for the guide on each interior row. Rows 70–71 repeat row 69 while the sprites are repositioned.
- The two buttons are separate pixel-precise examples. The idle sprite uses blue at x=21–28 and the pressed sprite uses red (index 34) at x=101–108. Both use y=59–69. Each controller switches independently between those two shapes.

Run `python -B ./MakeJoystickPortsCheckCart.py "./Joystick Ports Check.a26"` to regenerate the cartridge from both PNG files.

**Playfield Timing Check.a26** draws four 48-line bands with different mid-line PF1 write times. The fixed right bar covers native pixels 96–127. The left bar covers 16–47, 28–47, 40–47, then disappears. The two emulators matched the foreground pixel mask after aligning Stella's vertical crop.

## Compatibility

The RIOT model covers RAM, data direction and port registers, joystick and console switches, and the four timer intervals. The timer begins running at power-on even if the cartridge never writes a timer register. The TIA video model covers register updates delayed by their documented color clocks, four-clock playfield cells, players, missiles, ball, collisions, and the first trigger input. HMOVE advances in four-color-clock steps during horizontal blanking, including late motion that carries into the next scanline. It also handles the usual eight-clock HBLANK extension. A player reset during active display skips the primary copy for that scanline unless a copy has already been triggered and is waiting to draw. Some active-display motion and other raster edge cases are approximate. The Windows audio model clocks the two TIA voices and resamples the result to the host PCM buffer. Its waveform logic follows the FPGA pilot's `audio_argh2600` model, with credit and terms in [TIA_AUDIO_LICENSE.txt](TIA_AUDIO_LICENSE.txt). Paddles and DPC+ are still open. The FPGA pilot sends both TIA voices to the Aquarius+ audio jack and has its own cartridge format support.

The Windows plug-in detects PAL-50 from sustained PAL-length vertical sync intervals at startup. It uses the PAL VGA palette, advances the CPU and audio at the PAL clock rate across Aquarius+'s 60 Hz host updates, and presents a fixed 274-scanline picture window. The first PAL comparison used *Fatal Run*. PAL-60, NTSC-50, SECAM, and PAL color-loss emulation are outside this implementation. [Stella display formats](https://stella-emu.github.io/docs/index.html)

The CPU model samples the current bus access after advancing its three color clocks. This corrected the early playfield writes that broke the continuous walls in 2600-Snakes. The foreground mask at a matching frame was checked against Stella 8.0 pre-release build 8005 through Libretro, with palette differences excluded. [Stella source and documentation](https://github.com/stella-emu/stella)

The Windows plug-in enables phosphor blending for the tested NTSC images of *Princess Rescue*, *Asteroids*, *Dark Chambers*, *Frogger II*, *Star Wars: The Arcade Game*, *Funky Fish*, and *Pleiades*. It retains 60 percent of each preceding displayed color channel so graphics drawn on alternating frames stay visible. This keeps both diagonals of the *Star Wars* aiming reticle and both halves of the *Funky Fish* title visible. [Stella cartridge presets](https://github.com/stella-emu/stella/blob/master/src/emucore/DefProps.hxx)

The signed AppContainer regression covers the built-in joystick cartridge, an external mirrored 2 KiB test, F8/F6/F4, 2600-Snakes, Castle and Drawbridge, reset, and rejection of an unsupported size or wrong mapper extension. For independent ROMs, use the MIT-licensed [2600-Snakes release binary](https://github.com/RobinSergeant/2600-Snakes/blob/master/snakes.bin) and James O'Reilly's Apache-2.0 [Castle and Drawbridge demo](https://github.com/jamesor/atari-2600-examples/blob/master/test-04.asm). The author's Snakes binary is 4 KiB. The castle binary has two duplicate vector bytes beyond the standard 4 KiB window, so the test copy uses its first 4096 bytes.
