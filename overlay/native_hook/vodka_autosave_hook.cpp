// GTA 6 Enhanced Save Manager — Phase 4 Optional Silent Autosave Hook DLL
// Target Runtime: VODKA v0.8.1 (vodka.exe)
//
// Safety Contract:
//   1. Never patches or invokes any internal function pointer unless AOB signature
//      scanning resolves EXACTLY ONE unique match in vodka.exe.
//   2. Always verifies all free-roam safety guards before triggering a silent save:
//      !in_mission && wanted_level == 0 && !in_combat && !in_cutscene &&
//      !is_loading && player_alive && in_free_roam.
//   3. Communicates with the standalone Save Manager companion via named pipe
//      \\.\pipe\GTA6SaveMgrHook; if signatures fail after a VODKA update,
//      exits cleanly so the companion app stays in Safe Mode without crashing.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "vodka_autosave_hook.h"

namespace {

using TriggerInternalSaveFn = bool(__fastcall*)(int32_t slot_index);

std::atomic<bool> g_running{false};
std::thread g_ipc_thread;
TriggerInternalSaveFn g_save_fn = nullptr;
const gta6_hook::SafetyGuardState* g_guard_state = nullptr;
bool g_signatures_verified = false;

// Unverified placeholder patterns — intentionally empty until verified against
// a live VODKA v0.8.1 debugging session. Empty pattern => 0 matches => safe refusal.
constexpr uint8_t kSaveFnPattern[] = {};
constexpr const char* kSaveFnMask = "";

std::vector<uintptr_t> ScanModulePattern(
    HMODULE mod, const uint8_t* pattern, const char* mask) {
    std::vector<uintptr_t> hits;
    const size_t len = std::strlen(mask);
    if (!mod || len == 0) {
        return hits;
    }

    MODULEINFO mi{};
    if (!GetModuleInformation(GetCurrentProcess(), mod, &mi, sizeof(mi))) {
        return hits;
    }

    const auto* base = static_cast<const uint8_t*>(mi.lpBaseOfDll);
    const size_t size = static_cast<size_t>(mi.SizeOfImage);
    if (size < len) {
        return hits;
    }

    for (size_t i = 0; i <= size - len; ++i) {
        bool match = true;
        for (size_t j = 0; j < len; ++j) {
            if (mask[j] != '?' && base[i + j] != pattern[j]) {
                match = false;
                break;
            }
        }
        if (match) {
            hits.push_back(reinterpret_cast<uintptr_t>(base + i));
        }
    }
    return hits;
}

bool VerifyRuntimeSignatures() {
    HMODULE vodka_mod = GetModuleHandleW(nullptr);
    auto save_hits = ScanModulePattern(vodka_mod, kSaveFnPattern, kSaveFnMask);
    if (save_hits.size() != 1) {
        // Strict uniqueness check: refuse to hook if 0 or ambiguous matches.
        g_save_fn = nullptr;
        g_guard_state = nullptr;
        g_signatures_verified = false;
        return false;
    }
    g_save_fn = reinterpret_cast<TriggerInternalSaveFn>(save_hits[0]);
    g_signatures_verified = (g_save_fn != nullptr && g_guard_state != nullptr);
    return g_signatures_verified;
}

bool EvaluateSafetyGuards(std::string& out_reason) {
    if (!g_signatures_verified || !g_guard_state) {
        out_reason = "Signatures not verified for this VODKA build";
        return false;
    }
    const auto& s = *g_guard_state;
    if (s.in_mission) { out_reason = "in_mission"; return false; }
    if (s.wanted_level > 0) { out_reason = "wanted_level"; return false; }
    if (s.in_combat) { out_reason = "in_combat"; return false; }
    if (s.in_cutscene) { out_reason = "in_cutscene"; return false; }
    if (s.is_loading) { out_reason = "is_loading"; return false; }
    if (!s.player_alive) { out_reason = "player_not_alive"; return false; }
    if (!s.in_free_roam) { out_reason = "not_in_free_roam"; return false; }
    out_reason = "ok";
    return true;
}

std::string HandleCommand(const std::string& req) {
    if (req.find("\"PING\"") != std::string::npos) {
        return std::string("{\"ok\":true,\"verified\":") +
               (g_signatures_verified ? "true" : "false") + "}\n";
    }
    if (req.find("\"SAFETY_CHECK\"") != std::string::npos) {
        std::string reason;
        bool safe = EvaluateSafetyGuards(reason);
        if (!g_guard_state) {
            return "{\"ok\":false,\"error\":\"unverified_build\"}\n";
        }
        const auto& s = *g_guard_state;
        std::ostringstream oss;
        oss << "{\"ok\":" << (safe ? "true" : "false")
            << ",\"in_mission\":" << (s.in_mission ? "true" : "false")
            << ",\"wanted_level\":" << s.wanted_level
            << ",\"in_combat\":" << (s.in_combat ? "true" : "false")
            << ",\"in_cutscene\":" << (s.in_cutscene ? "true" : "false")
            << ",\"is_loading\":" << (s.is_loading ? "true" : "false")
            << ",\"player_alive\":" << (s.player_alive ? "true" : "false")
            << ",\"in_free_roam\":" << (s.in_free_roam ? "true" : "false")
            << ",\"reason\":\"" << reason << "\"}\n";
        return oss.str();
    }
    if (req.find("\"TRIGGER_SAVE\"") != std::string::npos) {
        std::string reason;
        if (!EvaluateSafetyGuards(reason)) {
            return "{\"ok\":false,\"error\":\"" + reason + "\"}\n";
        }
        bool ok = g_save_fn ? g_save_fn(14) : false;
        return std::string("{\"ok\":") + (ok ? "true" : "false") + "}\n";
    }
    return "{\"ok\":false,\"error\":\"unknown_command\"}\n";
}

void IpcServerLoop() {
    VerifyRuntimeSignatures();
    while (g_running.load()) {
        HANDLE pipe = CreateNamedPipeA(
            gta6_hook::kHookPipeName,
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1, 4096, 4096, 0, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            Sleep(500);
            continue;
        }
        if (ConnectNamedPipe(pipe, nullptr) || GetLastError() == ERROR_PIPE_CONNECTED) {
            char buf[1024]{};
            DWORD read_bytes = 0;
            if (ReadFile(pipe, buf, sizeof(buf) - 1, &read_bytes, nullptr) && read_bytes > 0) {
                std::string resp = HandleCommand(std::string(buf, read_bytes));
                DWORD written = 0;
                WriteFile(pipe, resp.c_str(), static_cast<DWORD>(resp.size()), &written, nullptr);
                FlushFileBuffers(pipe);
            }
        }
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        g_running.store(true);
        g_ipc_thread = std::thread(IpcServerLoop);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_running.store(false);
        if (g_ipc_thread.joinable()) {
            g_ipc_thread.detach();
        }
    }
    return TRUE;
}
