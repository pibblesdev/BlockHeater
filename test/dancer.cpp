// The GIF player against ffmpeg's pictures (dancer-test <gif> <raw rgba>), against damaged files, and the secret code.
#include "dancer.hpp"
#include "konami.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
static std::string all(const char * p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
int main(int, char ** a) {
    const std::string gif = all(a[1]), raw = all(a[2]);
    Gif g;
    if (!g.open(gif)) return 1;
    const size_t one = (size_t) (g.width * g.height * 4);
    size_t n = 0, wrong = 0;
    for (; g.next(); ++n) for (size_t i = 0; i < one && (n + 1) * one <= raw.size(); i += 4) {
        const uint8_t * x = &g.pixels[i], * y = (const uint8_t *) &raw[n * one + i];
        wrong += x[3] != y[3] || (x[3] && std::memcmp(x, y, 3));
    }
    std::printf("%zu pictures, %zu expected, %zu wrong pixels\n", n, raw.size() / one, wrong);
    const bool again = g.next();
    unsigned dice = 1;
    for (int k = 0; k < 60; ++k) {
        std::string bad = gif.substr(0, k % 3 ? 60000 : 2000 + 700 * (size_t) k);
        for (int j = 0; j < 40; ++j) { dice = dice * 1664525 + 1013904223; bad[(dice >> 8) % (j < 8 ? 900 : bad.size())] = (char) (dice >> 24); }
        Gif b;
        if (b.open(bad)) for (int i = 0; i < 6; ++i) b.next();
    }
    using K = Konami;
    const auto works = [](std::initializer_list<uint32_t> keys) { Konami k; bool done = false; for (const uint32_t x : keys) done = k.press(x); return done; };
    const bool codes = works({ K::kUp, K::kUp, K::kDown, K::kDown, K::kLeft, K::kRight, K::kLeft, K::kRight, K::kCross, K::kCircle }) && works({ K::kUp, K::kUp, K::kUp, K::kDown, K::kDown, K::kLeft, K::kRight, K::kLeft, K::kRight, K::kCircle, K::kCross })
        && !works({ K::kUp, K::kDown, K::kDown, K::kLeft, K::kRight, K::kLeft, K::kRight, K::kCross, K::kCircle }) && !works({ K::kUp, K::kUp, K::kDown, K::kDown, K::kLeft, K::kRight, K::kLeft, K::kRight, K::kCross, K::kCross });
    std::printf("starts over: %s, secret code: %s\n", again ? "yes" : "NO", codes ? "right" : "WRONG");
    return wrong || n * one != raw.size() || !again || !codes;
}
