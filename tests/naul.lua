-- Run from the client repository with LuaJIT. Simulate buffered delivery,
-- including a second packet_in callback after a full receive buffer.
local events, cache, queue, seen = {}, {}, {}, {}
local writes, denyWrite, noTarget = 0, false, false
local id, status, locked, at = 0x12345678, 0, false, 10
local settings, camera = { ['offset.y'] = '-3', ['battle.distance'] = '1.2' }, {}
local function remember(key, data)
    at = at + 1
    cache[key] = {data, at}
end
addon = {}
vana = {
    events = { on = function(key, fn) events[key] = fn end },
    config = {
        get = function(_, k, def) return settings[k] or def end,
        set = function(_, k, v)
            assert(k == 'zoom')
            writes = writes + 1
            if denyWrite then return false end
            settings[k] = v
            return true
        end,
    },
    camera = { preview = function(k, v) camera[k] = v end },
    game = {
        self = function() return id, 1, 14, 10, 0, 0, status end,
        target = function() if not noTarget then return { locked = locked } end end,
    },
    packets = {
        last = function(incoming, key)
            assert(incoming)
            local data = cache[key]
            if data then return data[1], data[2] end
        end,
        inject = function(incoming, key, data)
            assert(incoming and key == 81 and #data == 24)
            queue[#queue + 1] = data
        end,
    },
}
local function load() dofile('addons/vanacore/naul/naul.lua') end
local function command(arg)
    assert(events.command({ command = '  /naul ' .. arg }))
end
local function flush(full, blocked, onlyOne)
    while queue[1] do
        local data = queue[1]
        local deny = events.packet_in({ injected = true, id = 81, data = data, blocked = blocked })
        if not blocked and not deny then
            if full then return end
            remember(81, data)
            seen[#seen + 1] = data:sub(5, 22)
        end
        table.remove(queue, 1)
        if onlyOne then return end
    end
end
local function login(race)
    local look = string.char(2, race) .. 'abcdefghijklmnop'
    remember(10, 'head' .. string.char(120, 86, 52, 18) .. string.rep('\0', 60) .. look)
    return look
end
local function roundtrip()
    command('on')
    flush()
    events.present()
    assert(seen[#seen] == '\79\9abcdefghijklmn\255\255')
end
load()
assert(not events.command({command = '/naulx on'}))
command('on')
assert(#queue == 0)
for race = 1, 8 do
    local original = login(race)
    roundtrip()
    command('off')
    flush()
    assert(seen[#seen] == original and settings.zoom == nil)
end
local current = '\2\5abcdefghijklmnop'
remember(81, 'head' .. current .. '\0\0')
roundtrip()
assert(camera['offset.y'] == 42 and settings.zoom == 'distance')
command('up')
events.present()
assert(camera['offset.y'] == 45, 'cannot reach the ceiling with a negative base')
command('down')
events.present()
assert(camera['offset.y'] == 40)
locked = true
events.present()
assert(camera['offset.y'] == 1 and math.abs(camera['battle.distance'] - 2.58) < 0.001)
assert(camera['offset.x'] == 0)
for _, case in ipairs({{'left', -20}, {'center', 0}, {'right', 20}}) do
    command(case[1])
    events.present()
    assert(camera['offset.x'] == case[2])
end
command('far')
command('up')
events.present()
assert(camera['offset.y'] == 6 and math.abs(camera['battle.distance'] - 2.76) < 0.001)
locked = false
events.present()
assert(camera['offset.x'] == 0)
assert(camera['offset.y'] == 40)
locked = true
events.present()
assert(camera['offset.x'] == 20)
command('off')
local writeCount = writes
command('on')
events.present()
assert(writes == writeCount, 'stale Naul packet enabled zoom before delivery')
flush(true)
events.present()
assert(writes == writeCount, 'buffer-full retry enabled zoom')
flush()
events.present()
assert(settings.zoom == 'distance' and camera['offset.x'] == 20)
events.unload()
assert(settings.zoom == nil and camera['offset.x'] == 0 and camera['offset.y'] == -3)
locked = false
load()
command('on')
flush()
events.present()
flush()
events.present()
assert(settings.zoom == 'distance' and camera['offset.y'] == 42)
assert(seen[#seen] == '\79\9abcdefghijklmn\255\255')
command('off')
flush()
assert(seen[#seen] == current and settings.zoom == nil)
assert(camera['offset.x'] == 0 and camera['offset.y'] == -3 and camera['battle.distance'] == 1.2)
-- If the new request is rejected after a rapid restart, the old
-- restore must have been delivered and zoom must stay off.
roundtrip()
command('off')
command('on')
local stopped = writes
events.present()
flush(false, false, true)
assert(seen[#seen] == current)
flush(false, true)
events.present()
assert(writes == stopped and settings.zoom == nil)
local n, before = #seen, writes
command('on')
command('off')
flush()
assert(#seen == n)
for _, key in ipairs({10, 11, 81}) do
    login(2)
    command('on')
    flush(true)
    events.present()
    events.packet_in({id = key})
    remember(key, 'head' .. current .. '\0\0')
    flush()
    assert(#seen == n and settings.zoom == nil)
end
login(1)
command('on')
flush(false, true)
assert(#seen == n and settings.zoom == nil)
assert(writes == before, 'cancelled/blocked preview changed zoom')
settings.zoom = 'on'
roundtrip()
events.packet_in({id = 81, blocked = true})
command('off')
flush(true)
events.packet_in({id = 81})
remember(81, 'head' .. current .. '\0\0')
flush()
assert(#seen == n + 1 and settings.zoom == 'on')
-- Reapply preview after a native INI refresh and preserve edits made in /vana.
load()
noTarget = true
roundtrip()
settings['offset.x'] = '-8'
settings['offset.y'], settings['battle.distance'], settings.zoom = '12', '2', '0'
camera['offset.x'], camera['offset.y'], camera['battle.distance'] = -8, 12, 2
events.present()
assert(camera['offset.x'] == 0 and camera['offset.y'] == 42 and math.abs(camera['battle.distance'] - 2.58) < 0.001)
command('off')
flush()
assert(camera['offset.x'] == -8 and camera['offset.y'] == 12 and camera['battle.distance'] == 2 and settings.zoom == '0')

settings['offset.y'], settings['battle.distance'] = '46', '0'
for _, value in ipairs({'game', '0'}) do
    settings.zoom = value
    roundtrip()
    assert(camera['offset.y'] == 45 and camera['battle.distance'] == 2.15)
    command('off')
    flush()
    assert(settings.zoom == value and camera['offset.y'] == 0 and camera['battle.distance'] == 1)
end
denyWrite = true
roundtrip()
assert(settings.zoom == '0')
for _ = 1, 20 do command('near') command('down') end
events.present()
assert(camera['offset.y'] == -45 and camera['battle.distance'] == 0.75)
command('off')
flush()
denyWrite = false
roundtrip()
settings.zoom = 'on'
command('off')
flush()
assert(settings.zoom == 'on')
-- A positive base starts at the ceiling. Down must work immediately.
noTarget, locked = false, false
for _, key in ipairs({10, 11, 81}) do
    load()
    login(1)
    settings.zoom = 'game'
    settings['offset.x'], settings['offset.y'] = '30', '20'
    settings['battle.distance'] = '6'
    roundtrip()
    assert(camera['offset.y'] == 45 and camera['battle.distance'] == 10)
    command('down')
    command('right')
    events.present()
    assert(camera['offset.y'] == 40 and camera['offset.x'] == 30)
    locked = true
    events.present()
    assert(camera['offset.x'] == 45 and camera['offset.y'] == 24)
    events.packet_in({id = key})
    assert(settings.zoom == 'game' and camera['offset.x'] == 30)
    assert(camera['offset.y'] == 20 and camera['battle.distance'] == 6)
    locked = false
end
load()
login(1)
settings['offset.x'], settings['offset.y'], settings['battle.distance'] = '-46', '-20', '0.1'
roundtrip()
for i = 1, 4 do
    command('up')
    events.present()
    assert(camera['offset.y'] == 25 + 5 * i)
end
for _ = 1, 12 do command('near') end
events.present()
assert(camera['offset.x'] == 0 and camera['battle.distance'] == 0.1)
denyWrite = true
local message, oldPrint = nil, print
print = function(text) message = text end
command('off')
print = oldPrint
assert(message and message:find('Restore failed', 1, true))
denyWrite = false
flush()
status = 2
command('on')
status, id = 0, 42
command('on')
assert(#queue == 0)
print('Naul appearance, delayed delivery and camera tests passed')
