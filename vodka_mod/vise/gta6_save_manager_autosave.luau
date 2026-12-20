-- GTA 6 Enhanced Save Manager v3.1.0 - 100% Silent Native Autosave (VISE Luau)
-- Calls GTA VI native MISC::_REQUEST_AUTO_SAVE on the game script tick thread:
--   * ZERO pause menu / ZERO unpausing
--   * ZERO keyboard inputs (no Esc, Up, Down, Enter)
--   * Works seamlessly while moving, driving, or in combat

local cfg_ok, cfg = pcall(require, "save_mgr_cfg")
if not cfg_ok or type(cfg) ~= "table" then
    cfg = { enabled = false, interval_ms = 300000, request_nonce = 0 }
end

local last_handled_nonce = tonumber(vise.storage.get("last_handled_nonce")) or 0
local pending_request = (type(cfg.request_nonce) == "number" and cfg.request_nonce > last_handled_nonce)
local elapsed_sec = 0.0

local function try_silent_autosave(reason: string)
    if not vise.native.available() then
        return false
    end

    local ok_prog, in_prog = pcall(vise.native.call, "MISC::_IS_SAVE_IN_PROGRESS", "->b")
    if ok_prog and in_prog then
        return false
    end

    local ok_pend, is_pend = pcall(vise.native.call, "MISC::_IS_AUTO_SAVE_PENDING", "->b")
    if ok_pend and is_pend then
        return false
    end

    local ok_req, queued = pcall(vise.native.call, "MISC::_REQUEST_AUTO_SAVE", "->b")
    if ok_req then
        vise.log(string.format("GTA6SaveManager: silent _REQUEST_AUTO_SAVE (%s) -> %s", reason, tostring(queued)))
        return true
    end
    return false
end

vise.on_tick(function(dt: number)
    if pending_request then
        if try_silent_autosave("manager_trigger") then
            pending_request = false
            elapsed_sec = 0.0
            last_handled_nonce = tonumber(cfg.request_nonce) or last_handled_nonce
            vise.storage.set("last_handled_nonce", last_handled_nonce)
        end
        return
    end

    if cfg.enabled then
        elapsed_sec = elapsed_sec + (dt or 0.016)
        local target_sec = (tonumber(cfg.interval_ms) or 300000) / 1000.0
        if elapsed_sec >= target_sec then
            if try_silent_autosave("timed_interval") then
                elapsed_sec = 0.0
            end
        end
    end
end)

vise.log(string.format(
    "GTA6SaveManager: VISE silent autosave ready (enabled=%s, interval_ms=%d, nonce=%d)",
    tostring(cfg.enabled),
    tonumber(cfg.interval_ms) or 300000,
    tonumber(cfg.request_nonce) or 0
))
