// Stratum v1 client for a solo pool. The PS5 has no internet: it talks to socat on the home server, which passes
// everything on to the pool over TLS. Work is only used if its reward goes to our own address.
#include "pool.h"
#include "view.h"
#include "json.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#define say heater_log
#define LEAST_SHARE 0.97        // the pool may keep up to 1.5% until it knows how slow we are
#define ASK_DIFFICULTY 8        // one ticket sent about every 20 s at full power
#define SILENCE 300             // seconds without new work before we call the pool gone

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct pool_view view;
static unsigned generation;
static char address[100], address_file[128], winner_file[128];
static bool changed;            // a new address: start over right away
static uint8_t script[40];
static int script_len, sock = -1;
static double difficulty = 1;
static unsigned next_id = 100;
static struct {
    bool ok;
    char id[72], ntime[9];
    uint8_t head[4096], tail[4096], branch[24][32], version[4], prev[32], bits[4], time[4];
    size_t head_len, tail_len;
    int branches;
} job;
static uint8_t en1[16];
static size_t en1_len, en2_len;
static uint64_t counter;

void pool_get(struct pool_view *out) { pthread_mutex_lock(&lock); *out = view; pthread_mutex_unlock(&lock); }
unsigned pool_generation(void) { pthread_mutex_lock(&lock); unsigned g = generation; pthread_mutex_unlock(&lock); return g; }

// ---- Address and reward ----
static uint32_t polymod(uint32_t c, int v) {
    static const uint32_t G[5] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa, 0x3d4233dd, 0x2a1462b3};
    uint32_t top = c >> 25;
    c = (c & 0x1ffffff) << 5 ^ (uint32_t)v;
    for (int i = 0; i < 5; i++) if (top >> i & 1) c ^= G[i];
    return c;
}
int address_script(const char *a, uint8_t out[40]) {
    static const char set[] = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
    uint8_t v[90];
    size_t len = strlen(a), n = 0;
    if (len < 14 || len > 90 || strncmp(a, "bc1", 3)) return 0;
    uint32_t c = 1;
    c = polymod(c, 'b' >> 5); c = polymod(c, 'c' >> 5); c = polymod(c, 0); c = polymod(c, 'b' & 31); c = polymod(c, 'c' & 31);
    for (const char *p = a + 3; *p; p++) {
        const char *at = strchr(set, *p);
        if (!at) return 0;
        v[n++] = (uint8_t)(at - set);
        c = polymod(c, v[n - 1]);
    }
    const int version = v[0];
    if (version > 16 || c != (version ? 0x2bc830a3u : 1u)) return 0;
    uint32_t acc = 0; int bits = 0, size = 0;
    for (size_t i = 1; i < n - 6; i++) {
        acc = (acc << 5 | v[i]) & 0xfff; bits += 5;
        if (bits >= 8) { bits -= 8; if (size >= 32) return 0; out[2 + size++] = (uint8_t)(acc >> bits); }
    }
    if (bits >= 5 || (acc & ((1u << bits) - 1))) return 0;
    if (version == 0 ? size != 20 && size != 32 : version != 1 || size != 32) return 0;
    out[0] = version ? 0x51 : 0;
    out[1] = (uint8_t)size;
    return size + 2;
}

