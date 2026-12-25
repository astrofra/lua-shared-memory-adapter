package.cpath = "./?.dll"
local shm = require("shm")
assert(shm == require("shm"))
assert(shm.AbiVersion() == 0x10000 and shm.OK == 1 and shm.TIMEOUT == 0)
local base = "lua-shm-é-" .. tostring({}):match("%x+$") .. math.random(10000000)
local function error_is(expected, value, code, message)
    assert(value == nil and code == expected and type(message) == "string",
           ("expected %s, got %s (%s)"):format(expected, code, message))
end

for _, name in ipairs({"", "a\0b", "Local\\thing", "\xff", ("ø"):rep(241)}) do
    error_is(shm.INVALID, shm.Create(name, 8))
end
error_is(shm.INVALID, shm.OpenProcess(0))
error_is(shm.RANGE, shm.Create(base, 0))
error_is(shm.NOT_FOUND, shm.Open(base, 1, "r"))
error_is(shm.INVALID, shm.Open(base, 1, "rw\0"))
assert(not pcall(shm.Create, base, 1.5))
assert(not pcall(shm.Create, base, -1))
assert(not pcall(shm.Create, base, "4"))
assert(not pcall(shm.Create, 123, 8))

local bytes = {}
for i = 0, 255 do bytes[i+1] = string.char(i) end
local payload = table.concat(bytes):rep(16385) .. "\0"
local size = #payload + 1
local name = base .. ("ø"):rep(240 - utf8.len(base))
local r = assert(shm.Create(name, size))
local reader = assert(shm.Open(name, size, "r"))
assert(r:Size() == size)
assert(r:Write(1, payload))
assert(reader:Read(1, #payload) == payload)
assert(reader:Read(0, 1) == "\0")
assert(reader:Read(size, 0) == "")
assert(r:Write(size, ""))
error_is(shm.EXISTS, shm.Create(name, size))
error_is(shm.NAME_CONFLICT, shm.CreateMutex(name))
error_is(shm.ACCESS, reader:Write(0, payload))
error_is(shm.RANGE, r:Write(2, payload))
error_is(shm.RANGE, reader:Read(1, math.maxinteger))
error_is(shm.RANGE, reader:Read(math.maxinteger, 1))
assert(not pcall(r.Write, r, 0, 10))
assert(not pcall(r.Read, r, 0, -1))
assert(r:Close() and r:Close())
error_is(shm.STATE, r:Read(0, 0))
error_is(shm.STATE, r:Write(0, ""))
error_is(shm.STATE, r:Size())
assert(reader:Read(1, #payload) == payload)
assert(reader:Close())

local mutex <close> = assert(shm.CreateMutex(base))
local second <close> = assert(shm.OpenMutex(base))
error_is(shm.EXISTS, shm.CreateMutex(base))
local ok, msg = pcall(mutex.WithLock, mutex, 5, function()
    error_is(shm.STATE, mutex:Close())
    error("intentional failure")
end)
assert(not ok and msg:find("intentional failure"))
local co = coroutine.create(function()
    mutex:WithLock(5, function() coroutine.yield() end)
end)
assert(not coroutine.resume(co))
assert(mutex:WithLock(0, function() end))
assert(mutex:Close()) -- also checks lock accounting after both failures
error_is(shm.STATE, mutex:WithLock(0, function() error("unreachable") end))
assert(second:WithLock(1, function() end))

local event <close> = assert(shm.CreateEvent(base .. "-event"))
local peer <close> = assert(shm.OpenEvent(base .. "-event"))
assert(event:Signal() and peer:Wait(0))
error_is(shm.TIMEOUT, peer:Wait(1))
assert(not pcall(event.Wait, event, 0xffffffff))
assert(not pcall(event.WaitOrExit, event, mutex, 1))
assert(not pcall(event.Wait, second, 0))
assert(event:Close())
error_is(shm.STATE, event:Signal())

for i = 1, 50 do
    assert(shm.Create(name, 128))
    collectgarbage("collect")
end
error_is(shm.NOT_FOUND, shm.Open(name, 1, "r"))
