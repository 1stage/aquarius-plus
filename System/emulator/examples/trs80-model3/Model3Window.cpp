#include "Model3Keys.h"
#include "Model3Video.h"
#include "SDL.h"
#include "lodepng.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string_view>
#include <vector>

namespace {
int aqKey(SDL_Scancode scancode) {
    constexpr int letters[] = {
        KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M,
        KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
    };
    constexpr int digits[] = {KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0};
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z)
        return letters[scancode - SDL_SCANCODE_A];
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_0)
        return digits[scancode - SDL_SCANCODE_1];
    switch (scancode) {
    case SDL_SCANCODE_RETURN: return KEY_RETURN;
    case SDL_SCANCODE_SPACE: return KEY_SPACE;
    case SDL_SCANCODE_EQUALS: return KEY_EQUALS;
    case SDL_SCANCODE_MINUS: return KEY_MINUS;
    case SDL_SCANCODE_SEMICOLON: return KEY_SEMICOLON;
    case SDL_SCANCODE_APOSTROPHE: return KEY_COLON;
    case SDL_SCANCODE_COMMA: return KEY_COMMA;
    case SDL_SCANCODE_PERIOD: return KEY_PERIOD;
    case SDL_SCANCODE_SLASH: return KEY_SLASH;
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT: return KEY_SHIFT;
    default: return -1;
    }
}

class Session {
public:
    explicit Session(std::vector<uint8_t> image = {})
        : frameBuffer(model3CanvasWidth * model3CanvasHeight), rom(std::move(image)) { reset(); }

    bool poll() {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT)
                return false;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                keyboard.fill(0xff);
            if (event.type == SDL_DROPFILE) {
                const auto path = std::filesystem::u8path(event.drop.file);
                SDL_free(event.drop.file);
                loadProgram(path);
                continue;
            }
            if (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP)
                continue;
            const auto code = event.key.keysym.scancode;
            const bool down = event.type == SDL_KEYDOWN;
            if (down && code == SDL_SCANCODE_ESCAPE)
                return false;
            if (down && code == SDL_SCANCODE_F5 && !event.key.repeat) {
                reset();
                continue;
            }
            const int key = aqKey(code);
            if (key >= 0) {
                const auto bit = static_cast<uint8_t>(1 << (key % 8));
                if (down)
                    keyboard[key / 8] &= static_cast<uint8_t>(~bit);
                else
                    keyboard[key / 8] |= bit;
            }
        }
        return true;
    }

    void frame() {
        model3SetAqKeys(machine, keyboard.data(), !rom.empty());
        model3Frame(&machine);
        model3Pixels(machine, frameBuffer.data(), model3CanvasWidth * sizeof(uint32_t));
    }

    Model3 machine{};
    std::vector<uint32_t> frameBuffer;

private:
    std::vector<uint8_t> rom;
    std::array<uint8_t, 8> keyboard{};

    void loadProgram(const std::filesystem::path &path) {
        auto extension = path.extension().string();
        for (auto &ch : extension)
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (extension != ".cmd") {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Model III program", "Choose a .CMD program.", nullptr);
            return;
        }

        std::ifstream input(path, std::ios::binary);
        std::vector<uint8_t> data(model3MaxCmdSize + 1);
        input.read(reinterpret_cast<char *>(data.data()), data.size());
        if (!input.eof() || input.bad() || !model3LoadProgram(&machine, data.data(), static_cast<size_t>(input.gcount())))
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Model III program", "Could not load this standalone .CMD program.", nullptr);
    }

    void reset() {
        keyboard.fill(0xff);
        if (rom.empty())
            model3Reset(&machine);
        else
            model3BootRom(&machine, rom.data(), rom.size());
    }
};

bool tap(Session &session, SDL_Scancode code) {
    for (const auto type : {SDL_KEYDOWN, SDL_KEYUP}) {
        SDL_Event event{};
        event.type = type;
        event.key.keysym.scancode = code;
        if (SDL_PushEvent(&event) != 1 || !session.poll())
            return false;
        session.frame();
    }
    return true;
}

int saveCapture(const Session &session, const char *capture) {
    const auto *rgba = reinterpret_cast<const unsigned char *>(session.frameBuffer.data());
    const auto error = lodepng::encode(capture, rgba, model3CanvasWidth, model3CanvasHeight);
    if (error) {
        std::fprintf(stderr, "%s\n", lodepng_error_text(error));
        return 1;
    }
    return 0;
}

