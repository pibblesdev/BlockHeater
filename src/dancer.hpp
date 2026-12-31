// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gfx/draw_list.hpp"
#include "gfx/renderer.hpp"
#include "soma.hpp"
#include <cstdint>
#include <string>
#include <vector>
// Plays an animated GIF one picture at a time.
class Gif {
  public:
    bool open(std::string data);
    bool next();                        // the next picture into `pixels`; after the last one false, and it starts over
    int width = 0, height = 0, delay_ms = 0;
    std::vector<uint8_t> pixels;        // red, green, blue, alpha
  private:
    bool picture(size_t at);
    std::string d_;
    size_t first_ = 0, at_ = 0;
    int clear_ = 0, x_ = 0, y_ = 0, w_ = 0, h_ = 0, see_through_ = -1;
    std::vector<uint8_t> index_;
};
// The rats behind the Konami code, piled up like the tower: rats come and go together with the pieces of the Soma.
class Dancer {
  public:
    bool missing() const { return broken_; }        // no GIF came with the app: the tower stays
    std::string file;                   // set before the first step
    void step(hui::gfx::Renderer & renderer, float seconds);        // 1.0 is the dance's own speed
    void pile(hui::gfx::DrawList & l, float cx, float foot, const Soma & soma) const;
  private:
    void draw(hui::gfx::DrawList & l, float cx, float foot, float size, size_t ahead, bool mirrored, float seen) const;
    struct Frame { uint32_t texture; float x, y, w, h, ms; };       // place and size as a share of the whole picture
    void load(hui::gfx::Renderer & renderer);
    Gif gif_;
    bool opened_ = false, complete_ = false, broken_ = false;
    std::vector<Frame> frames_;
    size_t now_ = 0;
    float shown_ = 0;
};
