// Real mining: talks to a solo pool (Stratum v1) through the relay on the home server.
#pragma once
#include "btc.h"
#ifdef __cplusplus
extern "C" {
#endif
struct work { uint8_t header[80]; char job[72], en2[34], ntime[9]; uint32_t bits; };
enum pool_state { POOL_BAD_ADDRESS, POOL_CONNECTING, POOL_LIVE, POOL_REFUSED };
struct pool_view { enum pool_state state; unsigned accepted, rejected, blocks; int height; double needed, asked, share; bool nobody, no_relay; };      // nobody: no address was entered, so nothing is mined; no_relay: pool.txt is missing

void pool_start(const char *address_file);
bool pool_set_address(const char *address);   // checks it, writes it down and starts over with it; false: not valid, or not saved
void pool_address(char out[100]);
struct sockaddr_in;
bool pool_relay(struct sockaddr_in *out);    // the computer that passes things on; false: pool.txt is missing or wrong
void pool_get(struct pool_view *out);
unsigned pool_generation(void);             // changes when the current work is out of date
bool pool_work(struct work *w);             // a fresh piece of work; false: nothing that would count
// A guess the CPU has confirmed. True when it wins a block.
bool pool_ticket(const struct work *w, uint32_t nonce_word, const uint8_t hash[32]);

// For the tests.
int address_script(const char *address, uint8_t out[40]);           // length, 0 if it is not a valid bc1 address
double coinbase_share(const uint8_t *tx, size_t len, const uint8_t *script, size_t script_len, int *height);  // 0 to 1, -1 broken
#ifdef __cplusplus
}
#endif
