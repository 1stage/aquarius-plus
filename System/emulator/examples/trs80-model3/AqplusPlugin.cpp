#include "CorePlugin.h"
#include "Model3Keys.h"
#ifdef MODEL3_USE_LOCAL_ROM
#include "Model3SdReader.h"
#endif
#include "Model3Video.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <new>
#include <string_view>

namespace {
#ifdef MODEL3_USE_LOCAL_ROM
constexpr char coreName[] = "TRS-80 M3 BASIC ";
#else
constexpr char coreName[] = "TRS-80 M3 diag  ";
#endif
static_assert(sizeof(coreName) == 17);

struct Core {
    Model3 machine{};
    std::array<uint8_t, 2048> text{}, font{};
    std::array<uint8_t, 32> palette{};
    std::array<uint8_t, 2049> request{};
    std::array<uint8_t, 8> response{};
    size_t requestSize = 0;
    size_t responseOffset = 0;
    bool selected = false;

#ifdef MODEL3_USE_LOCAL_ROM
    enum class Mode { rom, running, scan, picker, cmd, romError };
    Mode mode = Mode::rom;
    using SdResult = Model3SdReader::Result;
    Model3SdReader sd;
    std::array<uint8_t, model3RomSize> rom{};
    std::array<uint8_t, 8> oldMatrix{};
    std::vector<std::string> files;
    size_t cursor = 0;
    unsigned scanned = 0;
    std::string notice;

    explicit Core(const AqplusCoreHost &host) : sd(host) { reset(); }

    void reset() {
        sd.clearFile();
        sd.closeDirectory();
        mode = Mode::rom;
        notice.clear();
        oldMatrix.fill(0xff);
        model3Reset(&machine);
    }

    void loadRom() {
        const auto result = sd.step("model3.rom", rom.size());
        if (result == SdResult::pending)
            return;
        if (result == SdResult::complete && sd.bytes.size() == rom.size()) {
            std::copy(sd.bytes.begin(), sd.bytes.end(), rom.begin());
            model3BootRom(&machine, rom.data(), rom.size());
            mode = Mode::running;
        } else {
            mode = Mode::romError;
        }
        sd.clearFile();
    }

