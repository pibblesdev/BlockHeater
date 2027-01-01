// The TV screen of Block Heater: one page over the miner's numbers. It is made of PS5LM's parts
// (https://github.com/cobanov/PS5LM): its display code, colours and chart, and the ps5-homebrew-ui kit it uses.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screen.hpp"
#include "tip.inc"
#include "pool.h"
#include "monero_pool.h"
#include "scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace gfx = hui::gfx;
namespace ui = hui::ui;
using gfx::Align;
using gfx::Color;
using gfx::Rect;

namespace {
const Color kBase = Color::rgb(0x0b0c0d), kSurface = Color::rgb(0x17181a), kHair = Color::rgb(0x2c2e31), kInk = Color::rgb(0xf4f4f5),
            kInk2 = Color::rgb(0xa9abb1), kInk3 = Color::rgb(0x7d8087), kRed = Color::rgb(0xff5d5d), kGreen = Color::rgb(0x3dbe7a),
            kWarm = Color::rgb(0xff8a3d), kCool = Color::rgb(0x6ea3ff), kPink = Color::rgb(0xf078b4);
constexpr float kLeft = 96, kRight = 1824, kWide = 1300;        // kWide: the column left of the sculpture
// Full production: Bitcoin with the whole GPU, and Monero on 12 threads. Together they make the whole sculpture, Bitcoin alone three quarters.
constexpr double kBitcoinFull = 1850, kMoneroFull = 2550;
#define DEG "\xC2\xB0" "C"

std::string format(const char * fmt, double v) {
    char t[160];
    std::snprintf(t, sizeof(t), fmt, v);
    return t;
}
float put(gfx::DrawList & l, const ui::FontRef & f, std::string_view v, float x, float y, float size, Color c, Align a = Align::left) {
    return ui::text(l, f, v, x, y, size, c, a);
}
// PS5LM's plot(): newest on the right, 120 points wide.
void plot(gfx::DrawList & l, const std::vector<float> & v, const Rect & g, Color c, float lo, float hi) {
    const float step = g.w / 119.0f;
    const auto at = [&](float x) { return g.y + g.h - std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f) * g.h; };
    float lx = 0, ly = 0;
    for (size_t age = 0; age < v.size(); ++age) {
        const float x = g.x + g.w - (float) age * step, y = at(v[v.size() - 1 - age]);
        if (age > 0) l.line(lx, ly, x, y, 2.5f, c);
        lx = x;
        ly = y;
    }
    if (!v.empty()) l.circle(g.x + g.w, at(v.back()), 5, c);
}
std::string guesses(double n) {
    return n >= 1e12 ? format("%.2f trillion", n / 1e12) : n >= 1e9 ? format("%.1f billion", n / 1e9) : format("%.0f million", n / 1e6);
}
}  // namespace

static std::string money(double dollars) { return dollars < 0.995 ? format(dollars < 0.01 ? "%.2f\u00a2" : "%.1f\u00a2", dollars * 100) : format("$%.2f", dollars); }
static const Color kLevels[] = { Color::rgb(0x4ad478), Color::rgb(0xffd66e), kRed };       // cheap, in between, dear
static std::string price_text(const struct rate & r) {
    static constexpr const char * kNames[] = { "", "Off-peak ", "Mid-peak ", "On-peak " };
    return kNames[r.level] + format("%.1f\u00a2", r.cents) + (r.until[0] ? std::string(" until ") + r.until : r.level ? "" : " a kWh");
}
static const char * monero_mood(enum monero_mood m) {
    return m == MONERO_CONNECTS ? "Connecting" : m == MONERO_PREPARES ? "Getting ready" : m == MONERO_WORKS ? "Starting" : m == MONERO_BROKEN ? "Not working" : m == MONERO_NOBODY ? "No address" : "Off";
}
void Screen::sample(const struct view & v) {
    const auto push = [](std::vector<float> & h, float x) { h.push_back(x); if (h.size() > 120) h.erase(h.begin()); };
    if (!v.reading) return;
    push(cpu_, (float) v.cpu);
    push(average_, v.soc_average);
    push(hottest_, (float) v.soc);
    push(watts_, v.watts);
    push(guesses_, v.percent > 0 && !v.finished ? (float) (v.mhs / 1000) : 0);
    push(monero_, (float) v.monero_hs);
    push(found_, v.best > best_ ? 1 : 0);       // a new best ticket
    best_ = v.best;
    ++samples_;
}

