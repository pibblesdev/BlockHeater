// Both sticks work like the d-pad: pushed most of the way, a stick presses its arrow until it is nearly back. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstdlib>
class Sticks {
  public:
    static constexpr uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80;
    // The arrows that are pressed now. 128 is the middle, and up is 0.
    uint32_t press(int left_x, int left_y, int right_x, int right_y) { return one(held_[0], left_x - 128, left_y - 128) | one(held_[1], right_x - 128, right_y - 128); }
    void forget() { held_[0] = held_[1] = 0; }
  private:
    static uint32_t one(uint32_t & held, int x, int y) {
        // Two thresholds, so that a stick near the edge does not press again and again. Held, it keeps its arrow when it slips sideways.
        const int along = held == kUp ? -y : held == kDown ? y : held == kLeft ? -x : held == kRight ? x : 0;
        if (held && along < 48) held = 0;
        if (!held && std::abs(std::abs(x) - std::abs(y)) > 24 && (std::abs(x) > 88 || std::abs(y) > 88))        // not when it is between two arrows
            held = std::abs(x) > std::abs(y) ? x < 0 ? kLeft : kRight : y < 0 ? kUp : kDown;
        return held;
    }
    uint32_t held_[2] = {};
};
