#include "connection.h"
#include "view.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __PROSPERO__
int sceNetInit(void);
int sceNetPoolCreate(const char *name, int size, int flags);
int sceNetPoolDestroy(int pool);
int sceNetResolverCreate(const char *name, int pool, int flags);
int sceNetResolverStartNtoa(int resolver, const char *name, struct in_addr *out, int timeout, int retries, int flags);
int sceNetResolverDestroy(int resolver);
#else
#include <netdb.h>
#endif

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct connection now;
static char folder[100];
static atomic_uint version = 1;

static bool parse(const char *text, struct in_addr *ip, int *port) {
    char host[24], end;
    *port = 3333;
    if (strlen(text) >= sizeof host) return false;
    strcpy(host, text);
    char *colon = strchr(host, ':');
    if (colon) {
        *colon = 0;
        if (strspn(colon + 1, "0123456789") != strlen(colon + 1) || sscanf(colon + 1, "%5d%c", port, &end) != 1 || *port < 1 || *port > 65535) return false;
    }
    return inet_pton(AF_INET, host, ip) == 1 && ip->s_addr;
}
bool connection_fine(const char *text) { struct in_addr ip; int port; return !*text || parse(text, &ip, &port); }
unsigned connection_version(void) { return version; }
void connection_get(struct connection *out) { pthread_mutex_lock(&lock); *out = now; pthread_mutex_unlock(&lock); }

static bool save(const char *name, const char *text) {      // whole or not at all
    char file[130], fresh[140];
    snprintf(file, sizeof file, "%s/%s", folder, name);
    snprintf(fresh, sizeof fresh, "%s.new", file);
    FILE *f = fopen(fresh, "w");
    bool ok = f && fputs(text, f) >= 0;
    if (f) { ok = !fflush(f) && !fsync(fileno(f)) && ok; ok = !fclose(f) && ok; }
    return ok && !rename(fresh, file);
}
bool connection_set(const struct connection *c) {
    struct connection old;
    struct in_addr ip;
    int port = 3333;
    char line[40] = "", host[INET_ADDRSTRLEN];
    if (!connection_fine(c->address)) return false;
    if (*c->address) { parse(c->address, &ip, &port); snprintf(line, sizeof line, "%s %d\n", inet_ntop(AF_INET, &ip, host, sizeof host), port); }
    connection_get(&old);
    if ((strcmp(old.address, c->address) && !save("pool.txt", line)) || !save("connection.txt", c->relay ? "relay\n" : "direct\n")) { heater_log("connection: could not be saved"); return false; }
    pthread_mutex_lock(&lock);
    now = *c;
    pthread_mutex_unlock(&lock);
    version++;
    heater_log("connection: %s", c->relay ? "through the relay" : "straight to the pools");
    return true;
}
void connection_load(const char *where) {
    char file[130], host[24] = "", way[16] = "";
    int port = 3333;
    struct connection c = {0};
    snprintf(folder, sizeof folder, "%s", where);
    snprintf(file, sizeof file, "%s/pool.txt", folder);
    FILE *f = fopen(file, "r");
    if (f) { if (fscanf(f, " %15s %d", host, &port) < 1) host[0] = 0; fclose(f); }
    if (*host) snprintf(c.address, sizeof c.address, port == 3333 ? "%s" : "%s:%d", host, port);
    if (!connection_fine(c.address)) { heater_log("connection: pool.txt needs an address like 192.168.1.20 3333"); c.address[0] = 0; }
    c.relay = c.address[0] != 0;
    snprintf(file, sizeof file, "%s/connection.txt", folder);
    f = fopen(file, "r");
    if (f) { if (fscanf(f, " %15s", way) == 1) c.relay = !strcmp(way, "relay"); fclose(f); }
    pthread_mutex_lock(&lock);
    now = c;
    pthread_mutex_unlock(&lock);
    version++;
    heater_log("connection: %s", c.relay ? "through the relay" : "straight to the pools");
}

static bool look_up(const char *name, struct in_addr *out) {
#ifdef __PROSPERO__
    sceNetInit();               // says it is running already; that is fine
    const int pool = sceNetPoolCreate("heater", 16384, 0), r = pool < 0 ? pool : sceNetResolverCreate("heater", pool, 0);
    const int e = r < 0 ? r : sceNetResolverStartNtoa(r, name, out, 0, 0, 0);
    if (r >= 0) sceNetResolverDestroy(r);
    if (pool >= 0) sceNetPoolDestroy(pool);
#else
    struct addrinfo want = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *found = NULL;
    const int e = getaddrinfo(name, NULL, &want, &found);
    if (!e) { *out = ((struct sockaddr_in *)(void *)found->ai_addr)->sin_addr; freeaddrinfo(found); }
#endif
    static atomic_int told;
    if (e && told != e) { told = e; heater_log("connection: %s was not found (error %#x)", name, (unsigned)e); }
    // A name server that blocks a name often answers 0.0.0.0 or this machine.
    return !e && out->s_addr && (ntohl(out->s_addr) >> 24) != 127;
}
enum reach connection_to(enum place p, struct sockaddr_in *out) {
    struct connection c;
    int port;
    connection_get(&c);
    memset(out, 0, sizeof *out);
    out->sin_family = AF_INET;
#ifdef __PROSPERO__
    out->sin_len = sizeof *out;
#else
    // The PC tests have their practice pools on this machine.
    const char *own = getenv(p == TO_BITCOIN ? "POOL_PORT" : p == TO_MONERO ? "MONERO_PORT" : "NEWS_PORT");
    if (own) { out->sin_port = htons((uint16_t)atoi(own)); out->sin_addr.s_addr = htonl(INADDR_LOOPBACK); return REACH_OK; }
#endif
    if (c.relay || p == TO_NEWS) {
        if (!*c.address || !parse(c.address, &out->sin_addr, &port)) return REACH_NO_RELAY;
        out->sin_port = htons((uint16_t)(p == TO_BITCOIN ? port : p == TO_NEWS ? 3334 : 3335));
        return REACH_OK;
    }
    out->sin_port = htons(3333);        // both pools: without encryption
    return look_up(p == TO_BITCOIN ? BITCOIN_POOL : MONERO_POOL, &out->sin_addr) ? REACH_OK : REACH_NO_NAME;
}
