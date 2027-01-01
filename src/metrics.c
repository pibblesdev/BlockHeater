// The heater's web port, on its own thread. Nothing private in it.
// GET /metrics: the numbers for Prometheus. GET /settings: heat, fan, Monero, rat and headlines as JSON.
// POST /settings?watts=100&fan=2&monero=1&rat=0&news=1, any of them, with the header X-BlockHeater: 1, changes them like the controller does.
#include "view.h"
#include "pool.h"
#include "monero_pool.h"
#include "price.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0x20000
#endif

struct text { char s[8192]; size_t n; };
__attribute__((format(printf, 2, 3))) static void add(struct text *t, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(t->s + t->n, sizeof t->s - t->n, fmt, ap);
    va_end(ap);
    if (n > 0) t->n += (size_t)n < sizeof t->s - t->n ? (size_t)n : sizeof t->s - t->n - 1;
}
static void metric(struct text *t, const char *name, const char *type, const char *help, double value) {
    add(t, "# HELP blockheater_%s %s\n# TYPE blockheater_%s %s\nblockheater_%s %.10g\n", name, help, name, type, name, value);
}

static void body(struct text *t) {
    struct view v;
    view_get(&v);
    add(t, "# HELP blockheater_info The running version.\n# TYPE blockheater_info gauge\nblockheater_info{version=\"%s\"} 1\n", HEATER_VERSION);
    if (v.reading) {        // left out when the sensor helper is silent, so old values never look current
        add(t, "# HELP blockheater_temperature_celsius Chip temperatures: cpu is sceKernelGetCpuTemperature, the others come from the numbered chip sensors.\n# TYPE blockheater_temperature_celsius gauge\n"
               "blockheater_temperature_celsius{sensor=\"cpu\"} %d\nblockheater_temperature_celsius{sensor=\"average\"} %.1f\n"
               "blockheater_temperature_celsius{sensor=\"hottest\"} %d\n", v.cpu, v.soc_average, v.soc);
        metric(t, "hottest_sensor", "gauge", "The number of the hottest chip sensor.", v.soc_id);
        if (v.fan >= 0) metric(t, "fan_duty_ratio", "gauge", "Fan speed, 0 to 1.", v.fan);
        metric(t, "power_watts", "gauge", "Power of the main chip's two supplies.", v.watts);
    }
    metric(t, "energy_joules_total", "counter", "Energy used by the main chip since the app started.", v.joules);
    metric(t, "temperature_limit_celsius", "gauge", "Pauses at this temperature.", v.limit);
    metric(t, "power_target_watts", "gauge", "The heat chosen with the controller, for the main chip.", v.set.watts);
    metric(t, "fan_level", "gauge", "How eager the fan is, 1 to 4, chosen in the settings.", v.set.fan);
    metric(t, "gpu_share_ratio", "gauge", "Share of the GPU asked for, 0 to 1.", v.percent / 100.0);
    metric(t, "hashes_per_second", "gauge", "Double SHA-256 guesses a second.", v.mhs * 1e6);
    metric(t, "hashes_total", "counter", "Guesses since the app started.", v.tried);
    metric(t, "tickets_total", "counter", "Guesses of difficulty 1 or better.", v.tickets);
    metric(t, "wrong_results_total", "counter", "GPU results the CPU did not agree with.", v.wrong);
    metric(t, "best_ticket_difficulty", "gauge", "Best guess since the app started.", v.best);
    struct pool_view p;
    pool_get(&p);
    metric(t, "pool_live", "gauge", "1 while the guesses count: the pool gave the work and it pays our address.", v.live);
    metric(t, "pool_accepted_total", "counter", "Tickets the pool accepted.", p.accepted);
    metric(t, "pool_rejected_total", "counter", "Tickets the pool turned down.", p.rejected);
    metric(t, "blocks_won_total", "counter", "Blocks found.", p.blocks);
    metric(t, "network_difficulty", "gauge", "What a ticket needs to win a block.", p.needed);
    metric(t, "heating", "gauge", "1 while the GPU is mining.", v.mood == MOOD_HOT);
    metric(t, "monero_threads", "gauge", "Processor threads working on Monero.", v.monero_threads);
    metric(t, "monero_hashes_per_second", "gauge", "RandomX guesses a second.", v.monero_hs);
    struct monero_view m;
    monero_pool_get(&m);
    metric(t, "monero_live", "gauge", "1 while Monero's guesses count for the pool.", m.mood == MONERO_WORKS);
    metric(t, "monero_accepted_total", "counter", "Monero tickets the pool accepted.", m.accepted);
    metric(t, "monero_rejected_total", "counter", "Monero tickets the pool turned down.", m.rejected);
    metric(t, "monero_accepted_guesses_total", "counter", "Guesses the accepted Monero tickets stand for.", m.credited);
    struct rate r;
    if (price_now(&r)) metric(t, "electricity_price_cents", "gauge", "Price of a kWh: entered in the app, or told by the home server.", r.cents);
    metric(t, "electricity_dollars_total", "counter", "Estimated cost of the electricity at the wall since the app started.", v.cost);
    metric(t, "monero_earned_dollars", "gauge", "Estimated worth of the accepted Monero tickets.", v.earned);
    metric(t, "paused", "gauge", "1 while paused by heat or missing readings.", v.mood == MOOD_WAIT);
}

