// PC test: the thermostat on a made-up chip (part of the heat shows in seconds, the rest over minutes; the fan helps above its own target).
#include "../src/btc.h"
#include <math.h>
#include <stdio.h>
int main(void) {
    int bad = 0;
    for (int target = 65; target <= 90; target += 5) for (int fan_at = 60; fan_at <= 85; fan_at += 25) {
        double quick = 0, slow = 0, fan = 0.185, worst = 0, sum = 0, early = 0, low = 200, high = 0;
        float share = 100; int before = 46, pauses = 0;
        struct guard g = {.limit = 92};
        for (int s = 0; s < 1200; s++) {
            const double temp = 44 + quick + slow; const int now = (int)lround(temp);
            const enum heat h = guard_check(&g, 0, now, now - 10);
            pauses += h != HEAT_RUN;
            share = thermostat(share, target, now, before, 100); before = now;
            early += now < target - 8 && share < 100;
            fan += ((temp > fan_at ? 0.185 + (temp - fan_at) * 0.08 : 0.185) - fan) * 0.05; if (fan > 1) fan = 1;
            const double heat = h == HEAT_RUN ? share / 100 : 0, cooling = 1 + 1.2 * (fan - 0.185);
            quick += (26 * heat - quick) / 6; slow += (22 * heat / cooling - slow) / 90;
            if (temp > worst) worst = temp;
            if (s >= 600) { sum += share; if (temp < low) low = temp; if (temp > high) high = temp; }
        }
        const int ok = early < 3 && !pauses && !g.off && high <= target + 2 && high - low <= 3 && worst <= target + 6;
        printf("%s target %d, fan %d: settles at %.1f-%.1f C with %.0f%% power, peak %.1f, %d pauses\n", ok ? "PASS" : "FAIL", target, fan_at, low, high, sum / 600, worst, pauses);
        bad += !ok;
    }
    return bad != 0;
}
