// Memory for RandomX in a PS5 app; replaces its virtual_memory.c. Real ("direct") memory, never swapped to the SSD.
#include "virtual_memory.h"
#include <pthread.h>
#include <stdint.h>
#ifndef HOST
#include <ps5platform/exec.h>
#include <ps5platform/kernel.h>
// Code: readable, writable and executable from the start, so nothing has to be switched later.
void *allocMemoryPages(size_t n) { return ps5_exec_allocate(n, 0); }
void setPagesRW(void *p, size_t n) { (void)p; (void)n; }
void setPagesRX(void *p, size_t n) { (void)p; (void)n; }
void setPagesRWX(void *p, size_t n) { (void)p; (void)n; }
// Tables and scratchpads, in whole 2 MB pieces so that the processor can use its large pages.
static struct { void *at; size_t n; int64_t start; } kept[64];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const size_t BIG = 2 << 20;
void *allocLargePagesMemory(size_t n) {
    void *got = NULL;
    int64_t start = -1;
    n = (n + BIG - 1) & ~(BIG - 1);
    pthread_mutex_lock(&lock);
    int i = 0;
    while (i < 64 && kept[i].at) i++;
    if (i < 64 && !sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), n, BIG, PS5_KERNEL_DIRECT_TYPE_CPU, &start)) {
        void *at = (void *)0x3000000000;       // a wish: away from the graphics drivers and the heap
        if (sceKernelMapDirectMemory(&at, n, PS5_KERNEL_PROT_CPU_READ | PS5_KERNEL_PROT_CPU_WRITE, 0, start, BIG)) sceKernelReleaseDirectMemory(start, n);
        else { kept[i].at = got = at; kept[i].n = n; kept[i].start = start; }
    }
    pthread_mutex_unlock(&lock);
    return got;
}
void freePagedMemory(void *p, size_t n) {
    (void)n;
    if (!p || !ps5_exec_release(p)) return;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < 64; i++) if (kept[i].at == p) {
        sceKernelMunmap(p, kept[i].n); sceKernelReleaseDirectMemory(kept[i].start, kept[i].n); kept[i].at = NULL;
    }
    pthread_mutex_unlock(&lock);
}
#else
#include <sys/mman.h>
static void *get(size_t n, int prot) { void *p = mmap(NULL, n, prot, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0); return p == MAP_FAILED ? NULL : p; }
void *allocMemoryPages(size_t n) { return get(n, PROT_READ | PROT_WRITE | PROT_EXEC); }
void setPagesRW(void *p, size_t n) { (void)p; (void)n; }
void setPagesRX(void *p, size_t n) { (void)p; (void)n; }
void setPagesRWX(void *p, size_t n) { (void)p; (void)n; }
void *allocLargePagesMemory(size_t n) { return get(n, PROT_READ | PROT_WRITE); }
void freePagedMemory(void *p, size_t n) { munmap(p, n); }
#endif
