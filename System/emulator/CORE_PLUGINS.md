# Windows x64 core plugin prototype

This proof of concept lets the emulator load a software model from a Windows x64 DLL when a core filename has no built-in model. AQMS is the reference model. The example packager assembles one core folder with a manifest. A normal launch verifies the package against a public approval key configured at build time, then starts the DLL in a separate worker process. Developer mode also supports unsigned local packages. Production key ownership, operating-system sandboxing, and installer packaging are pending.

## Build and run

From the repository root, use PowerShell with CMake and Visual Studio 2022 C++ tools:

~~~powershell
cmake -S System/emulator -B build/aqplus-plugins -G 'Visual Studio 17 2022' -A x64 '-DAQPLUS_BUILD_AQMS_PLUGIN=ON' '-DAQPLUS_MARK_TEST_BUILD=ON' '-DAQPLUS_TEST_GUEST_VERSION=V1.8'
cmake --build build/aqplus-plugins --config Release
if ($LASTEXITCODE -ne 0) { throw 'Emulator build failed' }

$build = (Resolve-Path 'build/aqplus-plugins/Release').Path
Copy-Item -LiteralPath 'System/emulator/windows/SDL2-2.0.20/lib/x64/SDL2.dll' -Destination $build

$env:AQPLUS_EMU_PROFILE = (New-Item -ItemType Directory -Force 'build/aqplus-test-profile').FullName
$sd = (New-Item -ItemType Directory -Force 'build/aqplus-test-sd').FullName
$cores = (New-Item -ItemType Directory -Force (Join-Path $sd 'cores')).FullName
$coreFolder = Join-Path $cores 'aqms-plugin'
& ./System/emulator/Package-AqmsExample.ps1 -BuildDirectory $build -Destination $coreFolder
$env:AQPLUS_EMU_PACKAGE_ROOT = $cores

& (Join-Path $build 'aqplus-emu.exe') -u $sd
~~~

The launcher fixture replaces an equal-length filename in the stock AQMS launcher. It still sends the standard ESP core-load command. The copy of the bitstream is AQMS on hardware. In the emulator, the core's folder contains *emulator/plugin.json*, which declares the core name, ABI version, and Windows x64 DLL path relative to *emulator/*. Set *AQPLUS_EMU_PACKAGE_ROOT* only to a local directory containing development packages you trust. Keep *aqplus-core-worker.exe* beside *aqplus-emu.exe*. Keep this test fixture and profile separate from an existing SD card and emulator installation. Use a new destination when rerunning the packaging script. Copy a local SMS test ROM to the test SD card root to check game video and sound.

The test window shows **[TEST BUILD]**. The optional guest version override uses the numbered release format for guest compatibility checks. It is independent of the plugin ABI, and the release workflow can still supply the desktop and guest release version through *Version.cpp*.

## Launch and recovery checks

- **Launcher:** From Aquarius+ BASIC, enter the following as separate commands. The plugin should open the AQMS browser. Selecting a game uses **X**.

  ~~~basic
  CD "/cores/aqms-plugin"
  RUN "goaqpd.aqx"
  ~~~

