#pragma once
#include "btc.h"
#define GPU_STEP (1u << 23)     // nonces in one dispatch
#define GPU_FOUND_MAX 255
bool gpu_open(void);
const char *gpu_name(void);
const char *gpu_error(void);
// Tries steps * GPU_STEP nonces from j->base and waits. *found may exceed GPU_FOUND_MAX;
// only that many are stored. False means the GPU must not be used again.
bool gpu_scan(const struct job *j, unsigned steps, uint32_t nonces[GPU_FOUND_MAX], uint32_t *found);
void gpu_close(void);
