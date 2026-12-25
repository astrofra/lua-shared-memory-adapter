"""FABGen Lua extension. Use binary-safe proxies for strings and multiple returns."""

import lib.lua.std


def bind(gen):
    gen.start("shm")
    gen.add_include("string", True)
    lib.lua.std.bind_std(gen)
    gen.insert_binding_code('#include "shm_lua.h"\n')
    gen.bind_function("shm_abi_version", "uint32_t", [], bound_name="AbiVersion")

    # FABGen's Lua backend emits a luaL_Reg table from these proxies. They
    # already follow lua_CFunction, including the nil/status/message convention.
    for name, proxy in {
        "Create": "region<true>",
        "Open": "region<false>",
        "CreateMutex": "named<Mutex, shm_v1_mutex_create>",
        "OpenMutex": "named<Mutex, shm_v1_mutex_open>",
        "CreateEvent": "named<Event, shm_v1_event_create>",
        "OpenEvent": "named<Event, shm_v1_event_open>",
        "OpenProcess": "open_process",
    }.items():
        gen._bound_functions.append(dict(name=name, bound_name=name, proxy_name=proxy, protos=[]))

    statuses = ("OK TIMEOUT INVALID EXISTS NOT_FOUND ACCESS RANGE STATE "
                "ABANDONED NAME_CONFLICT SYSTEM EXITED").split()
    gen._enums["ShmStatus"] = {name: "SHM_" + name for name in statuses}

    gen.add_custom_init_code("    check_abi(L);\n")
    for kind, methods in {
        "Region": {"Size": "region_size", "Read": "read_bytes", "Write": "write_bytes"},
        "Mutex": {"WithLock": "with_lock"},
        "Event": {"Signal": "signal_event", "Wait": "wait_event", "WaitOrExit": "wait_or_exit"},
        "Process": {},
    }.items():
        methods["Close"] = f"close_handle<{kind}>"
        entries = "".join(f'    {{"{key}", {value}}},\n' for key, value in methods.items())
        gen.insert_binding_code(
            f"static const luaL_Reg methods_{kind}[] = {{\n{entries}    {{nullptr, nullptr}}\n}};\n"
        )
        gen.add_custom_init_code(f"    register_type<{kind}>(L, methods_{kind});\n")
    gen.finalize()
