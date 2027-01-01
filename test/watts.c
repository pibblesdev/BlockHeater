// PC test: the watt dial on a made-up chip, with noisy readings that lag, a changing load from Monero, a hot room and a broken reading.
// gcc -std=gnu11 -O2 -Wall -Wextra -Werror test/watts.c src/btc.c -lm -o build/watts && build/watts
#include "../src/btc.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static int bad;
static void result(int ok, const char *what, double a, double b) { printf("%s %s: %.1f, %.1f\n", ok ? "PASS" : "FAIL", what, a, b); bad += !ok; }
int main(void) {
    srand(1);
    for (int monero = 0; monero < 2; monero++) for (double slope = 1.0; slope < 1.7; slope += 0.3) for (int target = 60; target <= 120; target += 20) {
        struct watt_dial d = {0};
        double w = 40, sum = 0, most = 0; float share = watt_dial(&d, target, 0, false);
        for (int s = 0; s < 600; s++) {
            const double base = s >= 300 ? (monero ? 22 : 38) : (monero ? 38 : 22);     // Monero switches halfway
            w += (base + slope * share - w) * 0.6;
            share = watt_dial(&d, target, (float)(w + (rand() % 61 - 30) / 10.0), false);
            if ((s >= 60 && s < 300) || s >= 360) { sum += w; if (fabs(w - target) > most) most = fabs(w - target); }
        }
        char name[80]; snprintf(name, sizeof name, "%d W, %.1f W per percent, Monero %s (average, furthest off)", target, slope, monero ? "on then off" : "off then on");
        const double lowest = 38 + slope * 10;
        if (target < lowest + 2) continue;
        result(fabs(sum / 480 - target) < 0.02 * target && most <= 0.05 * target, name, sum / 480, most);
    }
    {   // A new target counts at once, and does not shoot past it.
        struct watt_dial d = {0}; double w = 40, top = 0; float share = watt_dial(&d, 60, 0, false); int there = -1;
        for (int s = 0; s < 200; s++) {
            w += (38 + 1.3 * share - w) * 0.6;
            const int target = s < 100 ? 60 : 120;
            share = watt_dial(&d, target, (float)w, false);
            if (s > 100) { if (w > top) top = w; if (there < 0 && w > 114) there = s - 100; }
        }
        result(there > 0 && there <= 10 && top <= 126, "60 to 120 W (seconds, highest)", there, top);
    }
    {   // Readings stop, then return.
        struct watt_dial d = {0}; double w = 40; float share = watt_dial(&d, 120, 0, false), blip = 0, blind = 0, before = 0;
        for (int s = 0; s < 200; s++) {
            w += (38 + 1.3 * share - w) * 0.6;
            if (s == 99) before = share;
            share = watt_dial(&d, 120, s == 50 || (s >= 100 && s < 140) ? 0 : (float)w, false);
            if (s == 50) blip = share;
            if (s == 139) blind = share;
        }
        result(fabsf(blip - before) < 2, "one bad reading changes nothing (share then, later)", blip, before);
        result(blind == WATT_BLIND_SHARE, "no readings (share)", blind, WATT_BLIND_SHARE);
        result(fabs(w - 120) < 6, "readings are back (watts)", w, 120);
    }
    {   // Hot room: the thermostat wins, and nothing overshoots once it has cooled down.
        struct watt_dial d = {0}; struct guard g = {.limit = 92};
        double w = 40, quick = 0, slow = 0, hottest = 0, top = 0; float share = watt_dial(&d, 150, 0, false); int before = 46, stops = 0, held_for = 0; bool held = false;
        for (int s = 0; s < 2400; s++) {
            const double room = s < 1200 ? 50 : 30; w += (38 + 1.3 * share - w) * 0.6;
            quick += (w * 0.2 - quick) / 6; slow += (w * 0.13 - slow) / 90;
            const double temp = room + quick + slow; const int now = (int)lround(temp);
            stops += guard_check(&g, 0, now, now - 5) != HEAT_RUN;
            const int target = s < 1200 ? 150 : 100;
            const float wanted = watt_dial(&d, target, (float)w, held);
            share = thermostat(share, 90, now, before, wanted); held = share < wanted - 0.5f; before = now; held_for += held;
            if (temp > hottest) hottest = temp;
            if (s > 1260 && w > top) top = w;
        }
        result(!stops && held_for > 100 && hottest <= 92, "hot room (hottest, seconds held back)", hottest, held_for);
        result(top <= 105 && fabs(w - 100) < 5, "cool again at 100 W (highest, last)", top, w);
    }
    return bad != 0;
}
