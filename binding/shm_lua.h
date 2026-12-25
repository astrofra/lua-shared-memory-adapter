// Included from FABGen's Lua extension. Keep C++ destructors out of Lua error paths.
#pragma once
#include "shm.h"
#include <cstring>

namespace {
static_assert(LUA_VERSION_NUM == 504 && sizeof(lua_Integer) == 8,
              "lua-shm needs Lua 5.4 with 64-bit integers");
enum Type { Region, Mutex, Event, Process };
constexpr const char *types[] = {"ShmRegion", "ShmMutex", "ShmEvent", "ShmProcess"};

void check_abi(lua_State *L) {
    luaL_checkversion(L);
    const uint32_t version = shm_abi_version();
    if ((version >> 16) != (SHM_ABI_VERSION >> 16) || version < SHM_ABI_VERSION)
        luaL_error(L, "Incompatible shared memory ABI");
}

int failure(lua_State *L, int32_t code) {
    const char *msg;
    switch (code) {
    case SHM_TIMEOUT: msg = "Wait timed out"; break;
    case SHM_INVALID: msg = "Invalid argument or object type"; break;
    case SHM_EXISTS: msg = "Object already exists"; break;
    case SHM_NOT_FOUND: msg = "Object not found"; break;
    case SHM_ACCESS: msg = "Access denied"; break;
    case SHM_RANGE: msg = "Invalid extent or byte range"; break;
    case SHM_STATE: msg = "Object closed or still locked"; break;
    case SHM_ABANDONED: msg = "Mutex abandoned, check shared data"; break;
    case SHM_NAME_CONFLICT: msg = "Name used by another object type"; break;
    case SHM_EXITED: msg = "Process exited"; break;
    default: msg = "System failure"; break;
    }
    lua_pushnil(L);
    lua_pushinteger(L, code);
    lua_pushstring(L, msg);
    return 3;
}

int result(lua_State *L, int32_t code) {
    if (code != SHM_OK) return failure(L, code);
    lua_pushboolean(L, 1);
    return 1;
}

uint64_t number(lua_State *L, int index, uint64_t max = INT64_MAX) {
    if (!lua_isinteger(L, index)) luaL_argerror(L, index, "integer expected");
    lua_Integer n = lua_tointeger(L, index);
    if (n < 0 || uint64_t(n) > max) luaL_argerror(L, index, "integer out of range");
    return uint64_t(n);
}

uint32_t timeout(lua_State *L, int i) {
    return static_cast<uint32_t>(number(L, i, UINT32_MAX - 1));
}

const char *bytes(lua_State *L, int index, size_t *length) {
    luaL_checktype(L, index, LUA_TSTRING);
    return lua_tolstring(L, index, length);
}

ShmHandle **slot(lua_State *L, Type type, int index = 1) {
    return static_cast<ShmHandle **>(luaL_checkudata(L, index, types[type]));
}

// Allocate Lua storage and register its finalizer before acquiring native resources.
ShmHandle **make_slot(lua_State *L, Type type) {
    auto item = static_cast<ShmHandle **>(lua_newuserdatauv(L, sizeof(ShmHandle *), 0));
    *item = nullptr;
    luaL_setmetatable(L, types[type]);
    return item;
}

template<Type T> int close_handle(lua_State *L) {
    return result(L, shm_v1_close(slot(L, T)));
}

template<Type T> int finalize(lua_State *L) {
    shm_v1_close(slot(L, T));
    return 0;
}

template<Type T> void register_type(lua_State *L, const luaL_Reg *methods) {
    if (luaL_newmetatable(L, types[T])) {
        lua_pushcfunction(L, finalize<T>);
        lua_setfield(L, -2, "__gc");
        lua_pushcfunction(L, finalize<T>);
        lua_setfield(L, -2, "__close");
        lua_pushstring(L, types[T]);
        lua_setfield(L, -2, "__metatable");
        lua_newtable(L);
        luaL_setfuncs(L, methods, 0);
        lua_setfield(L, -2, "__index");
    }
    lua_pop(L, 1);
}

template<bool Create> int region(lua_State *L) {
    size_t count;
    const char *name = bytes(L, 1, &count);
    if (count > UINT32_MAX) return failure(L, SHM_INVALID);
    uint64_t size = number(L, 2);
    uint32_t access = SHM_READ_WRITE;
    if (!Create) {
        size_t length;
        const char *mode = bytes(L, 3, &length);
        if (length == 1 && mode[0] == 'r') access = SHM_READ_ONLY;
        else if (length != 2 || std::memcmp(mode, "rw", 2)) return failure(L, SHM_INVALID);
    }
    auto out = make_slot(L, Region);
    int32_t code = Create ? shm_v1_create(name, uint32_t(count), size, out)
                          : shm_v1_open(name, uint32_t(count), size, access, out);
    return code == SHM_OK ? 1 : failure(L, code);
}

template<Type T, auto Open> int named(lua_State *L) {
    size_t count;
    const char *name = bytes(L, 1, &count);
    if (count > UINT32_MAX) return failure(L, SHM_INVALID);
    int32_t code = Open(name, uint32_t(count), make_slot(L, T));
    return code == SHM_OK ? 1 : failure(L, code);
}

int open_process(lua_State *L) {
    uint32_t pid = uint32_t(number(L, 1, UINT32_MAX));
    int32_t code = shm_v1_process_open(pid, make_slot(L, Process));
    return code == SHM_OK ? 1 : failure(L, code);
}

int region_size(lua_State *L) {
    auto h = *slot(L, Region);
    uint64_t extent = 0;
    int32_t code = h ? shm_v1_size(h, &extent) : SHM_STATE;
    if (code != SHM_OK) return failure(L, code);
    lua_pushinteger(L, lua_Integer(extent));
    return 1;
}

int read_bytes(lua_State *L) {
    auto item = slot(L, Region);
    uint64_t offset = number(L, 2), length = number(L, 3), extent = 0;
    int32_t code = *item ? shm_v1_size(*item, &extent) : SHM_STATE;
    if (code != SHM_OK) return failure(L, code);
    if (offset > extent || length > extent - offset) return failure(L, SHM_RANGE);
    // Lua owns the temporary allocation, including during an allocation error.
    luaL_Buffer buffer;
    char *dst = luaL_buffinitsize(L, &buffer, length);
    code = *item ? shm_v1_read(*item, offset, dst, length) : SHM_STATE;
    luaL_pushresultsize(&buffer, code == SHM_OK ? length : 0);
    return code == SHM_OK ? 1 : failure(L, code);
}

int write_bytes(lua_State *L) {
    auto h = *slot(L, Region);
    uint64_t offset = number(L, 2);
    size_t count;
    const char *data = bytes(L, 3, &count);
    return result(L, h ? shm_v1_write(h, offset, data, count) : SHM_STATE);
}

int with_lock(lua_State *L) {
    auto h = *slot(L, Mutex);
    uint32_t ms = timeout(L, 2);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    lua_pushvalue(L, 3);
    int32_t code = h ? shm_v1_lock(h, ms) : SHM_STATE;
    if (code != SHM_OK) return failure(L, code);
    int status = lua_pcall(L, 0, 0, 0);
    code = shm_v1_unlock(h);
    if (status != LUA_OK) return lua_error(L);
    return result(L, code);
}

int signal_event(lua_State *L) {
    auto h = *slot(L, Event);
    return result(L, h ? shm_v1_signal(h) : SHM_STATE);
}

int wait_event(lua_State *L) {
    auto h = *slot(L, Event);
    return result(L, h ? shm_v1_wait(h, timeout(L, 2)) : SHM_STATE);
}

int wait_or_exit(lua_State *L) {
    auto event = *slot(L, Event);
    auto process = *slot(L, Process, 2);
    return result(L, event && process
        ? shm_v1_wait_event_or_exit(event, process, timeout(L, 3)) : SHM_STATE);
}
} // namespace
