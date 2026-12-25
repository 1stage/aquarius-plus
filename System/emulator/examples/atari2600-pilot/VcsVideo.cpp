#include "VcsVideo.h"
#include "joystick_cart.h"

#include <array>

void resetJoystickCart(Vcs &vcs) {
    static_assert(sizeof(joystickCart) == vcsCartSize);
    vcsReset(&vcs, joystickCart);
}

void vcsPixels(const Vcs &vcs, void *buffer, int pitch) {
    // A compact preview palette. Analog NTSC color and display calibration are separate from TIA timing.
    constexpr unsigned hue[16][3] = {
        {255, 255, 255}, {255, 221, 101}, {255, 179, 77}, {255, 137, 85},
        {240, 98, 95}, {236, 112, 159}, {196, 116, 229}, {137, 133, 251},
        {77, 161, 255}, {69, 203, 236}, {77, 230, 187}, {115, 238, 145},
        {151, 244, 102}, {194, 240, 91}, {232, 231, 102}, {247, 216, 105},
    };
    std::array<uint32_t, 128> palette{};
    for (unsigned color = 0; color < palette.size(); ++color) {
        const unsigned level = (color & 7) * 30 + ((color >> 3) == 0 ? 0 : 27);
        const auto &rgb = hue[color >> 3];
        palette[color] = 0xff000000 | (rgb[0] * level / 255) |
                         (rgb[1] * level / 255 << 8) | (rgb[2] * level / 255 << 16);
    }

    const auto *picture = vcsPicture(&vcs);
    for (int y = 0; y < vcsCanvasHeight; ++y) {
        auto *output = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + y * pitch);
        const auto *input = picture + (y * vcsHeight / vcsCanvasHeight) * vcsWidth;
        for (int x = 0; x < vcsCanvasWidth; ++x)
            output[x] = palette[input[x / 4] >> 1];
    }
}
