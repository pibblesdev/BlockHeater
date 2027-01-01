// The growing sculpture of Soma pieces. See soma.hpp. Seen from above at an angle, so of each block only the top, left and right sides show.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "soma.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cmath>

using namespace hui::gfx;

static float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }

unsigned Soma::random(unsigned below) {
    dice_ = dice_ * 1664525u + 1013904223u;
    return (dice_ >> 16) % below;
}
int Soma::owner(int a, int b, int z) const {
    const int r = kReach;
    return a < -r || a > r || b < -r || b > r || z < -r || z > r ? -1 : grid_[a + r][b + r][z + r];
}
void Soma::put(const Piece & p) {
    for (const Cell & c : p.cells) grid_[c.a + kReach][c.b + kReach][c.z + kReach] = (signed char) pieces.size();
    pieces.push_back(p);
}

Soma::Soma(unsigned seed) : dice_(seed) {
    for (auto & plane : grid_) for (auto & line : plane) for (signed char & cell : line) cell = -1;
    Piece core{ {}, 1, {} };
    for (int i = 0; i < 8; ++i) core.cells.push_back({ i & 1, i >> 1 & 1, i >> 2 });
    put(core);
    // The seven pieces of the real Soma cube, four times.
    static const int shapes[7][4][3] = { { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 0 } }, { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 }, { 0, 1, 0 } }, { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 }, { 1, 1, 0 } },
        { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 2, 1, 0 } }, { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 1, 0, 1 } }, { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 1, 1 } }, { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    int order[kPieces];
    for (int i = 0; i < kPieces; ++i) order[i] = i % 7;
    for (int i = kPieces - 1; i > 0; --i) std::swap(order[i], order[random((unsigned) i + 1)]);
    for (int nth = 0; nth < kPieces; ++nth) {
        const int shape = order[nth];
        const float level = 0.5f + (float) (kHeight - 2) * (float) nth / (kPieces - 1);       // how high this one should sit
        Piece best{};
        float best_score = -1e9f;
        for (int tries = 0; tries < 1600; ++tries) {
            int axis[3] = { 0, 1, 2 };
            std::swap(axis[0], axis[random(3)]);
            if (random(2)) std::swap(axis[1], axis[2]);
            const int way[3] = { random(2) ? 1 : -1, random(2) ? 1 : -1, random(2) ? 1 : -1 }, at[3] = { (int) random(7) - 2, (int) random(7) - 2, (int) level + (int) random(7) - 3 };
            Piece p{ {}, 0, {} };
            bool fits = true, touches = false;
            int clear = 0;
            float far = 0;
            for (int i = 0; i < (shape ? 4 : 3) && fits; ++i) {
                int c[3];
                for (int k = 0; k < 3; ++k) c[axis[k]] = at[axis[k]] + way[k] * shapes[shape][i][k];
                const auto [a, b, z] = c;
                // Its place on the screen: narrow enough for the column it stands in.
                fits = owner(a, b, z) < 0 && z >= 0 && z < kHeight && std::abs(a - b) <= 4 && a + b >= -2 && a + b <= 4;
                for (int k = 0; k < 6; ++k) touches |= owner(a + (k == 0) - (k == 1), b + (k == 2) - (k == 3), z + (k == 4) - (k == 5)) >= 0;
                bool seen = true;       // nothing between it and us
                for (int n = 1; n <= kReach && seen; ++n) seen &= owner(a + n, b + n, z + n) < 0;
                clear += seen;
                far += 0.45f * std::hypot((float) (2 * a - 1), (float) (2 * b - 1)) + 1.5f * std::abs((float) z - level);
                p.cells.push_back({ a, b, z });
            }
            if (!fits || !touches) continue;
            const float score = 1.1f * (float) clear - 0.55f * far + 0.01f * (float) random(500);
            if (score > best_score) { best_score = score; best = p; }
        }
        if (best.cells.empty()) continue;
        float way[3] = {}, length = 0;
        for (const Cell & c : best.cells) { way[0] += (float) c.a - 0.5f; way[1] += (float) c.b - 0.5f; way[2] += 0.4f; }
        for (const float x : way) length += x * x;
        for (int k = 0; k < 3; ++k) best.out[k] = way[k] / std::sqrt(std::max(0.01f, length));
        put(best);
    }
}

