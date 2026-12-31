// Monero's RandomX on the processor, next to Bitcoin on the GPU. monero_pool.c brings the work.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MONERO_MOST 13              // an app gets 13 of the PS5's 16 processor threads
#define MONERO_NONCE 39             // where the four bytes that change sit in the work
enum monero_state { MONERO_OFF, MONERO_PREPARING, MONERO_READY, MONERO_FAILED };
struct monero_job { uint8_t blob[256]; size_t len; uint64_t target; char id[72]; uint8_t seed[32]; int height; unsigned connection; };
void monero_start(const uint8_t seed[32]);      // makes the 2.1 GB table and checks the answers, on its own threads
enum monero_state monero_state(void);
void monero_threads(int n);         // how many work; 0 at the start
void monero_work(const struct monero_job *job);     // null: nothing to do
// Called by the working threads for every guess below the job's target. Set it before the start.
void monero_on_found(void (*found)(const struct monero_job *job, const uint8_t hash[32]));      // the nonce is in job->blob
void monero_allow(bool ok);         // must be repeated: without it all work stops after 2 s
double monero_done(void);           // guesses since the app started
bool monero_check(void);            // the answers once more, with the table in use; waits for a moment
void monero_stop(void);             // waits for the threads and gives the memory back
#ifdef __cplusplus
}
#endif
