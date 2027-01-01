#include "btc.h"
#include <stdio.h>
#include <string.h>

static const uint32_t K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static const uint32_t IV[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};

#define R(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static uint32_t s0(uint32_t x) { return R(x, 7) ^ R(x, 18) ^ (x >> 3); }
static uint32_t s1(uint32_t x) { return R(x, 17) ^ R(x, 19) ^ (x >> 10); }

uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static void rounds(uint32_t s[8], const uint8_t block[64], int n) {
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = be32(block + 4 * i);
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + s0(w[i - 15]) + w[i - 7] + s1(w[i - 2]);
    memcpy(v, s, sizeof v);
    for (int i = 0; i < n; i++) {
        uint32_t t = v[7] + (R(v[4], 6) ^ R(v[4], 11) ^ R(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
        uint32_t u = (R(v[0], 2) ^ R(v[0], 13) ^ R(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 7 * sizeof *v);
        v[4] += t;
        v[0] = t + u;
    }
    if (n == 64) for (int i = 0; i < 8; i++) s[i] += v[i];
    else memcpy(s, v, sizeof v);
}

void sha256(const void *data, size_t len, uint8_t out[32]) {
    const uint8_t *p = data;
    uint32_t s[8];
    uint8_t tail[128] = {0};
    size_t left = len;
    memcpy(s, IV, sizeof s);
    for (; left >= 64; left -= 64, p += 64) rounds(s, p, 64);
    memcpy(tail, p, left);
    tail[left] = 0x80;
    size_t total = left < 56 ? 64 : 128;
    for (int i = 0; i < 8; i++) tail[total - 1 - i] = (uint8_t)((uint64_t)len * 8 >> 8 * i);
    for (size_t i = 0; i < total; i += 64) rounds(s, tail + i, 64);
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(s[i / 4] >> (24 - 8 * (i % 4)));
}

void job_from_header(struct job *j, const uint8_t header[80]) {
    uint8_t second[64] = {0};
    *j = (struct job){.rot = {2, 13, 22, 6, 11, 25, 7, 18, 17, 19}};
    memcpy(j->mid, IV, sizeof j->mid);
    rounds(j->mid, header, 64);
    memcpy(second, header + 64, 12);
    memcpy(j->pre, j->mid, sizeof j->pre);
    rounds(j->pre, second, 3);
    j->w0 = be32(second); j->w1 = be32(second + 4); j->w2 = be32(second + 8);
    j->w16 = j->w0 + s0(j->w1);
    j->w17 = j->w1 + s0(j->w2) + s1(640);
}

void header_hash(const uint8_t header[80], uint32_t nonce_word, uint8_t out[32]) {
    uint8_t h[80];
    memcpy(h, header, 76);
    for (int i = 0; i < 4; i++) h[76 + i] = (uint8_t)(nonce_word >> (24 - 8 * i));
    sha256(h, 80, out);
    sha256(out, 32, out);
}

double hash_difficulty(const uint8_t hash[32]) {
    double v = 0;
    for (int i = 31; i >= 0; i--) v = v * 256 + hash[i];
    return v > 0 ? 0x1.fffep+223 / v : 1e300;
}

bool hash_meets_bits(const uint8_t hash[32], uint32_t bits) {
    uint8_t target[32] = {0};   // little-endian, like the hash
    int size = bits >> 24;
    if (bits & 0x800000 || size > 32) return false;
    for (int i = 0; i < 3; i++) if (size - 1 - i >= 0) target[size - 1 - i] = (uint8_t)(bits >> (16 - 8 * i));
    for (int i = 31; i >= 0; i--) if (hash[i] != target[i]) return hash[i] < target[i];
    return true;
}

bool unhex(const char *hex, uint8_t *out, size_t len) {
    for (size_t i = 0; i < len; i++) {
        unsigned v;
        if (sscanf(hex + 2 * i, "%2x", &v) != 1) return false;
        out[i] = (uint8_t)v;
    }
    return true;
}

enum heat guard_check(struct guard *g, int64_t age_ms, int cpu, int soc) {
    int t = cpu > soc ? cpu : soc;
    if (g->off) return HEAT_OFF;
    if (age_ms < 0 || age_ms > 5000 || cpu < 5 || soc < 5 || t > 130) return HEAT_WAIT;  // no believable reading
    if (t >= g->limit + 3) { g->off = true; return HEAT_OFF; }
    if (t >= g->limit) g->cooling = true;
    if (t <= g->limit - 8) g->cooling = false;
    return g->cooling ? HEAT_WAIT : HEAT_RUN;
}

float thermostat(float share, int target, int hottest, int before, float most) {
    // Far below the target there is nothing to hold back: a cold chip always heats up fast at first.
    if (hottest < target - 8) share += 10;
    else share += 0.3f * (float)(target - hottest) - 1.5f * (float)(hottest - before);
    return share < 10 ? 10 : share > most ? most : share;
}

// Measured on a PS5 with Monero on: 71 W at 25%, 104 W at 50%, 137 W at 80%. Only a first guess: the readings do the rest.
enum { WATTS_IDLE = 38 };
static const float per_percent = 1.3f;
static float share_within(float share) { return share < 10 ? 10 : share > 100 ? 100 : share; }
float watt_dial(struct watt_dial *d, int target, float watts, bool held) {
    if (!d->target) d->share = share_within((float)(target - WATTS_IDLE) / per_percent);
    else if (target != d->target) {             // at once, by about as much as it takes
        d->share = share_within(d->share + (float)(target - d->target) / per_percent);
    }
    if (target != d->target) d->settling = 4;   // the readings lag: correcting already would overshoot
    d->target = target;
    if (!(watts >= 10 && watts < 400)) {        // 0 would look like "far too little heat", and it would speed up
        if (++d->missing < WATT_BLIND_AFTER) return d->share;
        d->smooth = 0;
        d->share = d->share < WATT_BLIND_SHARE ? d->share : WATT_BLIND_SHARE;
        return d->share;
    }
    d->missing = 0;
    if (d->settling > 0) { d->settling--; d->smooth = 0; return d->share; }
    d->smooth = d->smooth > 0 ? d->smooth + 0.3f * (watts - d->smooth) : watts;
    const float step = 0.2f * ((float)target - d->smooth) / per_percent;
    if (step < 0 || !held) d->share = share_within(d->share + step);     // while it is too hot, asking for more would only overshoot later
    return d->share;
}

int fan_dial(struct fan_dial *d, int percent, int cpu, float fan_percent) {
    d->smooth = d->smooth > 0 ? d->smooth + 0.25f * ((float)cpu - d->smooth) : (float)cpu;
    if (!percent || fan_percent < 0) return FAN_AIM_MOST;
    const float aim = d->smooth - 0.25f * ((float)percent - fan_percent) + 0.5f;
    return aim < FAN_AIM_LEAST ? FAN_AIM_LEAST : aim > FAN_AIM_MOST ? FAN_AIM_MOST : (int)aim;
}
