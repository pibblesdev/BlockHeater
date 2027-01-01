// PC test of the steam: a wisp keeps its place and fades out, also while pieces come and go and the fan changes.
#include "soma.hpp"
#include <cmath>
#include <cstdio>
static int bad;
static void check(bool ok, const char * what) { std::printf("%s %s\n", ok ? "PASS" : "FAILED", what); bad += !ok; }
int main() {
    Soma s(7);
    size_t born = 0, died = 0, most = 0, gone = 0;
    bool stays = true, faded = true;
    float jump = 0;
    const auto light = [](const Soma::Wisp & w) { return w.strength * std::sin(3.14159f * w.age / w.life); };
    for (int f = 0; f < 60 * 600; ++f) {                // ten minutes: the heat goes up and down, the fan jumps
        const float t = (float) f / 60, heat = 0.5f + 0.5f * std::sin(t * 0.07f), fan = f / 400 % 3 == 0 ? 0.185f : f / 400 % 3 == 1 ? 0.5f : 0.27f;
        const auto before = s.wisps;
        size_t docked = 0, now = 0;
        for (const auto & p : s.pieces) docked += p.seen > 0.9f;
        s.step(1 / 60.0f, heat, fan);
        for (const auto & p : s.pieces) now += p.seen > 0.9f;
        gone += now < docked;
        size_t k = 0;
        for (const auto & w : before) {
            if (k < s.wisps.size() && s.wisps[k].sway == w.sway && s.wisps[k].a == w.a && s.wisps[k].b == w.b && s.wisps[k].z == w.z && s.wisps[k].life == w.life) { jump = std::fmax(jump, std::fabs(light(s.wisps[k]) - light(w))); ++k; continue; }
            ++died;
            faded &= light(w) < 0.01f;
        }
        stays &= s.wisps.size() - k <= 1;
        born += s.wisps.size() - k;
        most = std::max(most, s.wisps.size());
    }
    std::printf("%zu wisps, at most %zu at once, %zu pieces left, biggest step in brightness %.4f\n", born, most, gone, jump);
    check(gone > 50 && born > 500, "pieces left and wisps rose");
    check(stays, "a wisp never moves to another block");
    check(faded && died > 500, "and is gone only once it has faded");
    check(jump < 0.01f && most < 20, "no flashes, no fog");
    for (int f = 0; f < 60 * 12; ++f) s.step(1 / 60.0f, 0, 0);
    check(s.wisps.empty(), "no fan, no steam");
    return bad != 0;
}
