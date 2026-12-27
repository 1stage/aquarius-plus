# Windows x64 core plugin prototype

This prototype lets the emulator load a software model from a Windows x64 DLL when a core filename has no built-in model. AQMS is the reference model. The example packager assembles one core folder with a manifest. A normal launch verifies the package against a public approval key configured at build time, then starts the DLL in a separate AppContainer worker process. Developer package mode uses the same worker for unsigned local packages. The 1stage maintainer handles production approvals.

The [Zwackery-inspired diagnostic](examples/zwackery-diagnostic) provides a second reference DLL alongside AQMS. It builds separately against the public plugin header and renders an original 512 × 480 pattern inside a 640 × 480 canvas so the overlay fits.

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

For a build configured with *AQPLUS_TEST_GUEST_VERSION=V1.8*, run these commands at the plusBASIC prompt:

~~~basic
PRINT VER$(0)
IF VER(0)>=VER("V1.7") THEN PRINT "ACCEPTS V1.7"
IF VER(0)=VER("V1.8") THEN PRINT "MATCHES V1.8"
IF VER(0)<VER("V1.9") THEN PRINT "REQUIRES AN UPDATE FOR V1.9"
~~~

The first line should show `V1.8` and all three conditions should print their messages. CMake rejects the override in a build without *AQPLUS_MARK_TEST_BUILD* and rejects values with suffixes such as `V1.8-test`.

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

Use *-StartInPackageDirectory* if the Windows model opens files relative to its core folder. This writes `"sdWorkingDirectory": "package"` inside the `windows-x64` manifest entry. The emulator starts and resets that worker's UART filesystem context in the folder containing the selected `.core` file. A user can rename the folder without changing the launcher, manifest, or signature. If that folder was selected as the startup core, select it again to save the new path. Packages without the option start at the SD root. Absolute paths still refer to the mounted SD card and use the existing worker filesystem restrictions.

