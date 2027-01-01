// heater-sensor.elf: sends temperatures to the Block Heater app once a second. Apps can't read them, payloads can.
// Listens on 127.0.0.1:9377 for the app. Ends by itself when the app goes, or when it has not come within 5 minutes.
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __PROSPERO__
#include <ps5/klog.h>
#include <sys/syscall.h>
int sceKernelGetCpuTemperature(int *);
int sceKernelGetSocSensorTemperature(int, int *);
int sceKernelGetSocPowerConsumption(uint32_t *);
int sceKernelGetCurrentFanDuty(uint16_t *duty, uint64_t *chassis);     // duty is 0 to 1024 (drakmor/fan_target)
#else
#define klog_printf printf
// A console that warms up by a degree a second to 68 C, or past every limit with HOT set.
#include <stdlib.h>
static int tick;
static int sceKernelGetCpuTemperature(int *t) { *t = 50; return 0; }
// Sensor 12 is the hottest, the others up to 15 degrees cooler.
static int sceKernelGetSocSensorTemperature(int i, int *t) { *t = (getenv("HOT") ? 72 : 55) + (i ? tick : tick++); if (*t > 68 && !getenv("HOT")) *t = 68; *t -= (i * 7 + 12) % 16; return 0; }
static int sceKernelGetSocPowerConsumption(uint32_t *p) { for (int i = 0; i < 28; i++) p[i] = 0; p[0] = (uint32_t)(40000 + 900 * (tick % 30)); p[3] = 4000; p[25] = 50000; return 0; }
static int sceKernelGetCurrentFanDuty(uint16_t *d, uint64_t *c) { *d = getenv("FAN") ? (uint16_t)atoi(getenv("FAN")) : 190; *c = 0; return 0; }
#endif

// Each call gets a large buffer of its own: they may write more than one number, which on the stack
// overwrote the network address. "wrote" is the last changed byte. 0 means "could not read"; the app then pauses.
static struct { union { int v; uint32_t u; unsigned char b[1024]; } d; } buf[5];
static int wrote(int i) { int n = 1024; while (n > 0 && buf[i].d.b[n - 1] == 0xa5) n--; return n; }
enum { SENSORS = 16 };      // spread over the chip; Sony doesn't say where each one is
// The hottest of the numbered sensors, which one that is, and their average in tenths. Leaves out any that can't be read.
static int read_soc(int *id, int *average, int tell) {
    int hottest = 0, sum = 0, n = 0;
    *id = -1;
    for (int i = 0; i < SENSORS; i++) {
        memset(&buf[1], 0xa5, sizeof buf[1]);
        const int rc = sceKernelGetSocSensorTemperature(i, &buf[1].d.v), t = buf[1].d.v;
        if (tell) klog_printf("[Heater] sensor: soc %d: %d (result %x, wrote %d)\n", i, t, rc, wrote(1));
        if (rc || t < 5 || t > 130) continue;
        if (t > hottest) { hottest = t; *id = i; }
        sum += t; n++;
    }
    *average = n ? (sum * 10 + n / 2) / n : 0;
    return hottest;
}
static void read_all(int *cpu, int *soc, int *power, int *fan, int *average, int *id, int tell) {
    memset(buf, 0xa5, sizeof buf);
    int a = sceKernelGetCpuTemperature(&buf[0].d.v), c = sceKernelGetSocPowerConsumption(&buf[2].d.u);
    // In thousandths, -1 when it can't be read; nothing depends on it.
    const int f = sceKernelGetCurrentFanDuty((uint16_t *)(void *)buf[3].d.b, (uint64_t *)(void *)buf[4].d.b), duty = *(const uint16_t *)(const void *)buf[3].d.b;
    *fan = f || duty > 1024 ? -1 : duty * 1000 / 1024;
    if (tell) klog_printf("[Heater] sensor: fan %d of 1024 (result %x, wrote %d and %d)\n", duty, f, wrote(3), wrote(4));
    *cpu = a ? 0 : buf[0].d.v;
    *soc = read_soc(id, average, tell);
    // Two supplies, each as mW, mV, mA (0-2 and 3-5). Number 25 is the CPU temperature in thousandths of a degree, not power.
    const int *raw = (const int *)(const void *)buf[2].d.b;
    *power = c ? 0 : raw[0] + raw[3];
    static int calls;
    if (!c && calls++ % 10 == 0) klog_printf("[Heater] sensor: supplies %d mW (%d mV, %d mA) and %d mW (%d mV, %d mA)\n", raw[0], raw[1], raw[2], raw[3], raw[4], raw[5]);
    if (tell) klog_printf("[Heater] sensor: cpu %d (result %x, wrote %d), hottest soc %d (sensor %d), power %d (result %x, wrote %d)\n",
                          *cpu, a, wrote(0), *soc, *id, *power, c, wrote(2));
    if (tell) for (int i = 0; i < 28; i += 7) {
        const int *v = (const int *)(const void *)buf[2].d.b + i;
        klog_printf("[Heater] sensor: power data %d-%d: %d %d %d %d %d %d %d\n", i, i + 6, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
    }
}

int main(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(9377), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
#ifdef __PROSPERO__
    a.sin_len = sizeof a;       // the PS5 wants this filled in
#endif
#ifdef __PROSPERO__
    syscall(SYS_thr_set_name, -1, "heater-sensor.elf");
#endif
    signal(SIGPIPE, SIG_IGN);
    int c0, s0, p0, f0, a0, i0;
    read_all(&c0, &s0, &p0, &f0, &a0, &i0, 1);
    // An older helper still waiting for the app ends once someone connects and leaves.
    int old = socket(AF_INET, SOCK_STREAM, 0);
    if (old >= 0 && !connect(old, (struct sockaddr *)&a, sizeof a)) { close(old); klog_printf("[Heater] sensor: replaced an older helper\n"); sleep(1); }
    else if (old >= 0) { klog_printf("[Heater] sensor: no older helper (error %d)\n", errno); close(old); }
    if (s >= 0) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    const char *step = s < 0 ? "socket" : bind(s, (struct sockaddr *)&a, sizeof a) ? "bind" : listen(s, 1) ? "listen" : NULL;
    if (step) { klog_printf("[Heater] sensor: %s failed (error %d)\n", step, errno); return 1; }
    klog_printf("[Heater] sensor: started\n");
    struct pollfd wait = {.fd = s, .events = POLLIN};
    int app = poll(&wait, 1, 300000) == 1 ? accept(s, NULL, NULL) : -1;
    close(s);
    if (app < 0) { klog_printf("[Heater] sensor: the app did not come, ending\n"); return 1; }
    klog_printf("[Heater] sensor: the app is connected\n");
    for (;;) {
        int cpu, soc, power, fan, average, id;
        char line[64];
        read_all(&cpu, &soc, &power, &fan, &average, &id, 0);
        int n = snprintf(line, sizeof line, "H1 %d %d %d %d %d %d\n", cpu, soc, power, fan, average, id);
        if (send(app, line, (size_t)n, 0) != n) break;
        sleep(1);
    }
    klog_printf("[Heater] sensor: the app is gone, ending\n");
    close(app);
    return 0;
}
