// The easter egg: a dancing rat instead of the tower. See dancer.hpp.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dancer.hpp"
#include "core/save_file.hpp"

#include <algorithm>

using namespace hui::gfx;

// ---- GIF ----
bool Gif::open(std::string data) {
    d_ = std::move(data);
    if (d_.size() < 14 || d_.compare(0, 4, "GIF8")) return false;
    const auto u = [&](size_t i) { return (int) (uint8_t) d_[i]; };
    width = u(6) | u(7) << 8; height = u(8) | u(9) << 8;
    if (width < 1 || height < 1 || width > 2048 || height > 2048) return false;
    first_ = at_ = 13 + (u(10) & 128 ? 3u << ((u(10) & 7) + 1) : 0);
    pixels.assign((size_t) width * (size_t) height * 4, 0);
    return true;
}
bool Gif::picture(size_t at) {          // at: just behind the 0x2c
    const auto u = [&](size_t i) { return i < d_.size() ? (int) (uint8_t) d_[i] : 0; };
    x_ = u(at) | u(at + 1) << 8; y_ = u(at + 2) | u(at + 3) << 8; w_ = u(at + 4) | u(at + 5) << 8; h_ = u(at + 6) | u(at + 7) << 8;
    const int flags = u(at + 8);
    if (w_ < 1 || h_ < 1 || x_ + w_ > width || y_ + h_ > height || (flags & 64)) { w_ = h_ = clear_ = 0; return false; }      // 64: interlaced, not supported
    size_t colors = 13, count = (size_t) 2 << (u(10) & 7);
    at += 9;
    if (flags & 128) { colors = at; count = (size_t) 2 << (flags & 7); at += 3 * count; }
    const int least = u(at++);
    if (least < 2 || least > 8 || colors + 3 * count > d_.size()) return false;
    // LZW: every code stands for an earlier one plus one more pixel.
    static uint16_t before[4096];
    static uint8_t last[4096], stack[4097];
    const int clear = 1 << least, end = clear + 1;
    int size = least + 1, next = end + 1, old = -1, first = 0, bits = 0;
    uint32_t have = 0;
    const size_t all = (size_t) w_ * (size_t) h_;
    index_.clear();
    index_.reserve(all);
    for (int i = 0; i < clear; ++i) last[i] = (uint8_t) i;
    bool done = false;
    for (int block; (block = u(at)) != 0; at += (size_t) block + 1) for (int i = 1; i <= block && !done; ++i) {
        have |= (uint32_t) u(at + (size_t) i) << bits;
        bits += 8;
        while (bits >= size && !done) {
            int code = (int) (have & ((1u << size) - 1));
            have >>= size;
            bits -= size;
            if (code == clear) { size = least + 1; next = end + 1; old = -1; continue; }
            if (code == end || code > next || (old < 0 && code >= clear) || (code == next && old < 0)) { done = true; break; }
            const int in = code;
            int n = 0;
            if (code == next) { stack[n++] = (uint8_t) first; code = old; }
            while (code > end && n < 4096) { stack[n++] = last[code]; code = before[code]; }
            first = last[code];
            stack[n++] = (uint8_t) first;
            while (n && index_.size() < all) index_.push_back(stack[--n]);
            if (old >= 0 && next < 4096) {
                before[next] = (uint16_t) old;
                last[next++] = (uint8_t) first;
                if (next == 1 << size && size < 12) ++size;
            }
            old = in;
        }
    }
    at_ = at + 1;
    for (size_t i = 0; i < index_.size(); ++i) {
        if (index_[i] == see_through_ || index_[i] >= count) continue;
        uint8_t * p = &pixels[(((size_t) y_ + i / (size_t) w_) * (size_t) width + (size_t) x_ + i % (size_t) w_) * 4];
        for (size_t k = 0; k < 3; ++k) p[k] = (uint8_t) d_[colors + 3 * index_[i] + k];
        p[3] = 255;
    }
    return true;
}
bool Gif::next() {
    const auto u = [&](size_t i) { return i < d_.size() ? (int) (uint8_t) d_[i] : 0; };
    if (clear_ == 2) for (int y = y_; y < y_ + h_; ++y) std::fill_n(&pixels[((size_t) y * (size_t) width + (size_t) x_) * 4], w_ * 4, 0);     // the last picture leaves nothing behind
    clear_ = 0;
    see_through_ = -1;
    while (at_ < d_.size()) {
        const int kind = u(at_);
        if (kind == 0x2c) return picture(at_ + 1);
        if (kind != 0x21) break;
        if (u(at_ + 1) == 0xf9) {
            clear_ = u(at_ + 3) >> 2 & 7;
            delay_ms = 10 * (u(at_ + 4) | u(at_ + 5) << 8);
            if (u(at_ + 3) & 1) see_through_ = u(at_ + 6);
        }
        at_ += 2;
        while (at_ < d_.size() && u(at_)) at_ += (size_t) u(at_) + 1;
        ++at_;
    }
    at_ = first_;
    clear_ = 0;
    std::fill(pixels.begin(), pixels.end(), 0);
    return false;
}

