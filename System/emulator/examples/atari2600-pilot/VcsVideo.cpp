#include "VcsVideo.h"
#include "joystick_cart.h"

#include <algorithm>

namespace {
    constexpr std::array<uint32_t, 128> vgaColors(const uint16_t (&rgb444)[128]) {
        std::array<uint32_t, 128> colors{};
        for (unsigned i = 0; i < colors.size(); ++i) {
            const unsigned red = (rgb444[i] >> 8) * 17;
            const unsigned green = ((rgb444[i] >> 4) & 15) * 17;
            const unsigned blue = (rgb444[i] & 15) * 17;
            colors[i] = 0xff000000 | red | (green << 8) | (blue << 16);
        }
        return colors;
    }

    // TIA color-chart measurements from Stella, rounded to four-bit RGB.
    constexpr auto ntscPalette = vgaColors({
        0x000, 0x444, 0x666, 0x888, 0xaa9, 0xbbb, 0xccc, 0xeee,
        0x440, 0x661, 0x771, 0x992, 0xbb2, 0xcc3, 0xee4, 0xff4,
        0x720, 0x841, 0x951, 0xa72, 0xb83, 0xc94, 0xda4, 0xeb5,
        0x810, 0x931, 0xa42, 0xb63, 0xc74, 0xd85, 0xea5, 0xfb6,
        0x800, 0x911, 0xa22, 0xb44, 0xc55, 0xd66, 0xe77, 0xf88,
        0x705, 0x816, 0x928, 0xa39, 0xb5a, 0xc6b, 0xd7c, 0xe8d,
        0x407, 0x518, 0x72a, 0x83b, 0x95c, 0xa6d, 0xb7e, 0xc8f,
        0x108, 0x219, 0x42a, 0x54b, 0x75c, 0x86d, 0x97e, 0xb8f,
        0x008, 0x119, 0x22a, 0x34b, 0x45c, 0x56d, 0x67e, 0x78f,
        0x017, 0x139, 0x24a, 0x36b, 0x48c, 0x59d, 0x6ae, 0x7bf,
        0x025, 0x147, 0x268, 0x37a, 0x49b, 0x5ac, 0x6ce, 0x7df,
        0x032, 0x154, 0x275, 0x397, 0x4a8, 0x5ca, 0x6db, 0x7fc,
        0x030, 0x151, 0x272, 0x494, 0x5b5, 0x6c6, 0x7e7, 0x8f8,
        0x130, 0x351, 0x472, 0x693, 0x7a4, 0x9c5, 0xad6, 0xbf7,
        0x230, 0x451, 0x662, 0x783, 0x9a4, 0xab5, 0xcc6, 0xde7,
        0x420, 0x641, 0x762, 0x973, 0xb93, 0xca4, 0xec5, 0xfd6,
    });

    constexpr auto palPalette = vgaColors({
        0x000, 0x222, 0x555, 0x777, 0x888, 0xaaa, 0xccc, 0xddd,
        0x000, 0x222, 0x555, 0x777, 0x888, 0xaaa, 0xccc, 0xddd,
        0x320, 0x540, 0x860, 0xa80, 0xba3, 0xdb5, 0xfd7, 0xfe9,
        0x030, 0x060, 0x380, 0x5a0, 0x7c3, 0x9d5, 0xbf7, 0xcf9,
        0x500, 0x720, 0x940, 0xb63, 0xc85, 0xea7, 0xfc9, 0xfdb,
        0x040, 0x060, 0x181, 0x3a3, 0x6b6, 0x8d8, 0x9f9, 0xbfb,
        0x501, 0x701, 0x934, 0xb56, 0xd78, 0xe9a, 0xfbb, 0xfdd,
        0x032, 0x064, 0x085, 0x3a7, 0x5b9, 0x7db, 0x9fc, 0xbfe,
        0x403, 0x706, 0x928, 0xb59, 0xd7b, 0xe9d, 0xfae, 0xfce,
        0x034, 0x057, 0x179, 0x39a, 0x5ac, 0x7ce, 0x9ef, 0xbff,
        0x407, 0x609, 0x82a, 0xa4c, 0xc7e, 0xd8f, 0xeaf, 0xecf,
        0x027, 0x039, 0x25b, 0x47d, 0x69e, 0x8bf, 0xadf, 0xcef,
        0x208, 0x40a, 0x63c, 0x85d, 0xa7f, 0xb9f, 0xcbf, 0xedf,
        0x009, 0x21a, 0x44c, 0x66e, 0x88f, 0xaaf, 0xccf, 0xedf,
        0x000, 0x222, 0x555, 0x777, 0x888, 0xaaa, 0xccc, 0xddd,
        0x000, 0x222, 0x555, 0x777, 0x888, 0xaaa, 0xccc, 0xddd,
    });

