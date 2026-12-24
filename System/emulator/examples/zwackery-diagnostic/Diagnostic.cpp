#include "CorePlugin.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <new>

namespace {
constexpr int width = 640;
constexpr int height = 480;
constexpr int rasterWidth = 512;
constexpr int rasterLeft = (width - rasterWidth) / 2;
constexpr uint32_t black = 0xff000000;
constexpr uint32_t cyan = 0xffedcd36;
constexpr uint32_t amber = 0xff329ef1;

// The core ABI transports these standard Aquarius+ SPI commands unchanged.
constexpr uint8_t resetCommand = 0x01;
constexpr uint8_t overlayText = 0xf4;
constexpr uint8_t overlayFont = 0xf5;
constexpr uint8_t overlayPalette = 0xf6;
constexpr uint8_t systemInfo = 0xf8;
constexpr uint8_t nameFirst = 0xf9;
constexpr uint8_t nameSecond = 0xfa;

uint32_t overlayColor(uint16_t color) {
    const uint32_t r = (color >> 8) & 15;
    const uint32_t g = (color >> 4) & 15;
    const uint32_t b = color & 15;
    return black | (r * 17) | (g * 17 << 8) | (b * 17 << 16);
}

struct Diagnostic {
    unsigned hostFrame = 0;
    unsigned upperPosition = 0;
    unsigned lowerPosition = 0;
    std::array<uint8_t, 2048> text{};
    std::array<uint8_t, 2048> font{};
    std::array<uint8_t, 32> palette{};
    std::array<uint8_t, 2049> request{};
    std::array<uint8_t, 8> response{};
    size_t requestSize = 0;
    size_t responseOffset = 0;
    bool selected = false;

    void reset() {
        hostFrame = 0;
        upperPosition = 0;
        lowerPosition = 0;
    }

    void frame(int16_t *audio, unsigned frames) {
        if (audio)
            std::fill_n(audio, size_t{frames} * 2, int16_t{0});

        // The host runs at 60 Hz. Update the pattern on every second call.
        if ((++hostFrame & 1) != 0)
            return;
        const unsigned tick = hostFrame / 2;
        if (tick % 120 < 90)
            upperPosition = (upperPosition + 4) % rasterWidth;
        if (tick % 90 < 60)
            lowerPosition = (lowerPosition + 8) % rasterWidth;
    }

    void pixels(void *buffer, int pitch) const {
        for (int y = 0; y < height; ++y) {
            auto row = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + y * pitch);
            std::fill_n(row, width, black);
            const bool upper = y < height / 2;
            const unsigned position = upper ? upperPosition : lowerPosition;
            const uint32_t marker = upper ? cyan : amber;
            for (unsigned x = 0; x < rasterWidth; ++x) {
                const unsigned distance = (x + rasterWidth - position) % rasterWidth;
                const bool grid = ((x / 32) + (y / 32)) % 2 != 0;
                row[rasterLeft + x] = distance < 24 ? marker : (grid ? 0xff2a2020 : 0xff191310);
            }
        }
        drawOverlay(buffer, pitch);
    }

    void drawOverlay(void *buffer, int pitch) const {
        constexpr int columns = 40;
        constexpr int rows = 25;
        std::array<uint16_t, 16> colors{};
        for (unsigned i = 0; i < colors.size(); ++i)
            colors[i] = palette[i * 2] | (uint16_t{palette[i * 2 + 1]} << 8);

        for (int y = 0; y < rows * 16; ++y) {
            auto row = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + (y + 32) * pitch);
            for (int column = 0; column < columns; ++column) {
                const int cell = (y / 16 * columns + column) * 2;
                const uint8_t glyph = font[text[cell] * 8 + (y / 2) % 8];
                const uint8_t attributes = text[cell + 1];
                for (int pixel = 0; pixel < 8; ++pixel) {
                    const auto color = colors[glyph & (0x80 >> pixel) ? attributes >> 4 : attributes & 15];
                    if ((color >> 12) >= 8) {
                        row[column * 16 + pixel * 2] = overlayColor(color);
                        row[column * 16 + pixel * 2 + 1] = overlayColor(color);
                    }
                }
            }
        }
    }

    void spiSelect(bool enable) {
        if (enable && !selected) {
            requestSize = 0;
            responseOffset = 0;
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
            constexpr char name[] = "Zwackery diag   ";
            switch (request[0]) {
            case resetCommand: reset(); break;
            case systemInfo: response = {1, 0, 1, 0}; break;
            case nameFirst: std::memcpy(response.data(), name, 8); break;
            case nameSecond: std::memcpy(response.data(), name + 8, 8); break;
            }
        }
        if (request[0] == overlayText && requestSize == 1 + text.size())
            std::copy_n(request.begin() + 1, text.size(), text.begin());
        if (request[0] == overlayFont && requestSize == 1 + font.size())
            std::copy_n(request.begin() + 1, font.size(), font.begin());
        if (request[0] == overlayPalette && requestSize == 1 + palette.size())
            std::copy_n(request.begin() + 1, palette.size(), palette.begin());
    }

    void spiRead(void *data, size_t size) {
        auto output = static_cast<uint8_t *>(data);
        for (size_t i = 0; i < size; ++i)
            output[i] = selected && responseOffset < response.size() ? response[responseOffset++] : 0;
    }
};
}

extern "C" __declspec(dllexport) const AqplusCorePlugin *aqplus_get_core_plugin(uint32_t hostAbi) {
    static const AqplusCorePlugin api{
        AQPLUS_CORE_PLUGIN_ABI,
        [](const AqplusCoreHost *) -> void * { return new (std::nothrow) Diagnostic; },
        [](void *core) { delete static_cast<Diagnostic *>(core); },
        [](void *core, int) { static_cast<Diagnostic *>(core)->reset(); },
        [](void *core, int16_t *audio, unsigned frames) { static_cast<Diagnostic *>(core)->frame(audio, frames); },
        [](void *, int *w, int *h) { *w = width; *h = height; },
        [](void *core, void *buffer, int pitch) { static_cast<Diagnostic *>(core)->pixels(buffer, pitch); },
        [](void *core, int selected) { static_cast<Diagnostic *>(core)->spiSelect(selected != 0); },
        [](void *core, const void *data, size_t size) { static_cast<Diagnostic *>(core)->spiWrite(data, size); },
        [](void *core, void *data, size_t size) { static_cast<Diagnostic *>(core)->spiRead(data, size); },
    };
    return hostAbi == AQPLUS_CORE_PLUGIN_ABI ? &api : nullptr;
}
