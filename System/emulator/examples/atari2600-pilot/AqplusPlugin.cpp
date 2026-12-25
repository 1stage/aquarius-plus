#include "AqKeyboardDefs.h"
#include "CartPicker.h"
#include "CorePlugin.h"
#include "VcsVideo.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <new>

namespace {
struct Core {
    Vcs vcs{};
    CartPicker picker;
    std::array<uint8_t, vcsMaxCartSize> cartridge{};
    VcsMapper currentMapper = vcsUnsupported;
    uint8_t consoleSwitches = vcsColor;
    unsigned joystick = 0;
    uint64_t keys = 0;
    uint64_t newKeys = 0;
    bool selected = false;
    size_t length = 0;
    size_t replyOffset = 0;
    std::array<uint8_t, 2049> request{};
    std::array<uint8_t, 8> reply{};
    std::array<uint8_t, 2048> text{}, font{};
    std::array<uint8_t, 32> palette{};

    explicit Core(const AqplusCoreHost &host) : picker(host) { reset(); }

    void reset() {
        if (currentMapper != vcsUnsupported)
            vcsResetCart(&vcs, cartridge.data(), currentMapper);
        else
            resetJoystickCart(vcs);
        joystick = 0;
        keys = newKeys = 0;
    }

    void frame(int16_t *audio, unsigned frames) {
        if (audio)
            std::fill_n(audio, size_t{frames} * 2, int16_t{0});

        const auto pressed = [&](int key) { return (newKeys & (uint64_t{1} << key)) != 0; };
        if (pressed(KEY_C)) consoleSwitches ^= vcsColor;
        if (pressed(KEY_2)) consoleSwitches ^= vcsLeftExpert;
        if (pressed(KEY_3)) consoleSwitches ^= vcsRightExpert;
        if (picker.visible) {
            if (pressed(KEY_Z)) {
                picker.dismiss();
            } else {
                if (pressed(KEY_UP)) picker.move(-1);
                if (pressed(KEY_DOWN)) picker.move(1);
                if (pressed(KEY_PGUP)) picker.move(-17);
                if (pressed(KEY_PGDN)) picker.move(17);
                if (pressed(KEY_X) || pressed(KEY_RETURN)) picker.choose();
                switch (picker.update()) {
                case CartPicker::Result::demo:
                    currentMapper = vcsUnsupported;
                    resetJoystickCart(vcs);
                    picker.dismiss();
                    break;
                case CartPicker::Result::cartridge:
                    tryCartridge();
                    break;
                case CartPicker::Result::pending: break;
                }
            }
        } else if (pressed(KEY_R)) {
            picker.show();
        }
        newKeys = 0;
        if (picker.visible)
            return;
        vcs.consoleSwitches = consoleSwitches;
        vcsFrame(&vcs, joystick);
    }

    void tryCartridge() {
        Vcs test{};
        vcsResetCart(&test, picker.data.data(), picker.mapper);
        test.consoleSwitches = consoleSwitches;
        for (int i = 0; i < 4; ++i) {
            if (vcsFrame(&test, 0) && test.renderedLines >= 120 && test.hasSync) {
                std::copy_n(picker.data.begin(), picker.romSize(), cartridge.begin());
                vcs = test;
                vcs.cart = cartridge.data();
                currentMapper = picker.mapper;
                picker.dismiss();
                return;
            }
        }
        picker.status = "No usable picture. Try another ROM.";
    }

    void pixels(void *buffer, int pitch) const {
        if (picker.visible)
            picker.pixels(buffer, pitch, consoleSwitches);
        else
            vcsPixels(vcs, buffer, pitch);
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
            length = replyOffset = 0;
            reply.fill(0);
        }
        selected = enable;
    }

    void updateJoystick() {
        uint64_t latest = 0;
        for (unsigned i = 0; i < 8; ++i)
            latest |= uint64_t{static_cast<uint8_t>(~request[i + 1])} << (i * 8);
        newKeys |= latest & ~keys;
        keys = latest;
        const auto pressed = [&](int key) { return (keys & (uint64_t{1} << key)) != 0; };
        joystick = (pressed(KEY_UP) ? vcsUp : 0) | (pressed(KEY_DOWN) ? vcsDown : 0) |
                   (pressed(KEY_LEFT) ? vcsLeft : 0) | (pressed(KEY_RIGHT) ? vcsRight : 0) |
                   (pressed(KEY_SPACE) ? vcsFire : 0) | (pressed(KEY_S) ? vcsSelect : 0) |
                   (pressed(KEY_1) ? vcsConsoleReset : 0);
    }

    void write(const void *data, size_t size) {
        if (!selected || size == 0 || size > request.size() - length)
            return;
        std::memcpy(request.data() + length, data, size);
        length += size;
        if (length == 2) {
            constexpr char name[] = "Atari 2600 demo ";
            switch (request[0]) {
            case 0x01: reset(); break;
            case 0xf8: reply = {1, 0, 1, 0}; break;
            case 0xf9: std::memcpy(reply.data(), name, 8); break;
            case 0xfa: std::memcpy(reply.data(), name + 8, 8); break;
            }
        }
        switch (request[0]) {
        case 0x10: if (length == 9) updateJoystick(); break;
        case 0xf4: overlay(text); break;
        case 0xf5: overlay(font); break;
        case 0xf6: overlay(palette); break;
        }
    }

    void read(void *data, size_t size) {
        auto *out = static_cast<uint8_t *>(data);
        for (size_t i = 0; i < size; ++i)
            out[i] = selected && replyOffset < reply.size() ? reply[replyOffset++] : 0;
    }

    template <size_t N> void overlay(std::array<uint8_t, N> &destination) {
        if (length == 1 + N)
            std::copy_n(request.begin() + 1, N, destination.begin());
    }
};
}

extern "C" __declspec(dllexport) const AqplusCorePlugin *aqplus_get_core_plugin(uint32_t hostAbi) {
    static const AqplusCorePlugin api{
        AQPLUS_CORE_PLUGIN_ABI,
        [](const AqplusCoreHost *host) -> void * { return host ? new (std::nothrow) Core(*host) : nullptr; },
        [](void *core) { delete static_cast<Core *>(core); },
        [](void *core, int) { static_cast<Core *>(core)->reset(); },
        [](void *core, int16_t *audio, unsigned frames) { static_cast<Core *>(core)->frame(audio, frames); },
        [](void *, int *w, int *h) { *w = vcsCanvasWidth; *h = vcsCanvasHeight; },
        [](void *core, void *buffer, int pitch) { static_cast<Core *>(core)->pixels(buffer, pitch); },
        [](void *core, int selected) { static_cast<Core *>(core)->select(selected != 0); },
        [](void *core, const void *data, size_t size) { static_cast<Core *>(core)->write(data, size); },
        [](void *core, void *data, size_t size) { static_cast<Core *>(core)->read(data, size); },
    };
    return hostAbi == AQPLUS_CORE_PLUGIN_ABI ? &api : nullptr;
}
