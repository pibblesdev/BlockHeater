// The mining side of Block Heater: checks the GPU, then heats and mines until stopped. pool.c brings the work and
// hands in the tickets. It only runs the GPU while heater-sensor.elf sends temperatures.
// Runs on its own thread; screen.cpp shows what view_get() returns.
#include "view.h"
#include "gpu.h"
#include "pool.h"
#include "news.h"
#include "price.h"
#include "connection.h"
#include "monero.h"
#include "monero_pool.h"
#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __PROSPERO__
int sceKernelDebugOutText(int channel, const char *text);
#define DIR "/data/ps5heater"
#else
#define DIR "build/data"
#endif
#define PORT 9377

static FILE *logfile;
static struct view view;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
void view_get(struct view *out) { pthread_mutex_lock(&lock); *out = view; pthread_mutex_unlock(&lock); }
#define say heater_log
#define SHOW(...) do { pthread_mutex_lock(&lock); __VA_ARGS__; pthread_mutex_unlock(&lock); } while (0)
void heater_log(const char *fmt, ...) {
    char text[400], line[420];
    va_list ap;
    va_start(ap, fmt); vsnprintf(text, sizeof text, fmt, ap); va_end(ap);
    snprintf(line, sizeof line, "[Heater] %s\n", text);
#ifdef __PROSPERO__
    sceKernelDebugOutText(0, line);
#else
    fputs(line, stdout); fflush(stdout);
#endif
    if (logfile) { fprintf(logfile, "%s\n", text); fflush(logfile); fsync(fileno(logfile)); }     // on disk even if the console goes down
}
// The big line on the screen and the one under it.
static void show(enum mood mood, const char *title, const char *fmt, ...) {
    char detail[sizeof view.detail];
    va_list ap;
    va_start(ap, fmt); vsnprintf(detail, sizeof detail, fmt, ap); va_end(ap);
    SHOW(view.mood = mood; snprintf(view.title, sizeof view.title, "%s", title); memcpy(view.detail, detail, sizeof detail));
}
static int64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static int sock = -1, cpu, soc, power;      // soc: the hottest of the numbered chip sensors
static int soc_average, soc_id = -1;        // tenths of a degree; the hottest one's number
static int fan = -1;                    // thousandths of full speed, -1 unknown
static int64_t reading_at = -1;
static void drop_sensor(void) { if (sock >= 0) close(sock); sock = -1; }
// The app connects to the helper: the PS5 let PS5LM do that, but refused this app a UDP socket to listen on.
static void read_sensor(void) {
    static int64_t tried_at = -1;
    static char b[256];
    static size_t have;
    if (sock < 0) {
        if (tried_at >= 0 && now_us() - tried_at < 1000000) return;
        tried_at = now_us();
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
#ifdef __PROSPERO__
        a.sin_len = sizeof a;       // the PS5 wants this filled in
#endif
        have = 0;
        sock = socket(AF_INET, SOCK_STREAM, 0);
        if (sock < 0 || connect(sock, (struct sockaddr *)&a, sizeof a)) {
            static int told;
            if (told != errno) say("no sensor connection yet (error %d)", told = errno);
            drop_sensor();
            return;
        }
    }
    for (;;) {
        ssize_t n = recv(sock, b + have, sizeof b - 1 - have, MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return;
        if (n <= 0) { drop_sensor(); return; }      // helper gone: the last reading soon counts as too old
        have += (size_t)n;
        b[have] = 0;
        char *line = b, *end;
        int c, s, p, f, av, id;
        for (; (end = strchr(line, '\n')); line = end + 1)
            if (sscanf(line, "H1 %d %d %d %d %d %d", &c, &s, &p, &f, &av, &id) == 6) { soc_average = av; soc_id = id; fan = f <= 1000 ? f : -1; cpu = c; soc = s; power = p > 0 && p < 400000 ? p : 0; reading_at = now_us(); }
        have -= (size_t)(line - b);
        memmove(b, line, have);
        if (have > 100) have = 0;                   // not our helper
    }
}
// Tells fan_target.elf what to aim for. It reads this file every 2 s, and goes back to settings.conf when the file gets old.
static void steer_fan(void) {
    static struct fan_dial dial;
    static int64_t at, written;
    static int last;
    const int64_t now = now_us();
    if (reading_at < 0 || now - reading_at > 5000000 || (at && now - at < 2000000)) return;
    at = now;
    struct settings s;
    settings_get(&s);
    const int aim = fan_dial(&dial, FAN_PERCENT(s.fan), cpu, (float)fan / 10);
    if (aim == last && now - written < 6000000) return;
    FILE *f = fopen(DIR "/fan.new", "w");
    if (!f) return;
    const bool ok = fprintf(f, "fan=%d\n", aim) > 0;
    if (!fclose(f) && ok && !rename(DIR "/fan.new", DIR "/fan.conf")) { last = aim; written = now; }
}
static enum heat heat(struct guard *g) {
    read_sensor();
    steer_fan();
    static int64_t last;
    const int64_t now = now_us(), gap = last ? now - last : 0;
    last = now;
    SHOW(if (view.reading && gap < 5000000) view.joules += power / 1000.0 * (double)gap / 1e6);
    static double unpriced;             // kWh, until the price is known
    double kwh;
    const bool priced = price_kwh(&kwh);
    if (power && gap < 5000000) unpriced += WALL_WATTS(power / 1000.0) * (double)gap / 3.6e12;
    SHOW(view.priced = priced);
    if (priced) { SHOW(view.cost += unpriced * kwh); unpriced = 0; }
    SHOW(view.cpu = cpu; view.soc = soc; view.soc_id = soc_id; view.soc_average = (float)soc_average / 10; view.watts = (float)power / 1000; view.fan = fan < 0 ? -1 : (float)fan / 1000; view.reading = reading_at >= 0 && now_us() - reading_at < 5000000);
    const enum heat state = guard_check(g, reading_at < 0 ? -1 : (now_us() - reading_at) / 1000, cpu, soc);
    monero_allow(state == HEAT_RUN);        // it stops by itself when this is not repeated
    return state;
}

static int seconds, limit = 92;     // it switches off 3 degrees above the limit; the fan is set to hold 91
static void read_config(void) {
    FILE *f = fopen(DIR "/test.conf", "r");
    char line[80], key[32]; int v;
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, " %31[a-z]=%d", key, &v) != 2) continue;
        if (!strcmp(key, "seconds") && v >= 1 && v <= 600) seconds = v;
        else if (!strcmp(key, "limit") && v >= 40 && v <= 92) limit = v;
        else say("test.conf: ignored %s=%d", key, v);
    }
    fclose(f);
}
// fan_target.elf follows the fan line of the same file when steer_fan is silent.
static struct settings settings = {130, 2, 1, 0, 1};
void settings_get(struct settings *out) { pthread_mutex_lock(&lock); *out = settings; pthread_mutex_unlock(&lock); }
static void settings_save(void) {
    static pthread_mutex_t saving = PTHREAD_MUTEX_INITIALIZER;      // the controller and the web port may both save
    pthread_mutex_lock(&saving);
    struct settings s;
    settings_get(&s);
    FILE *f = fopen(DIR "/settings.new", "w");
    bool ok = f && fprintf(f, "watts=%d\nfan=%d\nmonero=%d\nrat=%d\nnews=%d\n", s.watts, FAN_DEGREES(s.fan), s.monero, s.rat, s.news) > 0;
    if (f) { fflush(f); fsync(fileno(f)); ok = !fclose(f) && ok; }
    if (ok) ok = !rename(DIR "/settings.new", DIR "/settings.conf");     // whole or not at all
    pthread_mutex_unlock(&saving);
    say("settings: %d W, fan %s, Monero %s%s%s", s.watts, FAN_NAME(s.fan), s.monero ? "on" : "off", s.rat ? ", with rat" : "", ok ? "" : " (NOT saved)");
}
static struct settings within_limits(struct settings s) {
    s.watts = s.watts < WATTS_MIN ? WATTS_MIN : s.watts > WATTS_MAX ? WATTS_MAX : s.watts;
    s.fan = s.fan < 1 ? 1 : s.fan > FAN_LEVELS ? FAN_LEVELS : s.fan;
    return s;
}
void settings_set(struct settings s, bool save) {
    s = within_limits(s);
    SHOW(settings = s; view.set = s);
    if (save) settings_save();
}
void settings_change(const int to[SETTINGS]) {
    SHOW(
        if (to[0] >= 0) settings.watts = to[0];
        if (to[1] >= 0) settings.fan = to[1];
        if (to[2] >= 0) settings.monero = to[2] != 0;
        if (to[3] >= 0) settings.rat = to[3] != 0;
        if (to[4] >= 0) settings.news = to[4] != 0;
        settings = within_limits(settings);
        view.set = settings
    );
    settings_save();
}
static void read_settings(void) {
    struct settings s = settings;
    char line[80]; int v, percent = 0, degrees = 0;
    FILE *f = fopen(DIR "/settings.conf", "r");
    if (!f) SHOW(view.first = true);
    while (f && fgets(line, sizeof line, f)) {
        if (sscanf(line, "watts=%d", &v) == 1) s.watts = v;
        else if (sscanf(line, "power=%d", &v) == 1) percent = v;
        else if (sscanf(line, "fan=%d", &v) == 1) degrees = v;
        else if (sscanf(line, "monero=%d", &v) == 1) s.monero = v != 0;
        else if (sscanf(line, "rat=%d", &v) == 1) s.rat = v != 0;
        else if (sscanf(line, "news=%d", &v) == 1) s.news = v != 0;
    }
    if (f) fclose(f);
    // Up to 2.0.1 the heat was a percentage of the GPU, and the fan started at 80 C: who never changed that gets the new start.
    if (percent) s.watts = (int)((percent * 1.3 + (s.monero ? 38 : 22)) / WATTS_STEP + 0.5) * WATTS_STEP;
    if (degrees && !(percent && degrees == 80)) s.fan = degrees >= 78 ? 1 : degrees >= 73 ? 2 : degrees >= 67 ? 3 : 4;
    settings_set(s, true);
}
static atomic_bool quit;
void miner_stop(void) { quit = true; }
static bool stop_asked(void) { struct stat st; return quit || stat(DIR "/stop", &st) == 0; }