    static bool isCmd(std::string_view name) {
        if (name.size() <= 4 || name[name.size() - 4] != '.')
            return false;
        constexpr std::string_view suffix = "cmd";
        for (size_t i = 0; i < suffix.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(name[name.size() - 3 + i])) != suffix[i])
                return false;
        }
        return true;
    }

    void openPicker() {
        files.clear();
        cursor = scanned = 0;
        notice.clear();
        if (sd.openDirectory()) {
            mode = Mode::scan;
        } else {
            notice = "CANNOT OPEN THE PACKAGE FOLDER";
            mode = Mode::picker;
        }
    }

    void scan() {
        for (int i = 0; i < 8; ++i) {
            std::string name;
            const auto result = sd.nextFile(name);
            if (result == SdResult::pending && isCmd(name))
                files.push_back(std::move(name));
            if (result != SdResult::pending || files.size() == 256 || ++scanned == 4096) {
                sd.closeDirectory();
                if (result == SdResult::failed)
                    notice = "CANNOT FINISH READING THE PACKAGE FOLDER";
                std::sort(files.begin(), files.end());
                mode = Mode::picker;
                return;
            }
        }
    }

    void loadCommand() {
        const auto result = sd.step(files[cursor].c_str(), model3MaxCmdSize);
        if (result == SdResult::pending)
            return;
        const bool loaded = result == SdResult::complete &&
                            model3LoadProgram(&machine, sd.bytes.data(), sd.bytes.size());
        sd.clearFile();
        mode = loaded ? Mode::running : Mode::picker;
        if (!loaded)
            notice = "CANNOT LOAD THIS STANDALONE CMD PROGRAM";
    }

    void keys(const uint8_t *matrix) {
        const auto held = [&](unsigned key) { return (matrix[key / 8] & (1 << (key % 8))) == 0; };
        const auto pressed = [&](unsigned key) { return held(key) && (oldMatrix[key / 8] & (1 << (key % 8))); };
        const bool wasRunning = mode == Mode::running;
        if (pressed(KEY_TAB) && !held(KEY_CTRL)) {
            if (wasRunning) {
                openPicker();
            } else if (mode == Mode::picker || mode == Mode::scan) {
                sd.closeDirectory();
                mode = Mode::running;
            }
        } else if (mode == Mode::picker && !files.empty()) {
            if (pressed(KEY_DOWN) && cursor + 1 < files.size())
                ++cursor;
            else if (pressed(KEY_UP) && cursor > 0)
                --cursor;
            else if (pressed(KEY_RETURN))
                mode = Mode::cmd;
        }

        if (wasRunning && mode == Mode::running)
            model3SetAqKeys(machine, matrix, true);
        else
            std::fill_n(machine.keyboard, model3KeyboardRows, uint8_t{0});
        std::copy_n(matrix, oldMatrix.size(), oldMatrix.begin());
    }

    void screen(void *buffer, int pitch) const {
        if (mode == Mode::running) {
            model3Pixels(machine, buffer, pitch);
            return;
        }

        std::array<uint8_t, model3Columns * model3Rows> cells;
        cells.fill(' ');
        const auto line = [&](unsigned y, std::string_view label, bool highlight = false) {
            auto row = cells.begin() + y * model3Columns;
            if (highlight)
                row[0] = '>';
            for (size_t i = 0; i < std::min<size_t>(label.size(), model3Columns - 4); ++i) {
                const unsigned char ch = label[i];
                row[2 + i] = ch >= 32 && ch < 127 ? ch : '?';
            }
        };
        switch (mode) {
        case Mode::rom: line(2, "READING MODEL3.ROM FROM THE PACKAGE FOLDER"); break;
        case Mode::scan: line(2, "READING THE PACKAGE FOLDER"); break;
        case Mode::cmd: line(2, "READING THE CMD PROGRAM"); break;
        case Mode::romError: line(2, "MODEL3.ROM IS MISSING OR INVALID. CHECK THE SD FOLDER."); break;
        case Mode::picker: {
            constexpr size_t rows = 10;
            const size_t first = cursor >= rows ? cursor - rows + 1 : 0;
            line(0, "CHOOSE A MODEL III CMD PROGRAM");
            if (files.empty() && notice.empty())
                line(3, "NO CMD FILES IN THIS PACKAGE");
            for (size_t i = first; i < files.size() && i - first < rows; ++i)
                line(2 + static_cast<unsigned>(i - first), files[i], i == cursor);
            line(13, notice);
            line(15, "ARROWS  ENTER TO LOAD  TAB TO GO BACK");
            break;
        }
        default: break;
        }
        model3TextPixels(cells.data(), buffer, pitch);
    }
#else
    Core() { reset(); }
    void reset() { model3Reset(&machine); }
    void keys(const uint8_t *matrix) { model3SetAqKeys(machine, matrix); }
    void screen(void *buffer, int pitch) const { model3Pixels(machine, buffer, pitch); }
