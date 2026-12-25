#include "CartPicker.h"
#include "VcsVideo.h"
#include "ovl_font.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace {
// Aquarius ESP UART commands (esp32/UartProtocol.h).
constexpr uint8_t openFile = 0x10, closeFile = 0x11, readFile = 0x12;
constexpr uint8_t openDirectory = 0x16, closeDirectory = 0x17, readDirectory = 0x18;
constexpr int endOfDirectory = 0xfc;
constexpr unsigned rows = 17;

std::string extension(const std::string &name) {
    const auto dot = name.rfind('.');
    auto suffix = dot == std::string::npos ? std::string{} : name.substr(dot);
    for (auto &c : suffix)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return suffix;
}

VcsMapper explicitMapper(std::string_view suffix) {
    if (suffix == ".f8") return vcsF8;
    if (suffix == ".f6") return vcsF6;
    if (suffix == ".f4") return vcsF4;
    return vcsUnsupported;
}

bool isRom(const std::string &name) {
    if (name.find_first_of("/\\:") != std::string::npos)
        return false;
    const auto suffix = extension(name);
    return suffix == ".a26" || suffix == ".bin" || explicitMapper(suffix) != vcsUnsupported;
}

void row(void *buffer, int pitch, int index, std::string_view label, uint32_t paper, uint32_t ink) {
    for (int y = 0; y < 16; ++y) {
        auto *dest = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + (32 + index * 16 + y) * pitch);
        for (size_t column = 0; column < 40; ++column) {
            unsigned char glyph = column < label.size() ? label[column] : ' ';
            if (glyph < 32 || glyph >= 127)
                glyph = '?';
            const auto bits = ovlFontStart[glyph * 8 + y / 2];
            for (int bit = 0; bit < 8; ++bit) {
                dest[0] = dest[1] = (bits & (0x80 >> bit)) ? ink : paper;
                dest += 2;
            }
        }
    }
}
}

int CartPicker::receive() const {
    return host.uart_read(1) & 1 ? host.uart_read(0) : -1;
}

int CartPicker::command(uint8_t code, int arg, const std::string *path) {
    host.uart_write(1, 0x80);
    host.uart_write(0, code);
    if (arg >= 0)
        host.uart_write(0, static_cast<uint8_t>(arg));
    if (path) {
        for (unsigned char c : *path)
            host.uart_write(0, c);
        host.uart_write(0, 0);
    }
    return receive();
}

void CartPicker::show() {
    entries.clear();
    selected = visited = 0;
    visible = scanning = true;
    status.clear();
}

void CartPicker::dismiss() {
    if (directory >= 0)
        command(closeDirectory, directory);
    if (file >= 0)
        command(closeFile, file);
    directory = file = -1;
    visible = scanning = choseDemo = false;
}

void CartPicker::move(int steps) {
    if (file < 0) {
        selected = std::clamp(static_cast<int>(selected) + steps, 0, static_cast<int>(entries.size()));
        status.clear();
    }
}

void CartPicker::choose() {
    if (file >= 0)
        return;
    if (selected == 0) {
        choseDemo = true;
        return;
    }
    const auto path = "roms/" + entries[selected - 1];
    const int reply = command(openFile, 0, &path);
    if (reply < 0 || reply >= 0x80) {
        status = "Cannot open this cartridge.";
        return;
    }
    file = reply;
    received = 0;
    status = "Loading cartridge...";
}

void CartPicker::scan() {
    const std::string path = "roms";
    if (directory < 0) {
        const int reply = command(openDirectory, -1, &path);
        if (reply < 0 || reply >= 0x80) {
            scanning = false;
            status = "Copy Atari cartridge files to roms/";
            return;
        }
        directory = reply;
    }
    for (unsigned i = 0; i < 6; ++i) {
        const int reply = command(readDirectory, directory);
        if (reply != 0 || ++visited > 4096 || entries.size() >= 512) {
            command(closeDirectory, directory);
            directory = -1;
            scanning = false;
            if (reply != 0 && reply != endOfDirectory)
                status = "Cannot finish reading roms/";
            return;
        }
        for (int i = 0; i < 4; ++i)
            receive();  // FAT date and time.
        const int attributes = receive();
        for (int i = 0; i < 4; ++i)
            receive();  // Size is checked when the file is read.
        std::string name;
        for (int c = receive(); c > 0 && name.size() < 260; c = receive())
            name += static_cast<char>(c);
        if (attributes >= 0 && !(attributes & 1) && isRom(name))
            entries.push_back(std::move(name));
    }
}

