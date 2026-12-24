# Windows x64 core plugin prototype

This proof of concept lets the emulator load a software model from a Windows x64 DLL when a core filename has no built-in model. AQMS is the reference model. The proof of concept uses an explicitly configured developer directory and loads trusted local DLLs in the emulator process. The single-folder release manifest, approval and signature checks, worker isolation, and installer packaging are pending.

## Build and run

From the repository root, use PowerShell with CMake and Visual Studio 2022 C++ tools:

~~~powershell
cmake -S System/emulator -B build/aqplus-plugins -G 'Visual Studio 17 2022' -A x64 '-DAQPLUS_BUILD_AQMS_PLUGIN=ON' '-DAQPLUS_MARK_TEST_BUILD=ON' '-DAQPLUS_TEST_GUEST_VERSION=V1.8'
cmake --build build/aqplus-plugins --config Release
if ($LASTEXITCODE -ne 0) { throw 'Emulator build failed' }

$build = (Resolve-Path 'build/aqplus-plugins/Release').Path
Copy-Item -LiteralPath 'System/emulator/windows/SDL2-2.0.20/lib/x64/SDL2.dll' -Destination $build

$env:AQPLUS_EMU_PROFILE = (New-Item -ItemType Directory -Force 'build/aqplus-test-profile').FullName
$env:AQPLUS_EMU_PLUGIN_DIR = $build
$sd = (New-Item -ItemType Directory -Force 'build/aqplus-test-sd').FullName
$coreFolder = (New-Item -ItemType Directory -Force (Join-Path $sd 'cores/aqms')).FullName
$sourceFolder = 'EndUser/sdcard/cores/aqms'
Copy-Item -LiteralPath "$sourceFolder/aqms.core" -Destination (Join-Path $coreFolder 'aqpd.core')
$launcher = [IO.File]::ReadAllBytes((Resolve-Path "$sourceFolder/goaqms.aqx").Path)
$offset = [Text.Encoding]::ASCII.GetString($launcher).IndexOf('aqms.core', [StringComparison]::Ordinal)
if ($offset -lt 0) { throw 'AQMS launcher does not contain the expected core filename' }
[Text.Encoding]::ASCII.GetBytes('aqpd.core').CopyTo($launcher, $offset)
[IO.File]::WriteAllBytes((Join-Path $coreFolder 'goaqpd.aqx'), $launcher)
'AQMS Windows x64 development snapshot 2026.12.24 build-0123456789abcdef0123456789abcdef01234567' |
    Set-Content -LiteralPath (Join-Path $coreFolder 'aqpd.coreinfo') -Encoding ascii

& (Join-Path $build 'aqplus-emu.exe') -u $sd
~~~

The launcher fixture replaces an equal-length filename in the stock AQMS launcher. It still sends the standard ESP core-load command. The copy of the bitstream is AQMS on hardware. In the emulator, the prototype uses its basename to find *aqpd.dll*. Keep this test fixture and profile separate from an existing SD card and emulator installation. Copy a local SMS test ROM to the root of the fixture if testing game video and sound.

The test window shows **[TEST BUILD]**. The optional guest version override uses the numbered release format for guest compatibility checks. It is independent of the plugin ABI, and the release workflow can still supply the desktop and guest release version through *Version.cpp*.

## Launch and recovery checks

- **Launcher:** From Aquarius+ BASIC, enter the following as separate commands. The plugin should open the AQMS browser. Selecting a game uses **X**.

  ~~~basic
  CD "/cores/aqms"
  RUN "goaqpd.aqx"
  ~~~

- **Overlay:** Press **Ctrl+Tab**, open **Change active core**, and select the AQMS test entry. The list abbreviates long names and the confirmation wraps the full label within the dialog's display limit. Press **Enter** with **Cancel** selected to stay in the current core. Select the entry again and press **Right**, then **Enter**, to switch.
- **Reset and persistence:** Warm and cold reset return AQMS to its browser. A successful overlay switch saves the startup core. **Restart ESP** and a full close and reopen with the same test profile should reload it. An AQX launch does not change the saved startup selection.
- **Damaged plugin:** Keep the working DLL in place. Copy *aqpd.core* to *aqbad.core* in the test SD card's *cores/aqms* directory. In the developer plugin directory, create a deliberately truncated *aqbad.dll* from the first 64 bytes of *aqpd.dll*. Select *aqbad.core* in the overlay and confirm. The **Core load failed** overlay should say that built-in Aquarius+ was restored. Dismiss it and select **Restart ESP** to confirm that the saved working core still loads. To test through the launcher, make a separate fixture by changing *aqpd.core* to the equal-length *aqbad.core* in a copy of *goaqpd.aqx*.
- **Missing plugin:** Repeat the failed launch using a fixture with a matching core file but no DLL in the configured developer plugin directory.

## Review map

| Area | Files |
| --- | --- |
| Plugin interface, loader and emulator adapter | [CorePlugin.h](fpga_cores/CorePlugin.h), [CorePlugin.cpp](fpga_cores/CorePlugin.cpp), [EmuState.cpp](fpga_cores/EmuState.cpp) |
| AQMS sample DLL | [AqmsEmuState.cpp](fpga_cores/aqms/AqmsEmuState.cpp), [CMakeLists.txt](CMakeLists.txt) |
| Overlay discovery, confirmation, persistence and recovery | [LoadCoreMenu.h](esp32/DisplayOverlay/LoadCoreMenu.h), [Menu.cpp](esp32/DisplayOverlay/Menu.cpp), [DisplayOverlay.cpp](esp32/DisplayOverlay/DisplayOverlay.cpp), [FpgaCore.cpp](esp32/FpgaCores/FpgaCore.cpp) |
| Matching firmware changes | [Hardware overlay](../esp32/main/DisplayOverlay), [Hardware core loader](../esp32/main/FpgaCores/FpgaCore.cpp) |

The ABI entry point receives the host ABI version and returns a function table or null if unsupported. The plugin owns its instance and frees it through *destroy*. It receives host UART callbacks and supplies reset, stereo audio, video and SPI callbacks. The host opens a DLL only when *AQPLUS_EMU_PLUGIN_DIR* is set and resolves it by the lowercase core basename after built-in dispatch. The ABI is provisional. Do not distribute this developer-mode build as an official release.

## Verification so far

- Built the emulator and the AQMS example with Visual Studio 2022 for Windows x64.
- Verified built-in AQMS as a baseline. Verified the DLL through both the AQX launcher and **Change active core**, with BaraBuruu graphics and sound.
- Verified confirmation and switching with a long development label. Fixed an access violation in mouse reporting during a core transition.
- Verified warm reset, cold reset, ESP restart, and restoration of the saved core after a full close and reopen.
- Verified missing-DLL fallback. Verified the damaged-DLL overlay through AQX, saved startup, and the picker. After a failed picker selection, **Restart ESP** loaded the previously saved working plugin.
- Verified the **[TEST BUILD]** title and the guest startup screen reporting **Aquarius+ System V1.8**. A separate plusBASIC version-gate regression suite is pending.
- The hardware overlay and loader changes have not been built or exercised on a physical Aquarius+.
