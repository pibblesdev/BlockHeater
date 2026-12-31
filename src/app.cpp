// BlockHeater's entry point on the console: opens the TV as PS5LM does, starts the miner's thread and draws.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "screen.hpp"
#include "konami.hpp"
#include <GL/glcorearb.h>
#include <vector>
#include "display.hpp"
#include "platform/ps5/pad.hpp"
#include "pool.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <pthread.h>
#include <unistd.h>

extern "C" {
int sceSystemServiceHideSplashScreen(void);
int sceSystemServicePowerTick(void);
int sceSystemServiceLoadExec(const char * path, const char * const * args);
int sceKernelDebugOutText(int channel, const char * text);
int ps5_klog_capture_stderr(const char * prefix);

// The app's folder is /app0, or below /mnt/sandbox once the HEN has moved the app out of its sandbox (from PS5LM's storage.cpp).
const char * app_file(const char * name) {
    static thread_local char path[192];
    std::snprintf(path, sizeof(path), "/app0/%s", name);
    for (int slot = 0; slot < 100 && access(path, F_OK) != 0; ++slot)
        std::snprintf(path, sizeof(path), "/mnt/sandbox/PPSA99580_%03d/app0/%s", slot, name);
    return path;
}
}

// For the developer: a file /data/ps5heater/look with "main", "settings" or "credits" in it makes the app show that page for a
// moment and save what the TV gets in look.rgba (look.py fetches it).
class Look {
  public:
    void ask(double t, Menu & menu) {           // before drawing
        if (frames_ || t - asked_ < 1) return;
        asked_ = t;
        FILE * f = std::fopen("/data/ps5heater/look", "r");
        if (!f) return;
        char page[16] = "";
        if (std::fscanf(f, "%15s", page) != 1) page[0] = 0;
        std::fclose(f);
        std::remove("/data/ps5heater/look");
        menu.open = page[0] != 'm';
        menu.credits = page[0] == 'c';
        menu.typing = false;
        menu.row = menu.credits ? 4 : 0;
        frames_ = 30;
    }
    void save(int w, int h, Menu & menu) {      // after drawing, before the swap
        if (!frames_ || --frames_) return;
        std::vector<unsigned char> px((size_t) w * (size_t) h * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        FILE * f = std::fopen("/data/ps5heater/look.new", "wb");
        const bool ok = f && std::fwrite(px.data(), 1, px.size(), f) == px.size();
        if (f && !std::fclose(f) && ok) std::rename("/data/ps5heater/look.new", "/data/ps5heater/look.rgba");
        menu.open = menu.credits = false;
    }
  private:
    double asked_ = 0;
    int frames_ = 0;
};

static double now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double) t.tv_sec + (double) t.tv_nsec / 1e9;
}

