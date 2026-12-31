// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx/draw_list.hpp"
#include <vector>
// The cube is really 4x4x4 blocks. Now and then some of the ones you can see join into a Tetris-like piece, also around the corners, and part again.
class Blocks {
  public:
    struct Piece { int cell[4], count; float age, life; };
    explicit Blocks(unsigned seed = 1) : dice_(seed) { for (int & o : owner) o = -1; }
    void step(float seconds);
    float joined(int cell) const;       // 0 apart, 0.5 the same colour, 1 no lines between them
    int owner[64];                      // the piece a block belongs to, -1 for none
    std::vector<Piece> pieces;
  private:
    unsigned random(unsigned below);
    unsigned dice_;
    float next_ = 0;
};
// The hotter, the more of its blocks are warm colours (all of them at 1); its flicker is the work, its steam the fan. bottom is its lowest corner, s its edge.
struct Cube { float cx, bottom, s, heat, danger, work, fan, flicker, steam; const Blocks & blocks; bool halo = true; };      // heat, danger (close to the cut-off), work, fan 0 to 1; flicker and steam are running phases
// Cold steel at 0, deep red, orange, pale yellow at 1.
hui::gfx::Color heat_color(float h);
hui::gfx::Color tile_color(float heat, int tile, int turn);      // a shade of that heat, or by chance a cool one
hui::gfx::Color deepen(hui::gfx::Color c, float power);         // glass in the shade
void draw_cube(hui::gfx::DrawList & l, const Cube & c);
