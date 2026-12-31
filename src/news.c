// Reads the headlines every 10 minutes: connects, takes the text until the other side closes. One line each: source, tab, headline.
#include "news.h"
#include "pool.h"
#include "view.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct headline list[NEWS_MOST];
static int count;
static unsigned latest;
static double per_guess, per_kwh;
void news_money(double *guess, double *kwh) { pthread_mutex_lock(&lock); *guess = per_guess; *kwh = per_kwh; pthread_mutex_unlock(&lock); }

int news_get(struct headline out[NEWS_MOST], unsigned *version) {
    int n = -1;
    pthread_mutex_lock(&lock);
    if (*version != latest) { memcpy(out, list, sizeof list); n = count; *version = latest; }
    pthread_mutex_unlock(&lock);
    return n;
}

static int fetch(void) {        // how many headlines, -1 without an answer
    static char b[16384];
    static struct headline fresh[NEWS_MOST];
    struct sockaddr_in a;
    if (!pool_relay(&a)) return -1;
    a.sin_port = htons(NEWS_PORT);
#ifndef __PROSPERO__
    if (getenv("NEWS_PORT")) a.sin_port = htons((uint16_t)atoi(getenv("NEWS_PORT")));
#endif
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    struct timeval limit = {.tv_sec = 5};
    if (s < 0) return -1;
    if (connect(s, (struct sockaddr *)&a, sizeof a)) { close(s); return -1; }
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    size_t have = 0;
    ssize_t n;
    while (have < sizeof b - 1 && (n = recv(s, b + have, sizeof b - 1 - have, 0)) > 0) have += (size_t)n;
    close(s);
    b[have] = 0;
    int got = 0;
    memset(fresh, 0, sizeof fresh);
    for (char *line = b, *end; got < NEWS_MOST && (end = strchr(line, '\n')); line = end + 1) {     // a cut-off last line does not count
        *end = 0;
        double billion, kwh;        // "#money <dollars for a billion Monero guesses> <dollars for a kWh>"; 0 when the server does not know
        if (sscanf(line, "#money %lf %lf", &billion, &kwh) == 2) {
            pthread_mutex_lock(&lock);
            if (billion > 0 && billion < 1000) per_guess = billion / 1e9;
            if (kwh > 0 && kwh < 10) per_kwh = kwh;
            pthread_mutex_unlock(&lock);
            continue;
        }
        char *tab = strchr(line, '\t');
        if (!tab || !tab[1]) continue;
        *tab = 0;
        if (strlen(line) >= sizeof fresh[got].source || strlen(tab + 1) >= sizeof fresh[got].text) continue;
        strcpy(fresh[got].source, line);
        strcpy(fresh[got++].text, tab + 1);
    }
    pthread_mutex_lock(&lock);
    if (got != count || memcmp(fresh, list, sizeof list)) { memcpy(list, fresh, sizeof list); count = got; latest++; }
    pthread_mutex_unlock(&lock);
    return got;
}

static void *run(void *unused) {
    (void)unused;
    for (int told = -2;;) {
        const int n = fetch();
        if ((n > 0) != (told > 0) || told == -2) heater_log(n > 0 ? "news: %d headlines" : "news: none (%d), the ticker stays away", told = n);
        sleep(n > 0 ? 600 : 60);
    }
    return NULL;
}

void news_start(void) {
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1u << 20);
    if (pthread_create(&t, &attr, run, NULL)) heater_log("news: no thread"); else pthread_detach(t);
    pthread_attr_destroy(&attr);
}
