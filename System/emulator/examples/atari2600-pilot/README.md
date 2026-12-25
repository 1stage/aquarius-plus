# Atari 2600 Windows pilot

The Aquarius+ Windows x64 plug-in starts with a cartridge picker and includes the original 4 KiB **Joystick Check** cartridge. The picker reads raw standard 2 KiB, 4 KiB, F8, F6, and F4 cartridges from the test SD card. The standalone program runs the built-in cartridge. The machines share a 6507 CPU implementation and display a 160×192 NTSC crop in a 640×480 canvas with an approximate color palette.

This uses the same `floooh/chips` CPU implementation as the C64 pilot. The 6507 address mask is applied on every bus access. The CPU dependency and license are from [floooh/chips at 7ef8776](https://github.com/floooh/chips/tree/7ef8776f637a6424ac615da64de6b968b06de791). [Atari Stella Programmer’s Guide](https://www.atarihq.com/danb/files/stella.pdf) · [Stella emulator documentation](https://stella-emu.github.io/docs/)

## Reproduce on Windows x64

From `System/emulator/examples/atari2600-pilot`, use Python 3, CMake 3.21 or later, and Visual Studio 2022 with the C++ tools. The build generates `Joystick Check.a26` from `MakeJoystickCart.py` and embeds the same cartridge in the two Windows targets.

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

The probes check the original cartridge, 262-line cadence, joystick input, console switch reads, timed playfield and player pixels, and all read and write hotspots for F8, F6, and F4. The standalone smoke test exercises the joystick controls through SDL events and saves a rendered frame.

## Try it in Aquarius+ Emulator

```powershell
pwsh -NoProfile -File ./New-Atari2600TestPackage.ps1 `
    -TestDirectory 'C:\atari2600-emulator-test' `
    -WindowsX64Plugin "$PWD/build/Release/a26d.dll"
```

Follow the developer or signing steps in `System/emulator/CORE_PLUGINS.md`. Mount the test directory’s `sd` folder in an isolated emulator profile. Run `goa26d.aqx` in `/cores/2600` or select **Atari 2600 joystick test (Windows only)** through **Change active core**. Keep this fixture on an emulator SD mount. Its `.core` file is a text marker for the Windows loader.

Put raw NTSC cartridge files in `/cores/2600/roms`. The worker accesses files through the emulator's UART broker. The manifest starts the worker in the selected core's folder, so the picker follows the package if you rename the folder. The ROM files are data and can be added after the plug-in is signed.

The packager puts [CONTROLS.TXT](CONTROLS.TXT) beside `goa26d.aqx` for quick reference.

- Use **Up/Down** or **Page Up/Page Down** to browse and **X** or **Enter** to load.
- Press **R** during play to reopen the picker or **Z** in the picker to resume the current cartridge.
- Use the arrows and **Space** for the first joystick. **S** and **1** are momentary Game Select and Game Reset. **C** toggles Color/B&W, and **2** and **3** toggle the left and right difficulty switches. The picker shows these three switch positions. They start at Color and B/B and stay set while switching cartridges or resetting within the core session.
- Aquarius+ warm and cold CPU resets restart the selected cartridge. After a rejected load, **Z** returns to the previous cartridge.

| ROM size | Behavior | Files |
| --- | --- | --- |
| 2 KiB | Mirrored into the 4 KiB cartridge window | `.a26`, `.bin` |
| 4 KiB | Flat ROM | `.a26`, `.bin` |
| 8 KiB | Atari F8 | `.a26`, `.bin`, `.f8` |
| 16 KiB | Atari F6 | `.a26`, `.bin`, `.f6` |
| 32 KiB | Atari F4 | `.a26`, `.bin`, `.f4` |

The picker defaults raw `.a26` and `.bin` files to the standard mapper for their size. Other schemes use some of the same sizes, and the pilot does not autodetect them. The explicit mapper extensions require the matching file size. F8 starts in bank 1, while F6 and F4 start in bank 0. The core switches banks on both reads and writes to their mirrored hotspots. [Stella mapper documentation](https://stella-emu.github.io/docs/index.html)

To build original bank-switch tests, run `python -B ./MakeBankingTestCarts.py ./build/bank-tests` and copy the generated files into the test SD card's `/cores/2600/roms` directory. Each test checks every bank on both read and write before drawing the joystick pattern.

For an independent scanline check, run `python -B ./MakeRasterCheckCart.py "./build/Playfield Timing Check.a26"`. The original ROM draws four 48-line bands with different mid-line PF1 write times. The fixed right bar covers native pixels 96–127. The left bar covers 16–47, 28–47, 40–47, then disappears. The two emulators matched the foreground pixel mask after aligning Stella's vertical crop.

## Compatibility

The RIOT model covers RAM, data direction and port registers, joystick and console switches, and the four timer intervals. The TIA video model covers an NTSC crop, register updates delayed by their documented color clocks, four-clock playfield cells, players, missiles, ball, collisions, and the first trigger input. HMOVE advances in four-color-clock steps and handles the usual eight-clock HBLANK extension. Late HMOVE and other raster edge cases are approximate. Other mappers and cartridge RAM, PAL, paddles, audio, and FPGA hardware remain open.

The CPU model samples the current bus access after advancing its three color clocks. This corrected the early playfield writes that broke the continuous walls in 2600-Snakes. The foreground mask at a matching frame was checked against Stella 8.0 pre-release build 8005 through Libretro, with palette differences excluded. [Stella source and documentation](https://github.com/stella-emu/stella)

The signed AppContainer regression covers the built-in joystick cartridge, an external mirrored 2 KiB test, F8/F6/F4, 2600-Snakes, Castle and Drawbridge, reset, and rejection of an unsupported size or wrong mapper extension. For independent ROMs, use the MIT-licensed [2600-Snakes release binary](https://github.com/RobinSergeant/2600-Snakes/blob/master/snakes.bin) and James O'Reilly's Apache-2.0 [Castle and Drawbridge demo](https://github.com/jamesor/atari-2600-examples/blob/master/test-04.asm). The author's Snakes binary is 4 KiB. The castle binary has two duplicate vector bytes beyond the standard 4 KiB window, so the test copy uses its first 4096 bytes.
