#include "Model3Video.h"
#include "ovl_font.h"

#include <algorithm>

void model3TextPixels(const uint8_t *text, void *pixels, int pitch) {
    constexpr int cellWidth = 8;
    constexpr int cellHeight = 12;
    constexpr int pictureHeight = model3Rows * cellHeight * 2;
    for (int y = 0; y < model3CanvasHeight; ++y) {
        auto *out = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(pixels) + y * pitch);
        std::fill_n(out, model3CanvasWidth, 0xff050805u);
        if (y < model3CanvasTop || y >= model3CanvasTop + pictureHeight)
            continue;

        const int line = (y - model3CanvasTop) / 2;
        const int glyphLine = line % cellHeight;
        const auto *cells = text + (line / cellHeight) * model3Columns;
        out += model3CanvasLeft;
        for (int column = 0; column < model3Columns; ++column) {
            const uint8_t code = cells[column];
            const bool semigraphics = (code & 0xc0) == 0x80;
            const unsigned glyph = glyphLine < 8 ? ovlFontStart[(code & 0x7f) * 8 + glyphLine] : 0;
            for (int x = 0; x < cellWidth; ++x) {
                const bool ink = semigraphics ? (code & (1u << ((glyphLine / 4) * 2 + x / 4))) != 0
                                              : (glyph & (0x80 >> x)) != 0;
                *out++ = ink ? model3Ink : model3Paper;
            }
        }
    }
}

void model3Pixels(const Model3 &machine, void *pixels, int pitch) {
    model3TextPixels(machine.screen, pixels, pitch);
}
