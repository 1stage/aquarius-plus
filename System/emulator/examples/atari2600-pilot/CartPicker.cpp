#include "CartPicker.h"
#include "atari_help_layout.h"
#include "VcsVideo.h"
#include "ovl_font.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace {
// Aquarius ESP UART commands (esp32/UartProtocol.h).
constexpr uint8_t openFile = 0x10, closeFile = 0x11, readFile = 0x12;
constexpr uint8_t openDirectory = 0x16, closeDirectory = 0x17, readDirectory = 0x18;
constexpr int directoryAttribute = 1;
constexpr int endOfDirectory = 0xfc;
constexpr unsigned rows = 17;

std::string extension(const std::string &name) {
    const auto dot = name.rfind('.');
    auto suffix = dot == std::string::npos ? std::string{} : name.substr(dot);
    for (auto &c : suffix)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return suffix;
}

VcsMapper explicitMapper(std::string_view suffix, size_t size = 0) {
    if (suffix == ".f8") return vcsF8;
    if (suffix == ".f6") return vcsF6;
    if (suffix == ".f4") return vcsF4;
    if (suffix == ".f0") return vcsF0;
    if (suffix == ".32n" || suffix == ".32n1") return vcs32In1;
    if (suffix == ".8n1") return vcs8In1;
    if (suffix == ".4n1") return size == vcsMapperSize(vcs4In1_2K) ? vcs4In1_2K : vcs4In1_4K;
    if (suffix == ".f8sc" || suffix == ".f8s") return vcsF8SC;
    if (suffix == ".f6sc" || suffix == ".f6s") return vcsF6SC;
    if (suffix == ".f4sc" || suffix == ".f4s") return vcsF4SC;
    if (suffix == ".fa") return vcsFA;
    if (suffix == ".ef") return vcsEF;
    if (suffix == ".efsc" || suffix == ".efs") return vcsEFSC;
    if (suffix == ".e0") return vcsE0;
    if (suffix == ".e7") return vcsE7;
    if (suffix == ".fe") return vcsFE;
    if (suffix == ".ua") return vcsUA;
    if (suffix == ".dpc") return vcsDPC;
    if (suffix == ".ar") return vcsAR;
    if (suffix == ".3f") return vcs3F;
    return vcsUnsupported;
}

bool validEntryName(const std::string &name) {
    return !name.empty() && name.back() != '.' && name.back() != ' ' &&
           name.find_first_of("/\\:") == std::string::npos &&
           std::none_of(name.begin(), name.end(), [](unsigned char byte) { return byte < 32; });
}

bool isRom(const std::string &name) {
    const auto suffix = extension(name);
    return suffix == ".a26" || suffix == ".bin" || explicitMapper(suffix) != vcsUnsupported;
}

constexpr uint32_t panelBackground = 0xff211a16, panelText = 0xffeee9e0, panelHighlight = 0xff6a4721;

