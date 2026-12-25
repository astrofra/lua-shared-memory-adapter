/* Launch "shm_peer send NAME", then "shm_peer receive NAME" in another process.
   The same commands work with lua exchange.lua on either side. */
#include "shm.h"
#include <stdio.h>
#include <string.h>

enum { CAPACITY = 65536, HEADER = 8 };
static const uint32_t lengths[] = {0, 257, CAPACITY - HEADER};
static unsigned char record[CAPACITY];

#define OK(expr) do { int32_t status = (expr); if (status != SHM_OK) { \
    fprintf(stderr, "%s returned %d\n", #expr, (int)status); goto cleanup; \
} } while (0)

static unsigned char sample(uint32_t index) {
    return (unsigned char)(index % 256);
}

int main(int argc, char **argv) {
    ShmHandle *region = NULL, *mutex = NULL, *ready = NULL, *ack = NULL;
    int result = 1;
    char name[192], lock[200], published[200], copied[200];
    if (argc < 3 || strlen(argv[2]) > 180 ||
        (strcmp(argv[1], "send") && strcmp(argv[1], "receive"))) {
        fprintf(stderr, "usage: shm_peer send|receive NAME [--pipe]\n");
        return 2;
    }
    const int send = !strcmp(argv[1], "send");
    if (!send && argc > 3 && !strcmp(argv[3], "--pipe")) {
        char line[16];
        if (!fgets(line, sizeof(line), stdin) || strncmp(line, "ready", 5)) return 1;
    }
    uint32_t n = (uint32_t)snprintf(name, sizeof(name), "%s", argv[2]);
    uint32_t l = (uint32_t)snprintf(lock, sizeof(lock), "%s.lock", name);
    uint32_t p = (uint32_t)snprintf(published, sizeof(published), "%s.ready", name);
    uint32_t c = (uint32_t)snprintf(copied, sizeof(copied), "%s.ack", name);
    if (send) {
        OK(shm_v1_create(name, n, CAPACITY, &region));
        OK(shm_v1_mutex_create(lock, l, &mutex));
        OK(shm_v1_event_create(published, p, &ready));
        OK(shm_v1_event_create(copied, c, &ack));
        puts("ready");
        fflush(stdout);
    } else {
        OK(shm_v1_open(name, n, CAPACITY, SHM_READ_ONLY, &region));
        OK(shm_v1_mutex_open(lock, l, &mutex));
        OK(shm_v1_event_open(published, p, &ready));
        OK(shm_v1_event_open(copied, c, &ack));
    }

    for (uint32_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i) {
        uint32_t header[2] = {i + 1, lengths[i]}; /* Windows x64 little-endian */
        if (send) {
            memcpy(record, header, HEADER);
            for (uint32_t j = 0; j < lengths[i]; ++j) record[HEADER + j] = sample(j);
        } else {
            OK(shm_v1_wait(ready, 15000));
        }
        OK(shm_v1_lock(mutex, 2000));
        int32_t transfer;
        if (send) {
            transfer = shm_v1_write(region, 0, record, HEADER + lengths[i]);
        } else {
            transfer = shm_v1_read(region, 0, header, HEADER);
            if (transfer == SHM_OK && header[0] == i + 1 && header[1] == lengths[i])
                transfer = shm_v1_read(region, HEADER, record, header[1]);
            else
                transfer = SHM_INVALID;
        }
        OK(shm_v1_unlock(mutex));
        OK(transfer);
        if (send) {
            OK(shm_v1_signal(ready));
            OK(shm_v1_wait(ack, 15000));
        } else {
            for (uint32_t j = 0; j < lengths[i]; ++j) {
                if (record[j] != sample(j)) goto cleanup;
            }
            OK(shm_v1_signal(ack));
        }
    }
    result = 0;
cleanup:
    shm_v1_close(&ack);
    shm_v1_close(&ready);
    shm_v1_close(&mutex);
    shm_v1_close(&region);
    return result;
}