bool Soma::holds_without(size_t gone) const {
    std::vector<char> there(pieces.size()), held(pieces.size());
    size_t all = 0, reached = 1;
    for (size_t i = 0; i < pieces.size(); ++i) all += there[i] = i != gone && (!i || (pieces[i].grown > 0.5f && pieces[i].away <= 0));
    std::vector<size_t> todo{ 0 };
    held[0] = 1;
    while (!todo.empty()) {
        const size_t i = todo.back();
        todo.pop_back();
        for (const Cell & c : pieces[i].cells) for (int k = 0; k < 6; ++k) {
            const int o = owner(c.a + (k == 0) - (k == 1), c.b + (k == 2) - (k == 3), c.z + (k == 4) - (k == 5));
            if (o < 0 || held[(size_t) o] || !there[(size_t) o]) continue;
            held[(size_t) o] = 1;
            ++reached;
            todo.push_back((size_t) o);
        }
    }
    return reached == all;
}
// As in Jenga: any piece, at any height, as long as nothing is left floating.
void Soma::pull_one() {
    size_t docked = 0, out = 0;
    for (size_t i = 1; i < pieces.size(); ++i) { docked += pieces[i].grown >= 1; out += pieces[i].in < 1; }
    if (docked < 3 || out > docked / 6) return;
    for (int tries = 0; tries < 12; ++tries) {
        const size_t i = 1 + random((unsigned) pieces.size() - 1);
        if (pieces[i].grown < 1 || pieces[i].in < 1 || !holds_without(i)) continue;
        pieces[i].away = 2.5f + 0.01f * (float) random(400);
        return;
    }
}

void Soma::steam(float seconds, float fan) {
    for (Wisp & w : wisps) w.age += seconds;
    std::erase_if(wisps, [](const Wisp & w) { return w.age >= w.life; });
    if (fan <= 0) return;
    const float speed = 0.10f + 0.95f * fan;            // lives a second; the faster the fan, the more wisps and the quicker
    breath_ -= seconds * speed * (3 + 9 * fan);
    if (breath_ > 0) return;
    breath_ = 0.6f + 0.008f * (float) random(100);
    std::vector<Cell> open;             // firm blocks with nothing above them
    for (const Piece & p : pieces) if (p.seen >= 0.9f) for (const Cell & c : p.cells) {
        const int o = owner(c.a, c.b, c.z + 1);
        if (o < 0 || pieces[(size_t) o].seen <= 0.1f) open.push_back(c);
    }
    if (open.empty()) return;
    const Cell & c = open[random((unsigned) open.size())];
    const auto some = [&] { return (float) random(256) / 255; };
    const float a = (float) c.a + some(), b = (float) c.b + some();
    wisps.push_back({ a, b, (float) c.z + 1, 0, 1 / speed, 55 + 45 * fan, 6.28f * some(), 0.075f + 0.05f * fan });
}

void Soma::step(float seconds, float production, float fan) {
    time_ += seconds;
    steam(seconds, fan);
    const float n = (float) (pieces.size() - 1);
    bool wanted = true;
    for (size_t i = 1; i < pieces.size(); ++i) {
        // Each piece has its own share of the production, and that line wanders a little: the outermost ones come and go.
        const float wander = 0.05f * production * std::sin(time_ * (0.21f + 0.013f * (float) (i % 5)) + 2.4f * (float) i);
        wanted = wanted && production + wander > ((float) i - 0.5f) / n;
        // It never leaves a gap: docks after the one before it, and leaves before it.
        const bool may = wanted ? i == 1 || pieces[i - 1].grown > 0.6f : i + 1 == pieces.size() || pieces[i + 1].grown < 0.4f;
        Piece & p = pieces[i];
        if (may) p.grown = std::clamp(p.grown + (wanted ? seconds : -seconds) / 2.2f, 0.0f, 1.0f);
        p.away = std::max(0.0f, p.away - seconds);
        p.in = std::clamp(p.in + (p.away > 0 ? -seconds : seconds) / 1.3f, 0.0f, 1.0f);
        p.seen = p.grown * p.in;
    }
    // The more it produces, the livelier it is.
    if (time_ < next_) return;
    pull_one();
    next_ = time_ + (0.7f + 0.01f * (float) random(120)) * (1.9f - std::clamp(production, 0.0f, 1.0f));
}

