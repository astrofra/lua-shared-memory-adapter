"""Independent Windows mapping, synchronization and payload checks. Standard library only."""
import base64
import mmap
from pathlib import Path
import subprocess
import sys
import tempfile
import uuid

lua = sys.argv[1]
name = "shm-" + uuid.uuid4().hex
examples = Path(__file__).resolve().parents[1] / "examples"


def start(*args):
    return subprocess.Popen([lua, "-E", *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE)


def expect(process, message):
    line = process.stdout.readline().strip()
    assert line == message, (line, message)


def resume(process):
    process.stdin.write(b"go\n")
    process.stdin.flush()


def finish(process):
    assert process.wait(timeout=5) == 0


# Python mmap uses Windows named mappings directly. Exchange bytes at both ends.
with mmap.mmap(-1, 8192, tagname="Local\\" + name) as native:
    native[:4] = b"\xff\x00AB"
    native[-1] = 77
    with start("-e", r"""
        local shm = require("shm")
        local region = assert(shm.Open(NAME, 8192, "rw"))
        assert(region:Read(0,4) == "\xff\0AB" and region:Read(8191,1) == "M")
        assert(region:Write(0, "Lua\0"))
        local other = assert(shm.Create(NAME .. ".lua", 8192))
        assert(other:Write(8190, "XY"))
        print("ready")
        io.flush()
        assert(io.read() == "go")
        assert(other:Read(0,1) == "Z")
    """.replace("NAME", '"' + name + '"')) as peer:
        expect(peer, b"ready")
        assert native[:4] == b"Lua\0"
        with mmap.mmap(-1, 8192, tagname="Local\\" + name + ".lua") as other:
            assert other[-2:] == b"XY"
            other[0] = 90
            resume(peer)
            finish(peer)

# Terminate our own test child while it holds a named mutex. The observer retains
# a separate handle so the object survives until abandonment has been observed.
with start("-e", r"""
    local m = assert(require("shm").CreateMutex(NAME))
    assert(m:WithLock(1000, function()
        print("held")
        io.flush()
        io.read()
    end))
""".replace("NAME", '"' + name + '"')) as holder:
    expect(holder, b"held")
    with start("-e", r"""
        local shm = require("shm")
        local m = assert(shm.OpenMutex(NAME))
        local e = assert(shm.CreateEvent(NAME .. ".event"))
        local p = assert(shm.OpenProcess(PID))
        assert(assert(shm.OpenProcess(PID)):Close())
        local function failed(expected, value, code)
            assert(value == nil and expected == code)
        end
        local function unreachable() error("unexpected callback") end
        failed(shm.TIMEOUT, m:WithLock(5, unreachable))
        failed(shm.TIMEOUT, e:WaitOrExit(p, 0))
        assert(e:Signal() and e:WaitOrExit(p, 1000))
        print("watching")
        io.flush()
        failed(shm.EXITED, e:WaitOrExit(p, 5000))
        assert(e:Signal() and e:WaitOrExit(p, 0))
        failed(shm.EXITED, e:WaitOrExit(p, 0))
        failed(shm.ABANDONED, m:WithLock(1000, unreachable))
        assert(m:WithLock(1000, function() end))
        assert(m:Close() and e:Close() and p:Close())
    """.replace("NAME", '"' + name + '"').replace("PID", str(holder.pid))) as watcher:
        expect(watcher, b"watching")
        holder.kill()
        holder.wait(timeout=5)
        finish(watcher)

# Run the standalone examples with an embedded 1x1 PNG.
with tempfile.TemporaryDirectory() as temp:
    source, output = Path(temp) / "in.png", Path(temp) / "out.png"
    source.write_bytes(base64.b64decode(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="))
    with start(examples / "send.lua", name, source) as writer:
        expect(writer, b"ready")
        with start(examples / "receive.lua", name, output) as reader:
            expect(reader, b'{"media":"image/png"}')
            finish(reader)
        finish(writer)
    assert source.read_bytes() == output.read_bytes()