void Screen::draw(gfx::DrawList & l, const struct view & v, float t) const {
    const ui::Fonts & f = fonts_;
    const bool hot = v.mood == MOOD_HOT;
    const int hottest = std::max(v.cpu, v.soc), limit = v.limit ? v.limit : 92;
    const float dt = std::clamp(t - drawn_, 0.0f, 0.5f);
    const auto ease = [&](float & x, float to, float seconds) { x += (to - x) * std::min(1.0f, dt / seconds); };
    ease(heat_, v.reading ? std::clamp((float) (hottest - 38) / (float) (limit - 38), 0.0f, 1.0f) : 0.0f, 0.8f);
    ease(work_, hot ? (float) v.percent / 100.0f : 0.0f, 0.8f);
    ease(fan_, v.reading && v.fan > 0 ? v.fan : 0.0f, 1.0f);
    flicker_ += dt * (0.09f + 0.48f * work_);
    ease(made_, hot ? (float) (0.75 * std::min(1.0, v.mhs / kBitcoinFull) + 0.25 * std::min(1.0, v.monero_hs / kMoneroFull)) : 0.0f, 1.5f);
    soma_.step(dt, made_, fan_);
    drawn_ = t;

    struct pool_view pool;
    pool_get(&pool);
    if (const int n = news_get(news_, &news_version_); n >= 0) { news_count_ = n; news_next_ = 0; }
    // The news runs only while all is well: anything that needs saying comes first, also who a win goes to.
    const bool news = v.set.news && hot && v.live && !v.won && (news_count_ > 0 || !headline_.text.empty());

    // What is happening, in words.
    put(l, f.semibold, v.won ? "YOU FOUND A BLOCK!" : v.title, kLeft - 3, 126, 60, v.won ? Color::rgb(0xffd66e) : kInk);
    put(l, f.regular, v.won ? "It was sent to the pool. Take a picture, and check your wallet!" : news ? "" : v.detail, kLeft, 174, 27, v.live || v.won ? kInk : kInk2);
    if (news) ticker(l, dt);
    put(l, f.semibold, v.set.rat && !dancer_.missing() ? "Rat Heater" : "Block Heater", kRight, 104, 28, kWarm, Align::right);
    put(l, f.regular, HEATER_VERSION, kRight, 138, 20, kInk3, Align::right);

    // What it takes to count: the GPU passed its check, the pool is there, and how it is going.
    const auto part = [&](int i, enum check state, const std::string & name, const std::string & result, float share) {
        const float w = (kRight - kLeft - 3 * 28) / 4, x = kLeft + (w + 28) * (float) i;
        const Color c = state == CHECK_BAD ? kRed : state == CHECK_RUNNING ? kWarm : kGreen;
        l.rounded_rect({ x, 208, w, 8 }, 4, kHair);
        if (state != CHECK_TODO && share > 0.01f) l.rounded_rect({ x, 208, std::max(8.0f, w * std::min(1.0f, share)), 8 }, 4, c);
        put(l, f.regular, name, x, 246, 20, state == CHECK_TODO ? kInk3 : kInk);
        put(l, f.regular, result, x + w, 246, 20, state == CHECK_BAD ? kRed : kInk2, Align::right);
    };
    const bool broken = v.blocks == CHECK_BAD || v.compare == CHECK_BAD, checked = v.compare == CHECK_OK;
    // Once the check has passed, the cost takes its place, and what Monero earned takes the pool's once that is there.
    if (checked && v.priced) part(0, CHECK_RUNNING, "Electricity so far", "About " + money(v.cost), 1.0f);
    else if (checked) part(0, CHECK_RUNNING, "Running cost", "Add your price in Settings", 0);
    else part(0, broken ? CHECK_BAD : CHECK_RUNNING, "GPU check", broken ? "Wrong answer" : v.blocks == CHECK_OK ? "Math" : "Real blocks", broken ? 1.0f : v.blocks == CHECK_OK ? 0.5f + v.progress / 2 : v.progress / 2);
    if (checked && pool.state == POOL_LIVE)         // the green bar is how much of the cost came back
        part(1, CHECK_OK, "Monero earned", v.earned > 0 ? "About " + money(v.earned) : "Nothing yet", v.cost > 0 ? (float) (v.earned / v.cost) : 0);
    else {
        const bool bad = !pool.nobody && (pool.no_relay || pool.no_name || pool.state == POOL_BAD_ADDRESS || pool.state == POOL_REFUSED);
        part(1, !checked || pool.nobody ? CHECK_TODO : bad ? CHECK_BAD : CHECK_RUNNING, "Pool",
            !checked ? "" : pool.nobody ? "No address yet" : pool.no_relay ? "No relay" : pool.no_name ? "Not found" : pool.state == POOL_CONNECTING ? "Connecting" : pool.state == POOL_REFUSED ? "Refused" : "Bad address", bad ? 1.0f : 0.5f);
    }
    part(2, pool.rejected > pool.accepted ? CHECK_BAD : pool.accepted ? CHECK_OK : CHECK_TODO, "Tickets handed in", pool.accepted || pool.rejected ? format("%.0f accepted", pool.accepted) + (pool.rejected ? format(", %.0f not", pool.rejected) : "") : "", 1.0f);
    const int minutes = v.running / 60;
    part(3, v.running ? v.finished ? CHECK_OK : CHECK_RUNNING : CHECK_TODO, "Heating for", !v.running ? "" : minutes >= 60 ? format("%.0f h ", minutes / 60) + format("%.0f min", minutes % 60) : minutes ? format("%.0f min", minutes) : format("%.0f s", v.running), 1.0f);

    if (v.set.watts != set_.watts && set_.watts) touched_[1] = t;
    if (v.set.fan != set_.fan && set_.fan) touched_[0] = t;
    set_ = v.set;

    // The numbers.
    struct monero_view monero;
    monero_pool_get(&monero);
    const float tw = (kWide - 4 * 20) / 5, first = tw;
    const bool fast = v.mhs >= 1000;
    const struct { const char * name; std::string value, note; } tiles[] = {
        { "Fan", v.reading && v.fan >= 0 ? format("%.0f%%", v.fan * 100) : "-", FAN_NAME(v.set.fan) },
        { "Heat", v.reading && v.watts > 0 ? format("%.0f W", v.watts) : "-", hot && v.held == HELD_HOT ? "Easing off: hot" : hot && v.held == HELD_BLIND ? "No watt reading" : hot && v.held == HELD_FULL ? format("Flat out, of %.0f W", v.set.watts) : format("Target %.0f W", v.set.watts) },
        { "Bitcoin", v.mhs > 0 ? format(fast ? "%.2f" : "%.0f", fast ? v.mhs / 1000 : v.mhs) : "-", v.mhs > 0 ? fast ? "Billion a second" : "Million a second" : v.tried > 0 ? guesses(v.tried) : "Not started" },
        { "Monero", v.monero_hs > 0 ? format("%.0f", v.monero_hs) : "-", v.monero_hs > 0 ? "A second, " + format("%.0f tickets", monero.accepted) : monero_mood(monero.mood) },
        { "Best ticket", v.best > 0 ? format(v.best < 1000 ? "%.1f" : "%.0f", v.best) : "-", v.best > 0 ? "1 in " + guesses(v.best * 4294967296.0) : "None yet" },
    };
    for (int i = 0; i < 5; ++i) {
        const Rect r{ kLeft + (tw + 20) * (float) i, 284, tw, 170 };
        l.rounded_rect(r, 20, kSurface);
        put(l, f.regular, tiles[i].name, r.x + 22, r.y + 42, 22, kInk2);
        put(l, f.semibold, tiles[i].value, r.x + 20, r.y + 102, 50, kInk);
        // The heat shows what the d-pad changes. Both notes light up when their setting changes.
        const bool pad = i == 1, set = i < 2;
        const Color note = set ? mix(kWarm, kInk3, std::clamp((t - touched_[i] - 1.5f) / 0.8f, 0.0f, 1.0f)) : kInk3;
        put(l, f.regular, tiles[i].note, r.x + (pad ? 46 : 22), r.y + 144, 18, note);
        if (pad) for (const float d : { -1.0f, 1.0f }) {
            const float x = r.x + 30, y = r.y + 138;
            const float arrow[] = { x - 5, y + 3 * d, x + 5, y + 3 * d, x, y + 9 * d };
            l.polygon(arrow, 3, note);
        }
    }
    // Sony's own number, and the 16 numbered sensors spread over the chip. The dots are the chart's colours.
    const struct { std::string name; float value; Color dot; } temps[] = {
        { "SCE CPU", (float) v.cpu, kWarm },
        { "Average", v.soc_average, kCool },
        { v.reading && v.soc_id >= 0 ? format("Hottest (%.0f)", v.soc_id) : "Hottest", (float) v.soc, kPink },
    };
    for (int i = 0; i < 3; ++i) {
        const Rect r{ kLeft, 474 + 88 * (float) i, first, 80 };
        l.rounded_rect(r, 20, kSurface);
        l.circle(r.x + 26, r.y + 40, 6, temps[i].dot);
        put(l, f.regular, temps[i].name, r.x + 40, r.y + 47, 20, kInk2);
        put(l, f.semibold, v.reading ? format("%.0f\u00b0", temps[i].value) : "-", r.x + r.w - 18, r.y + 53, 36, temps[i].value >= (float) limit - 3 ? kRed : kInk, Align::right);
    }

    // The three temperatures together.
    const auto chart = [&](const Rect & r, const char * name, const std::vector<float> & a, std::initializer_list<const std::vector<float> *> more, const char * unit, Color color, float least_span) {
        l.rounded_rect(r, 20, kSurface);
        put(l, f.regular, name, r.x + 22, r.y + 42, 22, kInk2);
        if (a.empty()) { put(l, f.regular, "Waiting for readings", r.x + 26, r.y + r.h / 2 + 16, 22, kInk3); return; }
        auto [mn, mx] = std::minmax_element(a.begin(), a.end());
        float least = *mn, most = *mx;
        for (const auto * b : more) for (const float x : *b) { least = std::min(least, x); most = std::max(most, x); }
        const float lo = std::max(0.0f, std::floor((least - 3) / 10) * 10), hi = std::max(lo + least_span, std::ceil((most + 3) / 10) * 10);
        const Rect g{ r.x + 100, r.y + 72, r.w - 134, r.h - 100 };
        for (int k = 0; k < 3; ++k) {
            const float y = g.y + g.h * 0.5f * (float) k;
            l.line(g.x, y, g.x + g.w, y, 1, kHair);
            put(l, f.regular, format("%.0f", hi - (hi - lo) * 0.5f * (float) k) + unit, g.x - 14, y + 7, 19, kInk3, Align::right);
        }
        Color each = kCool;
        for (const auto * b : more) { plot(l, *b, g, each, lo, hi); each = kPink; }
        plot(l, a, g, color, lo, hi);
    };
    const Rect temperature{ kLeft + first + 20, 474, kWide - first - 20, 256 };
    chart(temperature, "Temperature, last 2 minutes", cpu_, { &average_, &hottest_ }, DEG, kWarm, 40);
    put(l, f.regular, format("Eases off at %.0f" DEG, EASE_AT), temperature.x + temperature.w - 24, temperature.y + 42, 19, kInk3, Align::right);

    // Stacks of blocks: a column is three seconds and keeps its samples as it moves left.
    using Stops = float[5][3];
    const auto blocks = [&](const Rect & r, const char * name, const std::vector<float> & values, const char * unit, float hottest_color, const Stops & stops) {
        constexpr int kRows = 16, kColumns = 40, kEach = 3;
        const Rect g{ r.x + 84, r.y + 66, r.w - 108, 140 };
        const float bw = g.w / kColumns, bh = g.h / kRows;
        l.rounded_rect(r, 20, kSurface);
        put(l, f.regular, name, r.x + 22, r.y + 42, 22, kInk2);
        // Zoomed in on what the last two minutes did, in round steps; the colour still follows the real value.
        float least = 1e9f, most = 0, half_span = 0, lo = 0;
        for (const float x : values) if (x > 0) { least = std::min(least, x); most = std::max(most, x); }
        if (most <= 0) least = 0;
        for (const float step : { 5.0f, 10.0f, 20.0f, 40.0f, 80.0f, 160.0f }) {
            half_span = step;
            lo = std::max(0.0f, std::floor((least - 0.5f) / step) * step);
            if (lo + 2 * step >= most) break;
        }
        const float each = 2 * half_span / kRows;
        for (int k = 0; k < 3; ++k) put(l, f.regular, format("%.0f", lo + half_span * (float) (2 - k)) + unit, g.x - 12, g.y + g.h * 0.5f * (float) k + 7, 19, kInk3, Align::right);
        const auto block_color = [&](float h) {
            const float at = std::clamp(h, 0.0f, 1.0f) * 4;
            const int i = std::min(3, (int) at);
            const auto part = [&](int c) { return (unsigned) std::lround(stops[i][c] + (stops[i + 1][c] - stops[i][c]) * (at - (float) i)); };
            return Color::rgb(part(0) << 16 | part(1) << 8 | part(2));
        };
        const int newest = (samples_ - 1) / kEach, oldest = samples_ - (int) values.size();
        for (int c = 0; c < kColumns && samples_ > 0; ++c) {
            float sum = 0;
            int n = 0;
            for (int i = kEach * (newest - c); i < kEach * (newest - c + 1); ++i) {
                if (i < oldest || i < 0 || i >= samples_) continue;
                sum += values[(size_t) (i - oldest)];
                ++n;
            }
            const int lit = n && sum > 0 ? std::clamp((int) std::lround((sum / (float) n - lo) / each), 1, kRows) : 0;
            const float x = g.x + g.w - bw * (float) (c + 1);
            for (int k = 0; k < kRows; ++k)
                l.rounded_rect({ x + 1.5f, g.y + g.h - bh * (float) (k + 1) + 1, bw - 3, bh - 2 }, 1.5f, k < lit ? block_color((lo + each * (float) k) / hottest_color) : kHair.with_alpha(0.35f));
        }
    };
    // Heat: cool blue at 0 W, then violet, red, orange and yellow.
    static const Stops warm = { { 59, 130, 246 }, { 124, 92, 230 }, { 226, 62, 62 }, { 249, 135, 40 }, { 255, 214, 110 } };
    const float third = (kWide - 2 * 20) / 3;
    blocks({ kLeft, 750, third, 230 }, "Heat", watts_, " W", 150, warm);
    struct rate rate;
    if (price_now(&rate)) {
        const std::string text = price_text(rate);
        const float right = kLeft + third - 24, wide = f.regular.font->measure(text, 19);
        l.circle(right - wide - 14, 785, 3.5f, kLevels[std::max(0, rate.level - 1)]);
        put(l, f.regular, text, right, 792, 19, kInk3, Align::right);
    }
    // Zoomed in on what the last two minutes did; idle seconds don't count for the scale and lie on the floor. marks: a dot where one is above 0.
    const auto speed = [&](const Rect & r, const char * name, const std::vector<float> & values, const char * fine, const char * coarse, float least_step, Color c, const char * idle, const std::vector<float> * marks) {
        const Rect g{ r.x + 100, r.y + 72, r.w - 126, r.h - 100 };
        l.rounded_rect(r, 20, kSurface);
        put(l, f.regular, name, r.x + 22, r.y + 42, 22, kInk2);
        float least = 1e9f, most = 0;
        for (const float x : values) if (x > 0) { least = std::min(least, x); most = std::max(most, x); }
        if (most <= 0) { put(l, f.regular, idle, r.x + 26, r.y + r.h / 2 + 16, 22, kInk3); return; }
        float step = 0, lo = 0;
        for (const float s : { 1.0f, 2.0f, 4.0f, 10.0f, 20.0f, 40.0f, 100.0f, 200.0f, 400.0f, 1000.0f }) {
            step = s * least_step;
            lo = std::floor(least / step) * step;
            if (lo + 2 * step >= most) break;
        }
        for (int k = 0; k < 3; ++k) {
            const float y = g.y + g.h * 0.5f * (float) k;
            l.line(g.x, y, g.x + g.w, y, 1, kHair);
            put(l, f.regular, format(step < 2 * least_step ? fine : coarse, lo + step * (float) (2 - k)), g.x - 12, y + 7, 19, kInk3, Align::right);
        }
        plot(l, values, g, c, lo, lo + 2 * step);
        for (size_t i = 0; marks && i < marks->size(); ++i)
            if ((*marks)[i] > 0) l.circle(g.x + g.w - (float) (marks->size() - 1 - i) * g.w / 119.0f, g.y + g.h - std::clamp((values[i] - lo) / (2 * step), 0.0f, 1.0f) * g.h, 5, Color::rgb(0xffd66e));
    };
    const Rect bitcoin{ kLeft + third + 20, 750, third, 230 };
    speed(bitcoin, "Bitcoin a second", guesses_, "%.3f B", "%.2f B", 0.005f, Color::rgb(0x4ad478), "Not started", &found_);
    l.circle(bitcoin.x + bitcoin.w - 132, bitcoin.y + 35, 3.5f, Color::rgb(0xffd66e));
    put(l, f.regular, "Best ticket", bitcoin.x + bitcoin.w - 24, bitcoin.y + 42, 19, kInk3, Align::right);
    speed({ kLeft + 2 * (third + 20), 750, third, 230 }, "Monero a second", monero_, "%.0f", "%.0f", 5, kWarm, monero_mood(monero.mood), nullptr);

    // The sculpture: how much of it there is shows the production.
    if (v.set.rat && !dancer_.missing()) {
        const float red = std::clamp((heat_ - 0.12f) / 0.45f, 0.0f, 1.0f);
        l.glow({ 1632 - 120, 900 - 520 * made_, 240, 60 + 520 * made_ }, 30, 120, Color::rgb(0xff8a3d, 0.06f + 0.24f * red));
        dancer_.pile(l, 1632, 985, soma_);
    } else draw_sculpture(l, { 1632, 865, 40, heat_, std::clamp((float) (hottest - 84) / 11.0f, 0.0f, 1.0f) * heat_, work_, flicker_, soma_ });

    l.ring(kLeft + 13, 1026, 12, 2.5f, kInk2);
    put(l, f.regular, "Close", kLeft + 38, 1034, 24, kInk2);
    for (int i = 0; i < 3; ++i) l.line(kLeft + 142, 1019 + 7 * (float) i, kLeft + 164, 1019 + 7 * (float) i, 2.5f, kInk2);      // the Options button
    put(l, f.regular, "Settings", kLeft + 178, 1034, 24, kInk2);
    if (v.wrong || pool.needed > 0)
        put(l, f.regular, (v.wrong ? format("%.0f WRONG results. ", v.wrong) : "") + (v.live && !v.wrong ? format("Playing for block %.0f", pool.height / 1000) + format(",%03.0f", pool.height % 1000) + "     " : "") +
            (pool.needed > 0 ? "Wins a block at " + guesses(pool.needed) : ""), kLeft + kWide, 1034, 21, v.wrong ? kRed : kInk3, Align::right);
}