void draw_sculpture(DrawList & l, const Sculpture & q) {
    const float ax = q.edge * 0.866f, ay = q.edge * 0.5f;
    struct P { float x, y; };
    const auto at = [&](float a, float b, float z) { return P{ q.cx + (a - b) * ax, q.cy + (a + b - 2) * ay - (z - 1) * q.edge }; };       // the middle of the cube is (1, 1, 1)
    // The halo follows what is there: comes up as it turns red, and grows near the cut-off.
    float top = 1, side = 1;
    for (const Soma::Piece & p : q.soma.pieces) for (const Soma::Cell & c : p.cells) {
        top = std::max(top, (float) (c.z + 1) * smooth(p.seen));
        side = std::max(side, (float) std::abs(c.a - c.b) * smooth(p.seen));
    }
    const float red = std::clamp((q.heat - 0.12f) / 0.45f, 0.0f, 1.0f), halo = 0.55f * side * ax + 0.5f * q.edge, foot = q.cy + q.edge, high = std::max(2 * halo, (top - 0.5f) * q.edge);
    l.glow({ q.cx - halo, foot - high, 2 * halo, high }, halo, 80 + 20 * red + 90 * q.danger, heat_color(0.30f + 0.45f * q.heat).with_alpha(0.05f + red * (0.30f + 0.35f * q.danger)));

    struct Item { int piece; Soma::Cell c; };
    std::vector<Item> items;
    for (size_t i = 0; i < q.soma.pieces.size(); ++i) if (q.soma.pieces[i].seen > 0.003f) for (const Soma::Cell & c : q.soma.pieces[i].cells) items.push_back({ (int) i, c });
    std::sort(items.begin(), items.end(), [](const Item & x, const Item & y) { return x.c.a + x.c.b + x.c.z < y.c.a + y.c.b + y.c.z; });       // from the back

    std::vector<Color> hue;
    for (size_t i = 0; i < q.soma.pieces.size(); ++i) {
        const float step = q.flicker * 0.6f + 5.3f * (float) i, f = smooth(step - std::floor(step));
        const Color now = mix(tile_color(q.heat, 7 * (int) i + 3, (int) step), tile_color(q.heat, 7 * (int) i + 3, (int) step + 1), f);
        hue.push_back(i ? now : mix(Color::rgb(0x4478c8), now, smooth(q.heat / 0.35f)));        // cold blue when idle
    }

    for (const Item & item : items) {
        const Soma::Piece & p = q.soma.pieces[(size_t) item.piece];
        // It slides out in one piece and fades on the way.
        const float seen = smooth(p.seen), away = 1.3f * (1 - seen);
        const float a = (float) item.c.a + p.out[0] * away, b = (float) item.c.b + p.out[1] * away, z = (float) item.c.z + p.out[2] * away;
        const auto mine = [&](int da, int db, int dz) { return q.soma.owner(item.c.a + da, item.c.b + db, item.c.z + dz) == item.piece; };
        // How much of a side another block hides.
        const auto hidden = [&](int da, int db, int dz) { const int o = q.soma.owner(item.c.a + da, item.c.b + db, item.c.z + dz); return o < 0 ? 0.0f : o == item.piece ? 1.0f : q.soma.pieces[(size_t) o].seen; };
        int low[3] = { 99, 99, 99 }, high[3] = { -99, -99, -99 };
        for (const Soma::Cell & c : p.cells) { const int v[3] = { c.a, c.b, c.z }; for (int k = 0; k < 3; ++k) { low[k] = std::min(low[k], v[k]); high[k] = std::max(high[k], v[k]); } }

        // One side: u runs along it, v down it. The neighbours along both decide where a line is drawn, as the blocks of a piece have none between them.
        struct Side { int face[3], u[3], v[3]; float light; };
        static const Side sides[] = { { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 }, 1.0f }, { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 }, 0.6f }, { { 1, 0, 0 }, { 0, -1, 0 }, { 0, 0, -1 }, 0.25f } };
        for (const Side & s : sides) {
            if (hidden(s.face[0], s.face[1], s.face[2]) > 0.99f) continue;
            const auto joins = [&](const int (&d)[3], int way) {        // the piece goes on there, and its side is in the same plane
                return mine(way * d[0], way * d[1], way * d[2]) && !mine(way * d[0] + s.face[0], way * d[1] + s.face[1], way * d[2] + s.face[2]);
            };
            const bool left = joins(s.u, -1), right = joins(s.u, 1), up = joins(s.v, -1), down = joins(s.v, 1);
            // The corner where u and v start.
            const float o[3] = { a + (s.face[0] || s.u[0] < 0 || s.v[0] < 0 ? 1.0f : 0.0f), b + (s.face[1] || s.u[1] < 0 || s.v[1] < 0 ? 1.0f : 0.0f), z + (s.face[2] || s.u[2] < 0 || s.v[2] < 0 ? 1.0f : 0.0f) };
            const auto spot = [&](float i, float j) { return at(o[0] + (float) s.u[0] * i + (float) s.v[0] * j, o[1] + (float) s.u[1] * i + (float) s.v[1] * j, o[2] + (float) s.u[2] * i + (float) s.v[2] * j); };
            const P whole[] = { spot(0, 0), spot(1, 0), spot(1, 1), spot(0, 1) };
            l.polygon(&whole[0].x, 4, Color::rgb(0x08090b, 0.86f * seen));       // what is behind shines through only a little
            const float gap = 0.045f, i0 = left ? 0 : gap, i1 = right ? 1 : 1 - gap, j0 = up ? 0 : gap, j1 = down ? 1 : 1 - gap;
            const int along = s.v[0] ? 0 : s.v[1] ? 1 : 2, cell = along == 0 ? item.c.a : along == 1 ? item.c.b : item.c.z;
            const float first = s.v[along] > 0 ? (float) (cell - low[along]) : (float) (high[along] - cell), span = (float) (high[along] - low[along] + 1);
            const Color c = hue[(size_t) item.piece];
            const Color deep = deepen(c, 1.25f + 0.85f * (1 - s.light)), lit = mix(deepen(c, 1.0f + 0.45f * (1 - s.light)), Color::rgb(0xffffff), 0.10f + 0.12f * s.light);
            constexpr int kBands = 10;      // each reaches a little under the next: no seams between them
            // While it fades, one plain colour: the bands of a see-through side would show as stripes. They come in over it at the very end.
            const float bands = smooth((seen - 0.8f) / 0.2f);
            if (bands < 1) {
                const P plain[] = { spot(i0, j0), spot(i1, j0), spot(i1, j1), spot(i0, j1) };
                l.polygon(&plain[0].x, 4, mix(Color::rgb(0x08090b), mix(deep, lit, 0.3f), 0.73f).with_alpha(seen));
            }
            for (int n = 0; n < kBands && bands > 0; ++n) {
                const float ja = j0 + (j1 - j0) * (float) n / kBands, jb = j0 + (j1 - j0) * (float) (n + 1) / kBands, under = std::min(j1, jb + 0.03f), mid = (first + (ja + jb) / 2) / span;
                const float pool = mid * mid, gloss = std::max(0.0f, 1 - mid / 0.42f) * (0.05f + 0.13f * s.light);
                const P band[] = { spot(i0, ja), spot(i1, ja), spot(i1, under), spot(i0, under) };
                l.polygon(&band[0].x, 4, mix(Color::rgb(0x08090b), mix(mix(deep, lit, pool), Color::rgb(0xffffff), gloss), 0.66f + 0.24f * pool).with_alpha(bands));
            }
            const Color edge = mix(c, Color::rgb(0xffffff), 0.62f);
            const auto line = [&](bool joined, float ia, float ja, float ib, float jb, float strength) {
                if (joined) return;
                const P x = spot(ia, ja), y = spot(ib, jb);
                l.line(x.x, x.y, y.x, y.y, 1.5f, edge.with_alpha(strength * (0.45f + 0.55f * s.light) * seen));
            };
            line(up, i0, j0, i1, j0, 0.90f);
            line(left, i0, j0, i0, j1, 0.55f);
            line(down, i0, j1, i1, j1, 0.40f);
            line(right, i1, j0, i1, j1, 0.22f);
        }
    }

    for (const Soma::Wisp & w : q.soma.wisps) {
        const float u = w.age / w.life, size = 12 + 30 * u;
        const P from = at(w.a, w.b, w.z);
        const float x = from.x + 12 * std::sin(u * 5 + w.sway) * u, y = from.y - w.rise * u;
        l.glow({ x - size / 2, y - size / 2, size, size }, size / 2, size * 0.8f, Color::rgb(0xffffff, w.strength * std::sin(u * 3.14159f)));
    }
}