int main(int, char **) {
    ps5_klog_capture_stderr("[Heater:driver] ");
    static ps5lm::Display display;
    static Screen screen;
    const bool open = display.open(1920, 1080), ok = open && screen.init(app_file("fonts"), std::string(app_file("rat-dance.gif")));
    sceKernelDebugOutText(0, ok ? "[Heater] screen ready\n" : open ? "[Heater] the fonts or shaders did not load\n" : "[Heater] the TV did not open\n");
    const double start = now();
    if (ok) {
        struct view v = {};
        std::snprintf(v.title, sizeof(v.title), "Starting");
        screen.render(v, 0);
        display.present(screen.renderer);
        display.swap();
    }
    sceSystemServiceHideSplashScreen();
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 16u << 20);    // the console's default stack is small
    pthread_t thread;
    if (pthread_create(&thread, &attr, [](void *) -> void * { miner_run(); return nullptr; }, nullptr))
        sceKernelDebugOutText(0, "[Heater] the miner's thread did not start\n");
    hui::ps5::Pad pad;
    pad.open();
    // Buttons still held from before the app opened, or from the PS5's own menu, do not count: only new presses do.
    enum : uint32_t { kOptions = 0x8, kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kCircle = 0x2000, kCross = 0x4000, kSquare = 0x8000 };
    uint32_t held = ~0u;
    double repeat = 0, changed = 0;
    Menu menu = {};
    Konami konami;
    Look look;
    struct settings unspoilt = {};       // the arrows of the code also change the heat and the fan: this is how they were
    double sampled = 0, ticked = -60, closing = 0;
    for (;;) {
        struct view v;
        view_get(&v);
        const double t = now() - start;
        if (t - sampled >= 1) { screen.sample(v); sampled = t; }
        hui::PadSample keys[64];
        const size_t count = pad.read(keys);
        for (size_t i = 0; i < count; ++i) {
            if (!keys[i].connected || (keys[i].buttons & 0x80000000u)) { held = ~0u; continue; }     // the PS5 menu has the controller
            const uint32_t down = keys[i].buttons, fresh = down & ~held;
            held = down;
            if (closing > 0) continue;
            // A new press counts once; holding it repeats.
            const auto pressed = [&](uint32_t less, uint32_t more) {
                if (fresh & (less | more)) { repeat = t + 0.45; return fresh & more ? 1 : -1; }
                if (!(down & (less | more)) || t < repeat) return 0;
                repeat = t + 0.15;
                return down & more ? 1 : -1;
            };
            const auto change = [&](int power, int fan) {
                settings_get(&menu.set);
                menu.set.power += power * POWER_STEP;
                menu.set.fan += fan;
                settings_set(menu.set, false);          // counts at once; written down a moment later
                settings_get(&menu.set);
                changed = t;
            };
            if (menu.open && menu.typing) {
                const size_t len = std::strlen(menu.text);
                if (const int down_by = pressed(kUp, kDown)) menu.key = (menu.key + 8 * down_by + 32) % 32;
                else if (const int side_by = pressed(kLeft, kRight)) menu.key = menu.key / 8 * 8 + (menu.key + side_by + 8) % 8;
                else if (pressed(kSquare, 0) && len > 3) menu.text[len - 1] = 0;
                if ((fresh & kCross) && len < 62) { menu.text[len] = ADDRESS_KEYS[menu.key]; menu.text[len + 1] = 0; }
                if ((fresh & kOptions) && pool_set_address(menu.text)) menu.typing = false;
                if (fresh & kCircle) menu.typing = false;
                continue;
            }
            if (menu.open && menu.credits) { if (fresh & (kCircle | kCross | kOptions | kLeft)) menu.credits = false; continue; }
            if (menu.open) {
                if (fresh & (kUp | kDown)) menu.row = std::clamp(menu.row + (fresh & kUp ? -1 : 1), 0, 4);
                if (menu.row == 4 && (fresh & (kCross | kRight))) { menu.credits = true; continue; }
                if (menu.row == 3 && (fresh & kCross)) {
                    char now_used[100];
                    pool_address(now_used);
                    std::snprintf(menu.text, sizeof(menu.text), "%.62s", std::strncmp(now_used, "bc1", 3) ? "bc1" : now_used);
                    menu.key = 0;
                    menu.typing = true;
                    continue;
                }
                if (menu.row == 2 && (fresh & (kLeft | kRight | kCross))) {
                    settings_get(&menu.set);
                    menu.set.monero = fresh & kCross ? !menu.set.monero : (fresh & kRight) != 0;
                    settings_set(menu.set, false);
                    changed = t;
                }
                if (const int by = menu.row > 1 ? 0 : pressed(kLeft, kRight)) change(menu.row ? 0 : by, menu.row ? by : 0);
                if (fresh & (kCircle | kOptions)) menu.open = false;
                continue;
            }
            if (fresh) {
                const int before = konami.steps();
                struct settings here;
                settings_get(&here);
                const bool complete = konami.press(fresh);
                if (before == 0 || konami.steps() == 1) unspoilt = here;
                if (complete) {
                    unspoilt.rat = !here.rat;
                    settings_set(unspoilt, false);
                    changed = t;
                    continue;
                }
                if (konami.steps() == 8 && (fresh & (kCircle | kCross))) continue;      // the first of the last two
            }
            // Without the menu: up and down for the heat, left and right for the fan.
            if (const int by = pressed(kDown, kUp)) change(by, 0);
            else if (const int fan_by = pressed(kLeft, kRight)) change(0, fan_by);
            if (fresh & kOptions) { settings_get(&menu.set); menu.open = true; menu.row = 0; continue; }
            if (fresh & kCircle) {
                closing = t;
                miner_stop();
                sceKernelDebugOutText(0, "[Heater] Circle: closing\n");
            }
        }
        if (menu.open) settings_get(&menu.set);         // they may also change through the web port
        if (changed > 0 && (t - changed > 1 || closing > 0)) { settings_get(&menu.set); settings_set(menu.set, true); changed = 0; }
        if (closing > 0) {
            // Never leave while the GPU works. A stuck GPU call gives up after 10 s.
            if (v.finished || t - closing > 12) {
                sceKernelDebugOutText(0, v.finished ? "[Heater] GPU idle, leaving\n" : "[Heater] leaving without an answer from the miner\n");
                pad.close();
                sceSystemServiceLoadExec("exit", nullptr);
                for (;;) usleep(100000);
            }
            std::snprintf(v.title, sizeof(v.title), "Closing");
            std::snprintf(v.detail, sizeof(v.detail), "Letting the GPU finish first");
        }
        if (!v.finished && t - ticked >= 30) { sceSystemServicePowerTick(); ticked = t; }   // no rest mode while it works
        if (!ok) { usleep(500000); continue; }
        look.ask(t, menu);
        screen.render(v, (float) t, menu);
        display.present(screen.renderer);
        look.save(display.width(), display.height(), menu);
        if (!display.swap()) usleep(16000);         // normally paces the loop at the TV's 60 Hz
    }
}
