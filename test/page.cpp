#include <unistd.h>
// Pictures of the page with made-up numbers, on the PC: page <fonts> <folder>. SPDX-License-Identifier: GPL-3.0-or-later
#include "screen.hpp"
#include "pool.h"
#include "monero_pool.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#include "gfx/gl_program.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
extern "C" {
void pool_get(struct pool_view * p) { std::memset(p, 0, sizeof *p); p->state = POOL_LIVE; p->accepted = 39; p->needed = 1.267e14; p->height = 982413; }

int news_get(struct headline * out, unsigned * version) {
    if (*version || std::getenv("NO_NEWS")) return -1;     // NO_NEWS=1: the picture for the README
    *version = 1;
    for (int i = 0; i < 3; ++i) { std::strcpy(out[i].source, "Test"); std::snprintf(out[i].text, sizeof out[i].text, "Headline number %d of 3", i + 1); }
    return 3;
}
int address_script(const char *, uint8_t *) { return 0; }
void pool_address(char out[100]) { out[0] = 0; }
bool pool_set_address(const char *) { return false; }
void monero_address(char out[128]) { out[0] = 0; }
bool monero_set_address(const char *) { return false; }
void news_money(double * a, double * b) { *a = *b = 0; }
void heater_log(const char *, ...) {}
void settings_get(struct settings *) {}
void settings_set(struct settings, bool) {}
}
static struct monero_view monero_now;
static bool server = true;      // the relay computer tells the price
static struct rate rate_now = { 10.0, 1, "Mon 7 AM" };
bool rate_get(struct rate * r) { *r = rate_now; return server; }
void monero_pool_get(struct monero_view * m) { *m = monero_now; }
int main(int, char ** argv) {
    auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay d = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    EGLint a, b;
    const EGLint attrs[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
    if (!eglInitialize(d, &a, &b) || !eglBindAPI(EGL_OPENGL_API)) return 1;
    EGLContext c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attrs);
    if (!c || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) return 1;
    hui::gfx::set_glsl_prefix("#version 450 core\n");
    GLuint fb, rb;
    glGenFramebuffers(1, &fb); glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 1920, 1080);
    glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    stbi_flip_vertically_on_write(1);
    static Screen screen;
    if (!screen.init(argv[1], access("private/rat-dance.gif", F_OK) ? "assets/rat-dance.gif" : "private/rat-dance.gif")) return 1;
    // Idle, Bitcoin at 40%, Bitcoin at 80%, both at full.
    static const struct { const char * name; double mhs, hs; int percent, threads, cpu; float watts; bool menu = false; int rat = 0; int row = ROW_MONERO, turn = 0, page = 0, plan = 0; } parts[] = { { "1-idle", 0, 0, 0, 0, 41, 9 }, { "2-some", 740, 0, 40, 0, 66, 78 }, { "3-bitcoin", 1482, 0, 80, 0, 79, 128 }, { "4-both", 1850, 2550, 100, 12, 86, 152 }, { "5-menu", 1850, 2550, 100, 12, 86, 152, true }, { "6-rat", 1850, 2550, 100, 12, 86, 152, false, 1 }, { "7-rat-idle", 0, 0, 0, 0, 41, 9, false, 1 }, { "8-rat-some", 740, 0, 40, 0, 66, 78, false, 1 }, { "9-credits", 1850, 2550, 100, 12, 86, 152, true, 0, ROW_CREDITS, 0, PAGE_CREDITS }, { "10-fan", 1482, 0, 80, 0, 79, 128, true, 0, ROW_FAN },
        { "11-news", 1482, 0, 80, 0, 79, 128 }, { "12-news-next", 1482, 0, 80, 0, 79, 128, false, 0, ROW_MONERO, 1 }, { "13-news-before", 1482, 0, 80, 0, 79, 128, false, 0, ROW_MONERO, -1 },
        { "14-monero-address", 1482, 0, 80, 0, 79, 128, true, 0, ROW_MONERO_ADDRESS, 0, PAGE_MONERO }, { "15-monero-valid", 1482, 0, 80, 0, 79, 128, true, 0, ROW_MONERO_ADDRESS, 0, PAGE_MONERO, 1 }, { "16-bitcoin-address", 1482, 0, 80, 0, 79, 128, true, 0, ROW_BITCOIN, 0, PAGE_BITCOIN },
        { "17-price-none", 1482, 0, 80, 0, 79, 128, true, 0, ROW_PRICE, 0, PAGE_PRICE, 0 }, { "18-price-one", 1482, 0, 80, 0, 79, 128, true, 0, ROW_PRICE, 0, PAGE_PRICE, 1 }, { "19-price-hours", 1482, 0, 80, 0, 79, 128, true, 0, ROW_PRICE, 0, PAGE_PRICE, 2 }, { "20-price-weekend", 1482, 0, 80, 0, 79, 128, true, 0, ROW_PRICE, 0, PAGE_PRICE, 3 },
        { "21-first-time", 1482, 0, 80, 0, 79, 128 }, { "22-first-settings", 1482, 0, 80, 0, 79, 128, true, 0, ROW_PRICE }, { "24-connection", 1482, 0, 80, 0, 79, 128, true, 0, ROW_CONNECTION, 0, PAGE_CONNECTION, 0 }, { "25-connection-relay", 1482, 0, 80, 0, 79, 128, true, 0, ROW_CONNECTION, 0, PAGE_CONNECTION, 1 }, { "26-relay", 1482, 0, 80, 0, 79, 128, true, 0, ROW_CONNECTION, 0, PAGE_RELAY }, { "27-welcome", 740, 0, 40, 0, 66, 78, true, 0, ROW_HEAT, 0, PAGE_WELCOME },
        { "23-one-price", 1482, 0, 80, 0, 79, 128, false, 0, ROW_HEAT, 0, 0, 1 } };
    float t = 0;
    const char * only = std::getenv("ONLY");        // one picture: ONLY=19
    for (const auto & p : parts) {
        if (only && std::strncmp(p.name, only, std::strlen(only))) continue;
        const bool first_time = !std::strncmp(p.name, "21", 2) || !std::strncmp(p.name, "22", 2);
        server = !first_time;
        struct prices prices;
        prices_get(&prices);
        prices.plan = p.page == PAGE_MONERO ? 0 : std::min(p.plan, 2);
        prices_set(&prices, false);
        monero_now = { p.hs > 0 ? MONERO_WORKS : p.mhs > 1000 ? MONERO_PREPARES : MONERO_IS_OFF, 214, 0, 3839891, 72000, 0 };
        for (int i = 0; i < 450; ++i, t += 0.1f) {
            struct view v = {};
            v.mood = p.percent ? MOOD_HOT : MOOD_BUSY;
            std::snprintf(v.title, sizeof v.title, "%s", p.percent ? "Heating and mining" : "Starting"); std::snprintf(v.detail, sizeof v.detail, "%s", p.percent == 100 ? "Every guess counts" : p.name);
            v.reading = true; v.live = p.percent > 0; v.cpu = p.cpu; v.soc = p.cpu - 7; v.soc_id = 12; v.soc_average = (float) p.cpu - 17; v.limit = 92; v.watts = p.watts + 2 * std::sin(t); v.fan = 0.27f; v.compare = v.blocks = CHECK_OK;
            v.percent = p.percent; v.set = { 150, 2, 1, p.rat, !first_time }; v.priced = !first_time; v.mhs = p.mhs * (1 + 0.004 * std::sin(t * 0.7)); v.monero_hs = p.hs * (1 + 0.01 * std::sin(t)); v.monero_threads = p.threads; v.running = (int) t; v.cost = first_time ? 0 : p.hs > 0 ? 1.234 : p.mhs > 1000 ? 0.263 : 0.004; v.earned = p.hs > 0 ? 0.187 : p.mhs > 1000 ? 0.0042 : 0; v.tried = 3e12; v.best = 715.9;
            if (i % 10 == 0) screen.sample(v);
            Menu menu = {};
            menu.open = p.menu; menu.row = p.row; menu.page = p.page; menu.set = v.set; menu.prices = prices; menu.key = 30;
            menu.line = p.plan == 3 ? 5 : p.plan == 2 ? 4 : p.plan; menu.hour = 17;
            if (p.page == PAGE_MONERO) std::snprintf(menu.text, sizeof menu.text, "%.*s%s", p.plan ? 50 : 37, "44Cr7eA4T1aZX76WBH5GnLfE4Htagn2mS1oDExNjpcMrM28uD6", p.plan ? "J2UWY9bPQg373YzeRRNjgMWjiwuFqprHNcVAL8NNjf2mq" : "");
            menu.connection.relay = p.page == PAGE_CONNECTION && p.plan == 1;
            if (p.page == PAGE_RELAY) { std::strcpy(menu.text, "192.168.1.20"); menu.key = 3; }
            if (p.page == PAGE_BITCOIN) std::strcpy(menu.text, "bc1qw508d6qejxtdg4y5r3zarv");
            if (p.turn && i >= 440 && i < 444) screen.turn_news(p.turn);     // four presses: round the list of three and one on
            screen.render(v, t, menu);
            if (i % 50 && i != 449) continue;
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            screen.renderer.present(fb, 1920, 1080);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        std::vector<unsigned char> px(1920 * 1080 * 4);
        glReadPixels(0, 0, 1920, 1080, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (size_t k = 3; k < px.size(); k += 4) px[k] = 255;
        char name[256]; std::snprintf(name, sizeof name, "%s/%s.png", argv[2], p.name);
        stbi_write_png(name, 1920, 1080, 4, px.data(), 1920 * 4);
        std::printf("%s (GL error %x)\n", name, glGetError());
    }
    return 0;
}
