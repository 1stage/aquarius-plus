# Atari 2600 cartridge-bus probe

This source-only probe uses the same `floooh/chips` MOS 6502 implementation as the C64 pilot. An original 4 KiB cartridge runs through the 6507’s 13-bit address mask, writes and reads one byte of RIOT RAM, and writes that byte to a mock TIA background register. The CPU dependency and license are from [floooh/chips at 7ef8776](https://github.com/floooh/chips/tree/7ef8776f637a6424ac615da64de6b968b06de791).

## Reproduce on Windows x64

From `System/emulator/examples/atari2600-pilot`, use CMake 3.21 or later and Visual Studio 2022 with the C++ tools.

```powershell
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
cmake --build build --config Release
& ./build/Release/atari2600-probe.exe
```

The next milestone is an original joystick cartridge with NTSC scanline timing, TIA playfield output, and a 640×480 Windows presentation. Cartridge bank switching, paddles, sound, and an Aquarius+ FPGA implementation are later stages. [Atari Stella Programmer’s Guide](https://www.atarihq.com/danb/files/stella.pdf) · [Stella emulator documentation](https://stella-emu.github.io/docs/)
