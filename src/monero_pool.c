// Stratum for Monero (login, job, submit). One thread talks to the pool and is the only one that starts and stops the guessing.
#include "monero_pool.h"
#include "connection.h"
#include "json.h"
#include "monero.h"
#include "view.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#define say heater_log
#define SILENCE 600             // seconds without a word from the pool
#define KEEP_ALIVE 60           // the relay closes a connection that is quiet for long

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;    // never held while the guessing threads are waited for
static struct monero_view view;
static char address[128], session[72], address_file[140];
static atomic_bool usable, nobody, fresh;      // the address is fine; there is none; it has just changed
static int sock = -1, height;
static unsigned connection, next_id = 100;
static atomic_bool ended;
static atomic_uint seen;        // the connection in use
static pthread_t thread;
static bool running;
// Only used by the pool's thread:
static bool engine;
static uint8_t engine_seed[32];

void monero_pool_get(struct monero_view *out) { pthread_mutex_lock(&lock); *out = view; pthread_mutex_unlock(&lock); }
static void mood(enum monero_mood m) { pthread_mutex_lock(&lock); view.mood = m; pthread_mutex_unlock(&lock); }
static bool wanted(void) { struct settings s; settings_get(&s); return s.monero && usable && !fresh && !ended && seen == connection_version(); }

static bool send_line(const char *line) {           // with the lock held
    for (size_t at = 0, n = strlen(line); at < n;) {
        ssize_t w = sock < 0 ? -1 : send(sock, line + at, n - at, MSG_NOSIGNAL);
        if (w <= 0) return false;
        at += (size_t)w;
    }
    return true;
}
static void hex(const uint8_t *p, size_t n, char *out) { for (size_t i = 0; i < n; i++) snprintf(out + 2 * i, 3, "%02x", p[i]); }

static void found(const struct monero_job *j, const uint8_t hash[32]) {      // on a guessing thread
    char line[500], nonce[9], result[65];
    hex(j->blob + MONERO_NONCE, 4, nonce);
    hex(hash, 32, result);
    pthread_mutex_lock(&lock);
    if (j->connection == connection && j->height == height && sock >= 0) {     // an older block's ticket is worth nothing
        snprintf(line, sizeof line, "{\"id\":%u,\"jsonrpc\":\"2.0\",\"method\":\"submit\",\"params\":{\"id\":\"%s\",\"job_id\":\"%s\",\"nonce\":\"%s\",\"result\":\"%s\",\"algo\":\"rx/0\"}}\n",
            next_id++, session, j->id, nonce, result);
        if (!send_line(line)) say("monero: a ticket could not be sent");
    }
    pthread_mutex_unlock(&lock);
}

static void engine_off(void) {
    monero_work(NULL);
    if (engine) { monero_stop(); say("monero: stopped, memory given back"); }
    engine = false;
}

static bool number(const char *object, const char *key, double *out) {
    struct token t;
    const char *p = field(object, key);
    if (!p || !next(p, &t) || t.kind) return false;
    *out = strtod(t.s, NULL);
    return true;
}
static bool word(const char *object, const char *key, char *out, size_t room) {
    struct token t;
    const char *p = field(object, key);
    return p && next(p, &t) && text(&t, out, room);
}
// {"blob":"..","job_id":"..","target":"..","height":n,"seed_hash":"..","algo":"rx/0"}
static bool read_job(const char *p) {
    static struct monero_job j;
    struct token t;
    const char *at;
    uint8_t target[8];
    size_t n;
    double h;
    char algo[16];
    memset(&j, 0, sizeof j);
    if (!p || !next(p, &t) || t.kind != '{') return false;
    if (word(p, "algo", algo, sizeof algo) && strcmp(algo, "rx/0")) { say("monero: the pool wants %s, which this app does not know", algo); return false; }
    if (!(at = field(p, "blob")) || !next(at, &t) || !bytes(&t, j.blob, sizeof j.blob, &j.len) || j.len < MONERO_NONCE + 4) return false;
    if (!(at = field(p, "seed_hash")) || !next(at, &t) || !exactly(&t, j.seed, 32)) return false;
    if (!(at = field(p, "target")) || !next(at, &t) || !bytes(&t, target, sizeof target, &n) || (n != 4 && n != 8)) return false;
    if (!word(p, "job_id", j.id, sizeof j.id) || !number(p, "height", &h)) return false;
    for (size_t i = n; i--;) j.target = j.target << 8 | target[i];
    if (!j.target) return false;
    if (n == 4) j.target = UINT64_MAX / (UINT32_MAX / j.target);        // the short form, as every miner reads it
    j.height = (int)h;
    if (engine && memcmp(engine_seed, j.seed, 32)) { say("monero: the key has changed, a new table is needed"); engine_off(); }
    if (!engine) {
        memcpy(engine_seed, j.seed, 32);
        monero_on_found(found);
        monero_start(j.seed);
        monero_threads(MONERO_THREADS);
        engine = true;
        mood(MONERO_PREPARES);
    }
    pthread_mutex_lock(&lock);
    j.connection = connection;
    height = view.height = j.height;
    const double asked = 0x1p64 / (double)j.target;
    if (asked / view.asked > 1.05 || view.asked / asked > 1.05 || !view.asked) say("monero: block %d, the pool wants one ticket in %.0f guesses", j.height, asked);
    view.asked = asked;
    pthread_mutex_unlock(&lock);
    monero_work(&j);
    return true;
}