static const char *const blocks[] = {
#include "blocks.inc"
};
enum { NBLOCKS = sizeof blocks / sizeof *blocks };

static bool gpu_failed(void) {
    say("GPU error: %s", gpu_error());
    show(MOOD_BAD, "The GPU reported an error", "%s. It won't be used again until you restart the app.", gpu_error());
    return false;
}

// True, and says why on the screen, when the run has to end.
static bool must_end(enum heat state) {
    if (stop_asked()) {
        say("asked to stop");
        show(MOOD_DONE, "Stopped", "You asked it to stop. The GPU is idle.");
        return true;
    }
    if (state != HEAT_OFF) return false;
    say("too hot (cpu %d C, soc %d C): stopped for good", cpu, soc);
    show(MOOD_BAD, "Too hot, so it switched off", "It reached %d\u00b0C. The GPU stays idle until you restart the app.", cpu > soc ? cpu : soc);
    return true;
}

static bool self_test(void) {
    uint32_t got[GPU_FOUND_MAX], n;
    uint8_t h[80];
    struct job j;
    show(MOOD_BUSY, "Checking the GPU", "Can it find the winning number of real Bitcoin blocks?");
    for (int i = 0; i < NBLOCKS; i++) {
        if (must_end(HEAT_RUN)) return false;
        unhex(blocks[i], h, 80);
        uint32_t nonce = be32(h + 76);
        job_from_header(&j, h);
        j.base = nonce - 0x345678;
        if (!gpu_scan(&j, 1, got, &n)) return gpu_failed();
        bool hit = false;
        for (uint32_t k = 0; k < n && k < GPU_FOUND_MAX; k++) hit |= got[k] == nonce;
        say("self-test %d/%d: %s", i + 1, NBLOCKS, hit ? "found the real block's nonce" : "WRONG");
        if (!hit) {
            SHOW(view.blocks = CHECK_BAD);
            show(MOOD_BAD, "The GPU got a wrong answer", "It missed a real block, so the test stopped.");
            return false;
        }
        SHOW(view.blocks_ok = i + 1; view.progress = (float)(i + 1) / NBLOCKS);
        usleep(400000);
    }
    SHOW(view.blocks = CHECK_OK);
    return true;
}

