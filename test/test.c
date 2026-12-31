// PC test: CPU hashing against real blocks, then the shader against the CPU.
#include "../src/gpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static int bad;
#define CHECK(c, ...) do { int ok_ = (c); printf("%s ", ok_ ? "PASS" : "FAIL"); printf(__VA_ARGS__); puts(""); bad += !ok_; } while (0)
static int cmp(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }

int main(int argc, char **argv) {
    FILE *f = fopen(argc > 1 ? argv[1] : "test/blocks.txt", "r");
    char id[65], hex[161]; int height;
    uint8_t h[80], hash[32], want[32], abc[32];
    static uint8_t header[8][80]; int nh = 0;
    if (!f) return 2;
    sha256("abc", 3, abc);
    CHECK(be32(abc) == 0xba7816bf && be32(abc + 28) == 0xf20015ad, "sha256(\"abc\")");
    while (nh < 8 && fscanf(f, "%d %64s %160s", &height, id, hex) == 3) {
        unhex(hex, h, 80); unhex(id, want, 32);
        header_hash(h, be32(h + 76), hash);
        for (int i = 0; i < 16; i++) { uint8_t t = want[i]; want[i] = want[31 - i]; want[31 - i] = t; }
        uint32_t bits = h[72] | h[73] << 8 | h[74] << 16 | (uint32_t)h[75] << 24;
        CHECK(!memcmp(hash, want, 32) && hash_meets_bits(hash, bits), "CPU: block %d hash and target (difficulty %.4g)", height, hash_difficulty(hash));
        hash[31] ^= 1; CHECK(!hash_meets_bits(hash, bits), "CPU: block %d spoiled hash is refused", height);
        memcpy(header[nh++], h, 80);
    }
    CHECK(nh == 5, "5 blocks read");

    struct guard g = {.limit = 80};
    CHECK(guard_check(&g, -1, 0, 0) == HEAT_WAIT, "heat: no reading, no mining");
    CHECK(guard_check(&g, 6000, 50, 50) == HEAT_WAIT, "heat: old reading, no mining");
    CHECK(guard_check(&g, 0, 0, 50) == HEAT_WAIT && guard_check(&g, 0, 50, 0) == HEAT_WAIT, "heat: nonsense reading, no mining");
    CHECK(guard_check(&g, 0, 60, 79) == HEAT_RUN, "heat: runs below the limit");
    CHECK(guard_check(&g, 0, 60, 80) == HEAT_WAIT && guard_check(&g, 0, 60, 75) == HEAT_WAIT, "heat: pauses at the limit until cooler");
    CHECK(guard_check(&g, 0, 60, 72) == HEAT_RUN, "heat: resumes 8 degrees lower");
    CHECK(guard_check(&g, 0, 85, 60) == HEAT_OFF && guard_check(&g, 0, 40, 40) == HEAT_OFF, "heat: 5 over the limit stops for good");

    if (!gpu_open()) { printf("FAIL gpu: %s\n", gpu_error()); return 1; }
    printf("GPU: %s\n", gpu_name());
    static uint32_t got[GPU_FOUND_MAX], cpu[4096]; uint32_t n;
    struct job j;
    for (int i = 0; i < nh; i++) {
        uint32_t nonce = be32(header[i] + 76);
        job_from_header(&j, header[i]);
        j.base = nonce - 0x345678; j.limit = 0;
        bool hit = false, ok = gpu_scan(&j, 1, got, &n);
        for (uint32_t k = 0; ok && k < n && k < GPU_FOUND_MAX; k++) hit |= got[k] == nonce;
        CHECK(hit, "GPU: finds real block %d's nonce", i);
    }
    // Every nonce of two steps, one crossing the 32-bit wrap, against the CPU at an easy limit.
    for (int i = 0; i < 2; i++) {
        for (int k = 0; k < 76; k++) h[k] = (uint8_t)(k * 37 + i * 91 + 5);
        job_from_header(&j, h);
        j.base = i ? 0xffc00000u : 0x12345600u; j.limit = 0x1ffff;
        uint32_t nc = 0;
        for (uint32_t k = 0; k < GPU_STEP; k++) {
            header_hash(h, j.base + k, hash);
            if (be32(hash + 28) <= j.limit && nc < 4096) cpu[nc++] = j.base + k;
        }
        bool ok = gpu_scan(&j, 1, got, &n);
        uint32_t m = n < GPU_FOUND_MAX ? n : GPU_FOUND_MAX;
        qsort(got, m, 4, cmp); qsort(cpu, nc, 4, cmp);
        bool same = ok && n == nc;
        if (nc <= GPU_FOUND_MAX) same = same && !memcmp(got, cpu, 4 * m);
        else for (uint32_t k = 0; k < m; k++) same = same && bsearch(&got[k], cpu, nc, 4, cmp);
        CHECK(same && nc > 200, "GPU = CPU over 8.4M nonces (%u and %u hits)", n, nc);
    }
    gpu_close();
    printf("%s\n", bad ? "FAILED" : "ALL PASSED");
    return bad != 0;
}