constexpr float kFade = 0.9f;
void Screen::turn_news(int by) {
    if (news_count_ <= 0 || !set_.news) return;
    // news_next_ is one past the headline on the screen, and 0 when a new list has just come in.
    const int at = news_next_ > 0 ? news_next_ - 1 + by : by > 0 ? 0 : -1;
    news_next_ = (at % news_count_ + news_count_) % news_count_;
    const struct headline & h = news_[news_next_++];
    headline_ = { h.source, h.text };
    shown_ = kFade;     // there at once, without fading in
}
// One headline at a time: it fades in, stays long enough to read, and makes room for the next.
void Screen::ticker(gfx::DrawList & l, float dt) const {
    const ui::Fonts & f = fonts_;
    const float stay = 6 + 0.05f * (float) headline_.text.size();       // longer ones stay longer
    shown_ += dt;
    if (headline_.text.empty() || shown_ > stay + 2 * kFade) {
        if (news_count_ <= 0) { headline_ = {}; return; }
        const struct headline & h = news_[news_next_++ % news_count_];
        headline_ = { h.source, h.text };
        shown_ = 0;
    }
    const float x = std::clamp(std::min(shown_, stay + 2 * kFade - shown_) / kFade, 0.0f, 1.0f), seen = x * x * (3 - 2 * x);
    const float w = put(l, f.semibold, headline_.source, kLeft, 173, 21, kWarm.with_alpha(seen)), room = kRight - kLeft - w - 14;
    const float wide = f.regular.font->measure(headline_.text, 27);
    put(l, f.regular, headline_.text, kLeft + w + 14, 174, wide > room ? 27 * room / wide : 27, kInk.with_alpha(seen));      // a very long one gets smaller
}

