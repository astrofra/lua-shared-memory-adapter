#include "shm.h"
#include <windows.h>
#include <cstring>
#include <new>

enum class Kind { Region, Mutex, Event, Process };

struct ShmHandle {
    Kind kind;
    HANDLE object;
    unsigned char *view = nullptr;
    uint64_t extent = 0;
    bool writable = false;
    DWORD owner = 0;
    unsigned depth = 0;

    ~ShmHandle() {
        if (view) UnmapViewOfFile(view);
        CloseHandle(object);
    }
};

namespace {
int32_t system_error(DWORD error) {
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return SHM_NOT_FOUND;
    case ERROR_ACCESS_DENIED: return SHM_ACCESS;
    case ERROR_INVALID_HANDLE: return SHM_NAME_CONFLICT;
    case ERROR_INVALID_NAME: return SHM_INVALID;
    case ERROR_INVALID_PARAMETER:
    case ERROR_MAPPED_ALIGNMENT: return SHM_RANGE;
    default: return SHM_SYSTEM;
    }
}

bool is(ShmHandle *h, Kind kind) { return h && h->kind == kind; }

int32_t adopt(HANDLE object, Kind kind, ShmHandle **out) {
    *out = new (std::nothrow) ShmHandle{kind, object};
    if (*out) return SHM_OK;
    CloseHandle(object);
    return SHM_SYSTEM;
}

int32_t named(Kind kind, bool create, const char *name, uint32_t count,
              ShmHandle **out, uint64_t extent = 0, uint32_t access = SHM_READ_WRITE) {
    if (!out) return SHM_INVALID;
    *out = nullptr;
    if (!name || !count || count > 240 * 3 || std::memchr(name, 0, count) ||
        std::memchr(name, '\\', count)) return SHM_INVALID;

    wchar_t path[6 + 240 + 1] = L"Local\\";
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, static_cast<int>(count),
                                path + 6, 240);
    if (!n) return SHM_INVALID;
    path[6 + n] = 0;

    const bool writable = access == SHM_READ_WRITE;
    const DWORD mode = writable ? FILE_MAP_WRITE : FILE_MAP_READ;
    HANDLE object;
    SetLastError(ERROR_SUCCESS);
    switch (kind) {
    case Kind::Region:
        if (!extent || extent > INT64_MAX) return SHM_RANGE;
        if (!writable && access != SHM_READ_ONLY) return SHM_INVALID;
        object = create ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                              DWORD(extent >> 32), DWORD(extent), path)
                        : OpenFileMappingW(mode, FALSE, path);
        break;
    case Kind::Mutex:
        object = create ? CreateMutexW(nullptr, FALSE, path)
                        : OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, path);
        break;
    case Kind::Event:
        object = create ? CreateEventW(nullptr, FALSE, FALSE, path)
                        : OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, path);
        break;
    default: return SHM_INVALID;
    }
    const DWORD error = GetLastError();
    if (!object) return system_error(error);
    if (create && error == ERROR_ALREADY_EXISTS) {
        CloseHandle(object);
        return SHM_EXISTS;
    }
    int32_t result = adopt(object, kind, out);
    if (result != SHM_OK || kind != Kind::Region) return result;

    ShmHandle *h = *out;
    h->view = static_cast<unsigned char *>(MapViewOfFile(object, mode, 0, 0, extent));
    if (!h->view) {
        result = system_error(GetLastError());
        shm_v1_close(out);
        return result;
    }
    h->extent = extent;
    h->writable = writable;
    return SHM_OK;
}

int32_t validate(ShmHandle *h, uint64_t offset, const void *buffer, uint64_t length) {
    if (!is(h, Kind::Region) || (!buffer && length)) return SHM_INVALID;
    if (offset > h->extent || length > h->extent - offset) return SHM_RANGE;
    return SHM_OK;
}

int32_t wait_event(ShmHandle *event, ShmHandle *process, uint32_t timeout) {
    if (!is(event, Kind::Event) || timeout == INFINITE) return SHM_INVALID;
    const HANDLE handles[] = {event->object, process ? process->object : nullptr};
    switch (WaitForMultipleObjects(process ? 2 : 1, handles, FALSE, timeout)) {
    case WAIT_OBJECT_0: return SHM_OK;
    case WAIT_OBJECT_0 + 1: return SHM_EXITED;
    case WAIT_TIMEOUT: return SHM_TIMEOUT;
    default: return SHM_SYSTEM;
    }
}
} // namespace