static int order(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }

// Does the GPU report every hit, no more and no less? One step against the CPU, then a batch of four steps,
// the way it mines, against four single steps. The easy limit gives about 128 hits a step, 32 in the batch run.
static bool compare(struct guard *g) {
    static uint32_t got[GPU_FOUND_MAX], want[GPU_FOUND_MAX], n, m;
    uint8_t h[80], hash[32];
    struct job j;
    show(MOOD_BUSY, "Checking the GPU's math", "The processor redoes 8.4 million guesses and compares every result");
    SHOW(view.compare = CHECK_RUNNING; view.progress = 0);
    for (int i = 0; i < 80; i++) h[i] = (uint8_t)(i * 37 + 5);
    job_from_header(&j, h);
    j.base = 0x12800000; j.limit = 0xffff;
    if (!gpu_scan(&j, 1, got, &n)) return gpu_failed();
    m = 0;
    for (uint32_t k = 0; k < GPU_STEP; k++) {
        if (!(k & 0xffff)) {
            SHOW(view.progress = (float)k / GPU_STEP);
            if (must_end(heat(g))) { SHOW(view.compare = CHECK_TODO); return false; }
        }
        header_hash(h, j.base + k, hash);
        if (be32(hash + 28) <= j.limit && m < GPU_FOUND_MAX) want[m++] = j.base + k;
    }
    qsort(got, n < GPU_FOUND_MAX ? n : GPU_FOUND_MAX, 4, order);
    bool same = n == m && !memcmp(got, want, 4 * m);
    say("GPU against CPU: %u and %u hits, %s", n, m, same ? "identical" : "DIFFERENT");
    if (same) {
        uint32_t all = 0, one[GPU_FOUND_MAX];
        j.limit = 0x3fff;
        for (uint32_t i = 0; i < 4; i++) {
            struct job s1 = j;
            s1.base += i * GPU_STEP;
            if (!gpu_scan(&s1, 1, one, &m)) return gpu_failed();
            for (uint32_t k = 0; k < m && all < GPU_FOUND_MAX; k++) want[all++] = one[k];
        }
        if (!gpu_scan(&j, 4, got, &n)) return gpu_failed();
        qsort(got, n < GPU_FOUND_MAX ? n : GPU_FOUND_MAX, 4, order);
        qsort(want, all, 4, order);
        same = n == all && !memcmp(got, want, 4 * all);
        say("batch against single steps: %u and %u hits, %s", n, all, same ? "identical" : "DIFFERENT");
    }
    SHOW(view.compare = same ? CHECK_OK : CHECK_BAD);
    if (!same) show(MOOD_BAD, "The GPU and processor disagree", "The test stopped here. The details are in the log.");
    return same;
}

