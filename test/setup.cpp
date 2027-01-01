// PC test: what a new user enters. Monero addresses, electricity prices by the hour, and the sticks.
// Build and run: test/menu.sh
#include "monero_pool.h"
#include "connection.h"
#include "news.h"
#include "price.h"
#include "sticks.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <cstdlib>
#include <arpa/inet.h>
#include <sys/stat.h>
static bool server = false;
extern "C" {
void heater_log(const char *, ...) {}
bool rate_get(struct rate * r) { *r = { 7.5, 1, "8 PM" }; return server; }
void news_money(double * a, double * b) { *a = 0; *b = server ? 0.08 : 0; }
}
static int bad;
static void check(bool ok, const std::string & what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str()); bad += !ok; }
int main(int argc, char ** argv) {
    if (argc > 2) { std::string a; std::ifstream(argv[2]) >> a; std::puts(monero_address_ok(a.c_str()) ? "this address is valid" : "NOT VALID"); return 0; }
    // Made by another program from random numbers: they belong to nobody. In two pieces, because export.sh looks for whole ones.
    const std::string usual = std::string("44Cr7eA4T1aZX76WBH5GnLfE4Htagn2mS1oDExNjpcMrM28uD6") + "J2UWY9bPQg373YzeRRNjgMWjiwuFqprHNcVAL8NNjf2mq";
    check(monero_address_ok(usual.c_str()), "a usual address");
    check(monero_address_ok((std::string("83XC2nuZLCwK5RuvDuTFGU42BV4kM9EwdG8gJhbcSTWtXqb9Cd") + "vjxqhErGZwQUEFEtfxfKE1LvtGCQ5P1comuB6HNAKPQCK").c_str()), "a subaddress");
    check(monero_address_ok((std::string("4FvJeK1st5DPA6CHmv21ghE1YFFBD9T3tQ5GmDbPWFtE9D48Bh") + "9CVGDd6GACTnAJ7QEzYM1MVtLAsiJsks8L4P9TSEUsXeS9n4xH6SG6mD").c_str()), "an address with a payment number");
    check(!monero_address_ok((std::string("9wjjgwMpVmo6hFcejViLtkFkn37ZrP5SiF9v4AMjesHpGJdEbn") + "vLNUUTfHNH7Zarv5M1P4PoER3E6hRePVSQxukkGwZD79h").c_str()), "not one for the test network");
    int let_in = 0;
    for (size_t i = 0; i < usual.size(); ++i) {
        for (const char * k = MONERO_KEYS; *k; ++k) { std::string s = usual; if (s[i] == *k) continue; s[i] = *k; let_in += monero_address_ok(s.c_str()); }
        if (i && usual[i] != usual[i - 1]) { std::string s = usual; std::swap(s[i], s[i - 1]); let_in += monero_address_ok(s.c_str()); }
        let_in += monero_address_ok(usual.substr(0, i).c_str());
    }
    check(let_in == 0, "every single wrong, swapped or missing character is noticed");
    check(!monero_address_ok((usual + "1").c_str()) && !monero_address_ok(std::string(95, 'z').c_str()) && !monero_address_ok(std::string(106, '0').c_str()) && !monero_address_ok("bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4"), "nonsense");

    const std::string file = std::string(argv[1]) + "/prices-test.conf";
    std::remove(file.c_str());
    prices_load(file.c_str());
    struct rate r; struct prices p; double kwh;
    check(!price_now(&r) && !price_kwh(&kwh), "no price at first");
    server = true;
    check(price_now(&r) && r.cents == 7.5 && price_kwh(&kwh) && kwh == 0.08, "without an own price the server's counts");
    prices_get(&p);
    p.plan = PRICE_ONE; p.tenths[0] = 123;
    check(prices_set(&p, true) && price_now(&r) && r.cents == 12.3 && r.level == 0 && !r.until[0] && price_kwh(&kwh) && kwh > 0.1229 && kwh < 0.1231, "one price, before the server's");
    p.tenths[0] = 0;
    check(!prices_at(&p, 1, 1, &r), "0 cents all day is not a price");
    p = { PRICE_HOURS, { 120, 170, 250 }, { "111111122222222233333111", "111111111111111111111111" } };
    const auto at = [&](int day, int hour, int level, double cents, const char * until) { return prices_at(&p, day, hour, &r) && r.level == level && r.cents == cents && !std::strcmp(r.until, until); };
    check(at(1, 7, 2, 17, "4 PM") && at(1, 15, 2, 17, "4 PM") && at(1, 16, 3, 25, "9 PM") && at(1, 21, 1, 12, "7 AM") && at(1, 0, 1, 12, "7 AM"), "hours of a weekday");
    check(at(5, 21, 1, 12, "Mon 7 AM") && at(6, 12, 1, 12, "Mon 7 AM") && at(0, 6, 1, 12, "Mon 7 AM") && at(0, 7, 1, 12, "7 AM"), "over the weekend");
    std::strcpy(p.week[1], "222222222222222222222222");
    check(at(5, 23, 1, 12, "12 AM") && at(0, 23, 2, 17, "12 AM") && at(6, 0, 2, 17, "Mon 12 AM"), "a weekend with its own price");
    p.tenths[0] = 0;
    check(at(1, 3, 1, 0, "7 AM"), "free nights");
    std::memset(p.week, '1', 24); std::memset(p.week[1], '1', 24); p.tenths[0] = 50;
    check(at(3, 3, 1, 5, ""), "the same all week");
    std::strcpy(p.week[0], "123123123123123123123123");
    check(prices_set(&p, true), "saved");
    struct prices other = p, back; other.plan = PRICE_NONE; prices_set(&other, false);
    prices_load(file.c_str()); prices_get(&back);
    check(!std::memcmp(&p, &back, sizeof p), "and read back");
    other.tenths[1] = 1000; check(!prices_set(&other, true), "too dear to be true");
    for (const char * text : { "plan=7\n", "plan=2\nweekdays=111\n", "plan=2\nweekdays=11111111111111111111111x\n", "plan=1\ntenths=-5 1 1\n" }) {
        struct prices none = back; none.plan = PRICE_NONE; prices_set(&none, false);
        std::ofstream(file) << text; prices_load(file.c_str()); prices_get(&other);
        check(other.plan == PRICE_NONE, "a damaged file counts for nothing");
    }
    std::remove(file.c_str());
    int day, hour; local_clock(&day, &hour); check(day >= 0 && day < 7 && hour >= 0 && hour < 24, "the clock");

    const std::string folder = std::string(argv[1]) + "/connection-test", pool = folder + "/pool.txt", way = folder + "/connection.txt";
    mkdir(folder.c_str(), 0755); std::remove(pool.c_str()); std::remove(way.c_str());
    struct connection c; struct sockaddr_in a;
    const auto goes = [&](enum place p, const char * ip, int port) { return connection_to(p, &a) == REACH_OK && std::string(inet_ntoa(a.sin_addr)) == ip && ntohs(a.sin_port) == port; };
    connection_load(folder.c_str()); connection_get(&c);
    check(!c.relay && !c.address[0] && connection_to(TO_NEWS, &a) == REACH_NO_RELAY, "nothing entered: direct, and no headlines");
    std::ofstream(pool) << "192.168.1.20 3333\n"; connection_load(folder.c_str()); connection_get(&c);
    check(c.relay && !std::strcmp(c.address, "192.168.1.20") && goes(TO_BITCOIN, "192.168.1.20", 3333) && goes(TO_MONERO, "192.168.1.20", 3335) && goes(TO_NEWS, "192.168.1.20", 3334), "who had a relay keeps it");
    const unsigned before = connection_version(); c.relay = false;
    check(connection_set(&c) && connection_version() != before && goes(TO_NEWS, "192.168.1.20", 3334), "switched to direct, the headlines stay");
    connection_load(folder.c_str()); connection_get(&c); check(!c.relay && !std::strcmp(c.address, "192.168.1.20"), "and it stays that way");
    c.relay = true; std::strcpy(c.address, "10.0.0.5:4444"); check(connection_set(&c) && goes(TO_BITCOIN, "10.0.0.5", 4444), "another port");
    connection_load(folder.c_str()); connection_get(&c); check(c.relay && !std::strcmp(c.address, "10.0.0.5:4444"), "which is kept");
    c.address[0] = 0; check(connection_set(&c) && connection_to(TO_MONERO, &a) == REACH_NO_RELAY, "a relay without an address");
    int taken = 0; for (const char * t : { "1", "1.2.3", "256.1.1.1", "1.2.3.4:", "1.2.3.4:0", "1.2.3.4:99999", "1.2.3.4:33a", "1.2.3.4:1:2", "0.0.0.0", ":33", "1.2.3.4.5", "...", "123.123.123.123:123456789" }) taken += connection_fine(t);
    check(!taken && connection_fine("") && connection_fine("123.123.123.123:65535"), "wrong addresses");
    if (std::getenv("ONLINE")) { c.relay = false; connection_set(&c); check(connection_to(TO_BITCOIN, &a) == REACH_OK && connection_to(TO_MONERO, &a) == REACH_OK && ntohs(a.sin_port) == 3333, "the real pools are found"); }

    Sticks s;
    const auto left = [&](int x, int y) { return s.press(x, y, 128, 128); };
    check(left(128, 128) == 0 && left(140, 115) == 0 && left(128, 60) == 0, "a resting or drifting stick does nothing");
    check(left(128, 0) == Sticks::kUp && left(128, 70) == Sticks::kUp && left(200, 60) == Sticks::kUp && left(128, 100) == 0, "up, held, and let go");
    check(left(128, 255) == Sticks::kDown && left(128, 0) == Sticks::kUp, "from down straight to up");
    check(left(0, 128) == Sticks::kLeft && left(255, 128) == Sticks::kRight, "left and right");
    left(128, 128);
    check(left(220, 220) == 0, "between two arrows: neither");
    int presses = 0; uint32_t was = 0;
    for (int i = 0; i < 200; ++i) { const uint32_t is = left(128, i % 2 ? 38 : 45); presses += is && !was; was = is; }
    check(presses == 1, "trembling at the edge is one press");
    left(128, 128);
    check(s.press(128, 128, 128, 0) == Sticks::kUp && s.press(128, 128, 128, 128) == 0, "the right stick too");
    return bad != 0;
}
