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
// The watt dial, once a second: the share of the GPU that makes the chip use the watts asked for. Start with zeros.
struct watt_dial { float share, smooth; int target, missing, settling; };
#define WATT_BLIND_AFTER 5      // seconds without a believable reading before it falls back to WATT_BLIND_SHARE
#define WATT_BLIND_SHARE 25
// watts: 0 when it can't be read. held: the thermostat gave less than was asked for last time.
float watt_dial(struct watt_dial *d, int target, float watts, bool held);
// age_ms: how old the last reading is (negative: none yet).
enum heat guard_check(struct guard *g, int64_t age_ms, int cpu, int soc);

// The fan dial: the temperature the PS5's fan control should aim for, so that the fan turns at about `percent`. Call it every 2 s.
// Aiming below the chip's temperature speeds the fan up, above slows it down. Never above FAN_AIM_MOST: a hot chip gets more fan.
#define FAN_AIM_LEAST 46
#define FAN_AIM_MOST 80
struct fan_dial { float smooth; };
int fan_dial(struct fan_dial *d, int percent, int cpu, float fan_percent);