// The value of a header, or NULL.
static const char *header(const char *request, const char *name) {
    const size_t n = strlen(name);
    for (const char *l = strstr(request, "\r\n"); l; l = strstr(l + 2, "\r\n"))
        if (!strncasecmp(l + 2, name, n) && l[2 + n] == ':') return l + 3 + n + strspn(l + 3 + n, " ");
    return NULL;
}
// Web pages can't add the header without asking first, and nobody here says yes. A page that points its own name at this PS5
// could, but then its name is in Host: only plain addresses are let in.
static bool from_home(const char *request) {
    const char *own = header(request, "X-BlockHeater"), *host = header(request, "Host");
    if (!own || strncmp(own, "1\r\n", 3) || !host) return false;
    const size_t n = strspn(host, "0123456789.:");
    return n && host[n] == '\r';
}
// "watts=100&fan=2 HTTP/1.1...". Everything has to be right, or nothing changes. Returns what is wrong, or NULL.
static const char *change(const char *q) {
    static const struct { const char *name; int least, most; } known[] = {{"watts=", WATTS_MIN, WATTS_MAX}, {"fan=", 1, FAN_LEVELS}, {"monero=", 0, 1}, {"rat=", 0, 1}, {"news=", 0, 1}};
    int to[SETTINGS] = {-1, -1, -1, -1, -1};
    for (;; q++) {
        int k = 0;
        while (k < SETTINGS && strncmp(q, known[k].name, strlen(known[k].name))) k++;
        if (k == SETTINGS) return "Known settings: watts (50 to 150), fan (1 to 4), monero, rat and news (0 or 1)";
        q += strlen(known[k].name);
        const size_t n = strspn(q, "0123456789");
        int v = 0;
        for (size_t i = 0; i < n && i < 4; i++) v = 10 * v + (q[i] - '0');
        if (n < 1 || n > 3 || v < known[k].least || v > known[k].most) return "Out of range: watts 50 to 150, fan 1 to 4, monero, rat and news 0 or 1";
        to[k] = v;
        q += n;
        if (*q == ' ') break;
        if (*q != '&') return "Not understood. Example: /settings?watts=100&fan=2";
    }
    settings_change(to);
    return NULL;
}
static pthread_mutex_t rate_lock = PTHREAD_MUTEX_INITIALIZER;
static struct rate rate;
static time_t rate_heard;
static time_t clock_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }
bool rate_get(struct rate *out) {
    pthread_mutex_lock(&rate_lock);
    *out = rate;
    const bool fresh = rate.level && clock_now() - rate_heard < 300;
    pthread_mutex_unlock(&rate_lock);
    return fresh;
}
// "cents=10.0&level=1&until=Mon+7+AM HTTP/1.1..."
static const char *rate_page(const char *request, struct text *b) {
    if (!strstr(request, "\r\n\r\n") || !from_home(request)) { add(b, "{\"error\": \"Needs the header X-BlockHeater: 1\"}\n"); return "403 Forbidden"; }
    struct rate r = {0};
    int at = 0;
    if (sscanf(request, "POST /rate?cents=%lf&level=%d&until=%n", &r.cents, &r.level, &at) == 2 && at && r.cents > 0 && r.cents < 100 && r.level >= 1 && r.level <= 3) {
        const char *u = request + at;
        const size_t n = strspn(u, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+");
        if (n && n < sizeof r.until && u[n] == ' ') {
            for (size_t i = 0; i < n; i++) r.until[i] = u[i] == '+' ? ' ' : u[i];
            pthread_mutex_lock(&rate_lock);
            rate = r;
            rate_heard = clock_now();
            pthread_mutex_unlock(&rate_lock);
            add(b, "{\"cents\": %.1f, \"level\": %d, \"until\": \"%s\"}\n", r.cents, r.level, r.until);
            return "200 OK";
        }
    }
    add(b, "{\"error\": \"Example: /rate?cents=10.0&level=1&until=7+AM\"}\n");
    return "400 Bad Request";
}
static const char *settings_page(const char *request, struct text *b) {
    if (!strncmp(request, "POST ", 5)) {
        if (!strstr(request, "\r\n\r\n") || !from_home(request)) { add(b, "{\"error\": \"Needs the header X-BlockHeater: 1, and the PS5's address instead of a name\"}\n"); return "403 Forbidden"; }
        const char *wrong = change(request + strlen("POST /settings?"));
        if (wrong) { add(b, "{\"error\": \"%s\"}\n", wrong); return "400 Bad Request"; }
    }
    struct settings s;
    settings_get(&s);
    add(b, "{\"watts\": %d, \"fan\": %d, \"monero\": %d, \"rat\": %d, \"news\": %d}\n", s.watts, s.fan, s.monero, s.rat, s.news);
    return "200 OK";
}

static void answer(int c) {
    char request[1024];
    struct timeval limit = {.tv_sec = 2};
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    size_t have = 0;
    request[0] = 0;
    while (have < sizeof request - 1 && !strstr(request, "\r\n\r\n")) {
        ssize_t n = recv(c, request + have, sizeof request - 1 - have, 0);
        if (n <= 0) break;
        have += (size_t)n;
        request[have] = 0;
    }
    struct text b = {.n = 0}, out = {.n = 0};
    const char *status = "200 OK", *type = "text/plain; version=0.0.4; charset=utf-8";
    if (!strncmp(request, "GET /metrics ", 13)) body(&b);
    else if (!strncmp(request, "GET /settings ", 14) || !strncmp(request, "POST /settings?", 15)) { status = settings_page(request, &b); type = "application/json"; }
    else if (!strncmp(request, "POST /rate?", 11)) { status = rate_page(request, &b); type = "application/json"; }
    else { status = "404 Not Found"; add(&b, "Block Heater. The numbers are at /metrics, the settings at /settings\n"); }
    add(&out, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", status, type, b.n);
    const struct text *parts[] = {&out, &b};
    for (int i = 0; i < 2; i++)
        for (size_t at = 0; at < parts[i]->n;) {
            ssize_t n = send(c, parts[i]->s + at, parts[i]->n - at, MSG_NOSIGNAL);
            if (n <= 0) return;
            at += (size_t)n;
        }
    shutdown(c, SHUT_WR);
    while (recv(c, request, sizeof request, 0) > 0) {}      // so that a slow reader still gets everything
}

static void *serve(void *unused) {
    (void)unused;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(METRICS_PORT), .sin_addr.s_addr = htonl(INADDR_ANY)};
#ifdef __PROSPERO__
    a.sin_len = sizeof a;
#endif
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    if (s >= 0) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    const char *step = s < 0 ? "socket" : bind(s, (struct sockaddr *)&a, sizeof a) ? "bind" : listen(s, 4) ? "listen" : NULL;
    if (step) { heater_log("metrics: %s failed (error %d), the heater goes on without them", step, errno); if (s >= 0) close(s); return NULL; }
    heater_log("metrics: on port %d", METRICS_PORT);
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) { usleep(200000); continue; }
        answer(c);
        close(c);
    }
}

void metrics_start(void) {
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1u << 20);
    if (pthread_create(&t, &attr, serve, NULL)) heater_log("metrics: no thread");
    else pthread_detach(t);
    pthread_attr_destroy(&attr);
}