int smoke(const char *capture) {
    Session session;
    session.frame();
    for (const auto key : {SDL_SCANCODE_H, SDL_SCANCODE_E, SDL_SCANCODE_L, SDL_SCANCODE_L, SDL_SCANCODE_O,
                           SDL_SCANCODE_SPACE, SDL_SCANCODE_4, SDL_SCANCODE_2, SDL_SCANCODE_RETURN,
                           SDL_SCANCODE_A, SDL_SCANCODE_Q}) {
        if (!tap(session, key))
            return 1;
    }
    constexpr int input = 5 * model3Columns + 2;
    if (std::memcmp(session.machine.screen + input, "> HELLO 42  ", 12) ||
        std::memcmp(session.machine.screen + input + model3Columns, "AQ_", 3)) {
        std::fputs("The SDL keyboard sequence did not reach the diagnostic screen.\n", stderr);
        return 1;
    }
    if (saveCapture(session, capture))
        return 1;
    if (!tap(session, SDL_SCANCODE_F5) || std::memcmp(session.machine.screen + input, "> _ ", 4)) {
        std::fputs("F5 did not bring back the initial prompt.\n", stderr);
        return 1;
    }
    std::puts("PASS: SDL events reached the Model III guest, the raster was captured, and F5 reset the diagnostic.");
    return 0;
}

int cmdSmoke(const char *program, const char *capture) {
    Session session;
    session.frame();
    SDL_Event event{};
    event.type = SDL_DROPFILE;
    event.drop.file = SDL_strdup(program);
    if (!event.drop.file)
        return 1;
    if (SDL_PushEvent(&event) != 1) {
        SDL_free(event.drop.file);
        return 1;
    }
    if (!session.poll())
        return 1;
    session.frame();
    constexpr std::string_view message = "MODEL III CMD LOADED";
    if (!session.machine.cpu.halted || std::memcmp(session.machine.screen + 10 * model3Columns + 2,
                                                   message.data(), message.size())) {
        std::fputs("The standalone CMD did not print its expected screen message.\n", stderr);
        return 1;
    }
    std::puts("PASS: a dropped .CMD ran through the same SDL file path as a user drop.");
    return saveCapture(session, capture);
}

int interactive(std::vector<uint8_t> rom) {
    const char *title = rom.empty() ? "TRS-80 Model III diagnostic - drop a .CMD"
                                    : "TRS-80 Model III ROM test - drop a .CMD";
    const auto window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                         model3CanvasWidth, model3CanvasHeight, SDL_WINDOW_RESIZABLE), SDL_DestroyWindow);
    if (!window)
        return 1;
    const auto renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(
        SDL_CreateRenderer(window.get(), -1, 0), SDL_DestroyRenderer);
    if (!renderer)
        return 1;
    SDL_RenderSetLogicalSize(renderer.get(), model3CanvasWidth, model3CanvasHeight);
    const auto texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>(
        SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING,
                          model3CanvasWidth, model3CanvasHeight), SDL_DestroyTexture);
    if (!texture)
        return 1;

    Session session(std::move(rom));
    const auto start = SDL_GetTicks64();
    uint64_t frames = 0;
    while (session.poll()) {
        session.frame();
        SDL_UpdateTexture(texture.get(), nullptr, session.frameBuffer.data(), model3CanvasWidth * sizeof(uint32_t));
        SDL_RenderClear(renderer.get());
        SDL_RenderCopy(renderer.get(), texture.get(), nullptr, nullptr);
        SDL_RenderPresent(renderer.get());
        const auto due = start + ++frames * 1000 / 60;
        const auto now = SDL_GetTicks64();
        if (due > now)
            SDL_Delay(static_cast<uint32_t>(due - now));
    }
    return 0;
}
}

int main(int argc, char **argv) {
    const bool test = argc == 3 && std::string_view(argv[1]) == "--smoke";
    const bool cmdTest = argc == 4 && std::string_view(argv[1]) == "--cmd-smoke";
    const bool bootRom = argc == 3 && std::string_view(argv[1]) == "--rom";
    if (!test && !cmdTest && !bootRom && argc != 1) {
        std::fputs("Usage: model3-laptop [--smoke capture.png | --cmd-smoke demo.cmd capture.png | --rom model3.rom]\n", stderr);
        return 2;
    }
    std::vector<uint8_t> rom;
    if (bootRom) {
        std::ifstream input(std::filesystem::u8path(argv[2]), std::ios::binary);
        rom.resize(model3RomSize);
        if (!input.read(reinterpret_cast<char *>(rom.data()), rom.size()) || input.peek() != std::ifstream::traits_type::eof()) {
            std::fputs("Expected a readable 14 KiB Model III ROM image.\n", stderr);
            return 2;
        }
    }
    if (SDL_Init(test || cmdTest ? SDL_INIT_EVENTS : SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
    const int result = test ? smoke(argv[2]) : cmdTest ? cmdSmoke(argv[2], argv[3]) : interactive(std::move(rom));
    if (!test && !cmdTest && result != 0)
        std::fprintf(stderr, "%s\n", SDL_GetError());
    SDL_Quit();
    return result;
}
