// PC run of the whole app: the real miner on the PC's Vulkan, the real screen off-screen, pictures to build/shots.
// The context code is from PS5LM's preview_main.cpp.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/screen.hpp"
#include "../src/scene.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#include "gfx/gl_program.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <unistd.h>
extern "C" const char * app_file(const char * name) { return name; }

int main(int argc, char ** argv) {
    const std::string kit = argv[1], out = argv[2];
    const int most = argc > 3 ? atoi(argv[3]) : 60;
    auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay d = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    EGLint a, b;
    const EGLint attrs[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
    if (!eglInitialize(d, &a, &b) || !eglBindAPI(EGL_OPENGL_API)) return 1;
    EGLContext c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attrs);
    if (!c || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) return 1;
    hui::gfx::set_glsl_prefix("#version 450 core\n");
    static Screen screen;
    if (!screen.init(kit, access("private/rat-dance.gif", F_OK) ? "assets/rat-dance.gif" : "private/rat-dance.gif")) { std::puts("screen failed"); return 1; }
    GLuint fb, rb;
    glGenFramebuffers(1, &fb);
    glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 1920, 1080);
    glBindFramebuffer(GL_FRAMEBUFFER, fb);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    if (argc > 4 && !strcmp(argv[3], "icon")) {     // the app's icon: the cube alone, drawn large and halved
        const auto dark = hui::gfx::Color::rgb(0x121417);
        hui::gfx::BackdropSpec back;
        back.mode = hui::gfx::BackdropMode::gradient;
        back.colors[0] = back.colors[1] = back.colors[2] = dark;
        hui::gfx::DrawList l;
        l.clear();
        l.rounded_rect({ 0, 0, 1920, 1080 }, 0, dark);
        Blocks blocks(argc > 6 ? (unsigned) atoi(argv[6]) : 1);
        for (float t = 0; t < (argc > 5 ? (float) atof(argv[5]) : 40); t += 0.1f) blocks.step(0.1f);
        draw_cube(l, { 960, 540 + 425, 425, (float) atof(argv[4]), 0, 0.8f, 0, 3.3f, 0, blocks, false });
        screen.renderer.begin();
        screen.renderer.backdrop(back);
        screen.renderer.draw(l);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        screen.renderer.present(fb, 1920, 1080);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        std::vector<unsigned char> big(1024 * 1024 * 4), icon(512 * 512 * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(448, 28, 1024, 1024, GL_RGBA, GL_UNSIGNED_BYTE, big.data());
        for (int y = 0; y < 512; ++y) for (int x = 0; x < 512; ++x) for (int k = 0; k < 3; ++k) {
            const auto at = [&](int i, int j) { return (int) big[(size_t) (((2 * y + j) * 1024 + 2 * x + i) * 4 + k)]; };
            icon[(size_t) ((y * 512 + x) * 3 + k)] = (unsigned char) ((at(0, 0) + at(1, 0) + at(0, 1) + at(1, 1) + 2) / 4);
        }
        stbi_flip_vertically_on_write(1);
        return !stbi_write_png(out.c_str(), 512, 512, 3, icon.data(), 512 * 3);
    }
    pthread_t th;
    pthread_create(&th, nullptr, [](void *) -> void * { miner_run(); return nullptr; }, nullptr);
    std::vector<unsigned char> px(1920 * 1080 * 4);
    stbi_flip_vertically_on_write(1);
    std::string last;
    int shots = 0, after = 0;
    for (int i = 0; i < most * 10 && after < 12; ++i) {
        if (argc > 4 && i == 10 * atoi(argv[4])) { std::puts("stop asked"); miner_stop(); }
        struct view v;
        if (i == 330 && !getenv("NO_DPAD")) { settings s; settings_get(&s); settings_set({ 100, 3, s.monero, s.rat, s.news }, false); }      // as if the d-pad was used
        if (const char * n = getenv("NEWS")) if (i > 200 && i % 20 == 0) screen.turn_news(atoi(n));       // as if left or right was pressed
        view_get(&v);
        if (i % 10 == 0) screen.sample(v);
        Menu menu = {};
        if (const char * m = getenv("MENU")) { menu.open = v.running > 8; menu.row = 2; menu.page = atoi(m) > 1 ? PAGE_BITCOIN : PAGE_MAIN; menu.key = 12; std::snprintf(menu.text, sizeof menu.text, "%.*s", atoi(m) > 2 ? atoi(m) : 42, "bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4"); }
        settings_get(&menu.set);
        screen.render(v, (float) i / 10, menu);
        glBindFramebuffer(GL_FRAMEBUFFER, fb);
        screen.renderer.present(fb, 1920, 1080);
        if (v.finished) ++after;
        const std::string now = std::string(v.title) + (v.live ? "L" : "") + (v.running > 15 ? "m" : "") + (v.compare == CHECK_RUNNING && v.progress > 0.4f ? "c" : "") + (after > 10 ? "z" : "");
        static int since = 0;
        since = now == last ? since + 1 : 0;
        last = now;
        if (since == 8) {
            glBindFramebuffer(GL_FRAMEBUFFER, fb);
            glReadPixels(0, 0, 1920, 1080, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            for (size_t k = 3; k < px.size(); k += 4) px[k] = 255;
            char name[256];
            std::snprintf(name, sizeof name, "%s/%02d.png", out.c_str(), ++shots);
            stbi_write_png(name, 1920, 1080, 4, px.data(), 1920 * 4);
            std::printf("shot %s: %s (GL error %x)\n", name, v.title, glGetError());
        }
        usleep(100000);
    }
    return 0;
}
