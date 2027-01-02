#include "AqKeyboardDefs.h"
#include "CartPicker.h"
#include "CorePlugin.h"
#include "HID/GameCtrl.h"
#include "VcsVideo.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <new>

namespace {
constexpr unsigned cartridgeStartupLimit = 60;
constexpr unsigned palStartupProbe = 8;
constexpr unsigned joystickButtons = vcsUp | vcsDown | vcsLeft | vcsRight | vcsFire;
constexpr unsigned gamepadResume = 1 << 7;
constexpr unsigned gamepadPicker = 1 << 8;
constexpr uint8_t writeKeyboardBuffer = 0x12;
constexpr uint8_t f12Character = 0x93;
struct PaddleRange {
    int minimum;
    int center;
    int maximum;
};

// The two Night Driver ROMs measure different parts of the physical paddle range.
constexpr PaddleRange nightDriverNtsc{54, 92, 128};
constexpr PaddleRange nightDriverPal{92, 128, 155};
// The buckets reach both edges of the field over this range.
constexpr PaddleRange kaboom{30, 67, 112};
constexpr int paddleStep = 2;

const PaddleRange *configureControllers(Vcs &machine) {
    const size_t size = machine.cartSize / vcsMulticartGameCount(machine.mapper);
    if (size != 2048)
        return nullptr;
    const auto crc = vcsCartridgeCrc(machine.cart + machine.cartOffset, size);
    machine.drivingControllers = crc == 0xb43da2a3u || crc == 0x7f77afc9u; // Indy 500, NTSC and PAL.
    const PaddleRange *range = nullptr;
    if (crc == 0x600d8a96u)
        range = &nightDriverNtsc;
    else if (crc == 0xb028e338u)
        range = &nightDriverPal;
    else if (crc == 0x813f00f6u || crc == 0x63f8f529u || crc == 0xb4901d54u)
        range = &kaboom; // Activision NTSC/PAL and CCE.
    if (range)
        vcsSetPaddlePosition(&machine, range->center);
    return range;
}

unsigned gamepadButtons(const GamePadData &pad) {
    constexpr unsigned directions = GCB_DPAD_UP | GCB_DPAD_DOWN | GCB_DPAD_LEFT | GCB_DPAD_RIGHT;
    unsigned buttons = pad.buttons;
    if ((buttons & directions) == 0) {
        // Allow diagonals and prefer the D-pad when it is in use.
        constexpr int deadZone = 48;
        if (pad.ly < -deadZone) buttons |= GCB_DPAD_UP;
        if (pad.ly > deadZone) buttons |= GCB_DPAD_DOWN;
        if (pad.lx < -deadZone) buttons |= GCB_DPAD_LEFT;
        if (pad.lx > deadZone) buttons |= GCB_DPAD_RIGHT;
    }
    return ((buttons & GCB_DPAD_UP) ? vcsUp : 0) | ((buttons & GCB_DPAD_DOWN) ? vcsDown : 0) |
           ((buttons & GCB_DPAD_LEFT) ? vcsLeft : 0) | ((buttons & GCB_DPAD_RIGHT) ? vcsRight : 0) |
           ((buttons & GCB_A) ? vcsFire : 0) | ((buttons & GCB_B) ? gamepadResume : 0) |
           ((buttons & GCB_VIEW) ? gamepadPicker : 0);
}

struct Core {
    Vcs vcs{};
    Vcs startingCart{};
    VcsPhosphor phosphor;
    CartPicker picker;
    std::array<uint8_t, vcsMaxCartSize> cartridge{};
    VcsMapper currentMapper = vcsUnsupported;
    unsigned multicartGame = 0;
    const PaddleRange *paddleRange = nullptr;
    const PaddleRange *startingPaddleRange = nullptr;
    int paddlePosition = 0;
    uint8_t consoleSwitches = vcsColor;
    unsigned keyboardJoystick = 0;
    unsigned gamepads[2] = {};
    unsigned newGamepadButtons = 0;
    uint64_t keys = 0;
    uint64_t newKeys = 0;
    bool helpVisible = false;
    bool helpPressed = false;
    bool pickerUsedFire = false;
    bool selected = false;
    size_t length = 0;
    size_t replyOffset = 0;
    unsigned startupFrames = 0;
    unsigned palClockRemainder = 0;
    std::array<uint8_t, 2049> request{};
    std::array<uint8_t, 8> reply{};
    std::array<uint8_t, 2048> text{}, font{};
    std::array<uint8_t, 32> palette{};

    explicit Core(const AqplusCoreHost &host) : picker(host) { reset(); }