- **Overlay:** Press **Ctrl+Tab**, open **Change active core**, and select the AQMS test entry. To check wrapping, put a long development name on the first line of *aqpd.coreinfo*. The list abbreviates long names and the confirmation wraps the label within the dialog's display limit. Press **Enter** with **Cancel** selected to stay in the current core. Select the entry again and press **Right**, then **Enter**, to switch.
- **Reset and persistence:** Warm and cold reset return AQMS to its browser. A successful overlay switch saves the startup core. **Restart ESP** and a full close and reopen with the same test profile should reload it. An AQX launch does not change the saved startup selection.
- **Damaged plugin:** Keep the working package in place. Copy its entire folder into a sibling test package under *cores/*, change the display name in *aqpd.coreinfo*, and replace the copied *aqpd.dll* with its first 64 bytes. Select that package in the overlay and confirm. The **Core load failed** overlay should say that built-in Aquarius+ was restored. Dismiss it and select **Restart ESP** to confirm that the saved working core still loads. To test through the launcher, run *goaqpd.aqx* in the damaged package folder.
- **Missing plugin:** Repeat with a copied package whose manifest points to a DLL that does not exist.

## Package a new core

Keep the hardware bitstream, its existing AQX launcher, and shared support files in a release-input directory. Build the Windows x64 model separately against [CorePlugin.h](fpga_cores/CorePlugin.h). The launcher should request the same core filename on hardware and in the emulator. From the repository root, package the files in PowerShell 7:

~~~powershell
& ./System/emulator/Package-Core.ps1 -SourceDirectory ./zx128/release-input -CoreFile zx128.core -LauncherFile gozx128.aqx -WindowsX64Plugin ./zx128/build/Release/zx128.dll -Destination ./test-sd/cores/zx128 -DisplayName 'ZX128 development build'
~~~

The command copies your release inputs, puts the DLL and manifest under *emulator/*, and optionally writes the overlay label. It checks that the DLL targets x64 and requires a new destination so another release cannot be overwritten. The inputs keep their original contents. Put only the files you intend to distribute in the release-input directory. Use *-PluginAbi* when targeting a different supported ABI, and keep the default of 1 for the current prototype.

For local testing, point *AQPLUS_EMU_PACKAGE_ROOT* at the absolute path to *test-sd/cores* and mount *test-sd*. Launch from the overlay and from the AQX. Submit that same folder for approval once it works. After approval, distribute one archive containing the complete folder for users to extract under */cores*.

## Review map

| Area | Files |
| --- | --- |
| Plugin interface, loader and emulator adapter | [CorePlugin.h](fpga_cores/CorePlugin.h), [CorePlugin.cpp](fpga_cores/CorePlugin.cpp), [EmuState.cpp](fpga_cores/EmuState.cpp) |
| AQMS sample DLL | [AqmsEmuState.cpp](fpga_cores/aqms/AqmsEmuState.cpp), [CMakeLists.txt](CMakeLists.txt) |
| Core author packager and AQMS fixture | [Package-Core.ps1](Package-Core.ps1), [Package-AqmsExample.ps1](Package-AqmsExample.ps1) |
| Approval signing and verification | [Approve-CorePackage.ps1](Approve-CorePackage.ps1), [PackageApproval.cpp](fpga_cores/worker/PackageApproval.cpp) |
| Windows worker transport and entry point | [Protocol.h](fpga_cores/worker/Protocol.h), [Client.cpp](fpga_cores/worker/Client.cpp), [Main.cpp](fpga_cores/worker/Main.cpp) |
| Overlay discovery, confirmation, persistence and recovery | [LoadCoreMenu.h](esp32/DisplayOverlay/LoadCoreMenu.h), [Menu.cpp](esp32/DisplayOverlay/Menu.cpp), [DisplayOverlay.cpp](esp32/DisplayOverlay/DisplayOverlay.cpp), [FpgaCore.cpp](esp32/FpgaCores/FpgaCore.cpp) |
| Matching firmware changes | [Hardware overlay](../esp32/main/DisplayOverlay), [Hardware core loader](../esp32/main/FpgaCores/FpgaCore.cpp) |

The ABI entry point receives the host ABI version and returns a function table or null if unsupported. The plugin owns its instance and frees it through *destroy*. It receives host UART callbacks and supplies reset, stereo audio, video and SPI callbacks. Built-in dispatch takes precedence. The Windows x64 manifest loader checks that the manifest matches the core and ABI and that the DLL resolves within the package's *emulator/* directory. An unsigned manifest is accepted only inside the explicitly configured developer root. The earlier *AQPLUS_EMU_PLUGIN_DIR* opt-in still works for loose local DLLs when no developer package root is configured. The ABI is provisional.

The emulator sends worker requests through a shared channel and waits for a response, servicing UART calls on the host when requested. Startup has a five-second timeout and an individual command has a two-second timeout. On an unexpected worker exit or timeout, the host returns to built-in Aquarius+ and shows the cause in the overlay. The worker runs with the user's permissions. Package DLLs should depend only on Windows system libraries and the installed MSVC runtime. The worker does not search the package directory for secondary DLLs. The legacy loose-DLL developer mode runs in process.

