// The guessing itself. The threads run at the lowest priority, so the GPU's work, the screen and the heat checks go first.
#include "monero.h"
#include "view.h"
#include "randomx.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>
#include <pthread.h>
#include <unistd.h>
#ifdef __PROSPERO__
extern "C" { void *scePthreadSelf(void); int scePthreadSetprio(void *, int); int scePthreadGetprio(void *, int *); }
#else
#include <sys/resource.h>
#endif
static std::atomic<int> state{ MONERO_OFF }, wanted{ 0 };
static std::atomic<bool> stop{ false };
static std::atomic<int64_t> allowed_until{ 0 };
static randomx_cache *cache;
static randomx_dataset *set;
static randomx_flags full;
static pthread_t manager;
static bool started;
struct alignas(64) worker { pthread_t th; randomx_vm *vm; std::atomic<uint64_t> done; uint32_t nonce; int id; };
static worker workers[MONERO_MOST];
static unsigned char seed[32];
static pthread_mutex_t job_lock = PTHREAD_MUTEX_INITIALIZER;
static monero_job job;
static std::atomic<unsigned> job_number{ 1 };
static void (*found)(const monero_job *, const uint8_t *);

static int64_t now_ms() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t) t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static bool allowed() { return now_ms() < allowed_until; }
static int step_back() {            // the lowest priority; returns what it became
#ifdef __PROSPERO__
    int p = -1;
    const int rc = scePthreadSetprio(scePthreadSelf(), 767);        // 256 first, 700 normal, 767 last
    scePthreadGetprio(scePthreadSelf(), &p);
    return rc ? -1 : p;
#else
    return setpriority(PRIO_PROCESS, 0, 19);
#endif
}
static bool begin(pthread_t *th, void *(*f)(void *), void *arg) {
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 2u << 20);
    const bool ok = !pthread_create(th, &a, f, arg);
    pthread_attr_destroy(&a);
    return ok;
}

// Three answers are published for one key. A slow and simple machine has to give those; then it says what the pool's key must give,
// and the fast machine has to agree.
static const char *const questions[] = { "This is a test", "Lorem ipsum dolor sit amet", "sed do eiusmod tempor incididunt ut labore et dolore magna aliqua" };
static unsigned char expected[3][32];
static void ask(randomx_vm *vm, unsigned char out[3][32]) { for (int i = 0; i < 3; i++) randomx_calculate_hash(vm, questions[i], std::strlen(questions[i]), out[i]); }
static bool published(randomx_vm *vm) {
    static const char *const right[] = { "639183aae1bf4c9a35884cb46b09cad9175f04efd7684e7262a0ac1c2f0b4e3f",
        "300a0adb47603dedb42228ccb2b211104f4da45af709cd7547cd049e9489c969", "c36d4ed4191e617309867ed66a443be4075014e2b061bcdaf9ce7b721d2b77a8" };
    unsigned char got[3][32];
    ask(vm, got);
    for (int i = 0; i < 3; i++) {
        char hex[65];
        for (int k = 0; k < 32; k++) std::snprintf(hex + 2 * k, 3, "%02x", got[i][k]);
        if (std::strcmp(hex, right[i])) return false;
    }
    return true;
}
static bool as_expected(randomx_vm *vm) { unsigned char got[3][32]; ask(vm, got); return !std::memcmp(got, expected, sizeof got); }

static void *work(void *p) {
    worker & w = *static_cast<worker *>(p);
    const int priority = step_back();
    if (!w.id) heater_log("monero: threads run at priority %d", priority);
    monero_job fresh = {}, running = {};        // running: what the machine is busy with; its answer comes with the next question
    unsigned seen = 0;
    unsigned char h[32];
    bool going = false;
    while (!stop) {
        if (w.id >= wanted || !allowed()) { going = false; usleep(20000); continue; }
        if (seen != job_number) { pthread_mutex_lock(&job_lock); fresh = job; seen = job_number; pthread_mutex_unlock(&job_lock); }
        if (!fresh.len) { going = false; usleep(20000); continue; }
        const uint32_t n = (uint32_t) w.id << 24 | (w.nonce++ & 0xffffff);      // every thread its own range, never started over
        std::memcpy(fresh.blob + MONERO_NONCE, &n, 4);
        if (!going) { randomx_calculate_hash_first(w.vm, fresh.blob, fresh.len); running = fresh; going = true; continue; }
        randomx_calculate_hash_next(w.vm, fresh.blob, fresh.len, h);
        uint64_t value;
        std::memcpy(&value, h + 24, 8);
        if (value < running.target && found) found(&running, h);
        running = fresh;
        const uint64_t done = w.done.load(std::memory_order_relaxed) + 1;
        w.done.store(done, std::memory_order_relaxed);
        if (done % 32 == 0) usleep(100);        // lets others in even if the priority did not take
    }
    return nullptr;
}

struct part { pthread_t th; unsigned long from, count; };
static void *fill(void *p) {        // in small pieces, so that it can wait and stop
    const part & j = *static_cast<part *>(p);
    step_back();
    for (unsigned long at = 0; at < j.count && !stop;) {
        if (!allowed()) { usleep(20000); continue; }
        const unsigned long n = j.count - at < 8192 ? j.count - at : 8192;
        randomx_init_dataset(set, cache, j.from + at, n);
        at += n;
    }
    return nullptr;
}