static bool handle(const char *line) {
    struct token t;
    const char *p = field(line, "method");
    double id;
    if (p) return !next(p, &t) || t.n != 3 || memcmp(t.s, "job", 3) || read_job(field(line, "params")) || (say("monero: work we could not read"), false);
    if (!number(line, "id", &id)) return true;
    const char *e = field(line, "error"), *r = field(line, "result");
    const bool good = (!e || (next(e, &t) && t.n == 4 && !memcmp(t.s, "null", 4))) && r;
    if (id == 1) {
        pthread_mutex_lock(&lock);
        const bool ok = good && word(r, "id", session, sizeof session);
        pthread_mutex_unlock(&lock);
        if (!ok) { say("monero: the pool did not let us in: %.200s", line); return false; }
        return read_job(field(r, "job")) || (say("monero: work we could not read"), false);
    }
    if (id < 100) return true;
    pthread_mutex_lock(&lock);
    if (good) { view.credited += view.asked; if (!view.accepted++) say("monero: the pool accepted the first ticket"); }
    else { view.rejected++; say("monero: ticket turned down: %.200s", line); }
    const bool hopeless = view.rejected >= 20 && !view.accepted;
    if (hopeless) view.mood = MONERO_BROKEN;
    pthread_mutex_unlock(&lock);
    return !hopeless;
}

static int reach(void) {        // the pool or the relay; gives up after 3 s
    struct sockaddr_in a;
    if (connection_to(TO_MONERO, &a) != REACH_OK) return -1;
    const int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    if (s < 0) return -1;
    const int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
    int error = connect(s, (struct sockaddr *)&a, sizeof a) ? errno : 0;
    if (error == EINPROGRESS) {
        struct pollfd p = {.fd = s, .events = POLLOUT};
        socklen_t n = sizeof error;
        if (poll(&p, 1, 3000) != 1) error = ETIMEDOUT;
        else if (getsockopt(s, SOL_SOCKET, SO_ERROR, &error, &n)) error = errno;
    }
    if (error) {
        static int told;
        if (told != error) say("monero: no connection (error %d)", told = error);
        close(s);
        return -1;
    }
    fcntl(s, F_SETFL, flags);
    struct timeval wait = {.tv_sec = 1}, limit = {.tv_sec = 5};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one);
    return s;
}

static void talk(void) {
    static char b[16384];
    char line[400];
    size_t have = 0;
    const int s = reach();
    if (s < 0) return;
    pthread_mutex_lock(&lock);
    sock = s; connection++; session[0] = 0;
    snprintf(line, sizeof line, "{\"id\":1,\"jsonrpc\":\"2.0\",\"method\":\"login\",\"params\":{\"login\":\"%s\",\"pass\":\"BlockHeater\",\"agent\":\"BlockHeater/" HEATER_VERSION "\",\"algo\":[\"rx/0\"]}}\n", address);
    bool ok = send_line(line);
    pthread_mutex_unlock(&lock);
    time_t heard = time(NULL), sent = heard;
    while (ok && wanted()) {
        ssize_t n = recv(s, b + have, sizeof b - 1 - have, 0);
        if (n == 0) { if (wanted()) say("monero: the connection was closed"); break; }
        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) { say("monero: connection lost (error %d)", errno); break; }
        if (n > 0) {
            heard = time(NULL);
            have += (size_t)n;
            b[have] = 0;
            char *at = b, *end;
            for (; ok && (end = strchr(at, '\n')); at = end + 1) { *end = 0; ok = handle(at); }
            have -= (size_t)(at - b);
            memmove(b, at, have);
            if (have == sizeof b - 1) { say("monero: message too long"); break; }
        }
        if (ok && engine) {
            const enum monero_state e = monero_state();
            if (e == MONERO_FAILED) { mood(MONERO_BROKEN); break; }
            if (ok) mood(e == MONERO_READY ? MONERO_WORKS : MONERO_PREPARES);
        }
        const time_t now = time(NULL);
        if (now - heard > SILENCE) { say("monero: nothing from the pool for %d s", SILENCE); break; }
        if (ok && now - sent >= KEEP_ALIVE) {
            pthread_mutex_lock(&lock);
            snprintf(line, sizeof line, "{\"id\":2,\"jsonrpc\":\"2.0\",\"method\":\"keepalived\",\"params\":{\"id\":\"%s\"}}\n", session);
            ok = send_line(line);
            pthread_mutex_unlock(&lock);
            sent = now;
        }
    }
    monero_work(NULL);
    pthread_mutex_lock(&lock);
    sock = -1;
    close(s);
    pthread_mutex_unlock(&lock);
}

