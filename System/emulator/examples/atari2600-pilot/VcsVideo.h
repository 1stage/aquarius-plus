#pragma once

#include "Vcs.h"

#include <array>

constexpr int vcsCanvasWidth = 640;
constexpr int vcsCanvasHeight = 480;

class VcsPhosphor {
public:
    void selectCartridge(const uint8_t *rom, size_t size);
    void reset() { height = 0; }
    void update(const Vcs &vcs);
    const uint32_t *picture() const { return height ? pixels.data() : nullptr; }

private:
    unsigned height = 0;
    bool enabled = false;
    std::array<uint32_t, vcsWidth * vcsMaxHeight> pixels{};
};

void resetJoystickCart(Vcs &vcs);
void vcsPixels(const Vcs &vcs, void *buffer, int pitch, const uint32_t *blended = nullptr);
