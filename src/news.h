// Headlines for the ticker, from the news file on the home server. Without one the ticker stays away.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#define NEWS_PORT 3334
struct headline { char source[24], text[200]; };
#define NEWS_MOST 32
void news_start(void);                                  // after pool_start(): it asks the same computer
void news_money(double *dollars_per_guess, double *dollars_per_kwh);     // for Monero and for electricity, from the same file; 0 unknown
int news_get(struct headline out[NEWS_MOST], unsigned *version);     // how many; does nothing and returns -1 if version is still the latest
#ifdef __cplusplus
}
#endif