// Work that never counts, for when there is no pool: an old block with our own time stamp.
static void practice_work(struct work *w) {
    static uint32_t stamp;
    if (!stamp) stamp = (uint32_t)time(NULL);
    stamp++;
    unhex(blocks[NBLOCKS - 1], w->header, 80);
    memcpy(w->header + 68, &stamp, 4);
}

static const char *why_practice(const struct pool_view *p) {
    const enum pool_state s = p->state;
    return p->nobody ? "To play for Bitcoin as well, add your address under Settings"
        : p->no_relay ? "Practice only: the relay needs its address, under Settings > Connection"
        : p->no_name ? "Practice only: the pool wasn't found. Is the PS5 online?"
        : s == POOL_BAD_ADDRESS ? "Practice only: the Bitcoin address isn't valid. Correct it under Settings"
        : s == POOL_REFUSED ? "Practice only: the pool's work wouldn't pay your address"
        : "Practice only until the pool answers: a win wouldn't count right now";
}

// Monero's speed for the screen, once a second.
static void monero_speed(void) {
    static double last;
    static int64_t at;
    const double done = monero_done();
    const int64_t now = now_us();
    const double rate = at ? (done - last) / ((double)(now - at) / 1e6) : 0;
    last = done; at = now;
    double guess, kwh;
    struct monero_view m;
    news_money(&guess, &kwh);
    monero_pool_get(&m);
    SHOW(view.earned = m.credited * guess);
    SHOW(view.monero_hs = rate; view.monero_threads = rate > 0 ? MONERO_THREADS : 0);
}