#endif

    void frame(int16_t *audio, unsigned frames) {
        if (audio)
            std::fill_n(audio, size_t{frames} * 2, int16_t{0});
#ifdef MODEL3_USE_LOCAL_ROM
        switch (mode) {
        case Mode::rom: loadRom(); return;
        case Mode::scan: scan(); return;
        case Mode::cmd: loadCommand(); return;
        case Mode::running: break;
        default: return;
        }
#endif
        model3Frame(&machine);
    }

    void pixels(void *buffer, int pitch) const {
        screen(buffer, pitch);
        std::array<uint32_t, 16> colors{};
        for (size_t i = 0; i < colors.size(); ++i) {
            const unsigned value = palette[2 * i] | (unsigned{palette[2 * i + 1]} << 8);
            if ((value >> 12) >= 8) {
                const unsigned red = ((value >> 8) & 15) * 17;
                const unsigned green = ((value >> 4) & 15) * 17;
                const unsigned blue = (value & 15) * 17;
                colors[i] = 0xff000000 | red | (green << 8) | (blue << 16);
            }
        }

        for (int y = 0; y < 400; ++y) {
            auto *out = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + (y + 32) * pitch);
            for (int column = 0; column < 40; ++column) {
                const int cell = (y / 16 * 40 + column) * 2;
                const uint8_t glyph = font[text[cell] * 8 + (y / 2) % 8];
                const uint8_t attr = text[cell + 1];
                for (int bit = 0; bit < 8; ++bit) {
                    const auto color = colors[(glyph & (0x80 >> bit)) ? attr >> 4 : attr & 15];
                    if (color)
                        out[bit * 2] = out[bit * 2 + 1] = color;
                }
                out += 16;
            }
        }
    }

    void select(bool enable) {
        if (enable && !selected) {
            requestSize = responseOffset = 0;
            response.fill(0);
        }
        selected = enable;
    }

    void write(const void *data, size_t size) {
        if (!selected || size == 0 || size > request.size() - requestSize)
            return;
        std::memcpy(request.data() + requestSize, data, size);
        requestSize += size;
        if (requestSize == 2) {
            switch (request[0]) {
            case 0x01: reset(); break;
            case 0xf8: response = {1, 0, 1, 0}; break;
            case 0xf9: std::memcpy(response.data(), coreName, 8); break;
            case 0xfa: std::memcpy(response.data(), coreName + 8, 8); break;
            }
        }
        switch (request[0]) {
        case 0x10: if (requestSize == 9) keys(request.data() + 1); break;
        case 0xf4: copyOverlay(text); break;
        case 0xf5: copyOverlay(font); break;
        case 0xf6: copyOverlay(palette); break;
        }
    }

    void read(void *data, size_t size) {
        auto *out = static_cast<uint8_t *>(data);
        for (size_t i = 0; i < size; ++i)
            out[i] = selected && responseOffset < response.size() ? response[responseOffset++] : 0;
    }

    template <size_t N> void copyOverlay(std::array<uint8_t, N> &destination) {
        if (requestSize == 1 + N)
            std::copy_n(request.begin() + 1, N, destination.begin());
    }
};
}

extern "C" __declspec(dllexport) const AqplusCorePlugin *aqplus_get_core_plugin(uint32_t hostAbi) {
    static const AqplusCorePlugin api{
        AQPLUS_CORE_PLUGIN_ABI,
#ifdef MODEL3_USE_LOCAL_ROM
        [](const AqplusCoreHost *host) -> void * {
            return host && host->uart_read && host->uart_write ? new (std::nothrow) Core(*host) : nullptr;
        },
#else
        [](const AqplusCoreHost *) -> void * { return new (std::nothrow) Core; },
#endif
        [](void *core) { delete static_cast<Core *>(core); },
        [](void *core, int) { static_cast<Core *>(core)->reset(); },
        [](void *core, int16_t *audio, unsigned frames) { static_cast<Core *>(core)->frame(audio, frames); },
        [](void *, int *w, int *h) { *w = model3CanvasWidth; *h = model3CanvasHeight; },
        [](void *core, void *buffer, int pitch) { static_cast<Core *>(core)->pixels(buffer, pitch); },
        [](void *core, int selected) { static_cast<Core *>(core)->select(selected != 0); },
        [](void *core, const void *data, size_t size) { static_cast<Core *>(core)->write(data, size); },
        [](void *core, void *data, size_t size) { static_cast<Core *>(core)->read(data, size); },
    };
    return hostAbi == AQPLUS_CORE_PLUGIN_ABI ? &api : nullptr;
}
