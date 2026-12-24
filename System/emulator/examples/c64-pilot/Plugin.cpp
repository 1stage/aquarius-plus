#include "AqKeyboardDefs.h"
#include "ChipsModel.h"
#include "SdReader.h"

#include <array>
#include <cctype>
#include <cstring>
#include <new>
#include <string_view>

namespace {
constexpr int width = 640;
constexpr int height = 480;
constexpr int statusTop = 460;
constexpr uint32_t black = 0xff000000;
constexpr uint32_t white = 0xffffffff;
constexpr uint32_t yellow = 0xff60e2ff;

constexpr std::array<const char *, 3> romFiles{"chargen.rom", "basic.rom", "kernal.rom"};
constexpr std::array<size_t, 3> romSizes{4096, 8192, 8192};
constexpr size_t maxPrg = 0xa000 - 0x0800 + 2;

bool isPrg(std::string_view name) {
    if (name.size() <= 4 || name[name.size() - 4] != '.')
        return false;
    const auto suffix = name.substr(name.size() - 3);
    return std::tolower(static_cast<unsigned char>(suffix[0])) == 'p' &&
           std::tolower(static_cast<unsigned char>(suffix[1])) == 'r' &&
           std::tolower(static_cast<unsigned char>(suffix[2])) == 'g';
}

struct KeyBinding { unsigned aq; uint8_t normal; uint8_t shifted; };
constexpr KeyBinding bindings[] = {
    {KEY_A, 'A', 'a'}, {KEY_B, 'B', 'b'}, {KEY_C, 'C', 'c'}, {KEY_D, 'D', 'd'},
    {KEY_E, 'E', 'e'}, {KEY_F, 'F', 'f'}, {KEY_G, 'G', 'g'}, {KEY_H, 'H', 'h'},
    {KEY_I, 'I', 'i'}, {KEY_J, 'J', 'j'}, {KEY_K, 'K', 'k'}, {KEY_L, 'L', 'l'},
    {KEY_M, 'M', 'm'}, {KEY_N, 'N', 'n'}, {KEY_O, 'O', 'o'}, {KEY_P, 'P', 'p'},
    {KEY_Q, 'Q', 'q'}, {KEY_R, 'R', 'r'}, {KEY_S, 'S', 's'}, {KEY_T, 'T', 't'},
    {KEY_U, 'U', 'u'}, {KEY_V, 'V', 'v'}, {KEY_W, 'W', 'w'}, {KEY_X, 'X', 'x'},
    {KEY_Y, 'Y', 'y'}, {KEY_Z, 'Z', 'z'},
    {KEY_0, '0', ')'}, {KEY_1, '1', '!'}, {KEY_2, '2', '@'}, {KEY_3, '3', '#'},
    {KEY_4, '4', '$'}, {KEY_5, '5', '%'}, {KEY_6, '6', '6'}, {KEY_7, '7', '&'},
    {KEY_8, '8', '*'}, {KEY_9, '9', '('}, {KEY_EQUALS, '=', '+'}, {KEY_MINUS, '-', '-'},
    {KEY_COLON, '\'', '"'}, {KEY_SEMICOLON, ';', ':'}, {KEY_PERIOD, '.', '>'},
    {KEY_COMMA, ',', '<'}, {KEY_SLASH, '/', '?'}, {KEY_SPACE, ' ', ' '},
    {KEY_RETURN, C64_KEY_RETURN, C64_KEY_RETURN}, {KEY_BACKSPACE, C64_KEY_DEL, C64_KEY_DEL},
    {KEY_INSERT, C64_KEY_INST, C64_KEY_INST}, {KEY_DELETE, C64_KEY_DEL, C64_KEY_DEL},
    {KEY_HOME, C64_KEY_HOME, C64_KEY_CLR}, {KEY_LEFT, C64_KEY_CSRLEFT, C64_KEY_CSRLEFT},
    {KEY_RIGHT, C64_KEY_CSRRIGHT, C64_KEY_CSRRIGHT}, {KEY_UP, C64_KEY_CSRUP, C64_KEY_CSRUP},
    {KEY_DOWN, C64_KEY_CSRDOWN, C64_KEY_CSRDOWN}, {KEY_CTRL, C64_KEY_CTRL, C64_KEY_CTRL},
    {KEY_ALT, C64_KEY_CBM, C64_KEY_CBM}, {KEY_PAUSE, C64_KEY_STOP, C64_KEY_STOP},
};

class Plugin {
public:
    explicit Plugin(const AqplusCoreHost &host) : sd(host) { oldMatrix.fill(255); }
    ~Plugin() { if (machine.valid) c64_discard(&machine); }