// Heats and mines until it is asked to stop, or gets too hot. With test.conf's seconds it ends by itself.
static bool mine(struct guard *g) {
    static struct job j;
    struct work w;
    struct pool_view pool;
    uint32_t got[GPU_FOUND_MAX], n;
    uint8_t hash[32];
    uint64_t tried = 0, recent = 0;
    unsigned steps = 1, generation = 0;
    int64_t start = now_us(), shown = start, logged = start, waited = 0;
    double watts = 0;
    int samples = 0, cpu_max = 0, soc_max = 0, told = -1;
    bool ok = true, paused = true, live = false, need_work = true;
    struct settings set;
    settings_get(&set);
    struct watt_dial dial = {0};
    float share = watt_dial(&dial, set.watts, 0, false);
    bool held = false;
    int last_hottest = cpu > soc ? cpu : soc;
    say("heating with %d W, limit %d C, %s", set.watts, limit, seconds ? "for a set time" : "until stopped");
    SHOW(view.percent = (int)(share + 0.5f));
    while (!seconds || now_us() - start < (int64_t)seconds * 1000000) {
        enum heat state = heat(g);
        SHOW(view.running = (int)((now_us() - start) / 1000000));
        if (must_end(state)) { ok = quit; break; }
        if (state == HEAT_WAIT) {
            if (!paused || !waited) say("paused: %s (cpu %d C, soc %d C)", g->cooling ? "cooling down" : "no temperature readings", cpu, soc);
            if (g->cooling) show(MOOD_WAIT, "Cooling down", "It reached %d\u00b0C and goes on below %d\u00b0C", limit, limit - 8);
            else show(MOOD_WAIT, "Paused", "No temperature readings, so the GPU rests");
            paused = true;
            waited++;
            SHOW(view.mhs = 0);
            if (now_us() - shown >= 1000000) { shown = now_us(); monero_speed(); }
            usleep(250000);
            continue;
        }
        if (need_work || pool_generation() != generation) {
            generation = pool_generation();
            live = pool_work(&w);
            if (!live) practice_work(&w);
            job_from_header(&j, w.header);      // starts at nonce 0
            need_work = false;
        }
        pool_get(&pool);
        const int now_playing = live ? pool.height : -10 - (int)pool.state - 10 * pool.nobody - 20 * pool.no_relay - 40 * pool.no_name;
        if (paused || told != now_playing) {
            if (paused && waited) say("running again");
            if (told != now_playing) say(live ? "mining for real: block %d" : "practice only (pool state %d)", live ? pool.height : (int)pool.state);
            if (live) show(MOOD_HOT, "Heating and mining", "Every guess counts");
            else show(MOOD_HOT, "Heating", "%s", why_practice(&pool));
            SHOW(view.live = live);
            paused = false;
            told = now_playing;
        }
        int64_t t = now_us();
        if (!gpu_scan(&j, steps, got, &n)) return gpu_failed();
        t = now_us() - t;
        tried += (uint64_t)steps * GPU_STEP;
        recent += (uint64_t)steps * GPU_STEP;
        for (uint32_t i = 0; i < n && i < GPU_FOUND_MAX; i++) {
            header_hash(w.header, got[i], hash);
            if (be32(hash + 28)) { SHOW(view.wrong++); continue; }
            if (live && pool_ticket(&w, got[i], hash)) SHOW(view.won = true);
            const double d = hash_difficulty(hash);
            SHOW(view.tickets++; if (d > view.best) view.best = d);
        }
        uint32_t before = j.base;
        j.base += steps * GPU_STEP;
        if (j.base < before) need_work = true;      // all 4 billion nonces used
        // Keep each piece of GPU work near 20 ms, so pauses and stops act quickly. Steps stay a power of
        // two and only double when lined up, so the range ends exactly at the wrap and nothing repeats.
        if (t < 10000 && steps < 64 && !(j.base & (2 * steps * GPU_STEP - 1))) steps *= 2;
        else if (t > 40000 && steps > 1) steps /= 2;
        int64_t rest = (int64_t)((float)t * (100 - share) / share);
        if (rest > 0) usleep(rest > 1000000 ? 1000000 : (useconds_t)rest);
        const int64_t now = now_us();
        if (now - shown >= 1000000) {
            watts += power / 1000.0; samples++;
            if (cpu > cpu_max) cpu_max = cpu;
            if (soc > soc_max) soc_max = soc;
            SHOW(view.mhs = (double)recent / (double)(now - shown); view.tried += (double)recent);
            recent = 0;
            shown = now;
            const int chosen = set.watts;
            settings_get(&set);
            const float wanted = watt_dial(&dial, set.watts, (float)power / 1000, held);
            if (set.watts > chosen) share = wanted;                 // more heat at once; the thermostat trims it if needed
            const int hottest = cpu > soc ? cpu : soc;
            share = thermostat(share, EASE_AT, hottest, last_hottest, wanted);
            held = share < wanted - 0.5f;
            last_hottest = hottest;
            const enum held why = held ? HELD_HOT : dial.missing >= WATT_BLIND_AFTER ? HELD_BLIND : share > 99 && dial.smooth < 0.95f * (float)set.watts ? HELD_FULL : HELD_WATTS;
            SHOW(view.percent = (int)(share + 0.5f); view.held = why);
            monero_speed();
        }
        if (now - logged >= 60000000) {
            logged = now;
            say("%.0f MH/s, GPU %.0f%%, cpu %d C, soc %d C, fan %.0f%%, %.1f of %d W; %u tickets, best %.4g; pool state %d, %u accepted, %u turned down",
                (double)tried / (double)(now - start), share, cpu, soc, fan / 10.0, power / 1000.0, set.watts, view.tickets, view.best, pool.state, pool.accepted, pool.rejected);
            struct monero_view m;
            monero_pool_get(&m);
            if (m.mood != MONERO_IS_OFF) say("monero: %.0f H/s, state %d, %u accepted, %u turned down", view.monero_hs, m.mood, m.accepted, m.rejected);
        }
    }
    if (samples) watts /= samples;
    pool_get(&pool);
    SHOW(view.tried += (double)recent; view.mhs = 0; view.percent = 0; view.live = false);
    say("RESULT %d W: %.0f MH/s, %.1f W average, cpu up to %d C, soc up to %d C; so far %.1f GH, %u tickets, %u wrong, best %.4g; pool accepted %u, turned down %u, blocks %u",
        set.watts, (double)tried / (double)(now_us() - start), watts, cpu_max, soc_max, view.tried / 1e9, view.tickets, view.wrong, view.best, pool.accepted, pool.rejected, pool.blocks);
    return ok;
}

