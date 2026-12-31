// The glowing cube. See scene.hpp for what each part of it shows.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace hui::gfx;

namespace {
struct P { float x, y; };

float noise(int a, int b) {     // 0 to 1, the same every time
    unsigned n = (unsigned) a * 374761393u + (unsigned) b * 668265263u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float) ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
}
}  // namespace

Color heat_color(float h) {
    static const struct { float at; Color c; } stops[] = { { 0, Color::rgb(0x4a4f5c) }, { 0.22f, Color::rgb(0x7d3a34) }, { 0.45f, Color::rgb(0xd2431f) },
                                                           { 0.72f, Color::rgb(0xff8330) }, { 1, Color::rgb(0xffdc94) } };
    for (int i = 1; i < 5; ++i) if (h <= stops[i].at) return mix(stops[i - 1].c, stops[i].c, (std::max(0.0f, h) - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return stops[4].c;
}

// One tile's colour for one turn: a shade of the cube's own heat, or by chance a muted cool one. Those get rare quickly as it heats up; at 1 there are none.
Color tile_color(float heat, int tile, int turn) {
    static const Color cool[] = { Color::rgb(0x3f5f8c), Color::rgb(0x574a80), Color::rgb(0x3a6a7c), Color::rgb(0x6d4468) };
    heat = std::clamp(heat, 0.0f, 1.0f);
    const float pick = noise(tile + 200, turn), shade = noise(tile + 400, turn), odds = 0.96f * std::pow(1 - heat, 1.7f);
    const float chill = std::clamp((odds - 0.96f * pick) / 0.04f, 0.0f, 1.0f);      // a short fade, so that a rising heat doesn't make tiles jump
    return mix(heat_color(0.38f + 0.32f * heat + 0.28f * (shade - 0.5f)), cool[std::min(3, (int) (shade * 4))], chill);
}

// Glass in the shade gets deeper, not browner: each channel falls off by its own strength. Also a little richer than it came in.
Color deepen(Color c, float power) {
    const float grey = 0.3f * c.r + 0.6f * c.g + 0.1f * c.b;
    const auto f = [&](float x) { return std::pow(std::clamp(grey + (x - grey) * 1.25f, 0.0f, 1.0f), power); };
    return Color{ f(c.r), f(c.g), f(c.b), c.a };
}

// A block is a + 4 * b + 16 * c: a runs to the lower right, b to the lower left, c down. You can see it if it is on the top, left or right side.
static bool in_sight(int cell) { return cell / 16 == 0 || cell / 4 % 4 == 3 || cell % 4 == 3; }

unsigned Blocks::random(unsigned below) {
    dice_ = dice_ * 1664525u + 1013904223u;
    return (dice_ >> 16) % below;
}

void Blocks::step(float seconds) {
    static const float kFade = 6.5f;        // seconds to join: half for the colour, half for the lines
    for (size_t i = 0; i < pieces.size();) {
        pieces[i].age += seconds;
        if (pieces[i].age < pieces[i].life) { ++i; continue; }
        pieces.erase(pieces.begin() + (long) i);
    }
    // About half of the 37 blocks in sight take part at any time.
    int busy = 0;
    for (const Piece & p : pieces) busy += p.count;
    next_ -= seconds;
    if (next_ <= 0 && busy < 20) {
        next_ = 0.8f + 0.1f * (float) random(16);
        // I, O, L, T and S, as steps along two directions.
        static const struct { int count, at[4][2]; } shapes[] = {
            { 2, { { 0, 0 }, { 1, 0 } } }, { 3, { { 0, 0 }, { 1, 0 }, { 0, 1 } } }, { 3, { { 0, 0 }, { 1, 0 }, { 2, 0 } } },
            { 4, { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } } }, { 4, { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 0, 1 } } }, { 4, { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 2, 1 } } },
            { 4, { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 1, 1 } } }, { 4, { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 1, 1 } } }, { 4, { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 } } } };
        bool taken[64] = {};
        for (const Piece & p : pieces) for (int i = 0; i < p.count; ++i) taken[p.cell[i]] = true;
        for (int tries = 0; tries < 40; ++tries) {
            const auto & shape = shapes[random(9)];
            const int start = (int) random(64), one = (int) random(3), two = (one + 1 + (int) random(2)) % 3, way[2] = { random(2) ? 1 : -1, random(2) ? 1 : -1 };
            Piece p = { {}, shape.count, 0, 2 * kFade + 6 + (float) random(22) };
            bool fits = true;
            for (int i = 0; i < shape.count && fits; ++i) {
                int at[3] = { start % 4, start / 4 % 4, start / 16 };
                at[one] += way[0] * shape.at[i][0];
                at[two] += way[1] * shape.at[i][1];
                for (const int x : at) fits = fits && x >= 0 && x < 4;
                if (!fits) break;
                p.cell[i] = at[0] + 4 * at[1] + 16 * at[2];
                fits = in_sight(p.cell[i]) && !taken[p.cell[i]];
            }
            if (!fits) continue;
            pieces.push_back(p);
            break;
        }
    }
    for (int & o : owner) o = -1;
    for (size_t i = 0; i < pieces.size(); ++i) for (int k = 0; k < pieces[i].count; ++k) owner[pieces[i].cell[k]] = (int) i;
}

