-- Run from the client repository with LuaJIT. Simulate buffered delivery,
-- including a second packet_in callback after a full receive buffer.
local events, cache, queue, seen = {}, {}, {}, {}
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
        set = function(_, k, v) assert(k == 'zoom') settings[k] = v return true end,
    },
    camera = { preview = function(k, v) camera[k] = v end },
    game = {
        self = function() return id, 1, 14, 10, 0, 0, status end,
        target = function() return { locked = locked } end,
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
local function flush(full, blocked)
    while queue[1] do
        local data = queue[1]
        local deny = events.packet_in({ injected = true, id = 81, data = data, blocked = blocked })
        if not blocked and not deny then
            if full then return end
            remember(81, data)
            seen[#seen + 1] = data:sub(5, 22)
        end
        table.remove(queue, 1)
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
assert(camera['offset.y'] == 19 and settings.zoom == 'distance')
locked = true
events.present()
assert(camera['offset.y'] == 1 and math.abs(camera['battle.distance'] - 1.86) < 0.001)
command('far')
command('up')
events.present()
assert(camera['offset.y'] == 6 and math.abs(camera['battle.distance'] - 2.04) < 0.001)
locked = false
events.present()
assert(camera['offset.y'] == 19)
command('off')
roundtrip()
events.unload()
load()
command('on')
flush()
events.present()
flush()
assert(seen[#seen] == '\79\9abcdefghijklmn\255\255')
command('off')
flush()
assert(seen[#seen] == current and settings.zoom == nil)
assert(camera['offset.y'] == -3 and camera['battle.distance'] == 1.2)
local n = #seen
command('on')
command('off')
flush()
assert(#seen == n)
for _, key in ipairs({10, 11, 81}) do
    login(2)
    command('on')
    flush(true)
    events.packet_in({id = key})
    remember(key, 'head' .. current .. '\0\0')
    flush()
    assert(#seen == n and settings.zoom == nil)
end
login(1)
command('on')
flush(false, true)
assert(#seen == n and settings.zoom == nil)
settings.zoom = 'on'
roundtrip()
events.packet_in({id = 81, blocked = true})
command('off')
flush(true)
events.packet_in({id = 81})
remember(81, 'head' .. current .. '\0\0')
flush()
assert(#seen == n + 1 and settings.zoom == 'on')
status = 2
command('on')
status, id = 0, 42
command('on')
assert(#queue == 0)
print('Naul appearance, delayed delivery and camera tests passed')