    void reset(bool cold) {
        sd.clearFile();
        sd.closeDirectory();
        setKeys({});
        oldMatrix.fill(255);
        selectedFile.clear();
        notice.clear();
        bootFrames = frameTime = 0;
        if (machine.valid && !cold) {
            c64_reset(&machine);
            mode = Mode::booting;
            return;
        }
        if (machine.valid)
            c64_discard(&machine);
        romIndex = 0;
        mode = Mode::roms;
    }

    void frame(int16_t *audio, unsigned frames) {
        if (audio)
            std::fill_n(audio, size_t{frames} * 2, int16_t{0});

        switch (mode) {
        case Mode::roms: loadRom(); break;
        case Mode::booting:
            runC64();
            if (++bootFrames >= 180)
                mode = Mode::running;
            break;
        case Mode::running: runC64(); break;
        case Mode::scan: scanFiles(); break;
        case Mode::loading: loadPrg(); break;
        default: break;
        }
    }

    void pixels(void *buffer, int pitch) {
        for (int y = 0; y < height; ++y)
            std::fill_n(row(buffer, pitch, y), width, black);

        switch (mode) {
        case Mode::roms: drawLine(buffer, pitch, 224, "Reading C64 ROMs from SD"); break;
        case Mode::booting:
        case Mode::running:
            drawMachine(buffer, pitch);
            drawLine(buffer, pitch, statusTop, notice.empty() ? "Tab: choose a PRG" : notice);
            break;
        case Mode::scan: drawLine(buffer, pitch, 224, "Reading package folder"); break;
        case Mode::loading: drawLine(buffer, pitch, 224, "Reading PRG from SD"); break;
        case Mode::romError: drawLine(buffer, pitch, 224, notice); break;
        case Mode::browser: drawBrowser(buffer, pitch); break;
        }
        drawOverlay(buffer, pitch);
    }

    void spiSelect(bool enable) {
        if (enable && !selected) {
            requestSize = responseOffset = 0;
            response.fill(0);
        }
        selected = enable;
    }

    void spiWrite(const void *data, size_t size) {
        if (!selected || size == 0 || size > request.size() - requestSize)
            return;
        std::memcpy(request.data() + requestSize, data, size);
        requestSize += size;
        if (requestSize == 2) {
            constexpr char name[] = "C64 Windows test";
            switch (request[0]) {
            case 0x01: reset(false); break;
            case 0xf8: response = {1, 0, 1, 0}; break;
            case 0xf9: std::memcpy(response.data(), name, 8); break;
            case 0xfa: std::memcpy(response.data(), name + 8, 8); break;
            }
        }
        switch (request[0]) {
        case 0x10: if (requestSize == 9) updateKeys(); break;
        case 0xf4: receiveOverlay(text); break;
        case 0xf5: receiveOverlay(font); break;
        case 0xf6: receiveOverlay(palette); break;
        }
    }

    void spiRead(void *data, size_t size) {
        auto out = static_cast<uint8_t *>(data);
        for (size_t i = 0; i < size; ++i)
            out[i] = selected && responseOffset < response.size() ? response[responseOffset++] : 0;
    }

private:
    enum class Mode { roms, booting, running, scan, browser, loading, romError };
    Mode mode = Mode::roms;
    SdReader sd;
    c64_t machine{};
    std::array<std::vector<uint8_t>, 3> roms;
    size_t romIndex = 0;
    unsigned bootFrames = 0;
    unsigned frameTime = 0;

    std::vector<std::string> files;
    std::string selectedFile, notice;
    size_t cursor = 0;
    unsigned scanned = 0;
    std::array<uint8_t, 8> oldMatrix{};
    std::array<bool, 256> activeKeys{};

    std::array<uint8_t, 2048> text{}, font{};
    std::array<uint8_t, 32> palette{};
    std::array<uint8_t, 2049> request{};
    std::array<uint8_t, 8> response{};
    size_t requestSize = 0;
    size_t responseOffset = 0;
    bool selected = false;

    void loadRom() {
        const auto result = sd.readFile(romFiles[romIndex], romSizes[romIndex]);
        if (result == SdReader::Result::pending)
            return;
        if (result != SdReader::Result::complete || sd.data.size() != romSizes[romIndex]) {
            notice = std::string("Cannot read ") + romFiles[romIndex];
            sd.clearFile();
            mode = Mode::romError;
            return;
        }
        roms[romIndex] = std::move(sd.data);
        sd.clearFile();
        if (++romIndex != roms.size())
            return;

        c64_desc_t desc{};
        desc.roms.chars = {roms[0].data(), roms[0].size()};
        desc.roms.basic = {roms[1].data(), roms[1].size()};
        desc.roms.kernal = {roms[2].data(), roms[2].size()};
        c64_init(&machine, &desc);
        mode = Mode::booting;
    }