struct reader { const uint8_t *p; size_t left; bool bad; };
static const uint8_t *take(struct reader *r, uint64_t n) {
    if (r->bad || n > r->left) { r->bad = true; return NULL; }
    const uint8_t *p = r->p;
    r->p += n; r->left -= (size_t)n;
    return p;
}
static uint64_t little(struct reader *r, int n) {
    const uint8_t *p = take(r, (uint64_t)n);
    uint64_t v = 0;
    for (int i = n - 1; p && i >= 0; i--) v = v << 8 | p[i];
    return v;
}
static uint64_t varint(struct reader *r) {
    uint64_t v = little(r, 1);
    return v < 0xfd ? v : little(r, v == 0xfd ? 2 : v == 0xfe ? 4 : 8);
}
double coinbase_share(const uint8_t *tx, size_t len, const uint8_t *want, size_t want_len, int *height) {
    struct reader r = {tx, len, false};
    double ours = 0, all = 0;
    little(&r, 4);
    if (varint(&r) != 1) return -1;
    take(&r, 36);
    uint64_t n = varint(&r);
    const uint8_t *in = take(&r, n);
    if (height && in && n > 4 && in[0] == 3) *height = in[1] | in[2] << 8 | in[3] << 16;
    little(&r, 4);
    n = varint(&r);
    if (n > 1000) return -1;
    while (n-- && !r.bad) {
        const double value = (double)little(&r, 8);
        const uint64_t size = varint(&r);
        const uint8_t *s = take(&r, size);
        all += value;
        if (s && size == want_len && !memcmp(s, want, want_len)) ours += value;
    }
    little(&r, 4);
    return r.bad || r.left || all <= 0 ? -1 : ours / all;
}

static void sha256d(const void *p, size_t n, uint8_t out[32]) { sha256(p, n, out); sha256(out, 32, out); }
static double needed(const uint8_t bits[4]) {       // bits as sent: most significant byte first
    double v = bits[1] << 16 | bits[2] << 8 | bits[3];
    for (int e = bits[0] - 3; e > 0; e--) v *= 256;
    return v > 0 ? 0x1.fffep+223 / v : 0;
}

static bool send_line(const char *line) {           // with the lock held
    for (size_t at = 0, n = strlen(line); at < n;) {
        ssize_t w = sock < 0 ? -1 : send(sock, line + at, n - at, MSG_NOSIGNAL);
        if (w <= 0) return false;
        at += (size_t)w;
    }
    return true;
}

// ["job", "previous block", "coinbase start", "coinbase end", ["branch", ...], "version", "bits", "time", new block?]
static bool read_job(const char *p) {
    struct token t;
    uint8_t whole[sizeof job.head + sizeof job.tail + 32];
    job.ok = false;
    if (!p || !(p = next(p, &t)) || t.kind != '[') return false;
#define VALUE(test) if (!(p = next(p, &t)) || !(test) || !(p = next(p, &t)) || t.kind != ',') return false
    VALUE(text(&t, job.id, sizeof job.id));
    VALUE(exactly(&t, job.prev, 32));
    VALUE(bytes(&t, job.head, sizeof job.head, &job.head_len));
    VALUE(bytes(&t, job.tail, sizeof job.tail, &job.tail_len));
    if (!(p = next(p, &t)) || t.kind != '[') return false;
    for (job.branches = 0;;) {
        if (!(p = next(p, &t))) return false;
        if (t.kind == ']') break;
        if (t.kind == ',') continue;
        if (job.branches == 24 || !exactly(&t, job.branch[job.branches++], 32)) return false;
    }
    if (!(p = next(p, &t)) || t.kind != ',') return false;
    VALUE(exactly(&t, job.version, 4));
    VALUE(exactly(&t, job.bits, 4));
    VALUE(exactly(&t, job.time, 4) && text(&t, job.ntime, sizeof job.ntime));
#undef VALUE
    memcpy(whole, job.head, job.head_len);
    memcpy(whole + job.head_len, en1, en1_len);
    memset(whole + job.head_len + en1_len, 0, en2_len);
    memcpy(whole + job.head_len + en1_len + en2_len, job.tail, job.tail_len);
    int height = 0;
    const double share = coinbase_share(whole, job.head_len + en1_len + en2_len + job.tail_len, script, (size_t)script_len, &height);
    const enum pool_state was = view.state;
    view.share = share; view.height = height; view.needed = needed(job.bits);
    if (share < LEAST_SHARE) {
        if (was != POOL_REFUSED) say("pool: REFUSED its work: only %.1f%% of the reward would go to our address", share < 0 ? 0 : share * 100);
        view.state = POOL_REFUSED;
        return true;
    }
    job.ok = true;
    if (was != POOL_LIVE) say("pool: live. Block %d, %.2f%% of the reward goes to our address, a win needs a ticket of %.4g", height, share * 100, view.needed);
    view.state = POOL_LIVE;
    return true;
}

