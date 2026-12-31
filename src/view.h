// What the screen shows. Written by miner.c, read by screen.cpp.
#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HEATER_VERSION "2.0.1"
#define METRICS_PORT 9378
enum mood { MOOD_BUSY, MOOD_HOT, MOOD_WAIT, MOOD_DONE, MOOD_BAD };
enum check { CHECK_TODO, CHECK_RUNNING, CHECK_OK, CHECK_BAD };
// What the d-pad and the menu change: how much heat, and how strongly the fan blows. The fan's speed is never set directly:
// a stronger level makes the PS5 speed it up at a lower temperature.
struct settings { int power, fan, monero, rat; };    // percent of the GPU; level 1 to FAN_LEVELS; 1 when Monero may use the processor; 1 for the rat
#define POWER_MIN 10
#define POWER_STEP 5
#define FAN_LEVELS 6
#define FAN_DEGREES(level) (90 - 5 * (level))       // 85 C down to 60 C
#define EASE_AT 90              // the thermostat holds back here; the fixed safety stops are 92 and 95 C
// The chip's power is measured; at the wall come the memory, SSD and the rest (about 30 W) and the power supply's losses. Not measured yet.
#define WALL_WATTS(chip) (((chip) + 30) / 0.87)
struct view {
    enum mood mood;
    char title[64], detail[160];
    float progress;                 // of what is running now, 0 to 1
    int running;                    // seconds of heating
    bool live, won;                 // live: guesses count, the pool gave the work
    bool reading, finished;
    int cpu, soc, limit;            // cpu: sceKernelGetCpuTemperature; soc: the hottest of the numbered chip sensors
    int soc_id;                     // which one that is
    float soc_average;              // of all the numbered ones
    float watts, fan;               // fan 0 to 1, below 0 unknown
    enum check blocks, compare;
    int blocks_ok;
    int percent;                    // what the GPU does now: the chosen power, or less when the thermostat holds back
    struct settings set;
    double mhs, tried, best, joules;
    unsigned tickets, wrong;
    int monero_threads;             // Monero on the processor: how many threads, and guesses a second
    double monero_hs;
    double cost, earned;            // dollars since the app started, both estimates: electricity at the wall, and the Monero tickets
};
void settings_get(struct settings *out);
void settings_set(struct settings s, bool save);
void settings_change(const int to[4]);         // power, fan, monero, rat; below 0 stays as it is. Saved at once
void view_get(struct view *out);
void miner_run(void);               // never returns
void metrics_start(void);           // http://<PS5>:METRICS_PORT/metrics and /settings
void heater_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void miner_stop(void);              // the GPU is idle once view.finished is set
const char *app_file(const char *name);     // a file that came with the app; from ui code
// The electricity price now, told by the home server every minute (POST /rate). False when it has not been heard for 5 minutes.
struct rate { double cents; int level; char until[16]; };       // level 1 off-peak, 2 mid-peak, 3 on-peak; until "7 PM"
bool rate_get(struct rate *out);
#ifdef __cplusplus
}
#endif
