// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "view.h"
#include "news.h"
#include "soma.hpp"
#include "dancer.hpp"

#include "core/save_file.hpp"
#include "gfx/backdrop_spec.hpp"
#include "gfx/renderer.hpp"
#include "ui/fonts.hpp"

#include <ctime>
#include <string>
#include <vector>

struct Menu {
    bool open; int row; struct settings set;
    bool typing, credits; int key; char text[64];        // the Bitcoin address being typed; key is the place on the grid
};
#define ADDRESS_KEYS "023456789acdefghjklmnpqrstuvwxyz"     // all that a bc1 address uses, 8 in a row

class Screen {
  public:
    bool init(const std::string & fonts, const std::string & rat = "");     // the folder with the .huifont files, and the dancing GIF
    void sample(const struct view & v);              // once a second, for the charts
    void render(const struct view & v, float t, const Menu & menu = {});     // then renderer.present()
    void turn_news(int by);                          // the next headline at once, or the one before
    hui::gfx::Renderer renderer;

  private:
    void draw(hui::gfx::DrawList & l, const struct view & v, float t) const;
    void draw_typing(hui::gfx::DrawList & l, const Menu & menu) const;
    void ticker(hui::gfx::DrawList & l, float dt) const;
    void draw_credits(hui::gfx::DrawList & l) const;
    void draw_menu(hui::gfx::DrawList & l, const Menu & menu) const;
    hui::gfx::Font regular_, semibold_;
    hui::ui::Fonts fonts_;
    hui::gfx::DrawList list_;
    std::vector<float> cpu_, average_, hottest_, watts_, guesses_, found_, monero_;
    double best_ = 0;
    int samples_ = 0;
    mutable float heat_ = 0, work_ = 0, fan_ = 0, made_ = 0, flicker_ = 0, steam_ = 0, drawn_ = 0, touched_[2] = { -10, -10 };
    // The news: the headline on the screen, for how long, and the list the next one comes from.
    struct Shown { std::string source, text; };
    mutable Shown headline_;
    mutable struct headline news_[NEWS_MOST];
    mutable unsigned news_version_ = 0;
    mutable int news_count_ = 0, news_next_ = 0;
    mutable float shown_ = 0;
    mutable Soma soma_{ (unsigned) time(nullptr) };      // another one every time
    Dancer dancer_;
    mutable struct settings set_ = {};
};