For local testing, point *AQPLUS_EMU_PACKAGE_ROOT* at the absolute path to *test-sd/cores* and mount *test-sd*. Launch from the overlay and from the AQX. Zip the tested folder and link it in a [core approval request](https://github.com/1stage/aquarius-plus/issues/new?template=core-approval.yml). After approval, distribute one archive containing the complete signed folder for users to extract under */cores*.

### Build the Windows diagnostic DLL

~~~powershell
cmake -S System/emulator/examples/zwackery-diagnostic -B build/zwackery-diagnostic -G 'Visual Studio 17 2022' -A x64
cmake --build build/zwackery-diagnostic --config Release
~~~

The build produces *zwdg.dll*. The diagnostic shows moving cyan and amber bars that pause on independent schedules at a modeled 30 Hz. Both reset modes return the bars to their starting positions. For a local emulator-only package, adapt a copy of the AQMS example launcher by replacing its one null-terminated `aqms.core` filename with `zwdg.core`, and use `gozwdg.aqx` as the launcher filename. The current loader requires a nonempty `.core` file, so this local fixture uses a plain-text marker. Keep the resulting package on an isolated emulator SD mount. Stock hardware can attempt FPGA configuration when it encounters a nonempty `.core` file.

## Review map

| Area | Files |
| --- | --- |
| Plugin interface, loader and emulator adapter | [CorePlugin.h](fpga_cores/CorePlugin.h), [CorePlugin.cpp](fpga_cores/CorePlugin.cpp), [EmuState.cpp](fpga_cores/EmuState.cpp) |
| AQMS sample DLL | [AqmsEmuState.cpp](fpga_cores/aqms/AqmsEmuState.cpp), [CMakeLists.txt](CMakeLists.txt) |
| Core author packager and AQMS fixture | [Package-Core.ps1](Package-Core.ps1), [Package-AqmsExample.ps1](Package-AqmsExample.ps1) |
| Approval signing and verification | [Approve-CorePackage.ps1](Approve-CorePackage.ps1), [PackageApproval.cpp](fpga_cores/worker/PackageApproval.cpp) |
| Windows worker transport, sandbox, and entry point | [Protocol.h](fpga_cores/worker/Protocol.h), [Client.cpp](fpga_cores/worker/Client.cpp), [Sandbox.cpp](fpga_cores/worker/Sandbox.cpp), [Main.cpp](fpga_cores/worker/Main.cpp) |
| Worker UART and SD-card restrictions | [UartProtocol.cpp](esp32/UartProtocol.cpp), [VFS.cpp](esp32/VFS/VFS.cpp), [SDCardVFS.cpp](esp32/VFS/SDCardVFS.cpp) |
| Overlay discovery, confirmation, persistence and recovery | [LoadCoreMenu.h](esp32/DisplayOverlay/LoadCoreMenu.h), [Menu.cpp](esp32/DisplayOverlay/Menu.cpp), [DisplayOverlay.cpp](esp32/DisplayOverlay/DisplayOverlay.cpp), [FpgaCore.cpp](esp32/FpgaCores/FpgaCore.cpp) |

The ABI entry point receives the host ABI version and returns a function table or null if unsupported. The plugin owns its instance and frees it through *destroy*. It receives host UART callbacks and supplies reset, stereo audio, video and SPI callbacks. Built-in dispatch takes precedence. The Windows x64 manifest loader checks that the manifest matches the core and ABI and that the DLL resolves within the package's *emulator/* directory. An unsigned manifest is accepted only inside the explicitly configured developer root. The earlier *AQPLUS_EMU_PLUGIN_DIR* opt-in still works for loose local DLLs when no developer package root is configured. The ABI is provisional.

The emulator stages the worker executable and package DLL in a temporary Windows AppContainer profile. The worker checks its token before loading the DLL. It starts with no AppContainer capabilities, a limited Windows environment, three explicitly inherited IPC handles, and a job that limits it to one process. The host attempts to remove the temporary profile after the worker exits. Package DLLs should depend only on Windows system libraries and the installed MSVC runtime. The worker does not search the package directory for secondary DLLs. The legacy loose-DLL developer mode still runs in process.

The emulator sends worker requests through a shared channel and services UART calls through a separate context per worker. The worker can read and write the mounted local SD card through that context. Network VFS, ESP filesystem paths, core-switch commands, and paths that redirect out of the mount are rejected. Locally available cloud-tagged files can be used. Offline entries that require recall are blocked, so make the files available locally before starting a core. Startup has a five-second timeout and an individual command has a two-second timeout. On an unexpected worker exit or timeout, the host returns to built-in Aquarius+ and shows the cause in the overlay.

## Approving a package

An approver reviews a package and signs it in PowerShell 7 with an RSA key of at least 3072 bits. The signing script records SHA-256 digests for the core, launcher, and each platform DLL, then writes a detached *emulator/plugin.sig* for the exact bytes of *emulator/plugin.json*.

On the Windows signing machine, use the certificate thumbprint from the current user's Personal certificate store:

~~~powershell
& ./System/emulator/Approve-CorePackage.ps1 -PackageDirectory $coreFolder -SigningCertificateThumbprint $approvalThumbprint
~~~

To sign from an encrypted PFX backup, use the package signer with a password entered at the local prompt:

~~~powershell
$password = Read-Host 'Approval PFX password' -AsSecureString
& ./System/emulator/Approve-CorePackage.ps1 -PackageDirectory $coreFolder -SigningCertificatePath $approvalPfx -SigningCertificatePassword $password
~~~

Configure the emulator with *-DAQPLUS_PLUGIN_APPROVAL_KEY=/path/to/public.der*, where the file contains the matching DER SubjectPublicKeyInfo. The emulator embeds the public key. Store the encrypted PFX backup separately from the repository and the release package. Rebuild the emulator after changing the public key. A build without a configured key cannot auto-load approved packages.

Once a Windows release embeds the approval key, the same build can load newly approved packages through ABI 1. A core author builds and packages each release, and the approver signs that release's contents. The user installs the complete folder and launches it normally. Updates to the package need a fresh signature. Updates to the emulator are needed when the approval key or supported ABI changes.

For the Windows release workflow on GitHub, set the repository variable *AQPLUS_PLUGIN_APPROVAL_KEY_BASE64* to the public DER file encoded with Base64. The workflow writes it to a temporary file and supplies it to CMake. The portable ZIP and Inno Setup installer both place the worker next to the emulator executable.

For a normal launch, clear *AQPLUS_EMU_PACKAGE_ROOT* and *AQPLUS_EMU_PLUGIN_DIR*, mount the SD folder, and run the launcher or use **Change active core**. Approval is checked when the core is requested. It verifies the packaged launcher file as part of the release, while existing guest commands can still run AQX files independently.

To reproduce the rejection checks, use separate copies of the signed folder. Delete *plugin.sig*, sign a copy with a different test key, or append a byte to one of *plugin.json*, the DLL, the bitstream, or the launcher. Select the core from the overlay or seed it as the startup selection for the test profile. The emulator should reach built-in Aquarius+ without starting a worker for the changed package.

## Verification so far

- Copied the signed ZX128 pilot to a new folder named `Living room Spectrum` and verified that its manifest, signature, launcher, and `.core` bytes matched the signed original. With both developer overrides cleared, the launcher and a saved startup selection for the new path displayed both snapshots from that folder. A warm reset reopened that list. A signed AQMS package with the option absent still reached the SD root browser in the same build.
- Built the standalone Windows x64 diagnostic against `CorePlugin.h`. Checked its ABI, raster cadence, reset and overlay output directly. In a separate test profile, `gozwdg.aqx` displayed the diagnostic in the worker and warm and cold resets restarted the pattern. The AQMS package reached its browser in the same build. Launching a diagnostic package with a missing DLL returned to built-in Aquarius+ and reported the failure in the overlay.
- In a manual check, **Change active core** launched the diagnostic and saved it as the startup core. Selecting the missing-DLL copy reported the failure and returned to built-in Aquarius+. **Restart ESP** restored the last successfully saved diagnostic core.
- With a temporary approval key and both developer overrides cleared, the same Windows x64 build launched the signed diagnostic through its `.aqx`. An unsigned copy and a signed copy whose `.core` marker changed after signing both reported a load failure in the overlay and returned to built-in Aquarius+.
- Repackaged that AppContainer build as a portable ZIP and compiled a local installer with the release file list and a separate app identity. Both copies included identical host, worker, and SDL2 binaries and launched the approved diagnostic with the developer overrides cleared. The test installer used a workspace directory and omitted shortcuts and uninstall registration.
- Built the emulator and the AQMS example with Visual Studio 2022 for Windows x64.
- Generated an AQMS core folder and verified that its launcher loaded the DLL from the manifest without a loose DLL directory. Verified that the DLL stays unloaded without opt-in, outside the developer root, with a mismatched ABI, and with a path that escapes the manifest directory.
- Ran the reusable core packager on an AQMS author fixture with a nested support file. Verified that the generated folder loads through its AQX and that the packager rejects an existing destination and a Windows EXE renamed to DLL.
- Verified that the packaged AQMS DLL loads only in the child worker process and reaches the browser. BaraBuruu ran in the worker build with responsive gameplay, working graphics and sound, and no observed playback issues. A separate fixture raised an access violation or stopped responding during frame execution. In both cases the worker exited, the emulator stayed open, and the overlay reported the cause and fallback.
- With a temporary approval key, verified that an approved AQMS folder starts its worker with both developer overrides cleared. An unsigned folder, a folder signed by a different key, and copies with a changed manifest, DLL, bitstream, or launcher all left the emulator running without starting a worker.
- Built the Windows x64 emulator, worker, and AQMS DLL in a clean checkout. Packaged and signed a new AQMS folder from that checkout. The extracted portable ZIP and isolated installer installation both launched that folder with developer overrides cleared. The installer smoke test used the release file list with a separate app identity and no shortcuts or uninstall registration. The existing installed emulator executable passed a before-and-after hash check.
- Verified the approved AQMS browser in the AppContainer build and checked that the staged DLL matches the approved original. A sandbox probe confirmed mounted-SD UART access and was denied direct reading and writing outside the SD, direct loopback to a confirmed listener, brokered HTTP and TCP, and a junction out of the SD mount. The path guard also accepted an existing locally synced OneDrive ROM.
- Rechecked BaraBuruu gameplay, graphics, and sound with the AppContainer enabled. Re-ran crash and timeout fixtures with the sandbox enabled and verified that the emulator stayed up, the worker exited, and the staged DLL was removed in both cases.
- Verified built-in AQMS as a baseline. Verified the DLL through both the AQX launcher and **Change active core**, with BaraBuruu graphics and sound.
- Verified confirmation and switching with a long development label. Fixed an access violation in mouse reporting during a core transition.
- Verified warm reset, cold reset, ESP restart, and restoration of the saved core after a full close and reopen.
- Verified missing-DLL fallback. Verified the damaged-DLL overlay through AQX, saved startup, and the picker. After a failed picker selection, **Restart ESP** loaded the previously saved working plugin.
- Verified the **[TEST BUILD]** title and the guest startup screen reporting **Aquarius+ System V1.8**. At runtime, plusBASIC returned `V1.8` for `VER$(0)` and evaluated minimum version checks correctly for `V1.7`, `V1.8`, and `V1.9`. Separate CMake checks rejected `V1.8-test` and a numeric override in a build without the test marker.
- The hardware overlay and loader changes have not been built or exercised on a physical Aquarius+.
