local shm = require("shm")
local name = assert(arg[2])
assert(io.read() == "ready")
local region <close> = assert(shm.Open(name, 4 * 1024 * 1024, "r"))
local ready <close> = assert(shm.OpenEvent(name .. ".ready"))
local ack <close> = assert(shm.OpenEvent(name .. ".ack"))
for i = -100, 2000 + 96 - 1 do
    local size = i < 2000 and 64 or region:Size()
    assert(ready:Wait(5000))
    local payload = assert(region:Read(0, size))
    assert(payload:byte(size) == 77)
    assert(ack:Signal())
end