uint32_t shm_abi_version() { return SHM_ABI_VERSION; }

int32_t shm_v1_create(const char *name, uint32_t count, uint64_t extent, ShmHandle **out) {
    return named(Kind::Region, true, name, count, out, extent);
}
int32_t shm_v1_open(const char *name, uint32_t count, uint64_t extent, uint32_t access, ShmHandle **out) {
    return named(Kind::Region, false, name, count, out, extent, access);
}
int32_t shm_v1_size(ShmHandle *h, uint64_t *extent) {
    if (!extent || !is(h, Kind::Region)) return SHM_INVALID;
    *extent = h->extent;
    return SHM_OK;
}
int32_t shm_v1_read(ShmHandle *h, uint64_t offset, void *dst, uint64_t length) {
    int32_t result = validate(h, offset, dst, length);
    if (result == SHM_OK && length) std::memcpy(dst, h->view + offset, length);
    return result;
}
int32_t shm_v1_write(ShmHandle *h, uint64_t offset, const void *src, uint64_t length) {
    int32_t result = validate(h, offset, src, length);
    if (result != SHM_OK) return result;
    if (!h->writable) return SHM_ACCESS;
    if (length) std::memcpy(h->view + offset, src, length);
    return SHM_OK;
}

int32_t shm_v1_mutex_create(const char *name, uint32_t count, ShmHandle **out) {
    return named(Kind::Mutex, true, name, count, out);
}
int32_t shm_v1_mutex_open(const char *name, uint32_t count, ShmHandle **out) {
    return named(Kind::Mutex, false, name, count, out);
}
int32_t shm_v1_lock(ShmHandle *h, uint32_t timeout) {
    if (!is(h, Kind::Mutex) || timeout == INFINITE) return SHM_INVALID;
    switch (WaitForSingleObject(h->object, timeout)) {
    case WAIT_OBJECT_0:
        h->owner = GetCurrentThreadId();
        ++h->depth;
        return SHM_OK;
    case WAIT_TIMEOUT: return SHM_TIMEOUT;
    case WAIT_ABANDONED:
        return ReleaseMutex(h->object) ? SHM_ABANDONED : SHM_SYSTEM;
    default: return SHM_SYSTEM;
    }
}
int32_t shm_v1_unlock(ShmHandle *h) {
    if (!is(h, Kind::Mutex)) return SHM_INVALID;
    if (!h->depth || h->owner != GetCurrentThreadId()) return SHM_STATE;
    if (!ReleaseMutex(h->object)) return SHM_SYSTEM;
    if (!--h->depth) h->owner = 0;
    return SHM_OK;
}

int32_t shm_v1_event_create(const char *name, uint32_t count, ShmHandle **out) {
    return named(Kind::Event, true, name, count, out);
}
int32_t shm_v1_event_open(const char *name, uint32_t count, ShmHandle **out) {
    return named(Kind::Event, false, name, count, out);
}
int32_t shm_v1_signal(ShmHandle *h) {
    if (!is(h, Kind::Event)) return SHM_INVALID;
    return SetEvent(h->object) ? SHM_OK : SHM_SYSTEM;
}
int32_t shm_v1_wait(ShmHandle *event, uint32_t timeout) {
    return wait_event(event, nullptr, timeout);
}
int32_t shm_v1_process_open(uint32_t pid, ShmHandle **out) {
    if (!out) return SHM_INVALID;
    *out = nullptr;
    if (!pid) return SHM_INVALID;
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process) {
        const DWORD error = GetLastError();
        return error == ERROR_INVALID_PARAMETER ? SHM_NOT_FOUND : system_error(error);
    }
    return adopt(process, Kind::Process, out);
}
int32_t shm_v1_wait_event_or_exit(ShmHandle *event, ShmHandle *process, uint32_t timeout) {
    if (!is(process, Kind::Process)) return SHM_INVALID;
    return wait_event(event, process, timeout);
}
int32_t shm_v1_close(ShmHandle **slot) {
    if (!slot) return SHM_INVALID;
    if (*slot && (*slot)->depth) return SHM_STATE;
    delete *slot;
    *slot = nullptr;
    return SHM_OK;
}
