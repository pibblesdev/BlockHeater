// PC test: presses the buttons in the settings, as app.cpp passes them on. Build and run: test/menu.sh
#include "menu.hpp"
#include "pool.h"
#include "news.h"
#include <cstdio>
#include <string>
#include <sys/stat.h>
static struct settings now = { 100, 2, 1, 0, 1 };
static std::string saved_monero, saved_bitcoin;
static bool disk_full = false;
extern "C" {
void heater_log(const char *, ...) {}
bool rate_get(struct rate *) { return false; }
void news_money(double * a, double * b) { *a = *b = 0; }
void settings_get(struct settings * s) { *s = now; }
void settings_set(struct settings s, bool) { now = s; if (now.watts > WATTS_MAX) now.watts = WATTS_MAX; if (now.watts < WATTS_MIN) now.watts = WATTS_MIN; if (now.fan > FAN_LEVELS) now.fan = FAN_LEVELS; if (now.fan < 1) now.fan = 1; }
void pool_address(char out[100]) { std::snprintf(out, 100, "%s", saved_bitcoin.c_str()); }
bool pool_set_address(const char * a) { if (disk_full) return false; saved_bitcoin = a; return true; }
void monero_address(char out[128]) { std::snprintf(out, 128, "%s", saved_monero.c_str()); }
bool monero_set_address(const char * a) { if (disk_full || !monero_address_ok(a)) return false; saved_monero = a; return true; }
}
static int bad;
static void check(bool ok, const char * what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; }
static Menu m = {};
static Repeat b;
static void tap(uint32_t key) { b.t += 0.1; b.down = b.fresh = key; m.press(b); b.t += 0.02; b.down = b.fresh = 0; m.press(b); }
static void hold(uint32_t key, double seconds) {        // 120 readings a second
    b.down = b.fresh = key; m.press(b); b.fresh = 0;
    for (int i = 0; i < seconds * 120; ++i) { b.t += 1 / 120.0; m.press(b); }
    b.down = 0; m.press(b);
}
static void go(int row) { while (m.row < row) tap(kPadDown); while (m.row > row) tap(kPadUp); }
static void type(const std::string & text) {
    const Keyboard k = keyboard(m.page);
    for (const char c : text) {
        const int to = (int) (std::strchr(k.keys, c) - k.keys);
        for (int i = 0; m.key / k.wide != to / k.wide && i < 9; ++i) tap(kPadDown);
        for (int i = 0; m.key != to && i < 19; ++i) tap(kPadRight);
        tap(kCross);
    }
}
int main(int, char ** argv) {
    const std::string file = std::string(argv[1]) + "/menu-prices.conf";
    std::remove(file.c_str());
    prices_load(file.c_str());
    m.open = true;
    tap(kPadRight); check(now.watts == 110, "heat up"); tap(kPadLeft); tap(kPadLeft); check(now.watts == 90, "heat down");
    hold(kPadRight, 3); check(now.watts == 150, "held, up to the most");
    go(ROW_FAN); tap(kPadRight); check(now.fan == 3 && now.watts == 150, "the fan");
    go(ROW_NEWS); tap(kCross); check(!now.news && now.monero, "headlines off with X"); tap(kPadRight); check(now.news, "and on with right"); tap(kPadRight); check(now.news, "right again changes nothing");
    go(ROW_MONERO); tap(kPadLeft); check(!now.monero && now.news, "Monero off"); tap(kCross); check(now.monero, "and on");
    go(ROWS - 1); tap(kPadDown); check(m.row == ROWS - 1, "the last line"); tap(kCross); check(m.page == PAGE_CREDITS, "credits"); tap(kCircle); check(m.page == PAGE_MAIN && m.open, "and back");

    const std::string monero = std::string("44Cr7eA4T1aZX76WBH5GnLfE4Htagn2mS1oDExNjpcMrM28uD6") + "J2UWY9bPQg373YzeRRNjgMWjiwuFqprHNcVAL8NNjf2mq", bitcoin = "bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4";
    go(ROW_MONERO_ADDRESS); tap(kCross); check(m.page == PAGE_MONERO && !m.text[0], "the Monero page starts empty");
    for (int i = 0; i < 400; ++i) { tap(i % 7 ? kPadRight : kPadDown); if (m.key < 0 || m.key >= 58) { check(false, "the key is on the grid"); break; } }
    for (int i = 0; i < 400; ++i) { tap(i % 7 ? kPadLeft : kPadUp); if (m.key < 0 || m.key >= 58) { check(false, "the key is on the grid"); break; } }
    type(monero.substr(0, 94)); tap(kOptions); check(m.page == PAGE_MONERO && saved_monero.empty(), "one character short: not saved");
    type("r"); tap(kOptions); check(m.page == PAGE_MONERO && saved_monero.empty(), "a wrong last character: not saved");
    tap(kSquare); type(monero.substr(94)); check(monero == m.text, "typed on the grid");
    disk_full = true; tap(kOptions); check(m.page == PAGE_MONERO && m.failed, "it says when it can't be saved"); disk_full = false;
    tap(kOptions); check(m.page == PAGE_MAIN && saved_monero == monero && !m.failed, "saved");
    tap(kCross); check(monero == m.text, "opened again, the address is there"); hold(kSquare, 20); check(!m.text[0], "held, Square deletes it all"); tap(kCircle); check(saved_monero == monero, "Cancel keeps the old one");
    for (int i = 0; i < 1; ++i) { tap(kCross); hold(kSquare, 20); for (int n = 0; n < 130; ++n) tap(kCross); check(std::strlen(m.text) == 106, "never longer than an address"); tap(kCircle); }
    go(ROW_BITCOIN); tap(kCross); check(!std::strcmp(m.text, "bc1"), "the Bitcoin page starts with bc1"); hold(kSquare, 2); check(!std::strcmp(m.text, "bc1"), "which stays");
    type(bitcoin.substr(3)); tap(kOptions); check(m.page == PAGE_MAIN && saved_bitcoin == bitcoin, "a Bitcoin address");

    struct prices p; struct rate r;
    go(ROW_PRICE); tap(kCross); check(m.page == PAGE_PRICE && !price_now(&r), "the price page, and no price yet");
    tap(kPadDown); check(m.line == 0, "without a plan there is only one line");
    tap(kPadRight); tap(kPadDown); tap(kPadRight); tap(kPadRight); tap(kPadLeft); check(price_now(&r) && r.cents == 10.1, "one price, in tenths of a cent");
    hold(kPadRight, 60); prices_get(&p); check(p.tenths[0] == PRICE_MOST, "held, up to the most"); hold(kPadLeft, 60); prices_get(&p); check(p.tenths[0] == 0, "and down to nothing");
    hold(kPadUp, 1); hold(kPadRight, 2); prices_get(&p); check(p.plan == PRICE_HOURS && m.line == 0, "by the hour");
    for (int i = 0; i < 9; ++i) tap(kPadDown);
    check(m.line == 5, "down to the weekend"); tap(kPadLeft); check(m.hour == 23, "round to the last hour"); tap(kCross); tap(kCross);
    prices_get(&p); check(p.week[1][23] == '3' && p.week[0][23] == '1', "X changes that hour only"); tap(kCross); prices_get(&p); check(p.week[1][23] == '1', "and round again");
    tap(kPadUp); tap(kCross); prices_get(&p); check(p.week[0][23] == '2', "a weekday hour");
    tap(kCircle); check(m.page == PAGE_MAIN && m.open, "Done");
    struct prices none = p, back; none.plan = PRICE_NONE; prices_set(&none, false); prices_load(file.c_str()); prices_get(&back); check(!std::memcmp(&p, &back, sizeof p), "the prices were written down");
    tap(kCross); check(m.line == 0, "opens at the top"); hold(kPadLeft, 0.1); tap(kPadLeft); prices_get(&p); check(p.plan == PRICE_NONE, "no price again"); tap(kOptions); check(!price_now(&r), "and none is shown");
    const std::string folder = std::string(argv[1]) + "/menu-connection"; mkdir(folder.c_str(), 0755); std::remove((folder + "/pool.txt").c_str()); std::remove((folder + "/connection.txt").c_str());
    connection_load(folder.c_str()); struct connection c;
    go(ROW_CONNECTION); tap(kCross); check(m.page == PAGE_CONNECTION && !m.connection.relay, "the connection page, direct");
    tap(kPadRight); connection_get(&c); check(c.relay && !m.failed, "through a relay"); tap(kPadLeft); connection_get(&c); check(!c.relay, "direct again"); tap(kCross); connection_get(&c); check(c.relay, "X switches too");
    tap(kPadDown); tap(kCross); check(m.page == PAGE_RELAY && !m.text[0], "the relay's address"); type("192.168.1.2"); tap(kCross); type("0"); tap(kSquare); tap(kSquare); type("0"); tap(kOptions);
    connection_get(&c); check(m.page == PAGE_CONNECTION && !std::strcmp(c.address, "192.168.1.20") && c.relay, "typed and saved");
    tap(kCross); type("."); tap(kOptions); check(m.page == PAGE_RELAY, "a wrong one is not saved"); tap(kCircle); connection_get(&c); check(m.page == PAGE_CONNECTION && !std::strcmp(c.address, "192.168.1.20"), "Cancel goes back one page");
    tap(kCross); hold(kSquare, 5); tap(kOptions); connection_get(&c); check(!c.address[0], "emptied"); tap(kCircle); check(m.page == PAGE_MAIN && m.open, "Done");
    tap(kOptions); check(!m.open, "Options closes the settings");
    m.open = true; m.page = PAGE_WELCOME; tap(kPadUp); check(m.page == PAGE_WELCOME, "the welcome page waits"); tap(kCircle); check(!m.open, "Just heat");
    m.open = true; m.page = PAGE_WELCOME; tap(kCross); check(m.open && m.page == PAGE_MAIN && m.row == ROW_BITCOIN, "or on to the addresses");
    std::remove(file.c_str());
    return bad != 0;
}