    void reset(bool cold = false) {
        if (startupFrames) {
            startupFrames = 0;
            picker.status.clear();
        }
        if (currentMapper != vcsUnsupported) {
            const unsigned gameCount = vcsMulticartGameCount(currentMapper);
            const unsigned previousGame = multicartGame;
            if (cold && gameCount > 1) {
                do {
                    multicartGame = (multicartGame + 1) % gameCount;
                } while (!vcsValidMulticartGame(cartridge.data(), currentMapper, multicartGame));
            }
            const bool pal = vcs.pal && multicartGame == previousGame;
            vcsResetCartGame(&vcs, cartridge.data(), vcs.cartSize, currentMapper, multicartGame);
            paddleRange = configureControllers(vcs);
            vcs.pal = pal;
        } else {
            resetJoystickCart(vcs);
            paddleRange = nullptr;
        }
        if (paddleRange)
            paddlePosition = paddleRange->center;
        palClockRemainder = 0;
        phosphor.reset();
        helpVisible = false;
        helpPressed = false;
        keyboardJoystick = newGamepadButtons = 0;
        keys = newKeys = 0;
    }

    void frame(int16_t *audio, unsigned frames) {
        const auto pressed = [&](int key) { return (newKeys & (uint64_t{1} << key)) != 0; };
        const unsigned pad = newGamepadButtons;
        newGamepadButtons = 0;
        const bool toggleHelp = helpPressed;
        helpPressed = false;
        if (!picker.visible && toggleHelp) {
            helpVisible = !helpVisible;
        } else if (!helpVisible) {
            if (pressed(KEY_C)) consoleSwitches ^= vcsColor;
            if (pressed(KEY_2)) consoleSwitches ^= vcsLeftExpert;
            if (pressed(KEY_3)) consoleSwitches ^= vcsRightExpert;
        }
        if (!helpVisible && picker.visible) {
            if (pressed(KEY_Z) || (pad & gamepadResume)) {
                startupFrames = 0;
                picker.dismiss();
            } else if (startupFrames) {
                advanceCartridgeStartup();
            } else {
                if (pressed(KEY_UP) || (pad & vcsUp)) picker.move(-1);
                if (pressed(KEY_DOWN) || (pad & vcsDown)) picker.move(1);
                if (pressed(KEY_PGUP)) picker.move(-17);
                if (pressed(KEY_PGDN)) picker.move(17);
                if (pressed(KEY_X) || pressed(KEY_RETURN) || (pad & vcsFire)) {
                    if (pad & vcsFire)
                        pickerUsedFire = (gamepads[0] & vcsFire) != 0;
                    picker.choose();
                }
                switch (picker.update()) {
                case CartPicker::Result::demo:
                    currentMapper = vcsUnsupported;
                    paddleRange = nullptr;
                    resetJoystickCart(vcs);
                    phosphor.selectCartridge(nullptr, 0);
                    picker.dismiss();
                    break;
                case CartPicker::Result::cartridge:
                    vcsResetCartImage(&startingCart, picker.data.data(), picker.romSize(), picker.mapper);
                    startingPaddleRange = configureControllers(startingCart);
                    startupFrames = cartridgeStartupLimit;
                    picker.status = "Starting cartridge...";
                    break;
                case CartPicker::Result::pending: break;
                }
            }
        } else if (!helpVisible && !toggleHelp && (pressed(KEY_R) || (pad & gamepadPicker))) {
            picker.show();
        }
        newKeys = 0;
        if (picker.visible || helpVisible) {
            if (audio)
                std::fill_n(audio, size_t{frames} * 2, int16_t{0});
            return;
        }
        vcs.consoleSwitches = consoleSwitches;
        const unsigned pad1 = gamepads[0] & joystickButtons;
        const unsigned joystick = keyboardJoystick | (pickerUsedFire ? pad1 & ~vcsFire : pad1);
        if (paddleRange) {
            const int steering = ((joystick & vcsLeft) != 0) - ((joystick & vcsRight) != 0);
            paddlePosition = std::clamp(paddlePosition + steering * paddleStep, paddleRange->minimum, paddleRange->maximum);
            vcsSetPaddlePosition(&vcs, paddlePosition);
        }
        vcs.joystick2 = gamepads[1] & joystickButtons;
        vcsUpdateDriving(&vcs, joystick);
        bool updated;
        if (vcs.pal) {
            // Three TIA color clocks per CPU cycle and 60 Aquarius+ host updates
            // per second. Carry the fraction so audio also keeps PAL time.
            constexpr unsigned palColorClocks = 3546894;
            constexpr unsigned palClockDivisor = 3 * 60;
            const unsigned clocks = palClockRemainder + palColorClocks;
            updated = vcsRunCycles(&vcs, joystick, clocks / palClockDivisor);
            palClockRemainder = clocks % palClockDivisor;
        } else {
            updated = vcsFrame(&vcs, joystick);
        }
        if (vcs.supercharger.loadFailed) {
            picker.show();
            showMissingLoad(vcs);
            if (audio)
                std::fill_n(audio, size_t{frames} * 2, int16_t{0});
            return;
        }
        if (updated)
            phosphor.update(vcs);
        vcsAudioOutput(&vcs.audio, audio, frames);
    }

    void showMissingLoad(const Vcs &machine) {
        picker.status = "Supercharger load " + std::to_string(machine.supercharger.loadId) + " is missing.";
    }