// Sends a helper that comes with the app to the ELF loader, as PS5LM does with ps5-exporter.
static bool start_helper(const char *name) {
#ifdef __PROSPERO__
    char buf[16384];
    size_t n;
    bool ok = true;
    FILE *f = fopen(app_file(name), "rb");
    if (!f) { say("%s is missing from the app", name); return false; }
    struct sockaddr_in a = {.sin_len = sizeof a, .sin_family = AF_INET, .sin_port = htons(9021), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int s = socket(AF_INET, SOCK_STREAM, 0);
    ok = s >= 0 && !connect(s, (struct sockaddr *)&a, sizeof a);
    while (ok && (n = fread(buf, 1, sizeof buf, f)) > 0)
        for (size_t at = 0; ok && at < n;) {
            ssize_t w = send(s, buf + at, n - at, 0);
            if (w <= 0) ok = false; else at += (size_t)w;
        }
    if (!ok) say("could not reach the ELF loader (error %d)", errno);
    fclose(f);
    if (s >= 0) close(s);
    return ok;
#else
    (void)name;
    return true;
#endif
}

static void run(void) {
    struct guard g = {.limit = limit};
    show(MOOD_BUSY, "Starting", "Getting temperature readings first");
    say("waiting for the temperature helper");
    for (int i = 0; heat(&g) != HEAT_RUN; i++) {
        if (i == 8 && sock < 0 && !start_helper("payloads/heater-sensor.elf"))
            show(MOOD_WAIT, "Waiting for the temperature helper", "Load elfldr, or start heater-sensor.elf by hand");
        if (i == 1200 || g.off || stop_asked()) {
            if (quit) return;
            say("no safe temperature reading: GPU not used");
            show(MOOD_BAD, "No safe temperature reading", "The GPU was not used. Restart the app to try again.");
            return;
        }
        usleep(250000);
    }
    say("sensor: cpu %d C, soc %d C, %.1f W", cpu, soc, power / 1000.0);
    // Hands the fan's target to the PS5. It takes over from a copy that already runs, and stays after the app closes.
    if (!start_helper("payloads/fan_target.elf")) say("the fan keeps its own target");
    show(MOOD_BUSY, "Starting", "Opening the GPU");
    if (!gpu_open()) { gpu_failed(); gpu_close(); return; }
    say("GPU: %s", gpu_name());
    bool ok = self_test() && compare(&g);
    if (ok) { pool_start(DIR "/address.txt"); news_start(); monero_pool_start(DIR "/monero.txt"); ok = mine(&g); monero_pool_stop(); SHOW(view.monero_threads = 0; view.monero_hs = 0); }
    gpu_close();
    if (ok) show(MOOD_DONE, "All done", "The GPU is idle. You can close the app whenever you like.");
}

void miner_run(void) {
    mkdir(DIR, 0777);
    // The last ten runs stay: heater.log, then heater.1.log (the run before) to heater.9.log.
    for (int i = 9; i > 0; i--) {
        char from[64], to[64];
        if (i > 1) snprintf(from, sizeof from, DIR "/heater.%d.log", i - 1);
        else snprintf(from, sizeof from, DIR "/heater.log");
        snprintf(to, sizeof to, DIR "/heater.%d.log", i);
        rename(from, to);
    }
    logfile = fopen(DIR "/heater.log", "w");
    char date[32] = "";
    const time_t today = time(NULL);
    struct tm tm;
    if (gmtime_r(&today, &tm)) strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S UTC", &tm);
    say("Block Heater " HEATER_VERSION ", %s%s", date, logfile ? "" : " (cannot write " DIR ")");
    read_config();
    read_settings();
    prices_load(DIR "/prices.conf");
    connection_load(DIR);
    int day, hour;
    local_clock(&day, &hour);
    say("local time: day %d of the week, %d h", day, hour);
    metrics_start();
    SHOW(view.limit = limit; view.fan = -1);
    run();
    say("finished, GPU idle");
    SHOW(view.finished = true);
    // Keep the temperatures on the screen while it cools; the helper ends when the app is closed.
    for (struct guard g = {.limit = limit};;) { heat(&g); usleep(500000); }
}
