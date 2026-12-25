# TRS-80 Model III Windows diagnostic

This prototype runs an original Z80 program against a Model III-style memory map. It draws a 64×16 text screen, demonstrates the six-block semigraphics cells, and echoes keystrokes read from the active-high keyboard matrix. The display uses the Aquarius+ overlay glyphs. [Model III memory and keyboard reference](https://github.com/mamedev/mame/blob/6065dea60b64442a9a64076c61c2093893e6d400/src/mame/trs/trs80m3.cpp) · [Display reference](https://github.com/mamedev/mame/blob/6065dea60b64442a9a64076c61c2093893e6d400/src/mame/trs/trs80m3_v.cpp)

## Build and run

Use CMake 3.21 or later and Visual Studio 2022 with the C++ tools. Run the commands below from `System/emulator/examples/trs80-model3` in this checkout. On Windows x64 the build produces the standalone `model3-laptop.exe`, its dependency `SDL2.dll`, the console `model3-probe.exe`, and the Aquarius+ plug-ins `m3dg.dll` and `m3ba.dll`.

```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
cmake --build build --config Release
& ./build/Release/model3-laptop.exe
```

Type letters, digits, or spaces to echo them via the guest CPU. **Enter** starts a new line. **F5** resets the diagnostic. **Esc** closes the standalone window.

```powershell
& ./build/Release/model3-probe.exe
& ./build/Release/model3-laptop.exe --smoke "$PWD/diagnostic-smoke.png"
```

The console test checks text RAM, semigraphics, a held key, a new line, and reset. The standalone smoke test drives the same SDL input handling used in the window and captures the rendered frame. A local Aquarius+ replay also launched the DLL through an emulator-only AQX fixture with the Windows worker enabled. Its typed frame matched the standalone capture pixel-for-pixel. Its warm and cold resets reproduced the initial frame.

`New-Model3TestPackage.ps1` assembles an emulator-only fixture in a new scratch SD directory. Its `.core` file is a text marker for the emulator loader. Keep the fixture on the emulator’s scratch mount.

## Model III BASIC boot

Tim Mann documents `MODELA/III` as a compatible Model III or Model 4 ROM image from his authorized LS-DOS 6.3.1H distribution. Use the `ld4-631.iii` file linked from his xtrs page in a local firmware directory. The test uses this compatibility image and the Aquarius+ glyphs. [xtrs download notes](https://tim-mann.org/xtrs.html) · [LS-DOS distribution notice](https://www.tim-mann.org/misosys.html#download)

```powershell
python PrepareModel3Firmware.py firmware-local/ld4-631.iii firmware-local/model3-compat.rom
& ./build/Release/model3-probe.exe firmware-local/model3-compat.rom
& ./build/Release/model3-laptop.exe --rom firmware-local/model3-compat.rom
```

The console boot test passed the cassette and memory size prompts, ran `PRINT 6*7` through the emulated keyboard, and found `42` on the display. In the standalone window, press **Enter** at `Cass ?` and `Memory Size?`, then wait for `Ready`.

To assemble the separate Windows BASIC test package, use the packager with your local ROM image. The Aquarius+ checkout must support package-relative SD access (`e1e6354` or later). Follow `System/emulator/CORE_PLUGINS.md` in that checkout to mount the resulting `sd` directory and enable its developer package root, or sign the package for a build with the matching approval key.

```powershell
pwsh -NoProfile -File ./New-Model3TestPackage.ps1 `
    -TestDirectory 'C:\model3-emulator-test' -LocalRom 'firmware-local/model3-compat.rom'
```

Run `gom3ba.aqx` in `/cores/model3-basic`. The package loads `model3.rom` through the worker’s read-only SD connection. Use **Tab** to open the package’s CMD picker, **Up** or **Down** to select a file, and **Enter** to load it. Use **Tab** to return to BASIC. In the standalone window, drag a `.CMD` file onto the application instead.

Generate an original standalone test program with `python MakeModel3Cmd.py 'C:\model3-emulator-test\sd\cores\model3-basic\demo.cmd'`. It displays `MODEL III CMD LOADED`. The loader supports ordinary RAM load records and a transfer address. Programs that depend on TRSDOS services require a DOS environment. Cassette and floppy-disk emulation, authentic character glyphs, and an Aquarius+ FPGA implementation remain future work.

The signed Windows test copied the package to a new folder name and launched it with both developer overrides cleared. BASIC listed `10 LET A=6*7` and `20 PRINT A+1` and printed `43`. The picker rejected a truncated CMD while preserving the BASIC program, then ran the valid CMD. Warm and cold reset returned to `Cass ?`. A separate copy with the ROM missing displayed a readable error.
