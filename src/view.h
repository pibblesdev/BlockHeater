// What the screen shows. Written by miner.c, read by screen.cpp.
#pragma once
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HEATER_VERSION "2.2.0"
#define METRICS_PORT 9378
enum mood { MOOD_BUSY, MOOD_HOT, MOOD_WAIT, MOOD_DONE, MOOD_BAD };
enum held { HELD_WATTS, HELD_FULL, HELD_HOT, HELD_BLIND };      // the watts asked for; all it can do; the thermostat; no watt reading
enum check { CHECK_TODO, CHECK_RUNNING, CHECK_OK, CHECK_BAD };
// What the d-pad and the menu change: how much heat, and how eager the fan is. The PS5 always runs the fan itself:
// fan_dial in btc.c only moves the temperature it aims for, until the fan turns about as fast as FAN_PERCENT.
struct settings { int watts, fan, monero, rat, news; };      // what the main chip may use; 1 to FAN_LEVELS; 1 when Monero may use the processor; 1 for the rat; 1 for the headlines
#define SETTINGS 5
#define WATTS_MIN 50
#define WATTS_MAX 150
#define WATTS_STEP 10
#define FAN_LEVELS 4
#define FAN_PERCENT(level) ((level) == 1 ? 0 : (level) == 2 ? 27 : (level) == 3 ? 36 : 50)     // 0: the PS5's minimum, 18.5
// Saved in settings.conf to remember the level. The fan helper holds these degrees when the app is not there to steer.
#define FAN_DEGREES(level) ((level) == 1 ? 80 : (level) == 2 ? 75 : (level) == 3 ? 70 : 62)
#define FAN_NAME(level) ((level) == 1 ? "Lackadaisical" : (level) == 2 ? "Vaguely engaged" : (level) == 3 ? "Worrywart" : "Leslie Knope")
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
    int percent;                    // how much of the time the GPU works now
    enum held held;                 // what decides that
    struct settings set;
    double mhs, tried, best, joules;
    unsigned tickets, wrong;
    int monero_threads;             // Monero on the processor: how many threads, and guesses a second
    double monero_hs;
    bool first;                     // never opened before: there were no settings
    bool priced;                    // the price of electricity is known
    double cost, earned;            // dollars since the app started, both estimates: electricity at the wall, and the Monero tickets
};
void settings_get(struct settings *out);
void settings_set(struct settings s, bool save);
void settings_change(const int to[SETTINGS]);  // watts, fan, monero, rat, news; below 0 stays as it is. Saved at once
void view_get(struct view *out);
void miner_run(void);               // never returns
void metrics_start(void);           // http://<PS5>:METRICS_PORT/metrics and /settings
void heater_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void miner_stop(void);              // the GPU is idle once view.finished is set
const char *app_file(const char *name);     // a file that came with the app; from ui code
// The electricity price now, told by the home server every minute (POST /rate). False when it has not been heard for 5 minutes.
struct rate { double cents; int level; char until[16]; };       // level 1 off-peak, 2 mid-peak, 3 on-peak, 0 always the same; until "7 PM", or empty
bool rate_get(struct rate *out);
#ifdef __cplusplus
}
#endif
