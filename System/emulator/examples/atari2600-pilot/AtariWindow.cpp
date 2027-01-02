#include "VcsVideo.h"
#include "SDL.h"
#include "lodepng.h"

#include <cstdio>
#include <memory>
#include <string_view>
#include <vector>

namespace {
unsigned joystickBit(SDL_Scancode code) {
    switch (code) {
    case SDL_SCANCODE_UP: return vcsUp;
    case SDL_SCANCODE_DOWN: return vcsDown;
    case SDL_SCANCODE_LEFT: return vcsLeft;
    case SDL_SCANCODE_RIGHT: return vcsRight;
    case SDL_SCANCODE_SPACE: return vcsFire;
    default: return 0;
    }
}

struct Session {
    Vcs vcs{};
    std::vector<uint32_t> pixels = std::vector<uint32_t>(vcsCanvasWidth * vcsCanvasHeight);
    unsigned joystick = 0;

    Session() { resetJoystickCart(vcs); }

    bool poll() {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT)
                return false;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                joystick = 0;
            if (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP)
                continue;
            const bool down = event.type == SDL_KEYDOWN;
            const auto code = event.key.keysym.scancode;
            if (down && code == SDL_SCANCODE_ESCAPE)
                return false;
            if (down && code == SDL_SCANCODE_F5 && !event.key.repeat) {
                resetJoystickCart(vcs);
                joystick = 0;
            }
            if (down)
                joystick |= joystickBit(code);
            else
                joystick &= ~joystickBit(code);
        }
        return true;
    }

    bool frame() {
        if (!vcsFrame(&vcs, joystick))
            return false;
        vcsPixels(vcs, pixels.data(), vcsCanvasWidth * sizeof(uint32_t));
        return true;
    }
};

bool pushKey(SDL_Scancode code, Uint32 type) {
    SDL_Event event{};
    event.type = type;
    event.key.keysym.scancode = code;
    return SDL_PushEvent(&event) == 1;
}

int smoke(const char *capture) {
    Session session;
    if (!session.frame() || !session.frame())
        return 1;
    if (!pushKey(SDL_SCANCODE_RIGHT, SDL_KEYDOWN) || !pushKey(SDL_SCANCODE_DOWN, SDL_KEYDOWN) ||
        !pushKey(SDL_SCANCODE_SPACE, SDL_KEYDOWN) || !session.poll() || !session.frame() ||
        vcsPicture(&session.vcs)[74 * vcsWidth + 36] != 0xae) {
        std::fputs("The SDL joystick events did not move and recolor the guest playfield.\n", stderr);
        return 1;
    }
    const auto *rgba = reinterpret_cast<const unsigned char *>(session.pixels.data());
    const auto error = lodepng::encode(capture, rgba, vcsCanvasWidth, vcsCanvasHeight);
    if (error) {
        std::fprintf(stderr, "%s\n", lodepng_error_text(error));
        return 1;
    }
    if (!pushKey(SDL_SCANCODE_F5, SDL_KEYDOWN) || !session.poll() || !session.frame() ||
        vcsPicture(&session.vcs)[72 * vcsWidth + 32] != 0x3e) {
        std::fputs("F5 did not restore the original guest frame.\n", stderr);
        return 1;
    }
    std::puts("PASS: the SDL keyboard drove the original cartridge, and F5 restored its starting picture.");
    return 0;
}

int interactive() {
    const auto window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow("Atari 2600 joystick test - arrows, Space, F5", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                         vcsCanvasWidth, vcsCanvasHeight, SDL_WINDOW_RESIZABLE), SDL_DestroyWindow);
    if (!window)
        return 1;
    const auto renderer = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>(
        SDL_CreateRenderer(window.get(), -1, 0), SDL_DestroyRenderer);
    if (!renderer)
        return 1;
    SDL_RenderSetLogicalSize(renderer.get(), vcsCanvasWidth, vcsCanvasHeight);
    const auto texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>(
        SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING,
                          vcsCanvasWidth, vcsCanvasHeight), SDL_DestroyTexture);
    if (!texture)
        return 1;

    Session session;
    uint64_t nextFrame = SDL_GetPerformanceCounter();
    const uint64_t frameInterval = SDL_GetPerformanceFrequency() * 228 * 262 / 3579545;
    while (session.poll()) {
        if (!session.frame()) {
            std::fputs("The test cartridge did not complete a video frame.\n", stderr);
            return 1;
        }
        SDL_UpdateTexture(texture.get(), nullptr, session.pixels.data(), vcsCanvasWidth * sizeof(uint32_t));
        SDL_RenderClear(renderer.get());
        SDL_RenderCopy(renderer.get(), texture.get(), nullptr, nullptr);
        SDL_RenderPresent(renderer.get());
        nextFrame += frameInterval;
        const auto now = SDL_GetPerformanceCounter();
        if (nextFrame > now)
            SDL_Delay(static_cast<uint32_t>((nextFrame - now) * 1000 / SDL_GetPerformanceFrequency()));
        else if (now - nextFrame > frameInterval)
            nextFrame = now;
    }
    return 0;
}
}

int main(int argc, char **argv) {
    const bool test = argc == 3 && std::string_view(argv[1]) == "--smoke";
    if (!test && argc != 1) {
        std::fputs("Usage: atari2600-laptop [--smoke capture.png]\n", stderr);
        return 2;
    }
    if (SDL_Init(test ? SDL_INIT_EVENTS : SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    const int result = test ? smoke(argv[2]) : interactive();
    if (!test && result != 0)
        std::fprintf(stderr, "%s\n", SDL_GetError());
    SDL_Quit();
    return result;
}