CartPicker::Result CartPicker::readCart() {
    const auto count = std::min<size_t>(256, data.size() - received);
    host.uart_write(1, 0x80);
    host.uart_write(0, readFile);
    host.uart_write(0, static_cast<uint8_t>(file));
    host.uart_write(0, static_cast<uint8_t>(count));
    host.uart_write(0, static_cast<uint8_t>(count >> 8));

    unsigned actual = 0;
    bool ok = receive() == 0;
    if (ok) {
        const int low = receive();
        const int high = receive();
        ok = low >= 0 && high >= 0;
        if (ok)
            actual = static_cast<unsigned>(low | (high << 8));
        ok = ok && actual <= count;
        for (unsigned n = 0; ok && n < actual; ++n) {
            const int byte = receive();
            ok = byte >= 0;
            if (ok)
                data[received++] = static_cast<uint8_t>(byte);
        }
        if (ok && actual == count && received < data.size()) {
            status = "Loading " + std::to_string(received >> 10) + " KiB...";
            return Result::pending;
        }
    }

    command(closeFile, file);
    file = -1;
    const auto hint = explicitMapper(extension(entries[selected - 1]));
    mapper = vcsMapperForSize(received);
    if (!ok)
        status = "Cannot read this cartridge.";
    else if (mapper == vcsUnsupported)
        status = "Use a 2, 4, 8, 16, or 32 KiB ROM.";
    else if (hint != vcsUnsupported && hint != mapper)
        status = "File size does not match the mapper.";
    else if (!vcsValidResetVector(data.data(), mapper))
        status = "Invalid cartridge reset vector.";
    else
        return Result::cartridge;
    return Result::pending;
}

CartPicker::Result CartPicker::update() {
    if (choseDemo) {
        choseDemo = false;
        return Result::demo;
    }
    if (file >= 0)
        return readCart();
    if (scanning)
        scan();
    return Result::pending;
}

void CartPicker::pixels(void *buffer, int pitch, uint8_t switches) const {
    constexpr uint32_t background = 0xff211a16, foreground = 0xffeee9e0, highlight = 0xff6a4721;
    for (int y = 0; y < vcsCanvasHeight; ++y)
        std::fill_n(reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + pitch * y), vcsCanvasWidth, background);

    row(buffer, pitch, 0, " Atari 2600 cartridge picker", highlight, foreground);
    row(buffer, pitch, 2, " roms/   .a26 .bin .f8 .f6 .f4", background, foreground);
    const size_t first = selected / rows * rows;
    for (size_t i = first; i < first + rows && i <= entries.size(); ++i) {
        const std::string name = i == 0 ? "Joystick Check (built in)" : entries[i - 1];
        row(buffer, pitch, static_cast<int>(i - first + 3), " " + name,
            i == selected ? highlight : background, foreground);
    }
    const auto message = status.empty() && scanning ? "Scanning roms/..." : status;
    row(buffer, pitch, 21, " " + message, background, foreground);
    std::string console = (switches & vcsColor) ? " C Color   2 Left " : " C B/W     2 Left ";
    console += (switches & vcsLeftExpert) ? 'A' : 'B';
    console += "   3 Right ";
    console += (switches & vcsRightExpert) ? 'A' : 'B';
    row(buffer, pitch, 22, console, background, foreground);
    row(buffer, pitch, 23, " Arrows Move   X/Enter Load   Z Back", background, foreground);
}