## Approving a package

An approver reviews a package and signs it in PowerShell 7 using a PFX containing an RSA key of at least 3072 bits. The signing script records SHA-256 digests for the core, launcher, and each platform DLL, then writes a detached *emulator/plugin.sig* for the exact bytes of *emulator/plugin.json*.

~~~powershell
$password = Read-Host 'Approval PFX password' -AsSecureString
& ./System/emulator/Approve-CorePackage.ps1 -PackageDirectory $coreFolder -SigningCertificatePath $approvalPfx -SigningCertificatePassword $password
~~~

Configure the emulator with *-DAQPLUS_PLUGIN_APPROVAL_KEY=/path/to/public.der*, where the file contains the matching DER SubjectPublicKeyInfo. Only the public key is embedded in the executable. Keep the PFX out of the repository and package. Rebuild the emulator after changing the public key. A build without a configured key cannot auto-load approved packages.

For the Windows release workflow on GitHub, set the repository variable *AQPLUS_PLUGIN_APPROVAL_KEY_BASE64* to the public DER file encoded with Base64. The workflow writes it to a temporary file and supplies it to CMake. The portable ZIP and Inno Setup installer both place the worker next to the emulator executable.

For a normal launch, clear *AQPLUS_EMU_PACKAGE_ROOT* and *AQPLUS_EMU_PLUGIN_DIR*, mount the SD folder, and run the launcher or use **Change active core**. Approval is checked when the core is requested. It verifies the packaged launcher file as part of the release, while existing guest commands can still run AQX files independently.

To reproduce the rejection checks, use separate copies of the signed folder. Delete *plugin.sig*, sign a copy with a different test key, or append a byte to one of *plugin.json*, the DLL, the bitstream, or the launcher. Select the core from the overlay or seed it as the startup selection for the test profile. The emulator should reach built-in Aquarius+ without starting a worker for the changed package.

## Verification so far

- Built the emulator and the AQMS example with Visual Studio 2022 for Windows x64.
- Generated an AQMS core folder and verified that its launcher loaded the DLL from the manifest without a loose DLL directory. Verified that the DLL stays unloaded without opt-in, outside the developer root, with a mismatched ABI, and with a path that escapes the manifest directory.
- Ran the reusable core packager on an AQMS author fixture with a nested support file. Verified that the generated folder loads through its AQX and that the packager rejects an existing destination and a Windows EXE renamed to DLL.
- Verified that the packaged AQMS DLL loads only in the child worker process and reaches the browser. BaraBuruu ran in the worker build with responsive gameplay, working graphics and sound, and no observed playback issues. A separate fixture raised an access violation or stopped responding during frame execution. In both cases the worker exited, the emulator stayed open, and the overlay reported the cause and fallback.
- With a temporary approval key, verified that an approved AQMS folder starts its worker with both developer overrides cleared. An unsigned folder, a folder signed by a different key, and copies with a changed manifest, DLL, bitstream, or launcher all left the emulator running without starting a worker.
- Built the Windows x64 emulator, worker, and AQMS DLL in a clean checkout. Packaged and signed a new AQMS folder from that checkout. The extracted portable ZIP and isolated installer installation both launched that folder with developer overrides cleared. The installer smoke test used the release file list with a separate app identity and no shortcuts or uninstall registration. The existing installed emulator executable passed a before-and-after hash check.
- Verified built-in AQMS as a baseline. Verified the DLL through both the AQX launcher and **Change active core**, with BaraBuruu graphics and sound.
- Verified confirmation and switching with a long development label. Fixed an access violation in mouse reporting during a core transition.
- Verified warm reset, cold reset, ESP restart, and restoration of the saved core after a full close and reopen.
- Verified missing-DLL fallback. Verified the damaged-DLL overlay through AQX, saved startup, and the picker. After a failed picker selection, **Restart ESP** loaded the previously saved working plugin.
- Verified the **[TEST BUILD]** title and the guest startup screen reporting **Aquarius+ System V1.8**. A separate plusBASIC version-gate regression suite is pending.
- The hardware overlay and loader changes have not been built or exercised on a physical Aquarius+.
