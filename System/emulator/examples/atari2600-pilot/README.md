# Atari 2600 Windows pilot

The pilot runs an original 4 KiB joystick cartridge both as a standalone Windows x64 program and as an Aquarius+ Windows core plug-in. The guest program generates a 262-line NTSC frame, writes and reflects the TIA playfield, and reads the first joystick through RIOT and TIA input registers. The 160×192 playfield is displayed in a 640×480 canvas. The preview uses an approximate color palette.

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

Follow the developer or signing steps in `System/emulator/CORE_PLUGINS.md`. Mount the test directory’s `sd` folder in an isolated emulator profile. Run `goa26d.aqx` in `/cores/atari2600-demo` or select **Atari 2600 joystick test (Windows only)** through **Change active core**. Keep this fixture on an emulator SD mount. Its `.core` file is a text marker for the Windows loader.

The signed package was tested through the AQX launcher and the Windows AppContainer worker with the developer overrides cleared. Captured frames verified the initial playfield, movement and color changes from the joystick, color restoration after release, and return to the initial frame after warm and cold reset.

This milestone is limited to the generated cartridge and its required TIA registers and RIOT inputs. General cartridge loading, additional TIA objects and collisions, the RIOT timer, bank switching, paddles, audio, and FPGA integration remain open.