static const char *prepare() {      // what went wrong, or null
    const randomx_flags flags = (randomx_flags) (randomx_get_flags() | RANDOMX_FLAG_LARGE_PAGES);
    full = (randomx_flags) (flags | RANDOMX_FLAG_FULL_MEM);
    if (!(cache = randomx_alloc_cache(flags))) return "no memory for the small table";
    randomx_init_cache(cache, "test key 000", 12);
    randomx_vm *slow = randomx_create_vm(RANDOMX_FLAG_DEFAULT, cache, nullptr);
    if (!slow) return "no memory for the slow machine";
    const bool right = published(slow);
    if (right) { randomx_init_cache(cache, seed, sizeof seed); randomx_vm_set_cache(slow, cache); ask(slow, expected); }
    randomx_destroy_vm(slow);
    if (!right) return "the slow machine gives wrong answers";
    if (stop) return "stopped";
    if (!(set = randomx_alloc_dataset(flags))) return "no memory for the big table";
    static part parts[8];
    const unsigned long items = randomx_dataset_item_count();
    const int64_t t = now_ms();
    int made = 0;
    for (int i = 0; i < 8; i++, made++) {
        parts[i].from = items / 8 * i;
        parts[i].count = i == 7 ? items - parts[i].from : items / 8;
        if (!begin(&parts[i].th, fill, &parts[i])) break;
    }
    if (made < 8) stop = true;
    for (int i = 0; i < made; i++) pthread_join(parts[i].th, nullptr);
    if (made < 8) return "no thread for the big table";
    if (stop) return "stopped";
    heater_log("monero: big table ready in %.1f s", (double) (now_ms() - t) / 1000);
    randomx_release_cache(cache);
    cache = nullptr;
    for (int i = 0; i < MONERO_MOST; i++) if (!(workers[i].vm = randomx_create_vm(full, nullptr, set))) return "no memory for the threads";
    if (!as_expected(workers[0].vm)) return "the fast machine gives wrong answers";
    heater_log("monero: the slow machine gives the published answers, and the fast one agrees with it");
    return nullptr;
}
static void *manage(void *) {
    step_back();
    const char *wrong;
    try { wrong = prepare(); } catch (const std::exception & e) { wrong = "an error"; heater_log("monero: %s", e.what()); }
    for (int i = 0; !wrong && i < MONERO_MOST; i++) {
        workers[i].id = i;
        if (!begin(&workers[i].th, work, &workers[i])) { wrong = "no thread"; stop = true; while (i--) pthread_join(workers[i].th, nullptr); break; }
    }
    if (wrong) heater_log("monero: not used, %s", wrong);
    state = wrong ? MONERO_FAILED : MONERO_READY;
    return nullptr;
}

void monero_start(const uint8_t key[32]) {
    if (started) return;
    std::memcpy(seed, key, sizeof seed);
    stop = false; wanted = 0;
    state = MONERO_PREPARING;
    started = begin(&manager, manage, nullptr);
    if (!started) { state = MONERO_FAILED; heater_log("monero: not used, no thread"); }
}
enum monero_state monero_state(void) { return (enum monero_state) state.load(); }
void monero_threads(int n) { wanted = n < 0 ? 0 : n > MONERO_MOST ? MONERO_MOST : n; }
void monero_work(const monero_job *j) {
    pthread_mutex_lock(&job_lock);
    if (j) job = *j; else job.len = 0;
    if (job.len < MONERO_NONCE + 4 || job.len > sizeof job.blob) job.len = 0;
    job_number++;
    pthread_mutex_unlock(&job_lock);
}
void monero_on_found(void (*f)(const monero_job *, const uint8_t *)) { found = f; }
void monero_allow(bool ok) { allowed_until = ok ? now_ms() + 2000 : 0; }
double monero_done(void) { double n = 0; for (const auto & w : workers) n += (double) w.done.load(std::memory_order_relaxed); return n; }
static pthread_mutex_t table_lock = PTHREAD_MUTEX_INITIALIZER;      // the table is never thrown away in the middle of a check
bool monero_check(void) {
    pthread_mutex_lock(&table_lock);
    if (state != MONERO_READY) { pthread_mutex_unlock(&table_lock); return false; }
    randomx_vm *vm = randomx_create_vm(full, nullptr, set);
    const bool ok = vm && as_expected(vm);
    if (vm) randomx_destroy_vm(vm);
    pthread_mutex_unlock(&table_lock);
    return ok;
}
void monero_stop(void) {
    if (!started) return;
    stop = true;
    pthread_join(manager, nullptr);
    if (state == MONERO_READY) for (auto & w : workers) pthread_join(w.th, nullptr);
    pthread_mutex_lock(&table_lock);
    for (auto & w : workers) { if (w.vm) randomx_destroy_vm(w.vm); w.vm = nullptr; }
    if (set) randomx_release_dataset(set);
    if (cache) randomx_release_cache(cache);
    set = nullptr; cache = nullptr;
    started = false;
    state = MONERO_OFF;
    pthread_mutex_unlock(&table_lock);
}