bool Screen::init(const std::string & fonts, const std::string & rat) {
    dancer_.file = rat;
    const auto load = [&](const char * name, gfx::Font & font, ui::FontRef & ref) {
        std::string data;
        if (!hui::save::read_file(fonts + "/" + name, &data) || !font.load(data)) return false;
        ref.font = &font;
        ref.texture = renderer.batch().create_font_texture(font);
        return true;
    };
    return renderer.init() && load("manrope-500.huifont", regular_, fonts_.regular) && load("manrope-600.huifont", semibold_, fonts_.semibold);
}

// An address, typed on a grid. It contains a checksum, so a typing mistake shows.
void Screen::draw_typing(gfx::DrawList & l, const Menu & menu) const {
    const ui::Fonts & f = fonts_;
    const bool monero = menu.page == PAGE_MONERO, relay = menu.page == PAGE_RELAY;
    const Keyboard keys = keyboard(menu.page);
    const Rect r{ 420, 90, 1080, monero ? 900.0f : relay ? 616.0f : 780.0f };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, relay ? "The relay's address" : monero ? "Monero address" : "Bitcoin address", r.x + 48, r.y + 78, 40, kInk);
    put(l, f.regular, relay ? "A computer on your home network. Delete it all if you have none" : monero ? "Your receiving address, from your wallet app. Never the secret words" : "Your receiving address, from your wallet app. It starts with bc1. Never the secret words", r.x + 48, r.y + 116, 22, kInk3);
    const Rect box{ r.x + 48, r.y + 144, r.w - 96, monero ? 210.0f : 136.0f };
    l.rounded_rect(box, 16, kBase);
    const std::string text = menu.text;
    // Groups of four, as wallets show them. Every character gets the same room.
    float x = box.x + 28, y = box.y + (monero ? 46 : 54);
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i && i % 32 == 0) { x = box.x + 28; y += monero ? 46 : 50; }
        if (i == text.size()) { l.rounded_rect({ x, y - 26, 3, 32 }, 1, kWarm); break; }
        put(l, f.semibold, text.substr(i, 1), x + 11, y, 32, !monero && !relay && i < 3 ? kInk3 : kInk, Align::center);
        x += !relay && i % 4 == 3 ? 38 : 25;
    }
    const bool good = address_fine(menu.page, menu.text), begins = !monero || text.empty() || text[0] == '4' || text[0] == '8';
    const int left = (monero ? 95 : 42) - (int) text.size();
    const float top = box.y + box.h;
    put(l, f.regular, menu.failed ? "This address is valid, but it could not be saved" : relay ? text.empty() ? "No relay" : good ? "This address is valid" : "It looks like 192.168.1.20" : good ? "This address is valid" : !begins ? "A Monero address starts with 4 or 8"
        : left > 0 ? format(left == 1 ? "%.0f more character for most addresses" : "%.0f more characters for most addresses", left)
        : "Not valid yet: compare it with your wallet, group by group", r.x + 48, top + 42, 23, good && !menu.failed ? (relay && text.empty() ? kInk3 : kGreen) : left > 0 && begins && !menu.failed ? kInk3 : kRed);
    const float kw = (r.w - 96 + 8) / (float) keys.wide, kh = monero ? 78 : 82;
    for (int i = 0; i < keys.many; ++i) {
        const Rect k{ r.x + 48 + kw * (float) (i % keys.wide), top + 72 + kh * (float) (i / keys.wide), kw - 8, kh - 8 };
        const bool on = menu.key == i;
        l.rounded_rect(k, 14, on ? kWarm : Color::rgb(0x2a2d31));
        put(l, f.semibold, std::string(1, keys.keys[i]), k.x + k.w / 2, k.y + k.h / 2 + 12, 34, on ? kBase : kInk, Align::center);
    }
    const float by = r.y + r.h - 40, bx = r.x + 48;
    l.line(bx + 3, by - 16, bx + 19, by, 2.5f, kInk2);
    l.line(bx + 19, by - 16, bx + 3, by, 2.5f, kInk2);
    put(l, f.regular, "Type", bx + 32, by, 22, kInk2);
    for (const auto & [ax, ay, ex, ey] : { std::array{ 0, 0, 17, 0 }, std::array{ 17, 0, 17, 17 }, std::array{ 17, 17, 0, 17 }, std::array{ 0, 17, 0, 0 } })
        l.line(bx + 128 + (float) ax, by - 17 + (float) ay, bx + 128 + (float) ex, by - 17 + (float) ey, 2.5f, kInk2);
    put(l, f.regular, "Delete", bx + 158, by, 22, kInk2);
    for (int i = 0; i < 3; ++i) l.line(bx + 276, by - 15 + 7 * (float) i, bx + 296, by - 15 + 7 * (float) i, 2.5f, good ? kGreen : kInk3);
    put(l, f.regular, "Save", bx + 310, by, 22, good ? kGreen : kInk3);
    l.ring(r.x + r.w - 142, by - 7, 11, 2.5f, kInk2);
    put(l, f.regular, "Cancel", r.x + r.w - 48, by, 22, kInk2, Align::right);
}

