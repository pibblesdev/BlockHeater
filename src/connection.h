// How the app reaches the pools: straight, or through a relay on the home network for a PS5 that stays offline.
#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
// relay: the pools go through the home computer. address: that computer, "192.168.1.20" or "192.168.1.20:3333"; empty: none. It may send headlines either way.
struct connection { bool relay; char address[24]; };
enum place { TO_BITCOIN, TO_MONERO, TO_NEWS };
enum reach { REACH_OK, REACH_NO_RELAY, REACH_NO_NAME };      // no address for the relay; the pool's name was not found, so most likely not online
#define BITCOIN_POOL "public-pool.io"
#define MONERO_POOL "pool.hashvault.pro"
void connection_load(const char *folder);       // pool.txt (the relay) and connection.txt (which way). Only pool.txt: through the relay, as before 2.2
void connection_get(struct connection *out);
bool connection_set(const struct connection *c);        // saves it, and the pools start over; false: not valid, or not saved
bool connection_fine(const char *address);      // may be empty
unsigned connection_version(void);              // changes with every connection_set
struct sockaddr_in;
enum reach connection_to(enum place p, struct sockaddr_in *out);        // may take some seconds
#ifdef __cplusplus
}
#endif
