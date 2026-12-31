-- Local appearance test. No outgoing packets. Restore the camera on exit.
addon.name = 'naul'
addon.author = 'SoulspireXI'
addon.version = '1.2.1'
addon.desc = 'Preview Naul with /naul on, /naul up, /naul down and /naul off.'

local zoneIn, zoneOut, appearance = 10, 11, 81
local naul = string.char(0x4F, 0x09) -- model 2383
local monster = string.char(255, 255)
local original, owner, wanted, retry, beforeRequest
local lift, distance = { roam = 45, lock = 4 }, 2.15
local sides = { left = -20, center = 0, right = 20 }
local side = 'center'
local view

local function say(message)
    print('[Naul] ' .. message)
end

local function mode()
    local target = vana.game.target()
    return target and target.locked and 'lock' or 'roam'
end

-- Match VanaCore's fallback for invalid or out-of-range camera settings.
local function number(key, default, low, high)
    local value = tonumber(vana.config.get('camera', key, ''))
    if value and value >= low and value <= high then return value end
    return default
end

local function offset(axis)
    return number('offset.' .. axis, 0, -45, 45)
end

local function clampOffset(value)
    return math.max(-45, math.min(45, value))
end

local function camera(active)
    if not vana.camera or not vana.camera.preview then return end
    local get, set = vana.config.get, vana.config.set
    if not active then
        if not view then return end
        -- Preserve any preferences the player changed in /vana during the preview.
        vana.camera.preview('offset.x', offset('x'))
        vana.camera.preview('offset.y', offset('y'))
        vana.camera.preview('battle.distance', number('battle.distance', 1, 0.1, 10))
        if view.changed and get('camera', 'zoom') == 'distance' then
            if not set('camera', 'zoom', view.zoom) then say('Check True Zoom in /vana. Restore failed.') end
        end
        view = nil
        return
    end
    if not view then
        view = {
            zoom = get('camera', 'zoom'),
            x = offset('x'),
            y = offset('y'),
            distance = number('battle.distance', 1, 0.1, 10),
        }
        local zoom = (view.zoom or 'game'):lower()
        if zoom ~= 'distance' and zoom ~= '1' and zoom ~= 'on' then
            view.changed = set('camera', 'zoom', 'distance')
            if not view.changed then say('Enable True Zoom for lock-on distance.') end
        end
    end
    -- VanaCore rereads settings on the next frame after a zoom change.
    local key = mode()
    local shift = key == 'lock' and sides[side] or 0
    vana.camera.preview('offset.x', clampOffset(view.x + shift))
    vana.camera.preview('offset.y', clampOffset(view.y + lift[key]))
    vana.camera.preview('battle.distance', math.max(0.1, math.min(10, view.distance * distance)))
end

local function clear()
    if wanted then camera(false) end
    original, owner, wanted, retry = nil, nil, nil, nil
end

-- Tag our own local requests in the two padding bytes after the nine look
-- words. VanaCore can present the same request again if a buffer fills up.
local function show(look, tag)
    vana.packets.inject(true, appearance, string.rep('\0', 4) .. look .. tag)
end

local function current()
    local login, entered = vana.packets.last(true, zoneIn)
    local _, left = vana.packets.last(true, zoneOut)
    if not login or #login < 86 or not entered or (left and left >= entered) then return end
    local a, b, c, d = login:byte(5, 8)
    if a + 256 * (b + 256 * (c + 256 * d)) ~= vana.game.self() then return end
    local packet, at = vana.packets.last(true, appearance)
    if packet and at and at > entered then return packet:sub(5, 22), packet:sub(23, 24), at end
    return login:sub(69, 86), nil, entered
end

local function start()
    if wanted then return end
    local id, _, _, _, _, _, status = vana.game.self()
    if not id or (status ~= 0 and status ~= 1) then return say('Stand or engage first.') end
    local look, tag, at = current()
    if tag == 'N+' then
        -- Off followed by on before the restore reaches the game.
        if not original or id ~= owner then
            retry = true -- wait for the previous instance's restore on reload
            return say('Waiting for the original appearance.')
        end
        look = original
    end
    if not look or #look ~= 18 or look:byte(2) < 1 or look:byte(2) > 8 or look:sub(17) == monster then
        return say('Waiting for your normal player appearance.')
    end
    -- VanaCore timestamps each delivered packet monotonically. The previous
    -- preview can still be cached when off and on are pressed in one frame.
    beforeRequest = at
    original, owner, wanted, retry = look, id, true, nil
    show(naul .. look:sub(3, 16) .. monster, 'N+')
    say('Naul requested. Adjust with /naul up or /naul down.')
end

local function stop()
    retry = nil
    if wanted then camera(false) end
    wanted = false
    local _, tag = current()
    if original and tag == 'N+' and vana.game.self() == owner then show(original, 'N-') end
end

vana.events.on('command', function(e)
    local cmd, arg = e.command:lower():match('^%s*(%S+)%s*(.-)%s*$')
    if cmd ~= '/naul' then return end
    if arg == 'on' then
        start()
    elseif arg == 'off' then
        stop()
    elseif wanted and (arg == 'up' or arg == 'down') then
        local key = mode()
        -- Step from the visible position, even if the saved offset plus
        -- our default was already outside the game's display range.
        local base = view and view.y or offset('y')
        local height = clampOffset(base + lift[key])
        height = clampOffset(height + (arg == 'up' and 5 or -5))
        lift[key] = height - base
        say(key .. ' position ' .. height .. '%')
    elseif wanted and sides[arg] then
        side = arg
        say('Lock-on position ' .. side)
    elseif wanted and (arg == 'far' or arg == 'near') then
        distance = math.max(0.75, math.min(3, distance + (arg == 'far' and 0.15 or -0.15)))
        say(string.format('Lock-on distance %.2fx', distance))
    else
        say((wanted and 'Active' or 'Inactive') .. ' | /naul on, up, down, far, near, left, center, right, off')
    end
    return true
end)

vana.events.on('packet_in', function(e)
    if e.id == zoneIn or e.id == zoneOut or (e.id == appearance and not e.injected) then
        if not e.blocked then clear() end
    elseif e.id == appearance and e.injected then
        local tag = e.data:sub(23, 24)
        if tag == 'N+' then
            if not wanted or owner ~= vana.game.self() then return true end
            if e.blocked then clear() end
        elseif tag == 'N-' then
            local _, last = current()
            -- A fresh N+ can still be delayed or blocked. Deliver the queued
            -- restore first so a rejected restart cannot leave the old model.
            if last ~= 'N+' then return true end
            if e.blocked then say('Restore blocked. Try /naul off again.') end
        end
    end
end)

vana.events.on('present', function()
    -- Do not change zoom for a blocked, requeued or immediately cancelled request.
    if wanted then
        if view then
            camera(true)
        else
            local _, tag, at = current()
            if tag == 'N+' and at > beforeRequest then camera(true) end
        end
    end
    if retry then
        local _, tag = current()
        if tag == 'N-' then retry = nil start() end
    end
end)

vana.events.on('unload', function()
    if wanted then stop() end
end)
