// Up up down down left right left right, then X and O in either order. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
class Konami {
  public:
    static constexpr uint32_t kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kCircle = 0x2000, kCross = 0x4000;
    // For every new press. True when the code is complete.
    bool press(uint32_t key) {
        static constexpr uint32_t code[] = { kUp, kUp, kDown, kDown, kLeft, kRight, kLeft, kRight };
        if (at_ < 8) {
            if (key == code[at_]) ++at_;
            else at_ = key != kUp ? 0 : at_ == 2 ? 2 : 1;       // a third up still leaves two
            if (at_ == 8) first_ = 0;
            return false;
        }
        if ((key == kCircle || key == kCross) && key != first_) {
            if (first_) { at_ = 0; return true; }
            first_ = key;
            return false;
        }
        at_ = key == kUp ? 1 : 0;
        return false;
    }
    int steps() const { return at_; }       // how many arrows are right so far; O must not close the app while they all are
  private:
    int at_ = 0;
    uint32_t first_ = 0;
};
