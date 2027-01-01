// Monero for real: a shared pool, straight or through a relay.
#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MONERO_THREADS 12           // measured on the PS5: 13 bring 2% more and leave nothing for the rest
enum monero_mood { MONERO_IS_OFF, MONERO_CONNECTS, MONERO_PREPARES, MONERO_WORKS, MONERO_BROKEN, MONERO_NOBODY };
// MONERO_NOBODY: no address was entered
struct monero_view { enum monero_mood mood; unsigned accepted, rejected; int height; double asked, credited; };   // guesses a ticket takes on average now; the same, added up over the accepted ones
void monero_pool_start(const char *address_file);   // follows the switch in the settings
bool monero_set_address(const char *address);       // checks it, writes it down and starts over with it; false: not valid, or not saved
void monero_address(char out[128]);
#define MONERO_KEYS "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"     // all that an address uses
bool monero_address_ok(const char *address);        // the checksum too
void monero_pool_stop(void);                        // waits until all of it has stopped
void monero_pool_get(struct monero_view *out);
#ifdef __cplusplus
}
#endif
