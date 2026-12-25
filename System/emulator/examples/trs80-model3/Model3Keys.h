#pragma once

#include "AqKeyboardDefs.h"
#include "Model3.h"

#include <algorithm>
#include <array>

inline void model3SetAqKeys(Model3 &machine, const uint8_t *aqMatrix, bool pcPunctuation = false) {
    constexpr int unused = -1;
    // The guest reads active-high Model III rows through $3800-$3BFF.
    constexpr int bindings[8][8] = {
        {unused, KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G},
        {KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O},
        {KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W},
        {KEY_X, KEY_Y, KEY_Z, unused, unused, unused, unused, unused},
        {KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7},
        {KEY_8, KEY_9, KEY_COLON, KEY_SEMICOLON, KEY_COMMA, KEY_MINUS, KEY_PERIOD, KEY_SLASH},
        {KEY_RETURN, KEY_HOME, KEY_END, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_SPACE},
        {KEY_SHIFT, unused, unused, unused, unused, unused, unused, unused},
    };
    std::array<uint8_t, 8> mapped{};
    std::copy_n(aqMatrix, mapped.size(), mapped.begin());
    std::array<uint8_t, model3KeyboardRows> punctuation{};
    bool shift = (aqMatrix[KEY_SHIFT / 8] & (1 << (KEY_SHIFT % 8))) == 0;
    const bool pcShift = shift;
    if (pcPunctuation) {
        struct Override { int key; bool pcShift; unsigned row, bit; bool guestShift; };
        constexpr Override overrides[] = {
            {KEY_EQUALS, false, 5, 5, true}, {KEY_EQUALS, true, 5, 3, true}, // = +
            {KEY_8, true, 5, 2, true}, {KEY_7, true, 4, 6, true}, // * &
            {KEY_9, true, 5, 0, true}, {KEY_0, true, 5, 1, true}, // ( )
            {KEY_2, true, 0, 0, false}, {KEY_SEMICOLON, true, 5, 2, false}, // @ :
            {KEY_COLON, false, 4, 7, true}, {KEY_COLON, true, 4, 2, true}, // ' "
        };
        for (const auto &entry : overrides) {
            const auto mask = static_cast<uint8_t>(1 << (entry.key % 8));
            if (entry.pcShift == pcShift && (mapped[entry.key / 8] & mask) == 0) {
                mapped[entry.key / 8] |= mask;
                punctuation[entry.row] |= static_cast<uint8_t>(1 << entry.bit);
                shift = entry.guestShift;
            }
        }
    }
    constexpr auto shiftMask = static_cast<uint8_t>(1 << (KEY_SHIFT % 8));
    if (shift)
        mapped[KEY_SHIFT / 8] &= static_cast<uint8_t>(~shiftMask);
    else
        mapped[KEY_SHIFT / 8] |= shiftMask;

    for (unsigned row = 0; row < model3KeyboardRows; ++row) {
        uint8_t active = punctuation[row];
        for (unsigned column = 0; column < 8; ++column) {
            const int key = bindings[row][column];
            if (key >= 0 && (mapped[key / 8] & (1 << (key % 8))) == 0)
                active |= static_cast<uint8_t>(1 << column);
        }
        machine.keyboard[row] = active;
    }
}
