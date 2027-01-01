// What electricity costs, entered in the app. Without that the home server may tell (POST /rate, and the news file); without either there is no estimate.
#pragma once
#include "view.h"
#ifdef __cplusplus
extern "C" {
#endif
enum price_plan { PRICE_NONE, PRICE_ONE, PRICE_HOURS };
// tenths of a cent a kWh: [0] is the only price, or the cheap one. week: for each hour '1' cheap, '2' in between, '3' dear; [0] Monday to Friday, [1] the weekend.
struct prices { int plan, tenths[3]; char week[2][25]; };
#define PRICE_MOST 999
void prices_load(const char *file);
void prices_get(struct prices *out);
bool prices_set(const struct prices *p, bool save);         // false: not saved
bool prices_at(const struct prices *p, int weekday, int hour, struct rate *out);        // Sunday is 0. False: no price
void local_clock(int *weekday, int *hour);                  // as the PS5 is set
bool price_now(struct rate *out);                           // for the screen: the app's own, or else the server's
bool price_kwh(double *dollars);                            // for the estimate, in the same order
#ifdef __cplusplus
}
#endif
