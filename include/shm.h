#ifndef LUA_SHM_H
#define LUA_SHM_H

#include <stdint.h>

#ifdef SHM_BUILD
#define SHM_API __declspec(dllexport)
#else
#define SHM_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define SHM_ABI_VERSION 0x00010000u

typedef struct ShmHandle ShmHandle;

enum ShmStatus {
    SHM_OK = 1, SHM_TIMEOUT = 0, SHM_INVALID = -1, SHM_EXISTS = -2,
    SHM_NOT_FOUND = -3, SHM_ACCESS = -4, SHM_RANGE = -5, SHM_STATE = -6,
    SHM_ABANDONED = -7, SHM_NAME_CONFLICT = -8, SHM_SYSTEM = -9, SHM_EXITED = -10
};
enum ShmAccess { SHM_READ_ONLY = 1, SHM_READ_WRITE = 2 };

SHM_API uint32_t shm_abi_version(void);

/* Names are logical UTF-8 byte strings without a prefix or terminator.
   Creation is exclusive. Opening exposes exactly the requested byte extent. */
SHM_API int32_t shm_v1_create(const char *name, uint32_t count, uint64_t extent, ShmHandle **out);
SHM_API int32_t shm_v1_open(const char *name, uint32_t count, uint64_t extent, uint32_t access, ShmHandle **out);
SHM_API int32_t shm_v1_size(ShmHandle *region, uint64_t *extent);
SHM_API int32_t shm_v1_read(ShmHandle *region, uint64_t offset, void *dst, uint64_t length);
SHM_API int32_t shm_v1_write(ShmHandle *region, uint64_t offset, const void *src, uint64_t length);

/* All timeouts are finite milliseconds. Zero polls. On SHM_ABANDONED
   the mutex has been released and the data may be inconsistent. */
SHM_API int32_t shm_v1_mutex_create(const char *name, uint32_t count, ShmHandle **out);
SHM_API int32_t shm_v1_mutex_open(const char *name, uint32_t count, ShmHandle **out);
SHM_API int32_t shm_v1_lock(ShmHandle *mutex, uint32_t timeout);
SHM_API int32_t shm_v1_unlock(ShmHandle *mutex);

SHM_API int32_t shm_v1_event_create(const char *name, uint32_t count, ShmHandle **out);
SHM_API int32_t shm_v1_event_open(const char *name, uint32_t count, ShmHandle **out);
SHM_API int32_t shm_v1_signal(ShmHandle *event);
SHM_API int32_t shm_v1_wait(ShmHandle *event, uint32_t timeout);
SHM_API int32_t shm_v1_process_open(uint32_t pid, ShmHandle **out);
SHM_API int32_t shm_v1_wait_event_or_exit(ShmHandle *event, ShmHandle *process, uint32_t timeout);

/* Use a handle from one thread. Never race close or reuse aliases after close. */
SHM_API int32_t shm_v1_close(ShmHandle **slot);

#ifdef __cplusplus
}
#endif
#endif
