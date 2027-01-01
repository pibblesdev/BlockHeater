// PC test: the fan dial on a made-up chip and a copy of how the PS5's fan control behaved on 2027-01-01 (about 2.4% per degree at once, plus a slow climb).
// gcc -std=gnu11 -O2 -Wall -Wextra -Werror test/fan.c src/btc.c -lm -o build/fan && build/fan
#include "../src/btc.h"
#include "../src/view.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    int bad = 0; srand(1);
    for (int room = 0; room <= 30; room += 15) for (int watts = 50; watts <= 150; watts += 25) {
        double before = 0;
        for (int level = 1; level <= FAN_LEVELS; level++) {
            struct fan_dial d = {0};
            double temp = 50, seen = 50, slow = 0, fan = 18.5, sum = 0, most = 0, hot = 0; int aim = 80, n = 0;
            for (int s = 0; s < 900; s++) {
                const double still = 40 + 0.28 * watts + room, cooled = 20 + room + (still - 20 - room) * (1 - 0.0055 * (fan - 18.5));
                temp += (cooled - temp) / 15;
                const int cpu = (int)lround(temp + (rand() % 9 - 4));
                seen += (cpu - seen) / 4;
                slow = fmax(0, fmin(81.5, slow + 0.04 * (seen - aim)));
                fan = fmax(18.5, fmin(100, 18.5 + slow + 2.4 * (seen - aim)));
                if (s % 2 == 0) aim = fan_dial(&d, FAN_PERCENT(level), cpu, (float)fan);
                if (s >= 300) { sum += fan; n++; if (fan > most) most = fan; hot += temp; }
            }
            const double mean = sum / n, want = FAN_PERCENT(level) ? FAN_PERCENT(level) : 18.5;
            hot /= n;
            // Near the asked speed; when the chip sits at 76 C or more it may be faster, never slower.
            const int ok = mean > want - 5 && (hot > 75 || mean < want + 5) && mean >= before - 1 && hot < 85;
            printf("%s room +%d, %d W, %s: fan %.1f%% (most %.1f), chip %.1f C\n", ok ? "PASS" : "FAIL", room, watts, FAN_NAME(level), mean, most, hot);
            bad += !ok; before = mean;
        }
    }
    struct fan_dial d = {0};
    const int blind = fan_dial(&d, 50, 60, -1);
    printf("%s no fan reading: aims for %d C\n", blind == FAN_AIM_MOST ? "PASS" : "FAIL", blind); bad += blind != FAN_AIM_MOST;
    return bad != 0;
}