// ---- The dancer ----
void Dancer::load(Renderer & renderer) {
    if (!opened_) {
        std::string data;
        opened_ = true;
        broken_ = !hui::save::read_file(file, &data) || !gif_.open(std::move(data));
    }
    if (broken_ || complete_) return;
    if (!gif_.next()) { complete_ = true; broken_ = frames_.empty(); return; }
    // Only the part with something in it.
    const int w = gif_.width, h = gif_.height;
    const auto there = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && gif_.pixels[((size_t) y * (size_t) w + (size_t) x) * 4 + 3]; };
    int left = w, right = -1, top = h, bottom = -1;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (there(x, y)) { left = std::min(left, x); right = std::max(right, x); top = std::min(top, y); bottom = std::max(bottom, y); }
    if (right < 0) { left = top = right = bottom = 0; }
    const int cw = right - left + 1, ch = bottom - top + 1;
    std::vector<uint8_t> cut((size_t) cw * (size_t) ch * 4);
    for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
        if (!there(left + x, top + y)) continue;
        const uint8_t * from = &gif_.pixels[((size_t) (top + y) * (size_t) w + (size_t) (left + x)) * 4];
        uint8_t * to = &cut[((size_t) y * (size_t) cw + (size_t) x) * 4];
        int around = 0;         // softens the hard edge
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) around += there(left + x + i, top + y + j) ? 1 : 0;
        to[0] = from[0];
        to[1] = std::min(from[1], std::max(from[0], from[2]));      // what is left of the green screen
        to[2] = from[2];
        to[3] = (uint8_t) (255 * around / 9);
    }
    frames_.push_back({ renderer.batch().create_texture(cw, ch, cut.data()), (float) left / (float) w, (float) top / (float) h, (float) cw / (float) w, (float) ch / (float) h, (float) std::max(gif_.delay_ms, 20) });
}
void Dancer::step(Renderer & renderer, float seconds) {
    if (!complete_ && !broken_) load(renderer);         // one picture each time: all are there after three seconds
    if (frames_.empty()) return;
    shown_ += 1000 * std::clamp(seconds, 0.0f, 0.1f);
    if (shown_ < frames_[now_].ms) return;
    shown_ = std::min(shown_ - frames_[now_].ms, 20.0f);
    now_ = (now_ + 1) % frames_.size();
}
void Dancer::draw(DrawList & l, float cx, float foot, float size, size_t ahead, bool mirrored, float seen) const {
    const Frame & f = frames_[(now_ + (complete_ ? ahead : 0)) % frames_.size()];
    const float x = mirrored ? 1 - f.x - f.w : f.x;
    l.image(f.texture, { cx - size / 2 + x * size, foot - size + f.y * size, f.w * size, f.h * size }, mirrored ? Rect{ 1, 0, -1, 1 } : kFullUv, Color::rgb(0xffffff, seen), 0);
}
void Dancer::pile(DrawList & l, float cx, float foot, const Soma & soma) const {
    if (frames_.empty()) return;
    // Rows of three and two, like bricks, and one on top. From the foot up, so everybody stands on somebody's head.
    static constexpr int kRows[] = { 3, 2, 3, 2, 3, 2, 1 }, kRats = 16;
    const size_t last = soma.pieces.size() - 1;
    int n = 0;
    for (int row = 0; row < 7; ++row) for (int i = 0; i < kRows[row]; ++i, ++n) {
        const int order = kRows[row] == 3 && row == 0 ? (i == 0 ? 1 : i == 1 ? 0 : 2) : n;      // the one in the middle of the lowest row is always there
        const float at = soma.pieces[(size_t) order * last / (kRats - 1)].seen, seen = at * at * (3 - 2 * at);
        if (seen < 0.004f) continue;
        const float place = (float) i - (float) (kRows[row] - 1) / 2, side = place > 0 || (place == 0 && row % 2) ? 1.0f : -1.0f;
        draw(l, cx + 128 * place + side * 60 * (1 - seen), foot - 92 * (float) row, 172, (size_t) (n * 61), n % 2 == 1, seen);
    }
}