static bool handle(const char *line, bool *fresh) {
    struct token t;
    const char *p = field(line, "method");
    bool ok = true;
    pthread_mutex_lock(&lock);
    if (p && next(p, &t) && t.kind == '"') {
        const char *params = field(line, "params");
        if (t.n == 13 && !memcmp(t.s, "mining.notify", 13)) {
            ok = read_job(params);
            if (!ok) say("pool: work we could not read");
            generation++;
            *fresh = true;
        } else if (t.n == 21 && !memcmp(t.s, "mining.set_difficulty", 21) && params && (params = next(params, &t)) && next(params, &t) && !t.kind) {
            const double d = strtod(t.s, NULL);
            if (d > 0) { if (d != difficulty) say("pool: wants tickets of %.4g and better", d); view.asked = difficulty = d; generation++; }
        }
    } else if ((p = field(line, "id")) && next(p, &t) && !t.kind) {
        const long id = strtol(t.s, NULL, 10);
        const char *e = field(line, "error"), *r = field(line, "result");
        const bool good = (!e || (next(e, &t) && t.n == 4 && !memcmp(t.s, "null", 4))) && r && next(r, &t) && !(t.n == 5 && !memcmp(t.s, "false", 5));
        if (id == 1) {          // [[...], "extranonce1", size]
            int depth = 0;
            ok = false;
            for (p = good ? r : NULL; p && (p = next(p, &t));) {
                if (t.kind == '[') depth++;
                else if (t.kind == ']' && --depth == 0) break;
                else if (depth == 1 && t.kind == '"') ok = bytes(&t, en1, sizeof en1, &en1_len);
                else if (depth == 1 && !t.kind) { en2_len = (size_t)strtoul(t.s, NULL, 10); break; }
            }
            ok = ok && en2_len >= 2 && en2_len <= 16;
            if (!ok) say("pool: strange greeting");
        } else if (id == 3 && !good) { say("pool: did not accept the address: %.200s", line); ok = false; }
        else if (id >= 100) {
            if (good) view.accepted++;
            else { view.rejected++; say("pool: ticket turned down: %.200s", line); }
        }
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

static void talk(const struct sockaddr_in *a) {
    static char b[65536];
    char hello[400];
    size_t have = 0;
    pthread_mutex_lock(&lock);
    changed = false;
    pthread_mutex_unlock(&lock);
    const int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    struct timeval limit = {.tv_sec = 5};
    if (s < 0 || connect(s, (const struct sockaddr *)a, sizeof *a)) {
        static int told;
        if (told != errno) say("pool: no connection to the relay (error %d)", told = errno);
        if (s >= 0) close(s);
        return;
    }
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one);
    pthread_mutex_lock(&lock);
    snprintf(hello, sizeof hello, "{\"id\":1,\"method\":\"mining.subscribe\",\"params\":[\"BlockHeater\"]}\n"
        "{\"id\":2,\"method\":\"mining.suggest_difficulty\",\"params\":[%d]}\n"
        "{\"id\":3,\"method\":\"mining.authorize\",\"params\":[\"%s.BlockHeater\",\"x\"]}\n", ASK_DIFFICULTY, address);
    sock = s; en1_len = en2_len = 0; difficulty = ASK_DIFFICULTY; view.asked = difficulty;
    bool ok = !changed && send_line(hello);
    pthread_mutex_unlock(&lock);
    time_t last = time(NULL);
    while (ok) {
        ssize_t n = recv(s, b + have, sizeof b - 1 - have, 0);
        if (n == 0) { say("pool: the connection was closed"); break; }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { say("pool: connection lost (error %d)", errno); break; }
        if (n > 0) {
            have += (size_t)n;
            b[have] = 0;
            char *line = b, *end;
            for (; ok && (end = strchr(line, '\n')); line = end + 1) {
                bool fresh = false;
                *end = 0;
                ok = handle(line, &fresh);
                if (fresh) last = time(NULL);
            }
            have -= (size_t)(line - b);
            memmove(b, line, have);
            if (have == sizeof b - 1) { say("pool: message too long"); break; }
        }
        if (time(NULL) - last > SILENCE) { say("pool: no new work for %d s", SILENCE); break; }
    }
    pthread_mutex_lock(&lock);
    sock = -1; job.ok = false; generation++;
    if (view.state == POOL_LIVE) view.state = POOL_CONNECTING;
    close(s);
    pthread_mutex_unlock(&lock);
}

static bool usable(void) { pthread_mutex_lock(&lock); const bool b = script_len > 0; pthread_mutex_unlock(&lock); return b; }
static bool starting_over(void) { pthread_mutex_lock(&lock); const bool b = changed; pthread_mutex_unlock(&lock); return b; }

bool pool_relay(struct sockaddr_in *out) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(3333)};
    bool ok = true;
