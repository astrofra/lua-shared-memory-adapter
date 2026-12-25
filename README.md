# lua-shm

Shared memory for C and Lua 5.4 on Windows x64. Two local processes exchange bytes through a named, paging-file-backed region. Applications own every byte, starting at offset zero. The same DLL provides named mutexes, auto-reset events and process exit notification.

The default build of `shm.dll` exposes the [C API](include/shm.h) and `require("shm")`. The C-only build exports the same C ABI without importing Lua. Either build can exchange data with the other.

## Try it

Run from the installed directory with a Windows x64 Lua 5.4 interpreter that shares `lua54.dll`. The sender keeps its handles open until the receiver acknowledges the last message. Pick a fresh name per pair.

In the first terminal, run the sender.

```powershell
lua.exe examples/exchange.lua send Example42
```

When it prints `ready`, run the receiver in a second terminal within 15 seconds.

```powershell
lua.exe examples/exchange.lua receive Example42
```

Both programs exit successfully after verifying three records, including a zero-length payload and a full 64 KiB record. The [C peer](examples/exchange.c) understands the same arguments and layout. The [sender](examples/send.lua) and [receiver](examples/receive.lua) show a second layout for JSON and PNG bytes. Use `lua.exe examples/send.lua Photo42 input.png` and then `lua.exe examples/receive.lua Photo42 output.png` with a fresh output path. Those two scripts agree on an 8 MiB region.

## Lua API

```lua
local shm = require("shm")
local region <close> = assert(shm.Create("MyRegion", 4096))
assert(region:Write(0, "A\0B"))
assert(region:Read(0, 3) == "A\0B")
```

| Operation | Result on success |
| --- | --- |
| `shm.AbiVersion()` | Integer ABI version, currently `0x00010000` |
| `shm.Create(name, bytes)` | New zero-filled region, exclusive creation |
| `shm.Open(name, bytes, access)` | Existing region with access `"r"` or `"rw"` |
| `region:Size()` | Accessible byte count agreed by the caller |
| `region:Read(offset, length)`, `region:Write(offset, string)` | Binary Lua string for read, `true` for write |
| `shm.CreateMutex(name)`, `shm.OpenMutex(name)` | Mutex |
| `mutex:WithLock(ms, function() ... end)` | `true` after unlocking. A callback error is propagated after release. Yielding is forbidden. |
| `shm.CreateEvent(name)`, `shm.OpenEvent(name)` | Auto-reset event |
| `event:Signal()`, `event:Wait(ms)` | `true` |
| `shm.OpenProcess(pid)` | A process watch with synchronization rights only |
| `event:WaitOrExit(process, ms)` | `true` for the event. Exit returns `nil, shm.EXITED, message`. The event wins if both are ready. |
| `object:Close()` | `true` including repeat close. Lua 5.4 `<close>` and garbage collection are supported. |

Operational failures return `nil, status, message`. Compare the numeric status to `shm.TIMEOUT`, `shm.EXISTS`, `shm.ABANDONED` or the other [header constants](include/shm.h) with the `SHM_` prefix removed. Bad argument types, negative counts and non-integer counts raise Lua errors. Timeouts are integers from 0 (poll) to 4294967294 milliseconds.

## Interoperability and ownership

- Supply a logical UTF-8 name with 1 to 240 UTF-16 code units, no backslash and no embedded zero. For native Windows calls, prepend `Local\` once. All objects use the caller's default permissions in the current Windows session. Use different names for regions, mutexes and events.
- Both processes must agree on the byte extent and format. No metadata is inserted. Offset zero is the first application byte. A read or write outside the supplied extent fails as a whole. Each operation copies the bytes. A new mapping starts empty after the last reference to the old one is released.
- Lock across a complete record when updates could overlap. A mapping by itself supplies no message boundaries or atomic updates. Check each result within the callback. Return values from the callback are discarded. An abandoned mutex returns `ABANDONED` after unlocking and skips the callback. Treat the record as suspect.
- A signal wakes one waiter and repeated signals can coalesce. Use a sequence number and acknowledgement for reliable handoff. Wait outside the mutex and explicitly close each handle.
- C consumers link to `lib/shm.lib` and include `include/shm.h`. Check the major version with `shm_abi_version() >> 16`. Pass explicit UTF-8 byte counts excluding terminators. Check for `SHM_OK` (1), `SHM_TIMEOUT` (0) or negative errors. Use a handle from a single owner thread. Repeated close on a cleared slot is safe. Discard all other aliases on close.

## Build and install

Use CMake 3.22 or later, a Windows SDK and a C++17 toolchain. The tested toolchain is MSVC x64. For the default build, use Python 3 with pyPEG2 and the [tested FABGen revision](https://github.com/astrofra/FABGen/tree/bbfd5594a238b399068c6344d306e0ffca79116a). FABGen generates the extension in the build tree. Its Lua registration tables are used to keep byte strings length-aware and to handle multiple return values.

Set the two paths below for your SDK and generator. Match the Lua headers, import library, interpreter and shared runtime. The SDK layout in this example has `include`, `lib` and `bin` folders.

```powershell
$lua = "C:/sdk/lua54"
$fabgen = "C:/tools/FABGen"
python -m pip install pyPEG2==2.15.2
cmake -S . -B build/lua -A x64 -DSHM_BUILD_LUA=ON `
  "-DSHM_FABGEN_PATH=$fabgen" "-DLUA_INCLUDE_DIR=$lua/include" `
  "-DLUA_LIBRARY=$lua/lib/lua54.lib" "-DSHM_LUA_EXECUTABLE=$lua/bin/lua.exe"
cmake --build build/lua --config Release --parallel
ctest --test-dir build/lua -C Release --output-on-failure
cmake --install build/lua --config Release
```

This installs `installs/shm.dll`, the import library, C header, notices and examples. Use a directory on the host's Lua `package.cpath` for `shm.dll`. The Windows loader also needs the matching `lua54.dll` and the x64 Visual C++ runtime. A C client using this build needs those dependencies too. The generator and Python are build tools only.

For a C-only build, no Lua, Python or FABGen installation is needed. Keep this variant in a separate directory because the DLL names are identical.

```powershell
cmake -S . -B build/native -A x64 -DSHM_BUILD_LUA=OFF
cmake --build build/native --config Release --parallel
ctest --test-dir build/native -C Release --output-on-failure
cmake --install build/native --config Release --prefix build/native/package
```

See the [validation report](VALIDATION.md) for cross-process checks and benchmark instructions. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY.md) for distribution details.
