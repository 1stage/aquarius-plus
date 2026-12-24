# C64 Windows x64 pilot for Aquarius+

The Windows DLL adds a PAL Commodore 64 model to Mack Wharton’s existing dual-platform core folder. The same `goc64.aqx` and `c64.core` files remain the hardware launch path. The emulator loads the DLL through Windows core plugin ABI 1 and starts its SD context in the package directory.

The model comes from [floooh/chips at 7ef8776](https://github.com/floooh/chips/tree/7ef8776f637a6424ac615da64de6b968b06de791). The upstream headers and their license are under `chips/`. Supply your existing C64 ROMs and hardware files locally.

## Try it from this fork

On Windows x64, use Git, PowerShell 7, CMake 3.21 or later, and Visual Studio 2022 with the **Desktop development with C++** workload. Unpack your C64 hardware folder first. Set the two example paths below to that folder and a new test directory.

```powershell
git clone --single-branch --branch mack-c64-windows-test https://github.com/1stage/aquarius-plus.git
cd aquarius-plus
pwsh -NoProfile -File ./System/emulator/examples/c64-pilot/Start-C64Test.ps1 `
    -HardwarePackageDirectory 'C:\src\my-hardware-release\C64' `
    -TestDirectory 'C:\c64-emulator-test'
```

The script builds the fork’s emulator and the C64 DLL, copies the original launcher and hardware files into a test SD folder, and opens the emulator with an isolated profile. The title shows **Aquarius+ emulator [TEST BUILD]**. The original `goc64.aqx` should boot to the C64 BASIC prompt. Enter `PRINT 6*7` and expect `42`. The script uses the development package directory for this local test.

## Build the Windows package

Use PowerShell 7, CMake 3.21 or later, Visual Studio 2022 with the C++ tools, and a Windows x64 machine. Use an Aquarius+ checkout at `e1e6354` or later with `-StartInPackageDirectory` support.

Copy the C64 hardware release inputs to an ordinary local directory. Include `goc64.aqx`, `c64.core`, `chargen.rom` (4 KiB), `basic.rom` (8 KiB), `kernal.rom` (8 KiB), and the original support files. Give the packager a fresh destination under the `cores` directory of a separate emulator SD mount.

```powershell
pwsh -NoProfile -File ./Build-C64Package.ps1 `
    -AquariusPlusSource 'C:\src\aquarius-plus' `
    -HardwarePackageDirectory 'C:\src\c64-release-input' `
    -Destination 'C:\c64-test-sd\cores\C64'
```

For development, set `AQPLUS_EMU_PACKAGE_ROOT` to the absolute path to the test SD’s `cores` directory and launch the emulator with a separate `AQPLUS_EMU_PROFILE`. For the normal approval path, sign the package and use a build containing the matching approval public key. See `System/emulator/CORE_PLUGINS.md` in the Aquarius+ checkout for both workflows.

## Run the pilot

Launch `goc64.aqx` and wait for the C64 BASIC prompt. Press **Tab** to browse `.prg` files in the core’s folder, use **Up** and **Down** to select a file, and press **Enter** to load it. **Tab** closes the picker. Launch loaded BASIC programs with `RUN`. For machine code, follow the program’s `SYS` address. The pilot accepts ordinary RAM loads from `$0800` up to `$9FFF` or `$C000` up to `$CFFF`.

To generate a smoke test with Python from the repo root, run `python ./System/emulator/examples/c64-pilot/ProgramFixtures.py 'C:\c64-emulator-test\sd\cores\C64'`. The BASIC fixture prints `314` after `RUN`. The machine-code fixture changes the border to green after `SYS 49152`. The damaged fixture should be rejected in the picker, which stays open for another selection.

The keyboard map uses ordinary US PC punctuation positions. This milestone covers PAL video, BASIC, keyboard input, SD-based PRG selection, and emulator reset. Disk-drive and audio integration remain future work.

## Run the standalone boot probe

```powershell
cmake -S . -B build-probe -G 'Visual Studio 17 2022' -A x64
cmake --build build-probe --config Release --target c64-boot-probe
```

Run `c64-boot-probe.exe` with the hardware input directory as its working directory. The probe reads the same three ROMs and checks BASIC startup, a keyboard-driven `PRINT 6*7`, and machine code that changes the VIC-II border register.