    void advanceCartridgeStartup() {
        startingCart.consoleSwitches = consoleSwitches;
        const bool frameReady = vcsFrame(&startingCart, 0) && startingCart.renderedLines >= 120;
        if (startingCart.supercharger.loadFailed) {
            startupFrames = 0;
            showMissingLoad(startingCart);
            return;
        }
        // Let a likely PAL game settle before showing the first picture.
        const bool probingPal = !startingCart.pal && startingCart.palSignalFrames != 0 &&
                                startupFrames > cartridgeStartupLimit - palStartupProbe;
        if (frameReady && !probingPal) {
            std::copy_n(picker.data.begin(), picker.romSize(), cartridge.begin());
            vcs = startingCart;
            vcs.cart = cartridge.data();
            palClockRemainder = 0;
            currentMapper = picker.mapper;
            multicartGame = 0;
            paddleRange = startingPaddleRange;
            if (paddleRange)
                paddlePosition = paddleRange->center;
            phosphor.selectCartridge(cartridge.data(), picker.romSize());
            startupFrames = 0;
            picker.dismiss();
        } else if (--startupFrames == 0) {
            const bool laterPart = startingCart.mapper == vcsAR && startingCart.cartSize == vcsArBlockSize &&
                                   startingCart.supercharger.loadId != 0;
            picker.status = laterPart ? "No picture. Try the complete tape." : "No usable picture. Try another ROM.";
        }
    }

    void pixels(void *buffer, int pitch) const {
        if (picker.visible)
            picker.pixels(buffer, pitch, consoleSwitches);
        else
            vcsPixels(vcs, buffer, pitch, phosphor.picture());
        if (helpVisible)
            drawAtariControls(buffer, pitch, consoleSwitches, vcs, currentMapper == vcsUnsupported);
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
        keyboardJoystick = (pressed(KEY_UP) ? vcsUp : 0) | (pressed(KEY_DOWN) ? vcsDown : 0) |
                           (pressed(KEY_LEFT) ? vcsLeft : 0) | (pressed(KEY_RIGHT) ? vcsRight : 0) |
                           (pressed(KEY_SPACE) ? vcsFire : 0) | (pressed(KEY_S) ? vcsSelect : 0) |
                           (pressed(KEY_1) ? vcsConsoleReset : 0);
    }

    void updateGamepad(unsigned player) {
        GamePadData data;
        std::memcpy(&data, request.data() + 1, sizeof(data));
        const unsigned buttons = gamepadButtons(data);
        if (player == 0) {
            newGamepadButtons |= buttons & ~gamepads[0];
            if (!(buttons & vcsFire))
                pickerUsedFire = false;
        }
        gamepads[player] = buttons;
    }

    void write(const void *data, size_t size) {
        if (!selected || size == 0 || size > request.size() - length)
            return;
        std::memcpy(request.data() + length, data, size);
        length += size;
        if (length == 2) {
            constexpr char name[] = "Atari 2600      ";
            switch (request[0]) {
            case 0x01: reset(); break;
            case 0xf8: reply = {1, coreFlagGamepadReports, 1, 0}; break;
            case 0xf9: std::memcpy(reply.data(), name, 8); break;
            case 0xfa: std::memcpy(reply.data(), name + 8, 8); break;
            }
        }
        switch (request[0]) {
        case 0x10: if (length == 9) updateJoystick(); break;
        case writeKeyboardBuffer:
            // F12 arrives through the stock ESP character stream, outside the keyboard matrix.
            if (length == 2 && request[1] == f12Character && !(keys & (uint64_t{1} << KEY_CTRL)))
                helpPressed = true;
            break;
        case 0x14:
        case 0x15:
            if (length == 1 + sizeof(GamePadData)) updateGamepad(request[0] - 0x14);
            break;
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

#if defined(_WIN32)
extern "C" __declspec(dllexport)
#else
extern "C" __attribute__((visibility("default")))
#endif
const AqplusCorePlugin *aqplus_get_core_plugin(uint32_t hostAbi) {
    static const AqplusCorePlugin api{
        AQPLUS_CORE_PLUGIN_ABI,
        [](const AqplusCoreHost *host) -> void * { return host ? new (std::nothrow) Core(*host) : nullptr; },
        [](void *core) { delete static_cast<Core *>(core); },
        [](void *core, int cold) { static_cast<Core *>(core)->reset(cold != 0); },
        [](void *core, int16_t *audio, unsigned frames) { static_cast<Core *>(core)->frame(audio, frames); },
        [](void *, int *w, int *h) { *w = vcsCanvasWidth; *h = vcsCanvasHeight; },
        [](void *core, void *buffer, int pitch) { static_cast<Core *>(core)->pixels(buffer, pitch); },
        [](void *core, int selected) { static_cast<Core *>(core)->select(selected != 0); },
        [](void *core, const void *data, size_t size) { static_cast<Core *>(core)->write(data, size); },
        [](void *core, void *data, size_t size) { static_cast<Core *>(core)->read(data, size); },
    };
    return hostAbi == AQPLUS_CORE_PLUGIN_ABI ? &api : nullptr;
}
