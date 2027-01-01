// Is this a Monero address? Its last four bytes are a Keccak-256 checksum over the rest, so a typing mistake shows.
#include "monero_pool.h"
#include <stdint.h>
#include <string.h>

static uint64_t turn(uint64_t x, int n) { return n ? x << n | x >> (64 - n) : x; }
static void keccak_f(uint64_t a[25]) {
    uint8_t lfsr = 1;
    for (int round = 0; round < 24; round++) {
        uint64_t c[5], b[25];
        for (int x = 0; x < 5; x++) c[x] = a[x] ^ a[x + 5] ^ a[x + 10] ^ a[x + 15] ^ a[x + 20];
        for (int i = 0; i < 25; i++) a[i] ^= c[(i + 4) % 5] ^ turn(c[(i + 1) % 5], 1);
        b[0] = a[0];
        for (int t = 0, x = 1, y = 0; t < 24; t++) {        // turn each lane and move it to its new place
            const int nx = y, ny = (2 * x + 3 * y) % 5;
            b[nx + 5 * ny] = turn(a[x + 5 * y], (t + 1) * (t + 2) / 2 % 64);
            x = nx; y = ny;
        }
        for (int y = 0; y < 25; y += 5) for (int x = 0; x < 5; x++) a[y + x] = b[y + x] ^ (~b[y + (x + 1) % 5] & b[y + (x + 2) % 5]);
        for (int j = 0; j < 7; j++) {
            if (lfsr & 1) a[0] ^= 1ull << ((1 << j) - 1);
            lfsr = (uint8_t)(lfsr << 1 ^ (lfsr >> 7) * 0x71);
        }
    }
}
static void keccak256(const uint8_t *p, size_t n, uint8_t out[32]) {       // Monero's: the original padding, not SHA-3's. n below 136
    uint8_t block[200] = {0};
    uint64_t a[25] = {0};
    memcpy(block, p, n);
    block[n] = 1;
    block[135] |= 0x80;
    for (int i = 0; i < 17; i++) for (int k = 0; k < 8; k++) a[i] |= (uint64_t)block[8 * i + k] << 8 * k;
    keccak_f(a);
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(a[i / 8] >> 8 * (i % 8));
}

// Monero's Base58 turns every 11 characters into 8 bytes, and the last few into fewer.
bool monero_address_ok(const char *text) {
    static const int8_t bytes_of[12] = {0, -1, 1, 2, -1, 3, 4, 5, -1, 6, 7, 8};
    uint8_t raw[96], sum[32];
    size_t n = strlen(text), have = 0;
    if (n != 95 && n != 106) return false;
    for (size_t at = 0; at < n; at += 11) {
        const size_t some = n - at < 11 ? n - at : 11;
        const int bytes = bytes_of[some];
        unsigned __int128 v = 0;
        if (bytes < 0) return false;
        for (size_t i = 0; i < some; i++) {
            const char *k = strchr(MONERO_KEYS, text[at + i]);
            if (!k) return false;
            v = v * 58 + (unsigned)(k - MONERO_KEYS);
        }
        if (v >> 8 * bytes) return false;
        for (int i = bytes - 1; i >= 0; i--) raw[have++] = (uint8_t)(v >> 8 * i);
    }
    // 18: a usual address, 42: a subaddress, 19: with a payment number. Anything else is for a test network.
    if (!(have == 69 && (raw[0] == 18 || raw[0] == 42)) && !(have == 77 && raw[0] == 19)) return false;
    keccak256(raw, have - 4, sum);
    return !memcmp(sum, raw + have - 4, 4);
}
