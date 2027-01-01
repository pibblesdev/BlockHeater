// Monero's part with its pool: does it work, and does it stop when it must? See test/monero.sh.
#include "monero.h"
#include "monero_pool.h"
#include "view.h"
#include "connection.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <arpa/inet.h>
#include <pthread.h>
#include <unistd.h>
static std::atomic<int> on{ 1 };
static std::atomic<bool> allow{ true };
extern "C" void settings_get(struct settings *s) { *s = { 100, 2, on, 0, 1 }; }
void heater_log(const char *fmt, ...) { va_list a; va_start(a, fmt); std::vprintf(fmt, a); va_end(a); std::puts(""); std::fflush(stdout); }
extern "C" enum reach connection_to(enum place, struct sockaddr_in *a) { *a = {}; a->sin_family = AF_INET; const char *h = std::getenv("RELAY"), *p = std::getenv("MONERO_PORT"); a->sin_port = htons((uint16_t) (p ? std::atoi(p) : 3335)); return inet_pton(AF_INET, h ? h : "127.0.0.1", &a->sin_addr) == 1 ? REACH_OK : REACH_NO_RELAY; }
extern "C" unsigned connection_version(void) { return 1; }
static void check(bool ok, const char *what) { std::printf("%s: %s\n", ok ? "ok" : "FAILED", what); std::fflush(stdout); if (!ok) std::_Exit(1); }
static double in_a_while(int ms) { const double n = monero_done(); usleep(ms * 1000); return monero_done() - n; }
static struct monero_view now() { struct monero_view v; monero_pool_get(&v); return v; }
template <class F> static bool until(int seconds, F f) { for (int i = 0; i < seconds * 10; i++) { if (f()) return true; usleep(100000); } return f(); }
int main(int argc, char **argv) {
    const bool real = argc > 2 && !std::strcmp(argv[2], "real");
    pthread_t th;
    pthread_create(&th, nullptr, [](void *) -> void * { for (;;) { if (allow) monero_allow(true); usleep(250000); } return nullptr; }, nullptr);
    if (argc > 2 && !std::strcmp(argv[2], "deny")) {
        monero_pool_start(argv[1]); sleep(3);
        check(now().mood == MONERO_CONNECTS && monero_state() == MONERO_OFF, "a pool that says no: nothing is started");
        monero_pool_stop(); check(now().mood == MONERO_IS_OFF, "stops");
        std::remove(argv[1]); monero_pool_start(argv[1]);
        check(now().mood == MONERO_NOBODY, "without an address nothing is mined");
        std::ofstream(argv[1]) << "nonsense"; monero_pool_start(argv[1]);
        check(now().mood == MONERO_BROKEN, "a damaged address file is not used");
        std::string other = "4FvJeK1st5DPA6CHmv21ghE1YFFBD9T3tQ5GmDbPWFtE9D48Bh"; other += "9CVGDd6GACTnAJ7QEzYM1MVtLAsiJsks8L4P9TSEUsXeS9n4xH6SG6mD";
        check(!monero_set_address("4nonsense") && now().mood == MONERO_BROKEN, "a wrong address is not taken");
        check(monero_set_address(other.c_str()) && until(5, [] { return now().mood == MONERO_CONNECTS; }), "an address entered while it runs is used at once");
        std::string saved; std::ifstream(argv[1]) >> saved; check(saved == other, "and saved");
        monero_pool_stop(); return 0;
    }
    monero_pool_start(argv[1]);
    check(until(60, [] { return now().mood == MONERO_PREPARES; }), "gets work and prepares");
    if (!real) {
        monero_pool_stop();
        check(monero_state() == MONERO_OFF, "stops while it prepares");
        monero_pool_start(argv[1]);
    }
    check(until(90, [] { return now().mood == MONERO_WORKS; }), "ready");
    if (real) {
        monero_threads(argc > 3 ? std::atoi(argv[3]) : 4);
        const double n = monero_done();
        until(argc > 4 ? std::atoi(argv[4]) : 60, [] { return now().accepted >= 3 || now().rejected; });
        std::printf("%.0f guesses, %u accepted, %u turned down\n", monero_done() - n, now().accepted, now().rejected);
        check(now().accepted > 0 && !now().rejected, "the real pool agrees with our answers");
        monero_pool_stop(); return 0;
    }
    check(until(30, [] { return now().accepted >= 3; }), "tickets are accepted");
    allow = false; usleep(2400000);
    check(in_a_while(1000) == 0, "stops by itself 2 s after the last permission");
    monero_allow(true); usleep(300000); check(in_a_while(1000) > 0, "goes on when allowed again");
    monero_allow(false); usleep(300000); check(in_a_while(1000) == 0, "stops at once when it is not allowed");
    allow = true;
    check(until(10, [] { return in_a_while(500) > 0; }) && monero_check(), "answers still right");
    std::ofstream(std::getenv("NEWKEY")) << "x";
    check(until(20, [] { return now().mood == MONERO_PREPARES; }), "a new key: a new table");
    const unsigned before = now().accepted;
    check(until(90, [=] { return now().accepted > before + 2; }), "tickets are accepted with the new key");
    on = 0;
    check(until(10, [] { return now().mood == MONERO_IS_OFF; }) && monero_state() == MONERO_OFF, "switched off: all gone");
    on = 1;
    check(until(90, [] { return now().mood == MONERO_WORKS; }), "switched on again");
    monero_pool_stop();
    check(monero_state() == MONERO_OFF && now().mood == MONERO_IS_OFF && !now().rejected, "stops while it works, nothing was turned down");
    return 0;
}
