// The TV screen of BlockHeater: one page over the miner's numbers. It is made of PS5LM's parts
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
    char t[64];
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
    soma_.step(dt, made_);
    steam_ += dt * (0.10f + 0.95f * fan_);
    drawn_ = t;

    struct pool_view pool;
    pool_get(&pool);
    if (const int n = news_get(news_, &news_version_); n >= 0) { news_count_ = n; news_next_ = 0; }
    // The news runs only while all is well: anything that needs saying comes first, also who a win goes to.
    const bool news = hot && v.live && !v.won && (news_count_ > 0 || !headline_.text.empty());

    // What is happening, in words.
    put(l, f.semibold, v.won ? "YOU FOUND A BLOCK!" : v.title, kLeft - 3, 126, 60, v.won ? Color::rgb(0xffd66e) : kInk);
    put(l, f.regular, v.won ? "It was sent to the pool. Take a picture, and check your wallet!" : news ? "" : v.detail, kLeft, 174, 27, v.live || v.won ? kInk : kInk2);
    if (news) ticker(l, dt);
    put(l, f.semibold, v.set.rat && !dancer_.missing() ? "RatHeater" : "BlockHeater", kRight, 104, 28, kWarm, Align::right);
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
    const bool fine = checked && pool.state == POOL_LIVE && v.cost > 0;
    if (fine) {     // the first two have nothing more to say: the money takes their place. The green bar is how much of the cost came back.
        part(0, CHECK_RUNNING, "Electricity so far", "About " + money(v.cost), 1.0f);
        part(1, CHECK_OK, "Monero earned", v.earned > 0 ? "About " + money(v.earned) : "Nothing yet", (float) (v.earned / v.cost));
    } else {
        part(0, broken ? CHECK_BAD : checked ? CHECK_OK : CHECK_RUNNING, "GPU check", broken ? "Wrong answer" : checked ? "Passed" : v.blocks == CHECK_OK ? "Math" : "Real blocks",
            broken || checked ? 1.0f : v.blocks == CHECK_OK ? 0.5f + v.progress / 2 : v.progress / 2);
        const bool bad = !pool.nobody && (pool.no_relay || pool.state == POOL_BAD_ADDRESS || pool.state == POOL_REFUSED);
        part(1, !checked || pool.nobody ? CHECK_TODO : bad ? CHECK_BAD : pool.state == POOL_LIVE ? CHECK_OK : CHECK_RUNNING, "Pool",
            !checked ? "" : pool.nobody ? "No address yet" : pool.no_relay ? "No relay" : pool.state == POOL_LIVE ? "Connected" : pool.state == POOL_CONNECTING ? "Connecting" : pool.state == POOL_REFUSED ? "Refused" : "Bad address",
            pool.state == POOL_LIVE || bad ? 1.0f : 0.5f);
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
    if (rate_get(&rate)) {
        static constexpr const char * kNames[] = { "Off-peak", "Mid-peak", "On-peak" };
        const std::string text = std::string(kNames[rate.level - 1]) + format(" %.1f\u00a2", rate.cents) + " until " + rate.until;
        const float right = kLeft + third - 24, wide = f.regular.font->measure(text, 19);
        l.circle(right - wide - 14, 785, 3.5f, rate.level == 1 ? Color::rgb(0x4ad478) : rate.level == 2 ? Color::rgb(0xffd66e) : kRed);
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
    } else draw_sculpture(l, { 1632, 865, 40, heat_, std::clamp((float) (hottest - 84) / 11.0f, 0.0f, 1.0f) * heat_, work_, fan_, flicker_, steam_, soma_ });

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
    if (news_count_ <= 0) return;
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

// The Bitcoin address, typed on a grid. Its last six characters are a checksum, so a typing mistake shows.
void Screen::draw_typing(gfx::DrawList & l, const Menu & menu) const {
    const ui::Fonts & f = fonts_;
    const Rect r{ 420, 150, 1080, 780 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Bitcoin address", r.x + 48, r.y + 78, 40, kInk);
    put(l, f.regular, "Your receiving address, from your wallet app. It starts with bc1", r.x + 48, r.y + 116, 22, kInk3);
    const Rect box{ r.x + 48, r.y + 144, r.w - 96, 136 };
    l.rounded_rect(box, 16, kBase);
    const std::string text = menu.text;
    // Groups of four, as wallets show them. Every character gets the same room.
    float x = box.x + 28, y = box.y + 54;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == 32) { x = box.x + 28; y += 50; }
        if (i == text.size()) { l.rounded_rect({ x, y - 26, 3, 32 }, 1, kWarm); break; }
        put(l, f.semibold, text.substr(i, 1), x + 11, y, 32, i < 3 ? kInk3 : kInk, Align::center);
        x += i % 4 == 3 ? 38 : 25;
    }
    uint8_t script[40];
    const bool good = address_script(menu.text, script) > 0;
    const int left = 42 - (int) text.size();
    put(l, f.regular, good ? "This address is valid" : left > 0 ? format(left == 1 ? "%.0f more character for most addresses" : "%.0f more characters for most addresses", left)
        : "Not valid yet: compare it with your wallet, group by group", r.x + 48, r.y + 322, 23, good ? kGreen : left > 0 ? kInk3 : kRed);
    for (int i = 0; i < 32; ++i) {
        const Rect k{ r.x + 48 + 124 * (float) (i % 8), r.y + 352 + 82 * (float) (i / 8), 116, 74 };
        const bool on = menu.key == i;
        l.rounded_rect(k, 14, on ? kWarm : Color::rgb(0x2a2d31));
        put(l, f.semibold, std::string(1, ADDRESS_KEYS[i]), k.x + k.w / 2, k.y + 50, 34, on ? kBase : kInk, Align::center);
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

// Who made it, and a code to scan for a tip. Nothing in the app is ever mined for this address.
void Screen::draw_credits(gfx::DrawList & l) const {
    const ui::Fonts & f = fonts_;
    const Rect r{ 390, 170, 1140, 740 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "BlockHeater " HEATER_VERSION, r.x + 48, r.y + 78, 40, kInk);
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

void Screen::draw_menu(gfx::DrawList & l, const Menu & menu) const {
    struct monero_view monero;
    monero_pool_get(&monero);
    const ui::Fonts & f = fonts_;
    l.rounded_rect({ 0, 0, 1920, 1080 }, 0, Color::rgb(0x000000, 0.72f));
    if (menu.typing) return draw_typing(l, menu);
    if (menu.credits) return draw_credits(l);
    const Rect r{ 480, 80, 960, 920 };
    l.rounded_rect(r, 28, Color::rgb(0x1d1f22));
    put(l, f.semibold, "Settings", r.x + 48, r.y + 78, 40, kInk);
    const struct { const char * name; std::string note; int value, least, most; std::string shown; } rows[] = {
        { "Heat", "What the main chip may use. It mines as much as fits", menu.set.watts, WATTS_MIN, WATTS_MAX, format("%.0f W", menu.set.watts) },
        { "Fan zealousness", (FAN_PERCENT(menu.set.fan) ? format("Keeps the fan near %.0f%%, or faster when the chip is hot", FAN_PERCENT(menu.set.fan)) : std::string("As quiet as the PS5 allows, until the chip is hot")), menu.set.fan, 1, FAN_LEVELS, FAN_NAME(menu.set.fan) },
    };
    for (int i = 0; i < 2; ++i) {
        const auto & o = rows[i];
        const bool on = menu.row == i;
        const Rect b{ r.x + 28, r.y + 116 + 176 * (float) i, r.w - 56, 160 };
        if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
        put(l, f.semibold, o.name, b.x + 24, b.y + 48, 28, on ? kInk : kInk2);
        put(l, f.regular, o.note, b.x + 24, b.y + 82, 21, kInk3);
        put(l, f.semibold, o.shown, b.x + b.w - 24, b.y + 56, 40, on ? kWarm : kInk2, Align::right);
        const float x = b.x + 24, w = b.w - 48, y = b.y + 118, all = (float) (o.most - o.least);
        l.rounded_rect({ x, y, w, 8 }, 4, kHair);
        l.rounded_rect({ x, y, std::max(8.0f, w * (float) (o.value - o.least) / all), 8 }, 4, on ? kWarm : kInk3);
        l.circle(x + w * (float) (o.value - o.least) / all, y + 4, on ? 12 : 9, on ? kInk : kInk2);
    }
    {
        const bool on = menu.row == 2, yes = menu.set.monero;
        const Rect b{ r.x + 28, r.y + 116 + 176 * 2, r.w - 56, 112 };
        if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
        put(l, f.semibold, "Monero", b.x + 24, b.y + 48, 28, on ? kInk : kInk2);
        put(l, f.regular, monero.mood == MONERO_NOBODY ? "Needs your address in monero.txt. The README explains it" : "Mines on the processor while the GPU mines Bitcoin", b.x + 24, b.y + 82, 21, kInk3);
        const Rect s{ b.x + b.w - 24 - 84, b.y + 34, 84, 44 };
        l.rounded_rect(s, 22, yes ? (on ? kWarm : kInk3) : kHair);
        l.circle(yes ? s.x + s.w - 22 : s.x + 22, s.y + 22, 17, kInk);
        put(l, f.semibold, yes ? "On" : "Off", s.x - 18, b.y + 66, 30, on ? kWarm : kInk2, Align::right);
    }
    char address[100];
    pool_address(address);
    struct pool_view pool;
    pool_get(&pool);
    const std::string all = address;
    const bool on = menu.row == 3;
    const Rect b{ r.x + 28, r.y + 116 + 176 * 2 + 128, r.w - 56, 112 };
    if (on) l.rounded_rect(b, 20, Color::rgb(0x2a2d31));
    put(l, f.semibold, "Bitcoin address", b.x + 24, b.y + 48, 28, on ? kInk : kInk2);
    put(l, f.regular, pool.nobody ? "Only heating until you enter one" : "Where a win is paid to", b.x + 24, b.y + 82, 21, kInk3);
    put(l, f.semibold, all.empty() ? "Not set" : all.size() > 20 ? all.substr(0, 8) + " ... " + all.substr(all.size() - 6) : all, b.x + b.w - 24, b.y + 64, 30, on ? kWarm : kInk2, Align::right);
    const bool last = menu.row == 4;
    const Rect c{ b.x, b.y + 124, b.w, 84 };
    if (last) l.rounded_rect(c, 20, Color::rgb(0x2a2d31));
    put(l, f.semibold, "Credits and tips", c.x + 24, c.y + 52, 28, last ? kInk : kInk2);
    // It opens a page, so it looks like something to press.
    const Rect go{ c.x + c.w - 24 - 132, c.y + 18, 132, 48 };
    l.rounded_rect(go, 24, last ? kWarm : kHair);
    put(l, f.semibold, "Open", go.x + 24, go.y + 33, 24, last ? kBase : kInk2);
    l.line(go.x + 98, go.y + 16, go.x + 108, go.y + 24, 2.5f, last ? kBase : kInk2);
    l.line(go.x + 108, go.y + 24, go.x + 98, go.y + 32, 2.5f, last ? kBase : kInk2);
    put(l, f.regular, last ? "Press X to open" : on ? "Press X to change the address" : "Up and down to choose, left and right to change", r.x + 48, r.y + r.h - 40, 21, kInk3);
    l.ring(r.x + r.w - 124, r.y + r.h - 47, 11, 2.5f, kInk2);
    put(l, f.regular, "Done", r.x + r.w - 48, r.y + r.h - 40, 22, kInk2, Align::right);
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
