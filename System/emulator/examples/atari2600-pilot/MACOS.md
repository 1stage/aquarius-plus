# Atari 2600 on macOS

This developer build runs the Atari 2600 core inside the Aquarius+ emulator. The build produces a universal app and plug-in for Apple silicon and Intel Macs. Use the generated test SD folder with the emulator only. Its `2600.core` file is a marker for the local plug-in loader. Physical Aquarius+ hardware needs an FPGA bitstream.

## Test the signed ZIP

Extract the whole test ZIP and keep the app beside its `sdcard` folder. Open **AquariusPlusEmu.app** from Finder. The beta has its own settings folder. If the emulator has no SD folder mounted, choose **System > Select SD card directory** and select the extracted `sdcard`.

From Aquarius+ BASIC, press **Control+Tab**, choose **Change active core**, select **Atari 2600**, and confirm. Try **Joystick Ports Check (built in)** first. Copy your Alice cartridge into `sdcard/cores/2600/roms/` and select it in the cartridge picker. The app checks the package signature and hashes during normal loading.

## Build locally

Install the Xcode Command Line Tools with `xcode-select --install` if you need them. With Homebrew installed, run the following in Terminal.

```sh
brew install cmake ninja python
git clone --branch atari2600-macos-pilot --single-branch https://github.com/1stage/aquarius-plus.git aquarius-plus-macos
cd aquarius-plus-macos
cmake -S System/emulator -B build/macos -G Ninja -DCMAKE_BUILD_TYPE=Release -DAQPLUS_BUILD_ATARI2600_PLUGIN=ON
cmake --build build/macos
```

SDL2 is bundled with the emulator. Copy your local *Alice in Wonderland* cartridge file into `build/macos/atari2600-sd/roms/`. Keep its `.bin` or `.a26` extension.

## Run Alice

From the checkout directory, launch the app below. This enables the local developer loader for this launch and uses a separate emulator profile.

```sh
AQPLUS_EMU_PLUGIN_DIR="$PWD/build/macos/examples/atari2600-pilot" \
AQPLUS_EMU_PROFILE="$PWD/build/macos/atari2600-profile" \
  "$PWD/build/macos/AquariusPlusEmu.app/Contents/MacOS/aquarius_emu" \
  -u "$PWD/build/macos/atari2600-sd"
```

1. Click the emulator window and press **Control+Tab**. Choose **Change active core → Atari 2600** and confirm. If you previously changed directories in BASIC, run `CD "/"` before switching cores.
2. In the Atari 2600 Cartridge Selector, use **Up/Down** to highlight Alice and press **Return**. Once the game loads, use the **arrows** to move and **Space** to jump.
3. Press **F12** for in-core Help. On a Mac keyboard that uses F12 to change volume, use **Fn+F12**. Press **R** to reopen the selector and **Z** to resume the same cartridge.

Check that Alice appears in the selector, jumps, and scores when she collects a bottle. To verify the built-in diagnostic first, choose **Joystick Ports Check (built in)** in the selector.

If **Atari 2600** is missing from the Aquarius+ overlay, check that `build/macos/atari2600-sd/cores/2600/2600.core` was generated and that you launched with the `-u` argument above. If the overlay lists the core but it fails to start, check that `build/macos/examples/atari2600-pilot/2600.dylib` exists and capture the error printed in Terminal.