    void runC64() {
        // The host calls at 60 Hz. Advance the PAL model by elapsed time.
        frameTime += 1000000;
        c64_exec(&machine, frameTime / 60);
        frameTime %= 60;
    }

    void openBrowser() {
        files.clear();
        cursor = scanned = 0;
        notice.clear();
        if (sd.openDirectory()) {
            mode = Mode::scan;
        } else {
            notice = "Cannot open package folder";
            mode = Mode::browser;
        }
    }

    void scanFiles() {
        for (unsigned i = 0; i < 8; ++i) {
            std::string name;
            const auto result = sd.nextFile(name);
            if (isPrg(name))
                files.push_back(std::move(name));
            if (result != SdReader::Result::pending || files.size() == 256 || ++scanned == 4096) {
                sd.closeDirectory();
                if (result == SdReader::Result::failed)
                    notice = "Cannot finish reading the folder";
                std::sort(files.begin(), files.end());
                mode = Mode::browser;
                return;
            }
        }
    }

    void loadPrg() {
        const auto result = sd.readFile(selectedFile.c_str(), maxPrg);
        if (result == SdReader::Result::pending)
            return;
        if (result != SdReader::Result::complete || sd.data.size() < 3) {
            failPrg("Cannot read that PRG");
            return;
        }

        const unsigned address = sd.data[0] | (unsigned{sd.data[1]} << 8);
        const size_t end = address + sd.data.size() - 2;
        // Leave the stack, screen, I/O, and vectors outside the prototype's PRG loader.
        const bool basicRam = address >= 0x0800 && end <= 0xa000;
        const bool upperRam = address >= 0xc000 && end <= 0xd000;
        if (!basicRam && !upperRam) {
            failPrg("PRG is outside supported RAM");
            return;
        }

        if (address == 0x0801) {
            if (!c64_quickload(&machine, {sd.data.data(), sd.data.size()})) {
                failPrg("Cannot load that BASIC PRG");
                return;
            }
            notice = "Loaded PRG at $0801. Type RUN or SYS.";
        } else {
            std::copy(sd.data.begin() + 2, sd.data.end(), machine.ram + address);
            notice = "Loaded PRG. Type SYS " + std::to_string(address) + " from BASIC.";
        }
        sd.clearFile();
        mode = Mode::running;
    }

    void failPrg(std::string message) {
        notice = std::move(message);
        sd.clearFile();
        mode = Mode::browser;
    }

    void setKeys(const std::array<bool, 256> &keys) {
        for (size_t i = 0; i < keys.size(); ++i) {
            if (activeKeys[i] && !keys[i])
                c64_key_up(&machine, static_cast<int>(i));
        }
        for (size_t i = 0; i < keys.size(); ++i) {
            if (keys[i] && !activeKeys[i])
                c64_key_down(&machine, static_cast<int>(i));
        }
        activeKeys = keys;
    }

    void updateKeys() {
        const auto held = [&](unsigned key) { return (request[1 + key / 8] & (1 << (key % 8))) == 0; };
        const auto pressed = [&](unsigned key) { return held(key) && (oldMatrix[key / 8] & (1 << (key % 8))) != 0; };
        const bool wasRunning = mode == Mode::running;

        if (pressed(KEY_TAB) && !held(KEY_CTRL)) {
            if (wasRunning) {
                openBrowser();
            } else if (mode == Mode::browser || mode == Mode::scan) {
                sd.closeDirectory();
                notice.clear();
                mode = Mode::running;
            }
        } else if (mode == Mode::browser && !files.empty()) {
            if (pressed(KEY_DOWN) && cursor + 1 < files.size()) {
                ++cursor;
            } else if (pressed(KEY_UP) && cursor > 0) {
                --cursor;
            } else if (pressed(KEY_RETURN)) {
                selectedFile = files[cursor];
                mode = Mode::loading;
            }
        }

        std::array<bool, 256> keys{};
        if (wasRunning && mode == Mode::running) {
            const bool shift = held(KEY_SHIFT);
            for (const auto &binding : bindings) {
                if (held(binding.aq))
                    keys[shift ? binding.shifted : binding.normal] = true;
            }
        }
        setKeys(keys);
        std::copy_n(request.begin() + 1, oldMatrix.size(), oldMatrix.begin());
    }

    static uint32_t *row(void *buffer, int pitch, int y) {
        return reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + y * pitch);
    }

