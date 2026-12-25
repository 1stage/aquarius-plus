# Atari 2600 Windows pilot

The Aquarius+ Windows x64 plug-in starts with a cartridge picker and includes the original 4 KiB **Joystick Check** cartridge. The picker reads raw 2 KiB and 4 KiB cartridges from the test SD card. The standalone program runs the built-in cartridge. The machines share a 6507 CPU implementation and display a 160×192 NTSC crop in a 640×480 canvas with an approximate color palette.

This uses the same `floooh/chips` CPU implementation as the C64 pilot. The 6507 address mask is applied on every bus access. The CPU dependency and license are from [floooh/chips at 7ef8776](https://github.com/floooh/chips/tree/7ef8776f637a6424ac615da64de6b968b06de791). [Atari Stella Programmer’s Guide](https://www.atarihq.com/danb/files/stella.pdf) · [Stella emulator documentation](https://stella-emu.github.io/docs/)

## Reproduce on Windows x64

From `System/emulator/examples/atari2600-pilot`, use Python 3, CMake 3.21 or later, and Visual Studio 2022 with the C++ tools. The build generates `Joystick Check.a26` from `MakeJoystickCart.py` and embeds the same cartridge in the two Windows targets.

```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
cmake --build build --config Release
& ./build/Release/atari2600-probe.exe
& ./build/Release/vcs-video-probe.exe
& ./build/Release/atari2600-laptop.exe --smoke "$PWD/joystick-test.png"
& ./build/Release/atari2600-laptop.exe
```

Use the arrow keys to move the mirrored markers. Hold **Space** to change their color and release it to restore the default. **F5** resets the standalone test. **Esc** closes it.

The console tests check the original cartridge reset, RAM and mapped writes, scanline count, visible lines, playfield reflection, joystick input, boundary behavior, and reset. The standalone smoke test checks the same controls through SDL events and saves a rendered frame.

## Try it in Aquarius+ Emulator

```powershell
pwsh -NoProfile -File ./New-Atari2600TestPackage.ps1 `
    -TestDirectory 'C:\atari2600-emulator-test' `
    -WindowsX64Plugin "$PWD/build/Release/a26d.dll"
```

Follow the developer or signing steps in `System/emulator/CORE_PLUGINS.md`. Mount the test directory’s `sd` folder in an isolated emulator profile. Run `goa26d.aqx` in `/cores/2600` or select **Atari 2600 joystick test (Windows only)** through **Change active core**. Keep this fixture on an emulator SD mount. Its `.core` file is a text marker for the Windows loader.

Put raw NTSC `.a26` or `.bin` files in `/cores/2600/roms`. The worker accesses files through the emulator's UART broker. The manifest starts the worker in the selected core's folder, so the picker follows the package if you rename the folder. The ROM files are data and can be added after the plug-in is signed.

- Use **Up/Down** or **Page Up/Page Down** to browse and **X** or **Enter** to load.
- Press **R** during play to reopen the picker or **Z** in the picker to resume the current cartridge.
- Use the arrows and **Space** for the first joystick. **S** and **1** are console Select and Reset respectively. Aquarius+ warm and cold CPU resets restart the selected cartridge within the current core session.
- The picker mirrors 2 KiB ROMs and maps 4 KiB ROMs directly. It reports unsupported sizes, failed reads, invalid reset vectors, and cartridges that fail to produce a usable startup picture. After a rejected load, **Z** returns to the previous cartridge.

## Compatibility

The RIOT model covers RAM, data direction and port registers, joystick and console switch reads, and the four timer intervals. The TIA model covers VSYNC, VBLANK, WSYNC, an NTSC crop, timed playfield writes, players, missiles, ball, collision registers, and the first joystick trigger. Raster timing and horizontal motion are approximations. Bank switching, PAL, paddles, audio and FPGA hardware remain open.

The signed AppContainer test exercised the built-in joystick cartridge, an external mirrored 2 KiB test, 2600-Snakes, Castle and Drawbridge, rejection of an 8 KiB image, and reset of the loaded castle cartridge. For independent ROMs, use the MIT-licensed [2600-Snakes release binary](https://github.com/RobinSergeant/2600-Snakes/blob/master/snakes.bin) and James O'Reilly's Apache-2.0 [Castle and Drawbridge demo](https://github.com/jamesor/atari-2600-examples/blob/master/test-04.asm). The author's Snakes binary is 4 KiB. The castle binary has two duplicate vector bytes beyond the standard 4 KiB window, so the test copy uses its first 4096 bytes.
