// PC test of pool.c against test/fake_pool.py: finds tickets on the CPU and hands them in. Arguments: address file, seconds, difficulty words.
#include "../src/pool.h"
#include "../src/connection.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
void heater_log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); fflush(stdout); }
static int bad;
#define CHECK(c, n) do { int k = (c); printf("%s %s\n", k ? "PASS" : "FAIL", n); bad += !k; } while (0)
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    uint8_t s[40];
    // Examples from the Bitcoin standards BIP173 and BIP350.
    CHECK(address_script("bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t4", s) == 22 && be32(s) == 0x0014751eu, "address: BIP173 example");
    CHECK(address_script("bc1p0xlxvlhemja6c4dqv22uapctqupfhlxm9h8z3k2e72q4k9hcz7vqzk5jj0", s) == 34 && be32(s) == 0x512079beu, "address: BIP350 example");
    CHECK(!address_script("bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t5", s), "address: one wrong letter is refused");
    CHECK(!address_script("tb1qw508d6qejxtdg4y5r3zarvary0c5xw7kxpjzsx", s) && !address_script("1BoatSLRHtKNngkdXEeobR76b53LETtpyT", s), "address: other kinds are refused");
    CHECK(!pool_set_address("bc1qw508d6qejxtdg4y5r3zarvary0c5xw7kv8f3t5"), "a wrong address is not taken");
    char folder[200];
    snprintf(folder, sizeof folder, "%s", argv[1]);
    *strrchr(folder, '/') = 0;
    connection_load(folder);
    pool_start(argv[1]);
    const time_t half = time(NULL) + atoi(argv[2]) / 2;
    bool typed = argc < 4;
    const time_t end = time(NULL) + atoi(argv[2]);
    struct work w;
    struct pool_view v;
    unsigned gen, wins = 0, pieces = 0;
    uint8_t h[32];
    while (time(NULL) < end) {
        if (!typed && time(NULL) >= half) {
            typed = true;
            if (!strcmp(argv[3], "moved")) { const struct connection c = {0}; CHECK(connection_set(&c), "another connection while it runs is taken"); }
            else CHECK(pool_set_address(argv[3]), "an address typed while it runs is taken");
        }
        gen = pool_generation();
        if (!pool_work(&w)) { usleep(100000); continue; }
        pieces++;
        for (uint32_t n = 0; n < 400000 && gen == pool_generation(); n++) {
            header_hash(w.header, n, h);
            if (hash_difficulty(h) >= 1.0 / 65536) wins += pool_ticket(&w, n, h);
        }
    }
    pool_get(&v);
    printf("END state %d accepted %u rejected %u wins %u pieces %u height %d share %.4f\n", v.state, v.accepted, v.rejected, wins, pieces, v.height, v.share);
    return bad != 0;
}
