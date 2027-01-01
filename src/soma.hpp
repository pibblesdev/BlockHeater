// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx/draw_list.hpp"
#include <vector>
// The sculpture: a small cold cube when idle. The more it produces, the more Soma pieces dock onto it, upwards: at full production it is a crooked tower.
class Soma {
  public:
    explicit Soma(unsigned seed);
    void step(float seconds, float production, float fan);      // both 0 to 1
    struct Cell { int a, b, z; };                       // a runs to the lower right, b to the lower left, z up
    struct Piece { std::vector<Cell> cells; float seen; float out[3]; float grown = 0, in = 1, away = 0; };
    // seen: 0 away, 1 docked; out: where it comes from. grown: the production is high enough for it; in: 0 while it is pulled out, for `away` more seconds
    // The fan's steam. Once a wisp is in the air it is on its own: whatever happens to the block it came from, it drifts on and fades out.
    struct Wisp { float a, b, z, age, life, rise, sway, strength; };
    std::vector<Wisp> wisps;
    std::vector<Piece> pieces;                          // the first is the cube at the foot; each later one touches an earlier one
    int owner(int a, int b, int z) const;               // the piece there, -1 for none
    static constexpr int kReach = 14, kPieces = 28, kHeight = 14;       // the seven shapes four times; how many blocks high
  private:
    unsigned random(unsigned below);
    void put(const Piece & p);
    bool holds_without(size_t gone) const;              // everything else still hangs together
    void pull_one();
    void steam(float seconds, float fan);
    unsigned dice_;
    float time_ = 0, next_ = 4, breath_ = 0;            // breath_: wisps until the next one
    signed char grid_[2 * kReach + 1][2 * kReach + 1][2 * kReach + 1];
};
struct Sculpture { float cx, cy, edge, heat, danger, work, flicker; const Soma & soma; };     // cx, cy: the middle of the cube at its foot; the rest as in scene.hpp's Cube
void draw_sculpture(hui::gfx::DrawList & l, const Sculpture & q);