static void *run(void *unused) {
    (void)unused;
    for (int wait = 5; !ended;) {
        struct monero_view v;
        fresh = false;
        seen = connection_version();
        if (!usable) { engine_off(); mood(nobody ? MONERO_NOBODY : MONERO_BROKEN); usleep(200000); continue; }
        if (!wanted()) { engine_off(); mood(MONERO_IS_OFF); wait = 5; usleep(200000); continue; }
        monero_pool_get(&v);
        if (v.mood == MONERO_BROKEN) { engine_off(); usleep(200000); continue; }     // until it is switched off and on again
        mood(MONERO_CONNECTS);
        const time_t began = time(NULL);
        talk();
        if (time(NULL) - began > 60) wait = 5;
        monero_pool_get(&v);
        if (v.mood != MONERO_BROKEN) mood(MONERO_CONNECTS);
        for (int i = 0; i < 5 * wait && wanted() && v.mood != MONERO_BROKEN; i++) usleep(200000);
        wait = wait < 60 ? wait * 2 : 60;
    }
    engine_off();
    mood(MONERO_IS_OFF);
    return NULL;
}

void monero_pool_start(const char *file) {
    FILE *f = fopen(file, "r");
    pthread_mutex_lock(&lock);
    snprintf(address_file, sizeof address_file, "%s", file);
    if (!f || fscanf(f, " %127s", address) != 1) address[0] = 0;
    nobody = !address[0];
    usable = monero_address_ok(address);
    pthread_mutex_unlock(&lock);
    if (f) fclose(f);
    if (!usable) { say(nobody ? "monero: no address was entered: not used" : "monero: the address in monero.txt is not valid: not used"); mood(nobody ? MONERO_NOBODY : MONERO_BROKEN); }
    ended = false;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1u << 20);
    running = !pthread_create(&thread, &attr, run, NULL);
    pthread_attr_destroy(&attr);
    if (!running) say("monero: no thread for the pool");
}
void monero_address(char out[128]) { pthread_mutex_lock(&lock); memcpy(out, address, sizeof address); pthread_mutex_unlock(&lock); }
bool monero_set_address(const char *text) {
    char temporary[150];
    if (!monero_address_ok(text) || !address_file[0]) return false;
    snprintf(temporary, sizeof temporary, "%s.new", address_file);
    FILE *f = fopen(temporary, "w");
    bool ok = f && fprintf(f, "%s\n", text) > 0;
    if (f) { ok = !fflush(f) && !fsync(fileno(f)) && ok; ok = !fclose(f) && ok; }
    if (!ok || rename(temporary, address_file)) { say("monero: the new address could not be saved"); return false; }       // whole or not at all
    pthread_mutex_lock(&lock);
    if (!usable || strcmp(address, text)) {
        snprintf(address, sizeof address, "%s", text);
        view.mood = MONERO_CONNECTS;
        view.rejected = 0;
        fresh = true;           // ends the talk for the old address
        if (sock >= 0) shutdown(sock, SHUT_RDWR);
    }
    nobody = false;
    usable = true;
    pthread_mutex_unlock(&lock);
    say("monero: a new address was saved");
    return true;
}
void monero_pool_stop(void) {
    if (!running) return;
    ended = true;
    pthread_mutex_lock(&lock);
    if (sock >= 0) shutdown(sock, SHUT_RDWR);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    running = false;
}
