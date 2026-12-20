#pragma once
#include <cstdint>

namespace gta6_hook {

// Real-time player & gameplay safety flags evaluated before any silent autosave.
struct SafetyGuardState {
    bool in_mission;       // True while inside a scripted mission / objective lock
    int32_t wanted_level;  // Must be 0
    bool in_combat;        // True during active gunfire / melee / damage cooldown
    bool in_cutscene;      // True during scripted or rendered cutscenes
    bool is_loading;       // True during transitions, fades, or streaming loads
    bool player_alive;     // Must be true
    bool in_free_roam;     // Must be true
};

// Signature verification summary returned to the Python Save Manager bridge.
struct SignatureStatus {
    bool verified;
    uint32_t matched_save_fn_count;
    uint32_t matched_guard_state_count;
    const char* vodka_build_hint;
};

constexpr const char* kHookPipeName = R"(\\.\pipe\GTA6SaveMgrHook)";

}  // namespace gta6_hook