float Blocks::joined(int cell) const {
    if (owner[cell] < 0) return 0;
    const Piece & p = pieces[(size_t) owner[cell]];
    return std::clamp(std::min(p.age, p.life - p.age) / 6.5f, 0.0f, 1.0f);
}

void draw_cube(DrawList & l, const Cube & q) {
    const auto ramp = heat_color;
    const float cx = q.cx, bottom = q.bottom, s = q.s, ax = s * 0.866f, ay = s * 0.5f;
    const P core{ cx, bottom - s };
    // An even halo: comes up as the cube turns red, and grows when it gets near the cut-off.
    const float red = std::clamp((q.heat - 0.12f) / 0.45f, 0.0f, 1.0f), halo = s * 0.84f;
    if (q.halo) l.glow({ core.x - halo, core.y - halo, 2 * halo, 2 * halo }, halo, 62 + 20 * red + 90 * q.danger, ramp(0.30f + 0.45f * q.heat).with_alpha(red * (0.525f + 0.31f * q.danger)));
    if (q.halo) l.glow({ core.x - halo, core.y - halo, 2 * halo, 2 * halo }, halo, 26, ramp(0.40f + 0.45f * q.heat).with_alpha(red * 0.44f));
    // The inside, seen through the tiles: dark, with the three far sides and a light in the middle.
    const std::vector<P> hexagon{ { cx, bottom - 2 * s }, { cx + ax, bottom - s - ay }, { cx + ax, bottom - ay }, { cx, bottom }, { cx - ax, bottom - ay }, { cx - ax, bottom - s - ay } };
    l.polygon(&hexagon[0].x, 6, Color::rgb(0x07080a));
    const float lamp = s * 0.30f;
    l.glow({ core.x - lamp, core.y - lamp, 2 * lamp, 2 * lamp }, lamp, s * 0.62f, ramp(0.25f + 0.60f * q.heat).with_alpha(0.16f + 0.50f * q.heat));
    const Color far = mix(Color::rgb(0x9fb4d8), Color::rgb(0xffc890), q.heat);
    const P away[] = { { ax, ay }, { -ax, ay }, { 0, -s } };
    for (int a = 0; a < 3; ++a) {
        const P u = away[a], v = away[(a + 1) % 3];
        for (int n = 0; n < 4; ++n) {
            const float t = (float) n / 4, faint = n ? 0.13f : 0.34f;
            l.line(core.x + v.x * t, core.y + v.y * t, core.x + v.x * t + u.x, core.y + v.y * t + u.y, 2, far.with_alpha(faint));
            if (n) l.line(core.x + u.x * t, core.y + u.y * t, core.x + u.x * t + v.x, core.y + u.y * t + v.y, 2, far.with_alpha(faint));
        }
    }

    const auto smooth = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); };
    const auto own_hue = [&](int cell) {
        const float step = q.flicker + 16 * noise(cell, 5), f = step - std::floor(step), blend = f * f * (3 - 2 * f);
        const float n = noise(cell, (int) step), m = noise(cell, (int) step + 1), shine = (n + (m - n) * blend - 0.5f) * (0.08f + 0.26f * q.work);
        const Color c = mix(tile_color(q.heat, cell, (int) step), tile_color(q.heat, cell, (int) step + 1), blend);
        return mix(c, Color::rgb(shine > 0 ? 0xfff0d8 : 0x000000), std::fabs(shine));
    };
    const auto hue = [&](int cell) {        // a piece takes the colour of its first block
        const int piece = q.blocks.owner[cell];
        return piece < 0 ? own_hue(cell) : mix(own_hue(cell), own_hue(q.blocks.pieces[(size_t) piece].cell[0]), smooth(2 * q.blocks.joined(cell)));
    };
    const auto gone = [&](int cell) { return smooth(2 * q.blocks.joined(cell) - 1); };      // how far the lines inside its piece have faded

    // One side of the cube: cell(i, j) is the block behind each tile; left and up say whether another visible side follows there, right and down likewise.
    struct Bends { bool left, up, right, down; };
    const auto face = [&](P o, P u, P v, float light, Bends bends, const auto & cell) {
        const auto at = [&](float i, float j) { return P{ o.x + u.x * i + v.x * j, o.y + u.y * i + v.y * j }; };
        const auto box = [&](float i0, float j0, float i1, float j1, Color c) {
            const P p[] = { at(i0, j0), at(i1, j0), at(i1, j1), at(i0, j1) };
            l.polygon(&p[0].x, 4, c);
        };
        const float gap = 0.0125f;       // half the space between two blocks
        // How far the line between two neighbours is gone.
        const auto open = [&](int x, int y) { return q.blocks.owner[x] >= 0 && q.blocks.owner[x] == q.blocks.owner[y] ? gone(x) : 0.0f; };
        const Color seam = Color::rgb(0x050607);
        for (int k = 0; k < 16; ++k) {
            const int i = k % 4, j = k / 4, me = cell(i, j);
            const float x = (float) i / 4, y = (float) j / 4;
            const float left = i ? open(me, cell(i - 1, j)) : 1, up = j ? open(me, cell(i, j - 1)) : 1;
            if (i) box(x - gap, y + (j ? gap : 0), x + gap, y + 0.25f - (j < 3 ? gap : 0), seam.with_alpha(0.92f * (1 - left)));
            if (j) box(x + (i ? gap : 0), y - gap, x + 0.25f - (i < 3 ? gap : 0), y + gap, seam.with_alpha(0.92f * (1 - up)));
            if (i && j) box(x - gap, y - gap, x + gap, y + gap, seam.with_alpha(0.92f * (1 - std::min(open(me, cell(i - 1, j - 1)), std::min(left, up)))));
        }
        // The panes: deep and clear at the upper edge, light gathering at the lower one, bright thin edges. Joined blocks reach each other, and share one gradient.
        for (int k = 0; k < 16; ++k) {
            const int i = k % 4, j = k / 4, me = cell(i, j);
            const Color c = hue(me);
            const float left = i ? open(me, cell(i - 1, j)) : 1, right = i < 3 ? open(me, cell(i + 1, j)) : 1, up = j ? open(me, cell(i, j - 1)) : 1, down = j < 3 ? open(me, cell(i, j + 1)) : 1;
            const float i0 = (float) i / 4 + gap * (1 - left), i1 = (float) (i + 1) / 4 - gap * (1 - right), j0 = (float) j / 4 + gap * (1 - up), j1 = (float) (j + 1) / 4 - gap * (1 - down);
            const float corner = 0.022f, ul = corner * (1 - std::max(left, up)), ur = corner * (1 - std::max(right, up)), dl = corner * (1 - std::max(left, down)), dr = corner * (1 - std::max(right, down));
            const auto inset = [&](float y, float top, float low) {
                const float r = y < (j0 + j1) / 2 ? top : low, d = r - std::min(y - j0, j1 - y);
                return r <= 0 || d <= 0 ? 0.0f : r - std::sqrt(std::max(0.0f, r * r - d * d));
            };
            int first = j, last = j;        // the rows its piece covers on this side
            if (q.blocks.owner[me] >= 0) for (int n = 0; n < 16; ++n) if (q.blocks.owner[cell(n % 4, n / 4)] == q.blocks.owner[me]) { first = std::min(first, n / 4); last = std::max(last, n / 4); }
            const float whole = gone(me);
            const Color deep = deepen(c, 1.25f + 0.85f * (1 - light)), lit = mix(deepen(c, 1.0f + 0.45f * (1 - light)), Color::rgb(0xffffff), 0.10f + 0.12f * light);
            for (int n = 0; n < 12; ++n) {
                const float ja = j0 + (j1 - j0) * (float) n / 12, jb = j0 + (j1 - j0) * (float) (n + 1) / 12, y = (ja + jb) / 2;
                const float own = (y - j0) / (j1 - j0), shared = (y * 4 - (float) first) / (float) (last + 1 - first), mid = own + (shared - own) * whole;
                const float pool = mid * mid, gloss = std::max(0.0f, 1 - mid / 0.42f) * (0.05f + 0.13f * light);
                const P p[] = { at(i0 + inset(ja, ul, dl), ja), at(i1 - inset(ja, ur, dr), ja), at(i1 - inset(jb, ur, dr), jb), at(i0 + inset(jb, ul, dl), jb) };
                l.polygon(&p[0].x, 4, mix(mix(deep, lit, pool), Color::rgb(0xffffff), gloss).with_alpha(0.56f + 0.24f * pool));
            }
            const Color edge = mix(c, Color::rgb(0xffffff), 0.62f);
            const auto side = [&](float ia, float ja, float ib, float jb, float strength) {
                const P x = at(ia, ja), y = at(ib, jb);
                if (strength > 0.004f) l.line(x.x, x.y, y.x, y.y, 1.4f, edge.with_alpha(strength * (0.45f + 0.55f * light)));
            };
            // Where the cube bends, both sides belong to the same block: one soft bright edge, drawn by the side that has it on its left or upper end.
            side(i0 + ul, j0, i1 - ur, j0, j ? 0.85f * (1 - up) : bends.up ? 1.0f : 0.85f);
            side(i0, j0 + ul, i0, j1 - dl, i ? 0.50f * (1 - left) : bends.left ? 1.0f : 0.50f);
            side(i0 + dl, j1, i1 - dr, j1, j < 3 ? 0.38f * (1 - down) : bends.down ? 0.0f : 0.38f);
            side(i1, j0 + ur, i1, j1 - dr, i < 3 ? 0.18f * (1 - right) : bends.right ? 0.0f : 0.18f);
        }
        // One long reflection across the whole side, as on a sheet of glass.
        for (const auto & [from, to] : { std::pair{ 0.10f, 0.34f }, std::pair{ 0.40f, 0.46f } }) {
            const std::vector<P> sheen{ at(from + 0.22f, 0), at(to + 0.22f, 0), at(std::max(0.0f, to - 0.30f), 1), at(std::max(0.0f, from - 0.30f), 1) };
            l.polygon(&sheen[0].x, 4, Color::rgb(0xffffff, 0.045f + 0.075f * light));
        }
    };
    const P top{ cx, bottom - 2 * s };
    face(top, { ax, ay }, { -ax, ay }, 1.0f, { false, false, true, true }, [](int i, int j) { return i + 4 * j; });
    face({ cx - ax, bottom - s - ay }, { ax, ay }, { 0, s }, 0.6f, { false, true, true, false }, [](int i, int j) { return i + 12 + 16 * j; });
    face({ cx, bottom - s }, { ax, -ay }, { 0, s }, 0.25f, { true, true, false, false }, [](int i, int j) { return 3 + 4 * (3 - i) + 16 * j; });

    // The fan: a few slow wisps when it idles, more and faster at full speed. Low steam from the whole cube, sides too.
    const int puffs = q.fan <= 0 ? 0 : 9 + (int) (26 * q.fan);
    const float rise = 55 + 45 * q.fan;
    for (int i = 0; i < puffs; ++i) {
        const float turn = q.steam + (float) i / (float) puffs, u = turn - std::floor(turn);
        const int life = (int) turn, seed = i + 97 * life;        // a new place every time round
        const float a = 0.05f + 0.90f * noise(seed, 22), b = 0.05f + 0.90f * noise(seed, 23), side = noise(seed, 24);
        P from{ top.x + ax * (a - b), top.y + ay * (a + b) };                                         // the top
        if (side > 0.72f) from = { cx + ax * a, bottom - s - ay * a + s * 0.8f * b };                 // the right side
        else if (side > 0.44f) from = { cx - ax + ax * a, bottom - s - ay + ay * a + s * 0.8f * b };  // the left side
        const float x = from.x + 12 * std::sin(turn * 5 + (float) i) * u, y = from.y - rise * u, size = 12 + 30 * u;
        l.glow({ x - size / 2, y - size / 2, size, size }, size / 2, size * 0.8f, Color::rgb(0xffffff, (0.115f + 0.07f * q.fan) * std::sin(u * 3.14159f)));
    }
}