    void drawMachine(void *buffer, int pitch) {
        const auto display = c64_display_info(&machine);
        const auto source = static_cast<const uint8_t *>(display.frame.buffer.ptr);
        const auto colors = static_cast<const uint32_t *>(display.palette.ptr);
        const int outHeight = width * display.screen.height / display.screen.width;
        const int top = (statusTop - outHeight) / 2;
        for (int y = 0; y < outHeight; ++y) {
            auto *out = row(buffer, pitch, top + y);
            const int srcY = display.screen.y + y * display.screen.height / outHeight;
            const auto *input = source + srcY * display.frame.dim.width + display.screen.x;
            for (int x = 0; x < width; ++x)
                out[x] = colors[input[x * display.screen.width / width]];
        }
    }

    void drawLine(void *buffer, int pitch, int y, std::string_view line, bool highlight = false) const {
        line = line.substr(0, 39);
        const size_t left = (width - line.size() * 16) / 2;
        for (int glyphY = 0; glyphY < 16; ++glyphY) {
            auto *out = row(buffer, pitch, y + glyphY) + left;
            for (const unsigned char ch : line) {
                const auto glyph = font[ch * 8 + glyphY / 2];
                for (int bit = 0; bit < 8; ++bit) {
                    const bool ink = (glyph & (0x80 >> bit)) != 0;
                    const auto color = highlight ? (ink ? black : yellow) : (ink ? white : black);
                    *out++ = color;
                    *out++ = color;
                }
            }
        }
    }

    void drawBrowser(void *buffer, int pitch) const {
        constexpr size_t rows = 13;
        const size_t first = cursor < rows ? 0 : cursor - rows + 1;
        drawLine(buffer, pitch, 48, "Choose a C64 PRG");
        if (files.empty() && notice.empty())
            drawLine(buffer, pitch, 140, "No PRG files in this package");
        for (size_t i = first; i < files.size() && i - first < rows; ++i)
            drawLine(buffer, pitch, 96 + static_cast<int>(i - first) * 22, files[i], cursor == i);
        if (!notice.empty())
            drawLine(buffer, pitch, 410, notice);
        drawLine(buffer, pitch, 448, "Arrows  Enter: load  Tab: back");
    }

    void drawOverlay(void *buffer, int pitch) const {
        std::array<uint32_t, 16> colors{};
        for (size_t i = 0; i < colors.size(); ++i) {
            const uint16_t color = palette[i * 2] | (uint16_t{palette[i * 2 + 1]} << 8);
            if ((color >> 12) >= 8)
                colors[i] = black | (((color >> 8) & 15) * 17) | (((color >> 4) & 15) * 17 << 8) | ((color & 15) * 17 << 16);
        }
        for (int y = 0; y < 400; ++y) {
            auto *out = row(buffer, pitch, y + 32);
            for (int column = 0; column < 40; ++column) {
                const int cell = (y / 16 * 40 + column) * 2;
                const uint8_t glyph = font[text[cell] * 8 + (y / 2) % 8];
                const uint8_t attributes = text[cell + 1];
                for (int bit = 0; bit < 8; ++bit) {
                    const auto color = colors[(glyph & (0x80 >> bit)) ? attributes >> 4 : attributes & 15];
                    if (color)
                        out[2 * bit] = out[2 * bit + 1] = color;
                }
                out += 16;
            }
        }
    }

    template <size_t N> void receiveOverlay(std::array<uint8_t, N> &destination) {
        if (requestSize == 1 + N)
            std::copy_n(request.begin() + 1, N, destination.begin());
    }
};
}

extern "C" __declspec(dllexport) const AqplusCorePlugin *aqplus_get_core_plugin(uint32_t hostAbi) {
    static const AqplusCorePlugin api{
        AQPLUS_CORE_PLUGIN_ABI,
        [](const AqplusCoreHost *host) -> void * {
            return host && host->uart_read && host->uart_write ? new (std::nothrow) Plugin(*host) : nullptr;
        },
        [](void *core) { delete static_cast<Plugin *>(core); },
        [](void *core, int cold) { static_cast<Plugin *>(core)->reset(cold != 0); },
        [](void *core, int16_t *audio, unsigned frames) { static_cast<Plugin *>(core)->frame(audio, frames); },
        [](void *, int *w, int *h) { *w = width; *h = height; },
        [](void *core, void *buffer, int pitch) { static_cast<Plugin *>(core)->pixels(buffer, pitch); },
        [](void *core, int selected) { static_cast<Plugin *>(core)->spiSelect(selected != 0); },
        [](void *core, const void *data, size_t size) { static_cast<Plugin *>(core)->spiWrite(data, size); },
        [](void *core, void *data, size_t size) { static_cast<Plugin *>(core)->spiRead(data, size); },
    };
    return hostAbi == AQPLUS_CORE_PLUGIN_ABI ? &api : nullptr;
}