// What electricity costs: nothing entered, one price, or up to three with their hours.
void Screen::draw_prices(gfx::DrawList & l, const Menu & menu) const {
    const ui::Fonts & f = fonts_;
    const struct prices & p = menu.prices;
    const bool hours = p.plan == PRICE_HOURS;
    const Rect r{ 360, 90, 1200, 900 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Electricity price", r.x + 48, r.y + 78, 40, kInk);
    put(l, f.regular, "Only for the cost on the front page. It never changes the heat", r.x + 48, r.y + 116, 22, kInk3);
    const auto line = [&](int i, float y, const char * name, const std::string & note, const std::string & shown, const Color * dot) {
        const bool on = menu.line == i;
        const Rect b{ r.x + 28, y, r.w - 56, 84 };
        if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
        if (dot) l.circle(b.x + 32, b.y + 42, 8, *dot);
        const float w = put(l, f.semibold, name, b.x + (dot ? 56 : 24), b.y + 52, 28, on ? kInk : kInk2);
        put(l, f.regular, note, b.x + (dot ? 56 : 24) + w + 22, b.y + 51, 21, kInk3);
        put(l, f.semibold, shown, b.x + b.w - 52, b.y + 54, 32, on ? kWarm : kInk2, Align::right);
        if (on) for (const float d : { -1.0f, 1.0f }) {         // left and right change it
            const float x = d > 0 ? b.x + b.w - 32 : b.x + b.w - 72 - f.semibold.font->measure(shown, 32), my = b.y + 42;
            const float arrow[] = { x, my - 7, x, my + 7, x + 8 * d, my };
            l.polygon(arrow, 3, kWarm);
        }
    };
    struct rate server;
    const bool told = rate_get(&server);
    line(0, r.y + 146, "Price", p.plan == PRICE_NONE ? told ? "Your home computer's price counts" : "No cost is shown" : "", p.plan == PRICE_NONE ? "Not set" : hours ? "By the hour" : "The same all day", nullptr);
    if (p.plan == PRICE_ONE) line(1, r.y + 236, "A kWh costs", "With delivery and tax, as on your bill", format("%.1f\u00a2", p.tenths[0] / 10.0), nullptr);
    if (hours) {
        static constexpr const char * kNames[] = { "Off-peak", "Mid-peak", "On-peak" };
        for (int i = 0; i < 3; ++i) line(1 + i, r.y + 236 + 86 * (float) i, kNames[i], i ? "" : "A kWh with delivery and tax, as on your bill", format("%.1f\u00a2", p.tenths[i] / 10.0), &kLevels[i]);
        for (int w = 0; w < 2; ++w) {
            const bool on = menu.line == 4 + w;
            const Rect b{ r.x + 28, r.y + 500 + 150 * (float) w, r.w - 56, 142 };
            if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
            put(l, f.semibold, w ? "Weekend" : "Monday to Friday", b.x + 24, b.y + 36, 24, on ? kInk : kInk2);
            const auto clock = [](int h) { return format("%.0f", h % 12 ? h % 12 : 12) + (h % 24 < 12 ? " AM" : " PM"); };
            if (on) put(l, f.semibold, clock(menu.hour) + " to " + clock(menu.hour + 1) + ": " + kNames[p.week[w][menu.hour] - '1'], b.x + b.w - 24, b.y + 36, 24, kWarm, Align::right);
            const float cell = (b.w - 48) / 24;
            for (int h = 0; h < 24; ++h) {      // the dearer, the taller: not by colour alone
                const int level = p.week[w][h] - '0';
                const float x = b.x + 24 + cell * (float) h, tall = 16 * (float) level, base = b.y + 104;
                if (on && h == menu.hour) l.rounded_rect({ x, base - 54, cell, 60 }, 8, Color::rgb(0x4a4e55));
                l.rounded_rect({ x + 4, base - tall, cell - 8, tall }, 4, kLevels[level - 1]);
                if (h % 6 == 0) put(l, f.regular, clock(h), x + 4, base + 27, 17, kInk3);
            }
        }
    }
    struct rate rate;
    int day, hour;
    local_clock(&day, &hour);
    static constexpr const char * kDays[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    const std::string now = hours && prices_at(&p, day, hour, &rate) ? std::string("Now, ") + kDays[day] + format(" %.0f", hour % 12 ? hour % 12 : 12) + (hour < 12 ? " AM: " : " PM: ") + price_text(rate) : "";
    put(l, f.regular, menu.line >= 4 ? "Left and right choose the hour, X changes it" : !now.empty() ? now : "Left and right to change", r.x + 48, r.y + r.h - 40, 21, kInk3);
    l.ring(r.x + r.w - 124, r.y + r.h - 47, 11, 2.5f, kInk2);
    put(l, f.regular, "Done", r.x + r.w - 48, r.y + r.h - 40, 22, kInk2, Align::right);
}

// Who made it, and a code to scan for a tip. Nothing in the app is ever mined for this address.
void Screen::draw_credits(gfx::DrawList & l) const {
    const ui::Fonts & f = fonts_;
    const Rect r{ 390, 170, 1140, 740 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Block Heater " HEATER_VERSION, r.x + 48, r.y + 78, 40, kInk);
    put(l, f.regular, "A games console that heats the room. Free software, GPL-3.0", r.x + 48, r.y + 116, 22, kInk3);
    static constexpr const char * kThanks[][2] = {
        { "PS5LM", "the way onto the GPU, display, fonts" }, { "PS5_Vulkan, PS5_Mesa", "graphics driver" }, { "ps5-opengl, ps5-homebrew-ui", "drawing" },
        { "ps5-payload-dev", "the SDK" }, { "fan_target by drakmor", "the fan" }, { "RandomX by tevador", "Monero's math" },
        { "Public Pool, HashVault", "the pools" }, { "Claude Code", "wrote it with the maker" } };
    put(l, f.semibold, "Thanks to", r.x + 48, r.y + 190, 26, kWarm);
    float y = r.y + 232;
    for (const auto & who : kThanks) { put(l, f.regular, who[0], r.x + 48, y, 23, kInk); put(l, f.regular, who[1], r.x + 48, y + 25, 18, kInk3); y += 57; }
    constexpr float kDot = 10, kCode = kDot * TIP_SIZE, kQuiet = 4 * kDot;      // the white edge is part of the code
    const Rect q{ r.x + r.w - 48 - kCode - 2 * kQuiet, r.y + 168, kCode + 2 * kQuiet, kCode + 2 * kQuiet };
    l.rounded_rect(q, 16, Color::rgb(0xffffff));
    for (int row = 0; row < TIP_SIZE; ++row) for (int i = 0, n; i < TIP_SIZE; i += n) {         // a run of black dots is one bar
        for (n = 1; i + n < TIP_SIZE && tip_code[row][i + n] == tip_code[row][i]; ++n) {}
        if (tip_code[row][i] == '#') l.rounded_rect({ q.x + kQuiet + kDot * (float) i, q.y + kQuiet + kDot * (float) row, kDot * (float) n, kDot }, 0, Color::rgb(0x000000));
    }
    const float mid = q.x + q.w / 2;
    put(l, f.semibold, "Tip the maker", mid, q.y + q.h + 46, 28, kInk, Align::center);
    put(l, f.regular, "In Bitcoin, only if you feel like it", mid, q.y + q.h + 78, 20, kInk3, Align::center);
    const std::string all = TIP_ADDRESS;
    put(l, f.regular, all.substr(0, all.size() / 2), mid, q.y + q.h + 110, 18, kInk2, Align::center);
    put(l, f.regular, all.substr(all.size() / 2), mid, q.y + q.h + 134, 18, kInk2, Align::center);
    l.ring(r.x + r.w - 124, r.y + 63, 11, 2.5f, kInk2);
    put(l, f.regular, "Back", r.x + r.w - 48, r.y + 70, 22, kInk2, Align::right);
}

// Straight to the pools, or through a relay.
void Screen::draw_connection(gfx::DrawList & l, const Menu & menu) const {
    const ui::Fonts & f = fonts_;
    const bool relay = menu.connection.relay, none = !menu.connection.address[0];
    const Rect r{ 420, 250, 1080, 580 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Connection", r.x + 48, r.y + 78, 40, kInk);
    put(l, f.regular, "How Block Heater reaches the two mining pools", r.x + 48, r.y + 116, 22, kInk3);
    const std::string values[] = { relay ? "Through a relay" : "Direct", none ? "Not set" : menu.connection.address };
    const char * names[] = { "Pools", "Relay's address" };
    const char * notes[] = { relay ? "For a PS5 that stays offline: a computer at home passes it on" : "Needs a PS5 that is online. Block Sony's updates first",
        relay && none ? "Needed for this: press X to enter it" : "Optional for Direct. It can also send headlines" };
    for (int i = 0; i < 2; ++i) {
        const bool on = menu.line == i;
        const Rect b{ r.x + 28, r.y + 150 + 112 * (float) i, r.w - 56, 104 };
        if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
        put(l, f.semibold, names[i], b.x + 24, b.y + 46, 28, on ? kInk : kInk2);
        put(l, f.regular, notes[i], b.x + 24, b.y + 80, 21, i && relay && none ? kRed : kInk3);
        put(l, f.semibold, values[i], b.x + b.w - 52, b.y + 50, 30, on ? kWarm : kInk2, Align::right);
        if (!on) continue;
        const float mid = b.y + 40, right = b.x + b.w - 32, left = b.x + b.w - 72 - f.semibold.font->measure(values[i], 30);
        const float ahead[] = { right, mid - 7, right, mid + 7, right + 8, mid }, back[] = { left, mid - 7, left, mid + 7, left - 8, mid };
        l.polygon(ahead, 3, kWarm);
        if (i == 0) l.polygon(back, 3, kWarm);
    }
    put(l, f.regular, relay ? "The README explains how to set up a relay." : "The direct way isn't encrypted: others on the line can see that you mine, and for which address.", r.x + 48, r.y + 424, 21, kInk3);
    put(l, f.regular, relay ? "" : "For Bitcoin, work that wouldn't pay you is always refused.", r.x + 48, r.y + 454, 21, kInk3);
    put(l, f.regular, menu.failed ? "It could not be saved" : menu.line ? "Press X to change the address" : "Left and right to change", r.x + 48, r.y + r.h - 40, 21, menu.failed ? kRed : kInk3);
    l.ring(r.x + r.w - 124, r.y + r.h - 47, 11, 2.5f, kInk2);
    put(l, f.regular, "Done", r.x + r.w - 48, r.y + r.h - 40, 22, kInk2, Align::right);
}

// Once, when the app is opened for the first time. It heats behind this.
void Screen::draw_welcome(gfx::DrawList & l, const Menu & menu) const {
    const ui::Fonts & f = fonts_;
    const Rect r{ 400, 130, 1120, 820 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Welcome to Block Heater", r.x + 56, r.y + 92, 46, kInk);
    put(l, f.regular, "Your PS5 is now a small heater", r.x + 56, r.y + 134, 24, kInk3);
    const struct { const char * title; std::string lines[2]; } parts[] = {
        { "You choose the heat", { format("It starts by itself and aims for %.0f W. Up and down change that.", menu.set.watts), "The fan is under Settings: a bit of noise for a cooler chip." } },
        { "Hot is normal", { format("It eases off at %.0f" DEG ", and stops by itself if that isn't enough.", EASE_AT), "Give the PS5 plenty of air, and close this before you play." } },
        { "It mines for you, or for nobody", { "Without your address it only heats. Add one under Settings: Bitcoin, Monero or both.", "Only the receiving address. Never type a wallet's secret words anywhere." } },
        { "Don't expect to get rich", { "Monero brings a few cents a day: look up your address on hashvault.pro.", "Bitcoin is a lottery ticket. Electricity costs more than both bring in." } },
    };
    float y = r.y + 200;
    for (const auto & p : parts) {
        l.circle(r.x + 66, y - 9, 7, kWarm);
        put(l, f.semibold, p.title, r.x + 92, y, 27, kInk);
        put(l, f.regular, p.lines[0], r.x + 92, y + 36, 22, kInk2);
        put(l, f.regular, p.lines[1], r.x + 92, y + 66, 22, kInk2);
        y += 130;
    }
    const float by = r.y + r.h - 48, bx = r.x + 56;
    l.line(bx + 3, by - 16, bx + 19, by, 2.5f, kWarm);
    l.line(bx + 19, by - 16, bx + 3, by, 2.5f, kWarm);
    put(l, f.semibold, "Open the settings", bx + 34, by, 24, kWarm);
    const float w = f.regular.font->measure("Just heat", 24);
    l.ring(r.x + r.w - 56 - w - 24, by - 8, 11, 2.5f, kInk2);
    put(l, f.regular, "Just heat", r.x + r.w - 56, by, 24, kInk2, Align::right);
}

void Screen::draw_menu(gfx::DrawList & l, const Menu & menu) const {
    const ui::Fonts & f = fonts_;
    l.rounded_rect({ 0, 0, 1920, 1080 }, 0, Color::rgb(0x000000, 0.72f));
    if (menu.page == PAGE_WELCOME) return draw_welcome(l, menu);
    if (menu.page == PAGE_CONNECTION) return draw_connection(l, menu);
    if (menu.page == PAGE_BITCOIN || menu.page == PAGE_MONERO || menu.page == PAGE_RELAY) return draw_typing(l, menu);
    if (menu.page == PAGE_PRICE) return draw_prices(l, menu);
    if (menu.page == PAGE_CREDITS) return draw_credits(l);
    const Rect r{ 480, 36, 960, 1008 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Settings", r.x + 48, r.y + 70, 40, kInk);

    struct monero_view monero;
    struct pool_view pool;
    struct prices prices;
    char bitcoin_address[100], monero_used[128];
    monero_pool_get(&monero);
    pool_get(&pool);
    prices_get(&prices);
    pool_address(bitcoin_address);
    monero_address(monero_used);
    const auto shortened = [](const std::string & a) { return a.empty() ? "Not set" : a.size() > 20 ? a.substr(0, 8) + " ... " + a.substr(a.size() - 6) : a; };
    struct rate rate;
    const bool own = prices.plan != PRICE_NONE, known = price_now(&rate);

    float y = r.y + 96;
    const auto box = [&](int row, float h, const char * name, const std::string & note) {
        const bool on = menu.row == row;
        const Rect b{ r.x + 28, y, r.w - 56, h };
        y += h + 3;
        if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
        put(l, f.semibold, name, b.x + 24, b.y + (note.empty() ? 45 : 37), 27, on ? kInk : kInk2);
        put(l, f.regular, note, b.x + 24, b.y + 67, 20, kInk3);
        return b;
    };
    const auto slider = [&](int row, const char * name, const std::string & note, int value, int least, int most, const std::string & shown) {
        const bool on = menu.row == row;
        const Rect b = box(row, 114, name, note);
        put(l, f.semibold, shown, b.x + b.w - 24, b.y + 47, 36, on ? kWarm : kInk2, Align::right);
        const float x = b.x + 24, w = b.w - 48, at = w * (float) (value - least) / (float) (most - least);
        l.rounded_rect({ x, b.y + 89, w, 8 }, 4, kHair);
        l.rounded_rect({ x, b.y + 89, std::max(8.0f, at), 8 }, 4, on ? kWarm : kInk3);
        l.circle(x + at, b.y + 93, on ? 12 : 9, on ? kInk : kInk2);
    };
    const auto toggle = [&](int row, const char * name, const std::string & note, bool yes) {
        const bool on = menu.row == row;
        const Rect b = box(row, 84, name, note);
        const Rect s{ b.x + b.w - 24 - 84, b.y + 20, 84, 44 };
        l.rounded_rect(s, 22, yes ? (on ? kWarm : kInk3) : kHair);
        l.circle(yes ? s.x + s.w - 22 : s.x + 22, s.y + 22, 17, kInk);
        put(l, f.semibold, yes ? "On" : "Off", s.x - 18, b.y + 52, 28, on ? kWarm : kInk2, Align::right);
    };
    const auto opens = [&](int row, const char * name, const std::string & note, const std::string & shown) {       // a page of its own
        const bool on = menu.row == row;
        const Rect b = box(row, note.empty() ? 70 : 84, name, note);
        const float x = b.x + b.w - 36, my = b.y + b.h / 2;
        l.line(x, my - 9, x + 10, my, 2.5f, on ? kWarm : kInk2);
        l.line(x + 10, my, x, my + 9, 2.5f, on ? kWarm : kInk2);
        put(l, f.semibold, shown, x - 18, my + 10, 27, on ? kWarm : kInk2, Align::right);
    };
    slider(ROW_HEAT, "Heat", "What the main chip may use. It mines as much as fits", menu.set.watts, WATTS_MIN, WATTS_MAX, format("%.0f W", menu.set.watts));
    slider(ROW_FAN, "Fan zealousness", FAN_PERCENT(menu.set.fan) ? format("Keeps the fan near %.0f%%, or faster when the chip is hot", FAN_PERCENT(menu.set.fan)) : std::string("As quiet as the PS5 allows, until the chip is hot"), menu.set.fan, 1, FAN_LEVELS, FAN_NAME(menu.set.fan));
    opens(ROW_BITCOIN, "Bitcoin address", pool.nobody ? "No Bitcoin for you until you enter one" : pool.state == POOL_LIVE ? "Working. Look yourself up on web.public-pool.io" : "Where a win is paid to", shortened(bitcoin_address));
    opens(ROW_MONERO_ADDRESS, "Monero address", monero.mood == MONERO_NOBODY ? "No Monero until you enter one" : monero.mood == MONERO_WORKS ? "Working. Look yourself up on hashvault.pro" : "Where the pool pays you", shortened(monero_used));
    toggle(ROW_MONERO, "Mine Monero", monero.mood == MONERO_NOBODY ? "Needs your Monero address first" : "On the processor, while the GPU mines Bitcoin", menu.set.monero);
    struct connection way;
    connection_get(&way);
    opens(ROW_CONNECTION, "Connection", pool.no_relay ? "The relay needs its address" : pool.no_name ? "The pool wasn't found. Is the PS5 online?" : "How the pools are reached", way.relay ? "Through a relay" : "Direct");
    opens(ROW_PRICE, "Electricity price", own ? "For the cost on the front page" : known ? "Told by your home computer" : "Enter it to see what the heat costs", !own && !known ? "Not set" : known ? format("%.1f\u00a2", rate.cents) : "0\u00a2");
    toggle(ROW_NEWS, "Headlines", news_count_ > 0 || !menu.set.news ? "News under the title, left and right to turn" : "None yet: a computer at home can send them", menu.set.news);
    opens(ROW_CREDITS, "Credits and tips", "", "");
    const bool page = menu.row == ROW_BITCOIN || menu.row == ROW_MONERO_ADDRESS || menu.row == ROW_CONNECTION || menu.row == ROW_PRICE || menu.row == ROW_CREDITS;
    put(l, f.regular, page ? "Press X to open" : "Up and down to choose, left and right to change", r.x + 48, r.y + r.h - 32, 21, kInk3);
    l.ring(r.x + r.w - 124, r.y + r.h - 39, 11, 2.5f, kInk2);
    put(l, f.regular, "Done", r.x + r.w - 48, r.y + r.h - 32, 22, kInk2, Align::right);
}

void Screen::render(const struct view & v, float t, const Menu & menu) {
    gfx::BackdropSpec back;
    back.mode = gfx::BackdropMode::gradient;
    back.colors[0] = kBase;
    back.colors[1] = back.colors[2] = kBase;
    list_.clear();
    if (v.set.rat) dancer_.step(renderer, std::clamp(t - drawn_, 0.0f, 0.1f) * (0.45f + 0.75f * made_));       // the more it makes, the faster it dances
    draw(list_, v, t);
    if (menu.open) draw_menu(list_, menu);
    renderer.begin();
    renderer.backdrop(back);
    renderer.draw(list_);
}