#ifdef __PROSPERO__
    a.sin_len = sizeof a;
    // pool.txt next to the address: "<IPv4 address> <port>" of the relay, or of a pool without TLS. No names: the app does not ask DNS.
    char file[140], host[64] = "";
    int port = 3333;
    snprintf(file, sizeof file, "%s", address_file);
    char *slash = strrchr(file, '/');
    snprintf(slash ? slash + 1 : file, 12, "pool.txt");
    FILE *f = fopen(file, "r");
    if (f) {
        if (fscanf(f, " %63s %d", host, &port) < 1 || port < 1 || port > 65535) port = 3333;
        fclose(f);
    }
    ok = inet_pton(AF_INET, host, &a.sin_addr) == 1;
    a.sin_port = htons((uint16_t)port);
#else
    const char *port = getenv("POOL_PORT");
    if (port) a.sin_port = htons((uint16_t)atoi(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#endif
    *out = a;
    return ok;
}

static void *run(void *unused) {
    (void)unused;
    struct sockaddr_in a;
    if (!pool_relay(&a)) {
        say("pool: pool.txt is missing, or needs an address like 192.168.1.20 3333: practice only");
        pthread_mutex_lock(&lock);
        view.no_relay = true;
        pthread_mutex_unlock(&lock);
        return NULL;
    }
    say("pool: relay at %s, port %d", inet_ntoa(a.sin_addr), ntohs(a.sin_port));
    for (int wait = 5;; wait = wait < 60 ? wait * 2 : 60) {
        while (!usable()) usleep(200000);
        const time_t began = time(NULL);
        talk(&a);
        if (time(NULL) - began > 60) wait = 5;
        for (int i = 0; i < 5 * wait && !starting_over(); i++) usleep(200000);
        if (starting_over()) wait = 5;
    }
    return NULL;
}

void pool_address(char out[100]) { pthread_mutex_lock(&lock); memcpy(out, address, sizeof address); pthread_mutex_unlock(&lock); }

bool pool_set_address(const char *text) {
    uint8_t fresh[40];
    const int len = address_script(text, fresh);
    if (!len) return false;
    char temporary[140];
    snprintf(temporary, sizeof temporary, "%s.new", address_file);
    FILE *f = fopen(temporary, "w");
    bool ok = f && fprintf(f, "%s\n", text) > 0;
    if (f) { ok = !fflush(f) && !fsync(fileno(f)) && ok; ok = !fclose(f) && ok; }
    if (!ok || rename(temporary, address_file)) { say("pool: the new address could not be saved"); return false; }     // whole or not at all
    pthread_mutex_lock(&lock);
    view.nobody = false;
    if (strcmp(address, text)) {
        snprintf(address, sizeof address, "%s", text);
        memcpy(script, fresh, sizeof script);
        script_len = len;
        view.state = POOL_CONNECTING;
        job.ok = false; generation++; changed = true;       // work for the old address stops counting
        if (sock >= 0) shutdown(sock, SHUT_RDWR);
    }
    pthread_mutex_unlock(&lock);
    say("pool: a new address was saved");
    return true;
}

void pool_start(const char *file) {
    snprintf(address_file, sizeof address_file, "%s", file);
    snprintf(winner_file, sizeof winner_file, "%s", file);
    char *slash = strrchr(winner_file, '/');
    snprintf(slash ? slash + 1 : winner_file, 16, "winner.txt");
    FILE *f = fopen(file, "r");
    const bool got = f && fscanf(f, " %99s", address) == 1;
    view.nobody = !f;
    if (!got) address[0] = 0;
    if (f) fclose(f);
    script_len = address_script(address, script);
    view.state = script_len ? POOL_CONNECTING : POOL_BAD_ADDRESS;
    if (view.nobody) say("pool: no address was entered: only heating");
    else if (!script_len) { say("pool: the address is not a valid bc1 address: practice only"); }
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    counter = (uint64_t)t.tv_sec << 32 ^ (uint64_t)t.tv_nsec << 2;
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1u << 20);
    if (pthread_create(&thread, &attr, run, NULL)) say("pool: no thread"); else pthread_detach(thread);
    pthread_attr_destroy(&attr);
}

