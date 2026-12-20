-- GTA 6 Enhanced Save Manager v2.1.0 — 100% Silent Native Autosave Script for VISE (Luau)
-- Calls binary-verified GTA VI 1.0.2.1 native MISC::_REQUEST_AUTO_SAVE (0x84760FFBBA83E5AF)
-- directly on the game script tick thread:
--   • ZERO pause menu / ZERO unpausing
--   • ZERO keyboard inputs (no Esc, Up, Down, Enter)
--   • Works seamlessly while moving, driving, or in combat
--
-- Deployed automatically to <VODKA_DIR>/scripts/gta6_save_manager_autosave.luau

local cfg_ok, cfg = pcall(require, "save_mgr_cfg")
if not cfg_ok or type(cfg) ~= "table" then
    cfg = { enabled = true, interval_ms = 300000, request_nonce = 0 }
end

local NATIVE_REQUEST_AUTO_SAVE = "MISC::_REQUEST_AUTO_SAVE"
local NATIVE_IS_SAVE_IN_PROGRESS = "MISC::_IS_SAVE_IN_PROGRESS"
local NATIVE_IS_AUTO_SAVE_PENDING = "MISC::_IS_AUTO_SAVE_PENDING"

local last_handled_nonce = tonumber(vise.storage.get("last_handled_nonce")) or 0
local pending_request = false

if type(cfg.request_nonce) == "number" and cfg.request_nonce > last_handled_nonce then
    pending_request = true
end

local function try_silent_autosave(reason: string)
    if not vise.native.available() then
        return false
    end

    local ok_prog, in_prog = pcall(vise.native.call, NATIVE_IS_SAVE_IN_PROGRESS, "->b")
    if ok_prog and in_prog then
        return false
    end

    local ok_pend, is_pend = pcall(vise.native.call, NATIVE_IS_AUTO_SAVE_PENDING, "->b")
    if ok_pend and is_pend then
        return false
    end

    local ok_req, queued = pcall(vise.native.call, NATIVE_REQUEST_AUTO_SAVE, "->b")
    if ok_req then
        vise.log(string.format("GTA6SaveManager: silent _REQUEST_AUTO_SAVE (%s) -> %s", reason, tostring(queued)))
        return true
    end
    return false
end

vise.on_tick(function(_dt: number)
    if pending_request then
        if try_silent_autosave("manager_trigger") then
            pending_request = false
            last_handled_nonce = tonumber(cfg.request_nonce) or last_handled_nonce
            vise.storage.set("last_handled_nonce", last_handled_nonce)
        end
    end
end)

vise.log(string.format(
    "GTA6SaveManager: VISE silent autosave loaded (enabled=%s, nonce=%d)",
    tostring(cfg.enabled),
    tonumber(cfg.request_nonce) or 0
))
