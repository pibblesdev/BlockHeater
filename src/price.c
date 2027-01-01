#include "price.h"
#include "news.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#ifdef __PROSPERO__
int sceKernelConvertUtcToLocaltime(time_t utc, time_t *local, struct timezone *zone, int *dst_seconds);
#endif

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
// Only a place to start from: it counts once somebody chooses a plan.
static struct prices now = {PRICE_NONE, {100, 150, 200}, {"111111122222222233333111", "111111111111111111111111"}};
static char where[140];

static bool good(const struct prices *p) {
    if (p->plan < PRICE_NONE || p->plan > PRICE_HOURS) return false;
    for (int i = 0; i < 3; i++) if (p->tenths[i] < 0 || p->tenths[i] > PRICE_MOST) return false;
    for (int i = 0; i < 2; i++) if (p->week[i][24] || strspn(p->week[i], "123") != 24) return false;
    return true;
}
void prices_get(struct prices *out) { pthread_mutex_lock(&lock); *out = now; pthread_mutex_unlock(&lock); }
bool prices_set(const struct prices *p, bool save) {
    if (!good(p)) return false;
    pthread_mutex_lock(&lock);
    now = *p;
    pthread_mutex_unlock(&lock);
    if (!save) return true;
    char fresh[150];
    snprintf(fresh, sizeof fresh, "%s.new", where);
    FILE *f = *where ? fopen(fresh, "w") : NULL;
    bool ok = f && fprintf(f, "plan=%d\ntenths=%d %d %d\nweekdays=%s\nweekend=%s\n", p->plan, p->tenths[0], p->tenths[1], p->tenths[2], p->week[0], p->week[1]) > 0;
    if (f) { fflush(f); fsync(fileno(f)); ok = !fclose(f) && ok; }
    if (ok) ok = !rename(fresh, where);         // whole or not at all
    heater_log("electricity price: %s%s", p->plan == PRICE_NONE ? "none" : p->plan == PRICE_ONE ? "one" : "by the hour", ok ? "" : " (NOT saved)");
    return ok;
}
void prices_load(const char *file) {
    struct prices p;
    char line[80];
    prices_get(&p);
    snprintf(where, sizeof where, "%s", file);
    FILE *f = fopen(file, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "plan=%d", &p.plan) != 1 && sscanf(line, "tenths=%d %d %d", &p.tenths[0], &p.tenths[1], &p.tenths[2]) != 3 && sscanf(line, "weekdays=%24s", p.week[0]) != 1) sscanf(line, "weekend=%24s", p.week[1]);
    fclose(f);
    if (good(&p)) prices_set(&p, false); else heater_log("prices.conf is damaged: no price");
}

static int level_at(const struct prices *p, int weekday, int hour) { return p->week[weekday == 0 || weekday == 6][hour] - '0'; }
bool prices_at(const struct prices *p, int weekday, int hour, struct rate *out) {
    memset(out, 0, sizeof *out);
    if (p->plan == PRICE_NONE) return false;
    if (p->plan == PRICE_ONE) { out->cents = p->tenths[0] / 10.0; return p->tenths[0] > 0; }
    out->level = level_at(p, weekday, hour);
    out->cents = p->tenths[out->level - 1] / 10.0;
    static const char *const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    for (int h = 1; h <= 7 * 24; h++) {
        const int at = (hour + h) % 24, day = (weekday + (hour + h) / 24) % 7;
        if (level_at(p, day, at) == out->level) continue;
        snprintf(out->until, sizeof out->until, "%s%s%d %s", h > 24 ? days[day] : "", h > 24 ? " " : "", at % 12 ? at % 12 : 12, at < 12 ? "AM" : "PM");
        break;
    }
    return p->tenths[0] || p->tenths[1] || p->tenths[2];
}
void local_clock(int *weekday, int *hour) {
    time_t t = time(NULL);
    struct tm tm = {0};
#ifdef __PROSPERO__
    time_t local = t;
    struct timezone zone;
    int dst;
    if (!sceKernelConvertUtcToLocaltime(t, &local, &zone, &dst)) t = local;
    gmtime_r(&t, &tm);
#else
    localtime_r(&t, &tm);
#endif
    *weekday = tm.tm_wday;
    *hour = tm.tm_hour;
}
static bool own(struct rate *out) {
    struct prices p;
    int day, hour;
    prices_get(&p);
    local_clock(&day, &hour);
    return prices_at(&p, day, hour, out);
}
bool price_now(struct rate *out) { return own(out) || rate_get(out); }
bool price_kwh(double *dollars) {
    struct rate r;
    double guess;
    if (own(&r)) { *dollars = r.cents / 100; return true; }
    news_money(&guess, dollars);
    return *dollars > 0;
}