void row(void *buffer, int pitch, int index, std::string_view label, uint32_t paper, uint32_t ink,
         int left = 0, size_t columns = 40) {
    for (int y = 0; y < 16; ++y) {
        auto *dest = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + (32 + index * 16 + y) * pitch) + left;
        for (size_t column = 0; column < columns; ++column) {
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

void drawAtariControls(void *buffer, int pitch, uint8_t switches, const Vcs &vcs, bool builtIn) {
    const unsigned inputMode = vcs.drivingControllers ? 2 : vcs.paddleChargePerCycle ? 1 : 0;
    const bool blackAndWhite = !(switches & vcsColor);
    const unsigned cartState = builtIn ? 0 : 1;
    for (int index = 0; index < atari_help::rows; ++index) {
        const auto label = atari_help::text(index, inputMode, blackAndWhite, cartState);
        const bool header = atari_help::header(index);
        const auto paper = header ? atari_help::headerBackground : atari_help::background;
        const auto ink = header ? atari_help::headerForeground :
                         index == atari_help::statusRow ? atari_help::statusForeground : atari_help::foreground;
        if (index == atari_help::difficultyRow) {
            std::string settings(label);
            settings[atari_help::leftDifficulty] = (switches & vcsLeftExpert) ? 'A' : 'B';
            settings[atari_help::rightDifficulty] = (switches & vcsRightExpert) ? 'A' : 'B';
            row(buffer, pitch, atari_help::firstTextRow + index, settings, paper, ink,
                atari_help::panelX, atari_help::columns);
        } else {
            row(buffer, pitch, atari_help::firstTextRow + index, label, paper, ink,
                atari_help::panelX, atari_help::columns);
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
    folders.clear();
    visible = true;
    restartScan();
}

std::string CartPicker::folderPath() const {
    std::string path = "roms";
    for (const auto &folder : folders) {
        path += '/';
        path += folder;
    }
    return path;
}

void CartPicker::restartScan() {
    if (directory >= 0)
        command(closeDirectory, directory);
    directory = -1;
    entries.clear();
    selected = visited = 0;
    scanning = true;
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
        if (folders.empty()) {
            choseDemo = true;
        } else {
            folders.pop_back();
            restartScan();
        }
        return;
    }
    const auto &entry = entries[selected - 1];
    if (entry.directory) {
        folders.push_back(entry.name);
        restartScan();
        return;
    }
    const auto path = folderPath() + '/' + entry.name;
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
    if (directory < 0) {
        const auto path = folderPath();
        const int reply = command(openDirectory, -1, &path);
        if (reply < 0 || reply >= 0x80) {
            scanning = false;
            status = folders.empty() ? "Copy Atari cartridge files to roms/" : "Cannot open this folder.";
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
                status = "Cannot finish reading this folder.";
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
        if (attributes >= 0 && validEntryName(name)) {
            const bool folder = (attributes & directoryAttribute) != 0;
            if (folder || isRom(name))
                entries.push_back({std::move(name), folder});
        }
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
    const auto hint = explicitMapper(extension(entries[selected - 1].name), received);
    mapper = hint == vcsUnsupported ? vcsDetectMapper(data.data(), received) : hint;
    if (!ok)
        status = "Cannot read this cartridge.";
    else if (mapper == vcsUnsupported)
        status = "Unsupported cartridge size or mapper.";
    else if (!vcsMapperAcceptsSize(mapper, received))
        status = "File size does not match the mapper.";
    else if (!vcsValidCartImage(data.data(), received, mapper))
        status = mapper == vcsAR ? "Invalid Supercharger tape image." : "Invalid cartridge reset vector.";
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
    constexpr uint32_t background = panelBackground, foreground = panelText, highlight = panelHighlight;
    for (int y = 0; y < vcsCanvasHeight; ++y)
        std::fill_n(reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + pitch * y), vcsCanvasWidth, background);

    row(buffer, pitch, 0, " Atari 2600 Cartridge Selector", highlight, foreground);
    std::string location = folderPath() + '/';
    constexpr size_t pathColumns = 39;
    if (location.size() > pathColumns) {
        constexpr std::string_view prefix = "roms/.../";
        constexpr std::string_view suffix = ".../";
        constexpr size_t remaining = pathColumns - prefix.size();
        const size_t firstFolder = location.find('/', location.size() - remaining - 1) + 1;
        // Keep full folder names when they fit, or abbreviate the current folder.
        if (firstFolder < location.size()) {
            location = std::string(prefix) + location.substr(firstFolder);
        } else {
            const std::string_view parent = folders.size() == 1 ? "roms/" : prefix;
            location = std::string(parent) + folders.back().substr(0, pathColumns - parent.size() - suffix.size()) +
                       std::string(suffix);
        }
    }
    row(buffer, pitch, 2, " " + location, background, foreground);
    const size_t first = selected / rows * rows;
    for (size_t i = first; i < first + rows && i <= entries.size(); ++i) {
        std::string name;
        if (i == 0) {
            name = folders.empty() ? "  Joystick Ports Check (built in)" : " Up one folder";
        } else {
            const auto &entry = entries[i - 1];
            name = "  " + entry.name;
            if (entry.directory)
                name += '/';
        }
        row(buffer, pitch, static_cast<int>(i - first + 3), name,
            i == selected ? highlight : background, foreground);
    }
    const auto message = status.empty() && scanning ? "Scanning folder..." : status;
    row(buffer, pitch, 21, " " + message, background, foreground);
    row(buffer, pitch, 22, " C=          2=L Diff      3=R Diff", background, foreground);
    const auto switchValue = [&](int column, std::string_view text) {
        row(buffer, pitch, 22, text, background, 0xff72c8ff, column * 16, text.size());
    };
    switchValue(3, (switches & vcsColor) ? "Color" : "B/W");
    switchValue(22, (switches & vcsLeftExpert) ? "A" : "B");
    switchValue(36, (switches & vcsRightExpert) ? "A" : "B");
    row(buffer, pitch, 23, " Up/Down Move Enter/A Open Z/B Resume", background, foreground);
}