    uint32_t cartridgeCrc(const uint8_t *rom, size_t size) {
        uint32_t crc = 0xffffffffu;
        for (size_t i = 0; i < size; ++i) {
            crc ^= rom[i];
            for (unsigned bit = 0; bit < 8; ++bit) {
                const bool lowBit = (crc & 1) != 0;
                crc >>= 1;
                if (lowBit)
                    crc ^= 0xedb88320u;
            }
        }
        return ~crc;
    }
}

void VcsPhosphor::selectCartridge(const uint8_t *rom, size_t size) {
    // Stella enables phosphor for these NTSC cartridges with alternate-frame graphics.
    // Match on size and checksum so filenames can stay flexible.
    switch (size) {
    case 8192: {
        const auto crc = cartridgeCrc(rom, size);
        enabled = crc == 0x70a59647 || crc == 0x3ba0d9bf; // Asteroids, Frogger II.
        break;
    }
    case 16384: {
        const auto crc = cartridgeCrc(rom, size);
        // Dark Chambers, BurgerTime, and Masters of the Universe.
        enabled = crc == 0x83900281 || crc == 0xc183fbbc || crc == 0x0603e177;
        break;
    }
    case 32768:
        enabled = cartridgeCrc(rom, size) == 0x560dac0c; // Princess Rescue.
        break;
    default:
        enabled = false;
        break;
    }
    reset();
}

void VcsPhosphor::update(const Vcs &vcs) {
    if (!enabled)
        return;

    const bool sameHeight = height == vcs.pictureHeight;
    height = vcs.pictureHeight;
    const auto *source = vcsPicture(&vcs);
    const auto &palette = vcs.pal ? palPalette : ntscPalette;
    for (unsigned i = 0; i < height * vcsWidth; ++i) {
        const uint32_t current = palette[source[i] >> 1];
        const uint32_t previous = sameHeight ? pixels[i] : 0;
        uint32_t color = 0xff000000;
        // Retain 60 percent of the preceding output in each channel.
        for (unsigned shift = 0; shift < 24; shift += 8) {
            const uint32_t level = (current >> shift) & 255;
            const uint32_t afterglow = ((previous >> shift) & 255) * 3 / 5;
            color |= std::max(level, afterglow) << shift;
        }
        pixels[i] = color;
    }
}

void resetJoystickCart(Vcs &vcs) {
    static_assert(sizeof(joystickCart) == vcsCartSize);
    vcsReset(&vcs, joystickCart);
}

void vcsPixels(const Vcs &vcs, void *buffer, int pitch, const uint32_t *blended) {
    const auto *picture = vcsPicture(&vcs);
    const auto &palette = vcs.pal ? palPalette : ntscPalette;
    // A PAL TV window spans 274 lines, starting about 35 lines after VSYNC.
    constexpr unsigned palWindowTop = 35;
    constexpr unsigned palWindowHeight = 274;
    for (int y = 0; y < vcsCanvasHeight; ++y) {
        auto *output = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(buffer) + y * pitch);
        const unsigned line = vcs.pal ? y * palWindowHeight / vcsCanvasHeight + palWindowTop
                                      : y * vcs.pictureHeight / vcsCanvasHeight;
        const unsigned pictureTop = vcs.pal ? vcs.pictureTop : 0;
        if (line < pictureTop || line - pictureTop >= vcs.pictureHeight) {
            std::fill_n(output, vcsCanvasWidth, palette[0]);
            continue;
        }
        const unsigned row = (line - pictureTop) * vcsWidth;
        for (int x = 0; x < vcsWidth; ++x) {
            const uint32_t color = blended ? blended[row + x] : palette[picture[row + x] >> 1];
            std::fill_n(output + x * 4, 4, color);
        }
    }
}