bool pool_work(struct work *w) {
    uint8_t whole[sizeof job.head + sizeof job.tail + 32], en2[16] = {0}, pair[64];
    pthread_mutex_lock(&lock);
    const bool ok = job.ok;
    if (ok) {
        counter++;
        for (size_t i = 0; i < en2_len && i < 8; i++) en2[i] = (uint8_t)(counter >> 8 * i);
        for (size_t i = 0; i < en2_len; i++) snprintf(w->en2 + 2 * i, 3, "%02x", en2[i]);
        size_t n = 0;
        memcpy(whole, job.head, job.head_len); n += job.head_len;
        memcpy(whole + n, en1, en1_len); n += en1_len;
        memcpy(whole + n, en2, en2_len); n += en2_len;
        memcpy(whole + n, job.tail, job.tail_len); n += job.tail_len;
        sha256d(whole, n, pair);
        for (int i = 0; i < job.branches; i++) { memcpy(pair + 32, job.branch[i], 32); sha256d(pair, 64, pair); }
        for (int i = 0; i < 4; i++) {
            w->header[i] = job.version[3 - i];
            w->header[68 + i] = job.time[3 - i];
            w->header[72 + i] = job.bits[3 - i];
            w->header[76 + i] = 0;
        }
        for (int i = 0; i < 32; i++) w->header[4 + i] = job.prev[i ^ 3];    // sent as eight swapped words
        memcpy(w->header + 36, pair, 32);
        w->bits = be32(job.bits);
        memcpy(w->job, job.id, sizeof w->job);
        memcpy(w->ntime, job.ntime, sizeof w->ntime);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

bool pool_ticket(const struct work *w, uint32_t nonce_word, const uint8_t hash[32]) {
    const bool wins = hash_meets_bits(hash, w->bits);
    char line[400];
    pthread_mutex_lock(&lock);
    bool sent = true;
    if (wins || hash_difficulty(hash) >= difficulty) {
        snprintf(line, sizeof line, "{\"id\":%u,\"method\":\"mining.submit\",\"params\":[\"%s.BlockHeater\",\"%s\",\"%s\",\"%s\",\"%08x\"]}\n",
            next_id++, address, w->job, w->en2, w->ntime, __builtin_bswap32(nonce_word));
        sent = send_line(line);
    }
    if (wins) view.blocks++;
    pthread_mutex_unlock(&lock);
    if (wins) {     // first sent, then written down
        say("pool: *** BLOCK FOUND *** %s: %s", sent ? "sent to the pool" : "COULD NOT BE SENT", line);
        FILE *f = fopen(winner_file, "a");
        if (f) {
            fprintf(f, "%ssent: %s\nheader: ", line, sent ? "yes" : "no");
            for (int i = 0; i < 76; i++) fprintf(f, "%02x", w->header[i]);
            fprintf(f, "%08x\n", nonce_word);
            fflush(f); fsync(fileno(f)); fclose(f);
        }
    } else if (!sent) say("pool: a ticket could not be sent");
    return wins;
}
