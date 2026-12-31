// Bitcoin header hashing on the CPU, and the temperature rule. No PS5 or GPU code here.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What the shader reads; the layout matches Job in sha256d.comp.
struct job { uint32_t mid[8], pre[8], w0, w1, w2, w16, w17, base, limit, rot[10]; };

void sha256(const void *data, size_t len, uint8_t out[32]);
void job_from_header(struct job *j, const uint8_t header[80]);
// Hash of the header with this nonce word (big-endian, as the shader counts them).
void header_hash(const uint8_t header[80], uint32_t nonce_word, uint8_t out[32]);
double hash_difficulty(const uint8_t hash[32]);
bool hash_meets_bits(const uint8_t hash[32], uint32_t bits);
uint32_t be32(const uint8_t *p);
bool unhex(const char *hex, uint8_t *out, size_t len);

enum heat { HEAT_RUN, HEAT_WAIT, HEAT_OFF };   // OFF is final
struct guard { int limit; bool cooling, off; };
// The thermostat, once a second: the share of the GPU (percent) that brings the hottest sensor to the target.
float thermostat(float share, int target, int hottest, int before, float most);
// age_ms: how old the last reading is (negative: none yet).
enum heat guard_check(struct guard *g, int64_t age_ms, int cpu, int soc);
