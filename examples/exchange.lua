local shm = require("shm")
local capacity = 65536
local name = assert(arg[2], "usage: lua exchange.lua send|receive NAME [--pipe]")
assert(arg[1] == "send" or arg[1] == "receive")
local send = arg[1] == "send"
if not send and arg[3] == "--pipe" then assert(io.read() == "ready") end

local function connect()
    if send then return shm.Create(name, capacity) end
    return shm.Open(name, capacity, "r")
end
local region <close> = assert(connect())
local mutex <close> = assert((send and shm.CreateMutex or shm.OpenMutex)(name .. ".lock"))
local event = send and shm.CreateEvent or shm.OpenEvent
local ready <close> = assert(event(name .. ".ready"))
local ack <close> = assert(event(name .. ".ack"))
if send then
    print("ready")
    io.flush()
end

local bytes = {}
for i = 0, 255 do bytes[i+1] = string.char(i) end
local pattern = table.concat(bytes):rep(256)
for seq, length in ipairs({0, 257, capacity - 8}) do
    local expected = pattern:sub(1, length)
    if send then
        local message = string.pack("<I4I4", seq, length) .. expected
        assert(mutex:WithLock(2000, function()
            assert(region:Write(0, message))
        end))
        assert(ready:Signal())
        assert(ack:Wait(15000))
    else
        assert(ready:Wait(15000))
        local payload
        assert(mutex:WithLock(2000, function()
            local header = assert(region:Read(0, 8))
            local index, n = string.unpack("<I4I4", header)
            assert(index == seq and n == length)
            payload = assert(region:Read(8, n))
        end))
        assert(payload == expected)
        assert(ack:Signal())
    end
end
