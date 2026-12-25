#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "shm.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "line %d failed: %s\n", __LINE__, #expr); return 1; \
} } while (0)
#define OK(expr) CHECK((expr) == SHM_OK)

int main(void) {
    char name[64], bytes[5] = {0};
    uint32_t n = (uint32_t)snprintf(name, sizeof(name), "shm-test-%lu", GetCurrentProcessId());
    ShmHandle *a = NULL, *b = NULL, *c = NULL;
    uint64_t extent;
    CHECK(shm_abi_version() == SHM_ABI_VERSION);
    CHECK(shm_v1_create(name, n, 8, NULL) == SHM_INVALID);
    CHECK(shm_v1_create("a\0b", 3, 8, &a) == SHM_INVALID);
    CHECK(shm_v1_create("\xff", 1, 8, &a) == SHM_INVALID);
    CHECK(shm_v1_create("a\\b", 3, 8, &a) == SHM_INVALID);
    CHECK(shm_v1_create(name, n, 0, &a) == SHM_RANGE);
    CHECK(shm_v1_open(name, n, 8, SHM_READ_ONLY, &a) == SHM_NOT_FOUND);
    OK(shm_v1_create(name, n, 8, &a));
    OK(shm_v1_write(a, 0, "a\0bc", 4));
    c = a;
    CHECK(shm_v1_create(name, n, 8, &c) == SHM_EXISTS && !c);
    CHECK(shm_v1_event_create(name, n, &c) == SHM_NAME_CONFLICT && !c);
    CHECK(shm_v1_open(name, n, 8, 0, &c) == SHM_INVALID);
    OK(shm_v1_open(name, n, 4, SHM_READ_ONLY, &b));
    OK(shm_v1_size(b, &extent));
    CHECK(extent == 4);
    CHECK(shm_v1_write(b, 0, "x", 1) == SHM_ACCESS);
    CHECK(shm_v1_read(b, 0, bytes, 5) == SHM_RANGE);
    CHECK(shm_v1_write(a, 1, bytes, UINT64_MAX) == SHM_RANGE);
    CHECK(shm_v1_read(a, UINT64_MAX, bytes, 2) == SHM_RANGE);
    CHECK(shm_v1_read(a, 0, NULL, 1) == SHM_INVALID);
    OK(shm_v1_read(a, 8, NULL, 0));
    OK(shm_v1_write(a, 8, NULL, 0));
    OK(shm_v1_close(&a));
    OK(shm_v1_close(&a));
    OK(shm_v1_read(b, 0, bytes, 4));
    CHECK(memcmp(bytes, "a\0bc", 4) == 0);
    OK(shm_v1_close(&b));
    OK(shm_v1_create(name, n, 8, &a));
    OK(shm_v1_read(a, 0, bytes, 4));
    CHECK(memcmp(bytes, "\0\0\0\0", 4) == 0);
    OK(shm_v1_close(&a));

    OK(shm_v1_mutex_create(name, n, &a));
    OK(shm_v1_mutex_open(name, n, &b));
    CHECK(shm_v1_signal(a) == SHM_INVALID);
    CHECK(shm_v1_lock(a, INFINITE) == SHM_INVALID);
    OK(shm_v1_lock(a, 0));
    CHECK(shm_v1_close(&a) == SHM_STATE && a);
    CHECK(shm_v1_unlock(b) == SHM_STATE);
    OK(shm_v1_unlock(a));
    CHECK(shm_v1_unlock(a) == SHM_STATE);
    OK(shm_v1_close(&b));
    OK(shm_v1_close(&a));

    OK(shm_v1_event_create(name, n, &a));
    OK(shm_v1_event_open(name, n, &b));
    CHECK(shm_v1_wait(a, INFINITE) == SHM_INVALID);
    CHECK(shm_v1_process_open(0, &c) == SHM_INVALID);
    OK(shm_v1_process_open(GetCurrentProcessId(), &c));
    CHECK(shm_v1_wait_event_or_exit(a, c, 0) == SHM_TIMEOUT);
    OK(shm_v1_signal(a));
    OK(shm_v1_signal(a));
    OK(shm_v1_wait_event_or_exit(b, c, 0));
    CHECK(shm_v1_wait(b, 2) == SHM_TIMEOUT);
    OK(shm_v1_close(&c));
    OK(shm_v1_close(&b));
    OK(shm_v1_close(&a));

    DWORD before, after;
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (int i = 0; i < 1000; ++i) {
        OK(shm_v1_create(name, n, 128, &a));
        CHECK(shm_v1_create(name, n, 128, &b) == SHM_EXISTS);
        OK(shm_v1_close(&a));
    }
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after));
    CHECK(after == before);
    return 0;
}
