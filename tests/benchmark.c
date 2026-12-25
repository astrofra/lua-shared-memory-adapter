/* C sender, either C or Lua receiver. Use the same startup pipe as exchange.c. */
#include "shm.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WARMUP = 100, SAMPLES = 2000, BULK = 96, MIB = 1024 * 1024 };
static unsigned char bytes[4 * MIB];
static double samples[SAMPLES];
static double frequency;

static double now(void) {
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    return tick.QuadPart / frequency;
}

static int compare(const void *a, const void *b) {
    return (*(const double *)a > *(const double *)b) - (*(const double *)a < *(const double *)b);
}

#define OK(call) do { if ((call) != SHM_OK) { fprintf(stderr, "%s failed\n", #call); return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 3) return 1;
    const int send = !strcmp(argv[1], "send");
    const char *name = argv[2];
    char ready_name[128], ack_name[128];
    if (strlen(name) > 100) return 1;
    uint32_t n = (uint32_t)strlen(name);
    uint32_t r = (uint32_t)snprintf(ready_name, sizeof(ready_name), "%s.ready", name);
    uint32_t a = (uint32_t)snprintf(ack_name, sizeof(ack_name), "%s.ack", name);
    ShmHandle *region = NULL, *ready = NULL, *ack = NULL;
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    frequency = (double)freq.QuadPart;
    if (send) {
        OK(shm_v1_create(name, n, sizeof(bytes), &region));
        OK(shm_v1_event_create(ready_name, r, &ready));
        OK(shm_v1_event_create(ack_name, a, &ack));
        memset(bytes, 77, sizeof(bytes));
        puts("ready");
        fflush(stdout);
    } else {
        char line[16];
        if (!fgets(line, sizeof(line), stdin)) return 1;
        double start = now();
        OK(shm_v1_open(name, n, sizeof(bytes), SHM_READ_ONLY, &region));
        fprintf(stderr, "First C region open %.2f us\n", (now() - start) * 1e6);
        OK(shm_v1_event_open(ready_name, r, &ready));
        OK(shm_v1_event_open(ack_name, a, &ack));
    }
    double bulk_start = 0;
    for (int i = -WARMUP; i < SAMPLES + BULK; ++i) {
        if (i == SAMPLES) bulk_start = now();
        uint64_t size = i < SAMPLES ? 64 : sizeof(bytes);
        if (send) {
            double start = now();
            OK(shm_v1_write(region, 0, bytes, size));
            OK(shm_v1_signal(ready));
            OK(shm_v1_wait(ack, 5000));
            if (i >= 0 && i < SAMPLES) samples[i] = (now() - start) * 1e6;
        } else {
            OK(shm_v1_wait(ready, 5000));
            OK(shm_v1_read(region, 0, bytes, size));
            if (bytes[size - 1] != 77) return 1;
            OK(shm_v1_signal(ack));
        }
    }
    if (send) {
        double seconds = now() - bulk_start;
        qsort(samples, SAMPLES, sizeof(double), compare);
        fprintf(stderr, "64 B round trip median %.2f us, p95 %.2f us, 4 MiB transfer %.1f MiB/s\n",
                samples[SAMPLES / 2], samples[SAMPLES * 95 / 100 - 1], 4 * BULK / seconds);
    }
    OK(shm_v1_close(&ack));
    OK(shm_v1_close(&ready));
    OK(shm_v1_close(&region));
    return 0;
}
