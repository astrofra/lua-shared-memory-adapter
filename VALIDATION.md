# Windows x64 validation

Tested on 25 December 2026 with MSVC 19.51.36260, Windows SDK 10.0.26100.0, CMake 4.5.0-rc1, Lua 5.4.4, Python 3.12.5, pyPEG2 2.15.2 and FABGen `bbfd5594a238b399068c6344d306e0ffca79116a`. The C ABI landed at `f4c11db`, the binding at `8981590` and interoperability tests at `3098201`. All tests used Release binaries.

## Reproduction and results

Run the two build sequences in [README.md](README.md). CTest passed all seven tests with Lua enabled and both tests with Lua disabled. The Lua suite also passed five consecutive runs with up to six tests in parallel.

| Check | Observation |
| --- | --- |
| Native API | The C consumer checked names, exclusive creation, read-only views, overflow, wrong object kinds, signaling, repeat close and mapping lifetime. A thousand create and close cycles left the process handle count unchanged. |
| Lua API | All 256 byte values, embedded and trailing zeros, a payload over 4 MiB and unaligned reads survived. Illegal ranges and bad arguments failed. Callback errors and attempts to yield released the mutex. Garbage collection released unused mappings. |
| Process pairs | C → C, C → Lua, Lua → C and Lua → Lua exchanged three record sizes through a 64 KiB mapping with sequence numbers and acknowledgements. Separate pairs ran concurrently. |
| Independent implementation | Python's Windows `mmap` and Lua alternately created and opened named regions. Both saw the same bytes at offset zero and at the end of the region. |
| Peer failure | The observer timed out while another process held the lock, saw process exit, observed mutex abandonment and recovered the lock. A signalled event took precedence over simultaneous process exit. |
| Example files | The sender and receiver preserved the JSON text and a PNG file byte for byte. |

Two separate Lua 5.4 processes then loaded the installed DLL and ran the installed sender and receiver with a 383,666-byte PNG from a rendering test. The JSON text and every image byte matched the originals.

Additional manual checks used a separate source tree, standalone copies of the Lua headers, import library and executable, and a relocated installation. The installation ran from a directory named `Démo autonome` with only system directories on the process search path. The C-only and Lua-enabled builds exchanged records in both directions. The library loaded in a plain console interpreter and alongside another FABGen module in either load order. No rendering test is needed to exercise the protocol-independent library.

For the version check, a disposable source copy made `shm_abi_version()` return `0x00020000` while keeping the v1 binding. Import failed with `Incompatible shared memory ABI`. The normal build was restored afterwards. Inspecting the two DLLs with `dumpbin /exports` and `dumpbin /dependents` found the same 17 C symbols. Only the Lua build exported `luaopen_shm` and imported `lua54.dll`. Both variants require the Windows and Visual C++ runtimes.

## Timing sample

The C sender uses the Windows performance counter. An event publishes each record and the receiver acknowledges after reading it. Each pair warms up with 100 messages. Round-trip statistics use 2,000 messages of 64 bytes. Throughput counts each of 96 four-MiB messages once and includes copying, signaling and acknowledgement. The first C receiver opening the named mapping took 17.30 µs in this run.

| Pair | Median round trip | 95th percentile | Payload throughput |
| --- | ---: | ---: | ---: |
| C → C | 6.20 µs | 9.90 µs | 6,799.4 MiB/s |
| C → Lua | 7.70 µs | 11.90 µs | 1,904.7 MiB/s |

These single-host results depend on scheduling, hardware and the Lua allocator. They exclude JSON encoding, disk I/O, PNG compression and rendering.

From the source root, with the Lua SDK path set as in the build instructions, run the following in a fresh PowerShell session.

```powershell
$env:PATH = "$lua/bin;$env:PATH"
Push-Location build/lua/Release
foreach ($to in @("c", "lua")) {
    cmake "-DPEER=$PWD/shm_benchmark.exe" "-DLUA=$lua/bin/lua.exe" `
      "-DSCRIPT=$PWD/../../../tests/benchmark.lua" "-DFROM=c" "-DTO=$to" `
      -P ../../../tests/exchange.cmake
}
Pop-Location
```
