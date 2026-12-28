#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "asav_parser.h"
#include "json_mini.h"
#include "mission_art.h"
#include "ttdb_extractor.h"

namespace fs = std::filesystem;

namespace savemgr {

inline const char* kAppVersion = "4.3.0";
inline constexpr int kMaxAutosaveIntervalMin = 525600;  // Up to 1 year (365 days), safe in int64_t ms

inline std::string Trim(std::string s) {
    auto is_ws = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && is_ws((unsigned char)s.front())) s.erase(s.begin());
    while (!s.empty() && is_ws((unsigned char)s.back())) s.pop_back();
    return s;
}

inline std::string ToUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    }
    return s;
}

inline std::string StripQuotes(std::string s) {
    s = Trim(std::move(s));
    if (s.size() >= 2 &&
        ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

inline bool IsUnboundHotkey(const std::string& raw) {
    std::string k = ToUpperAscii(Trim(raw));
    return k == "UNBOUND" || k == "NONE" || k == "OFF" || k == "DISABLED";
}

inline int ParseVirtualKey(const std::string& raw, int fallback_vk) {
    std::string k = ToUpperAscii(Trim(raw));
    if (k.empty()) return fallback_vk;
    if (IsUnboundHotkey(k)) return 0;
    if (k == "INSERT" || k == "INS") return VK_INSERT;
    if (k == "HOME") return VK_HOME;
    if (k == "END") return VK_END;
    if (k == "PAGEUP" || k == "PGUP") return VK_PRIOR;
    if (k == "PAGEDOWN" || k == "PGDN") return VK_NEXT;
    if (k == "PAUSE" || k == "PAUSEBREAK") return VK_PAUSE;
    if (k == "SCROLLLOCK" || k == "SCROLL") return VK_SCROLL;
    if (k.size() >= 2 && k[0] == 'F') {
        bool all_dig = true;
        for (size_t i = 1; i < k.size(); ++i) {
            if (k[i] < '0' || k[i] > '9') { all_dig = false; break; }
        }
        if (all_dig) {
            int n = std::atoi(k.c_str() + 1);
            if (n >= 1 && n <= 12) return VK_F1 + (n - 1);
        }
    }
    if (k.size() == 4 && k.rfind("NUM", 0) == 0 && k[3] >= '0' && k[3] <= '9') {
        return VK_NUMPAD0 + (k[3] - '0');
    }
    if (k.size() == 1 && ((k[0] >= 'A' && k[0] <= 'Z') || (k[0] >= '0' && k[0] <= '9'))) {
        return (int)(unsigned char)k[0];
    }
    if (k.size() > 2 && k[0] == '0' && k[1] == 'X') {
        char* endp = nullptr;
        long val = std::strtol(k.c_str() + 2, &endp, 16);
        if (endp != k.c_str() + 2 && val > 0 && val < 255) return (int)val;
    }
    return fallback_vk;
}

inline std::string Utf8FromWide(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::wstring WideFromUtf8(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

inline std::string ExpandEnvUtf8(const wchar_t* expr) {
    wchar_t buf[1024] = {};
    DWORD n = ExpandEnvironmentStringsW(expr, buf, 1024);
    if (n == 0 || n >= 1024) return "";
    return Utf8FromWide(buf);
}

inline std::string GetModulePathUtf8(HMODULE mod) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = GetModuleFileNameW(mod, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= (DWORD)(sizeof(buf) / sizeof(buf[0]))) return "";
    return Utf8FromWide(std::wstring(buf, n));
}

inline std::string GetEnvUtf8(const wchar_t* name) {
    wchar_t buf[2048] = {};
    DWORD n = GetEnvironmentVariableW(name, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= (DWORD)(sizeof(buf) / sizeof(buf[0]))) return "";
    return Utf8FromWide(std::wstring(buf, n));
}

inline std::string NowIsoUtc() {
    std::time_t t = std::time(nullptr);
    std::tm gmt = {};
    gmtime_s(&gmt, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &gmt);
    return buf;
}

inline std::string NowCompactStamp() {
    std::time_t t = std::time(nullptr);
    std::tm gmt = {};
    gmtime_s(&gmt, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &gmt);
    return buf;
}

inline uint64_t DirSizeBytes(const fs::path& p) {
    std::error_code ec;
    uint64_t tot = 0;
    if (fs::is_regular_file(p, ec)) return fs::file_size(p, ec);
    if (fs::is_directory(p, ec)) {
        for (const auto& e : fs::recursive_directory_iterator(p, ec)) {
            if (e.is_regular_file(ec)) tot += fs::file_size(e.path(), ec);
        }
    }
    return tot;
}

inline std::string FormatBytes(uint64_t b) {
    char buf[48];
    if (b >= 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.2f MB", (double)b / (1024.0 * 1024.0));
    } else if (b >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f KB", (double)b / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%llu B", (unsigned long long)b);
    }
    return buf;
}

struct SaveRecord {
    std::string id;
    int slot_number = 0;
    std::string display_name;
    std::string category = "Manual";  // Manual | GTA Autosave | Mod Autosave | Mission Backup
    std::string original_slot_dir;    // e.g. SARC0000~...
    std::string original_version_dir; // e.g. v7
    std::string live_profile_rel;     // relative path under save_root to SARC parent
    std::string archive_rel;          // relative path under archives/
    std::string sha256;
    std::string checksum_status = "Verified";
    uint64_t file_size = 0;
    std::string archived_at;
    std::string notes;
    std::vector<std::string> tags;
    bool is_favorite = false;
    bool is_locked = false;
    bool is_deleted = false;
    std::string deleted_at;

    // Parsed gameplay snapshot
    asav::SaveInfo info;

    std::string slot_label() const {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "#%03d", slot_number);
        return buf;
    }
};

enum class SaveOrigin { Manual, GtaAutosave, ModAutosave, PreSwap };

inline bool IsAutosaveCategory(const std::string& cat) {
    return cat == "Autosave" || cat == "GTA Autosave" || cat == "Mod Autosave";
}

inline SaveOrigin ClassifySaveOrigin(const SaveRecord& r) {
    if (r.category == "Mod Autosave") return SaveOrigin::ModAutosave;
    if (r.category == "GTA Autosave") return SaveOrigin::GtaAutosave;
    if (r.category == "Mission Backup") return SaveOrigin::PreSwap;
    if (r.category == "Manual") return SaveOrigin::Manual;
    if (r.category == "Autosave") {
        // Backwards-compatible classification for archives created before v4.0 origin split
        for (const auto& t : r.tags) {
            if (t == "Mod Autosave") return SaveOrigin::ModAutosave;
        }
        if (r.notes.find("Silent Timed Autosave") != std::string::npos ||
            r.notes.find("Silent Autosave (Mod)") != std::string::npos) {
            return SaveOrigin::ModAutosave;
        }
        return SaveOrigin::GtaAutosave;
    }
    if (r.info.is_autosave && r.notes.find("Manual Snapshot") == std::string::npos) {
        return SaveOrigin::GtaAutosave;
    }
    return SaveOrigin::Manual;
}

inline std::string SaveOriginLabel(SaveOrigin o) {
    switch (o) {
        case SaveOrigin::ModAutosave: return "Mod Autosave";
        case SaveOrigin::GtaAutosave: return "GTA Autosave";
        case SaveOrigin::PreSwap:     return "Pre-Swap Backup";
        default:                      return "Manual";
    }
}

struct LiveSlotSummary {
    std::string sarc_name;
    std::string version_name;
    fs::path version_path;
    fs::path sarc_dir;
    std::string profile_rel;
    int version_num = 0;
    std::string sha256;
    asav::SaveInfo info;
    bool is_archived = false;
};

enum class ToastLevel {
    Off = 0,     // No toast notifications
    Error = 1,   // Errors only
    Warning = 2, // Warnings & Errors
    Info = 3,    // Info, Warnings & Errors (all)
};

struct ToastMessage {
    std::string text;
    ToastLevel level = ToastLevel::Info;
};

inline ToastLevel ParseToastLevel(const std::string& raw, ToastLevel fallback = ToastLevel::Info) {
    std::string k = ToUpperAscii(Trim(raw));
    if (k.empty()) return fallback;
    if (k == "OFF" || k == "NONE" || k == "DISABLED" || k == "0") return ToastLevel::Off;
    if (k == "ERROR" || k == "ERRORS" || k == "1") return ToastLevel::Error;
    if (k == "WARN" || k == "WARNING" || k == "WARNINGS" || k == "2") return ToastLevel::Warning;
    if (k == "INFO" || k == "ALL" || k == "ON" || k == "3") return ToastLevel::Info;
    return fallback;
}

inline std::string ToastLevelToString(ToastLevel lvl) {
    switch (lvl) {
        case ToastLevel::Off:     return "off";
        case ToastLevel::Error:   return "errors";
        case ToastLevel::Warning: return "warnings";
        default:                  return "info";
    }
}

inline std::string ToastLevelLabel(ToastLevel lvl) {
    switch (lvl) {
        case ToastLevel::Off:     return "Off";
        case ToastLevel::Error:   return "Errors";
        case ToastLevel::Warning: return "Warnings";
        default:                  return "Info";
    }
}

inline bool ShouldShowToast(ToastLevel msg_level, ToastLevel setting_level) {
    if (setting_level == ToastLevel::Off || msg_level == ToastLevel::Off) return false;
    return static_cast<int>(msg_level) <= static_cast<int>(setting_level);
}

inline bool ParseNonNegInt(const std::string& raw, int& out) {
    std::string s = Trim(raw);
    if (s.empty()) return false;
    char* endp = nullptr;
    long v = std::strtol(s.c_str(), &endp, 10);
    if (endp == s.c_str() || *endp != '\0' || v < 0) return false;
    out = (int)std::min<long>(v, kMaxAutosaveIntervalMin);
    return true;
}

inline bool ParseBoolValue(const std::string& raw, bool& out) {
    std::string k = ToUpperAscii(Trim(raw));
    if (k == "1" || k == "TRUE" || k == "YES" || k == "ON" || k == "ENABLED") { out = true; return true; }
    if (k == "0" || k == "FALSE" || k == "NO" || k == "OFF" || k == "DISABLED") { out = false; return true; }
    return false;
}

inline std::string FormatIntervalLabel(int mins) {
    mins = std::clamp(mins, 1, kMaxAutosaveIntervalMin);
    if (mins < 60) return std::to_string(mins) + " min";
    int d = mins / 1440;
    int h = (mins % 1440) / 60;
    int m = mins % 60;
    std::string out;
    if (d > 0) out += std::to_string(d) + "d";
    if (h > 0) out += (out.empty() ? "" : " ") + std::to_string(h) + "h";
    if (m > 0) out += (out.empty() ? "" : " ") + std::to_string(m) + "m";
    return out;
}

inline std::string FormatCountdown(int64_t rem_sec) {
    if (rem_sec < 0) rem_sec = 0;
    int64_t d = rem_sec / 86400;
    int64_t h = (rem_sec % 86400) / 3600;
    int64_t m = (rem_sec % 3600) / 60;
    int64_t s = rem_sec % 60;
    char buf[64];
    if (d > 0) std::snprintf(buf, sizeof(buf), "%lldd %02lld:%02lld:%02lld", (long long)d, (long long)h, (long long)m, (long long)s);
    else if (h > 0) std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", (long long)h, (long long)m, (long long)s);
    else std::snprintf(buf, sizeof(buf), "%02lld:%02lld", (long long)m, (long long)s);
    return buf;
}

struct OriginCounts {
    int gta_auto = 0;        // Unlocked GTA 6 built-in autosaves
    int mod_auto = 0;        // Unlocked Mod silent autosaves
    int manual = 0;          // Unlocked Manual saves
    int pre_swap = 0;        // Unlocked Pre-Swap backups
    int protected_cnt = 0;   // Favorited or locked active saves (never auto-evicted)
    int total_unlocked = 0;  // gta_auto + mod_auto + manual + pre_swap
    int total_active = 0;    // total_unlocked + protected_cnt
};

struct AppSettings {
    bool autosave_enabled = false;
    int autosave_interval_min = 5;
    int gta_autosave_cap = 15;        // 0 = unlimited; >0 = max unlocked GTA 6 built-in autosaves
    int mod_autosave_cap = 15;        // 0 = unlimited; >0 = max unlocked Mod silent autosaves
    int manual_save_cap = 0;          // 0 = unlimited; >0 = max unlocked Manual saves (excludes Pre-Swap)
    int rotating_pool_cap = 15;       // Legacy field kept for pre-v4.2 migration/compatibility
    int max_total_saves = 0;          // 0 = unlimited; >0 = max unlocked saves combined across all types
    ToastLevel toast_level = ToastLevel::Info;
    bool show_toast_notifications = true;  // Legacy bool kept synced (toast_level != Off)
    bool auto_tag_milestones = true;
    std::string custom_save_root;
    std::string custom_runner_dir;
    std::string custom_scripts_dir;
    std::string custom_game_dir;
    std::string toggle_hotkey = "F2";
    std::string autosave_hotkey = "F8";
    std::string last_pre_swap_backup_id;
    int next_slot_number = 1;
    uint64_t vise_nonce = 0;
};

struct IniOverrides {
    std::string save_root;
    std::string runner_dir;
    std::string scripts_dir;
    std::string game_dir;
    std::string data_dir;
    std::string toggle_hotkey;
    std::string autosave_hotkey;
    bool has_autosave_enabled = false;
    bool autosave_enabled = false;
    bool has_autosave_interval_min = false;
    int autosave_interval_min = 5;
    bool has_toast_level = false;
    ToastLevel toast_level = ToastLevel::Info;
    bool has_gta_autosave_cap = false;
    int gta_autosave_cap = 15;
    bool has_mod_autosave_cap = false;
    int mod_autosave_cap = 15;
    bool has_manual_save_cap = false;
    int manual_save_cap = 0;
    bool has_legacy_autosave_cap = false;
    int legacy_autosave_cap = 15;
    bool has_max_total_saves = false;
    int max_total_saves = 0;
    std::string loaded_from;
};

class SaveManager {
public:
    explicit SaveManager(const fs::path& custom_data_dir = fs::path(),
                         const fs::path& plugin_dir = fs::path(),
                         const fs::path& host_dir = fs::path())
        : plugin_dir_(plugin_dir), host_dir_(host_dir) {
        if (host_dir_.empty()) {
            std::string exe_p = GetModulePathUtf8(nullptr);
            if (!exe_p.empty()) host_dir_ = fs::path(exe_p).parent_path();
        }
        if (plugin_dir_.empty()) {
            plugin_dir_ = host_dir_;
        }

        // Load optional GTA6SaveManager.ini BEFORE finalizing data_root_ so data_dir can be overridden.
        std::string local = ExpandEnvUtf8(L"%LOCALAPPDATA%");
        fs::path default_data = fs::path(local) / "GTA6SaveManager";
        LoadIniOverrides(default_data);

        if (!custom_data_dir.empty()) {
            data_root_ = custom_data_dir;
        } else if (!ini_.data_dir.empty()) {
            data_root_ = fs::path(ini_.data_dir);
        } else {
            data_root_ = default_data;
        }
        archives_dir_ = data_root_ / "archives";
        restore_dir_ = data_root_ / "restore_bin";
        thumbnails_dir_ = data_root_ / "thumbnails";
        mission_art_dir_ = data_root_ / "mission_art";
        db_file_ = data_root_ / "data" / "library.json";
        log_file_ = data_root_ / "logs" / "native_asi.log";

        std::error_code ec;
        fs::create_directories(archives_dir_, ec);
        fs::create_directories(restore_dir_, ec);
        fs::create_directories(thumbnails_dir_, ec);
        fs::create_directories(mission_art_dir_, ec);
        fs::create_directories(db_file_.parent_path(), ec);
        fs::create_directories(log_file_.parent_path(), ec);

        LoadLibraryLocked();
        ApplyIniDefaultsToSettingsLocked();
        DetectEnvironment();
        DeployViseLuauScript();
        Log("Initialized GTA 6 Enhanced Save Manager v" + std::string(kAppVersion) +
            " | runner=" + runner_name_ +
            " | save_root=" + SaveRoot().string() + " (" + save_root_source_ + ")" +
            " | runner_dir=" + RunnerDir().string() +
            " | scripts_dir=" + ScriptsDir().string() +
            " | ttdb_ui=" + TtdbUiPath().string() +
            " | vise=" + (vise_installed_ ? "yes" : "no") +
            " | hotkeys=" + GetToggleHotkey() + "/" + GetAutosaveHotkey());
    }

    ~SaveManager() { StopBackgroundLoop(); }

    void Log(const std::string& msg) {
        std::lock_guard<std::mutex> lk(log_mtx_);
        std::ofstream f(log_file_, std::ios::app);
        if (f) f << NowIsoUtc() << " [INFO] " << msg << "\n";
    }

    fs::path DataRoot() const { return data_root_; }
    fs::path ArchivesDir() const { return archives_dir_; }
    fs::path ThumbnailsDir() const { return thumbnails_dir_; }
    fs::path MissionArtDir() const { return mission_art_dir_; }
    fs::path TtdbUiPath() const { return ttdb_extractor_.TtpfPath(); }
    bool HasOfficialArtStore() const { return ttdb_extractor_.IsAvailable(); }
    fs::path EnsureOfficialMissionArt(const std::string& mission_title) {
        return ttdb_extractor_.EnsureMissionArtwork(mission_title, mission_art_dir_);
    }
    void SetCustomGameDir(const std::string& path_str) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.custom_game_dir = StripQuotes(path_str);
            SaveLibraryLocked();
        }
        DetectEnvironment();
        WriteIniConfig();
        Log("Updated custom_game_dir=" + (path_str.empty() ? "(auto)" : path_str) +
            " -> ttdb_ui=" + TtdbUiPath().string());
    }
    void SetOverlayHwnd(HWND h) { overlay_hwnd_.store(h); }
    fs::path SaveRoot() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!settings_.custom_save_root.empty() && !custom_save_bypassed_) {
            return fs::path(settings_.custom_save_root);
        }
        return save_root_;
    }
    fs::path RunnerDir() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!settings_.custom_runner_dir.empty() && !custom_runner_bypassed_) {
            return fs::path(settings_.custom_runner_dir);
        }
        return runner_dir_;
    }
    fs::path VodkaDir() const { return RunnerDir(); }
    fs::path ScriptsDir() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!settings_.custom_scripts_dir.empty()) return fs::path(settings_.custom_scripts_dir);
        if (!scripts_dir_.empty()) return scripts_dir_;
        fs::path rd = (!settings_.custom_runner_dir.empty() && !custom_runner_bypassed_)
                          ? fs::path(settings_.custom_runner_dir)
                          : runner_dir_;
        return rd.empty() ? fs::path() : (rd / "scripts");
    }
    size_t TotalRecordCount() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return records_.size();
    }
    uint64_t LibraryRevision() const {
        return library_revision_.load();
    }
    fs::path IniConfigPath() const {
        if (!ini_.loaded_from.empty()) return fs::path(ini_.loaded_from);
        return data_root_ / "GTA6SaveManager.ini";
    }
    std::string RunnerName() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return runner_name_;
    }
    std::string SaveRootSource() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!settings_.custom_save_root.empty() && !custom_save_bypassed_) return "Custom (Saved Setting)";
        return save_root_source_;
    }
    std::string GetToggleHotkey() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return settings_.toggle_hotkey.empty() ? "F2" : settings_.toggle_hotkey;
    }
    std::string GetAutosaveHotkey() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (settings_.autosave_hotkey.empty()) return "F8";
        return IsUnboundHotkey(settings_.autosave_hotkey) ? "Unbound" : settings_.autosave_hotkey;
    }
    int GetToggleHotkeyVk() const { return ParseVirtualKey(GetToggleHotkey(), VK_F2); }
    int GetAutosaveHotkeyVk() const {
        std::string hk = GetAutosaveHotkey();
        return IsUnboundHotkey(hk) ? 0 : ParseVirtualKey(hk, VK_F8);
    }
    bool IsViseInstalled() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return vise_installed_;
    }

    void SetCustomSaveRoot(const std::string& path_str) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.custom_save_root = StripQuotes(path_str);
            SaveLibraryLocked();
        }
        DetectEnvironment();
        WriteIniConfig();
        Log("Updated custom_save_root=" + (path_str.empty() ? "(auto)" : path_str) +
            " -> effective=" + SaveRoot().string());
    }

    void SetCustomRunnerDir(const std::string& path_str) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.custom_runner_dir = StripQuotes(path_str);
            settings_.custom_scripts_dir.clear();
            SaveLibraryLocked();
        }
        DetectEnvironment();
        DeployViseLuauScript();
        WriteIniConfig();
        Log("Updated custom_runner_dir=" + (path_str.empty() ? "(auto)" : path_str) +
            " -> effective=" + RunnerDir().string() + " | vise=" + (vise_installed_ ? "yes" : "no"));
    }

    void SetHotkeys(const std::string& toggle_key, const std::string& autosave_key) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (!toggle_key.empty() && !IsUnboundHotkey(toggle_key)) {
                settings_.toggle_hotkey = Trim(toggle_key);
            }
            if (!autosave_key.empty()) {
                settings_.autosave_hotkey = IsUnboundHotkey(autosave_key) ? "Unbound" : Trim(autosave_key);
            }
            SaveLibraryLocked();
        }
        WriteIniConfig();
        Log("Updated hotkeys: toggle=" + GetToggleHotkey() + ", autosave=" + GetAutosaveHotkey());
    }

    void ReDetectPaths() {
        DetectEnvironment();
        DeployViseLuauScript();
    }

    bool WriteIniConfig() const {
        AppSettings s = GetSettings();
        fs::path target = data_root_ / "GTA6SaveManager.ini";
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
        std::ofstream f(target, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << "# GTA 6 Enhanced Save Manager v" << kAppVersion << " configuration\n"
          << "# Leave any path blank for automatic runner/save detection.\n"
          << "# You can also place a copy of this file beside GTA6SaveManager.asi for portable setups.\n\n"
          << "[paths]\n"
          << "save_root = " << s.custom_save_root << "\n"
          << "runner_dir = " << s.custom_runner_dir << "\n"
          << "scripts_dir = " << s.custom_scripts_dir << "\n"
          << "game_dir = " << s.custom_game_dir << "\n"
          << "data_dir = " << ini_.data_dir << "\n\n"
          << "[hotkeys]\n"
          << "toggle = " << (s.toggle_hotkey.empty() ? "F2" : s.toggle_hotkey) << "\n"
          << "autosave = " << (s.autosave_hotkey.empty() ? "F8" : (IsUnboundHotkey(s.autosave_hotkey) ? "Unbound" : s.autosave_hotkey)) << "\n\n"
          << "[autosave]\n"
          << "enabled = " << (s.autosave_enabled ? "true" : "false") << "\n"
          << "interval_min = " << std::clamp(s.autosave_interval_min, 1, kMaxAutosaveIntervalMin) << "\n\n"
          << "[notifications]\n"
          << "toast_level = " << ToastLevelToString(s.toast_level) << "\n\n"
          << "[retention]\n"
          << "gta_autosave_cap = " << s.gta_autosave_cap << "\n"
          << "mod_autosave_cap = " << s.mod_autosave_cap << "\n"
          << "manual_save_cap = " << s.manual_save_cap << "\n"
          << "max_total_saves = " << s.max_total_saves << "\n";
        return true;
    }

    AppSettings GetSettings() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return settings_;
    }

    void UpdateSettings(const AppSettings& s) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_ = s;
            SaveLibraryLocked();
        }
        DetectEnvironment();
        WriteViseConfig();
    }

    void SetAutosaveEnabled(bool enabled) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.autosave_enabled = enabled;
            ResetAutosaveDeadlineLocked();
            SaveLibraryLocked();
        }
        WriteIniConfig();
        WriteViseConfig(0, "none");
    }

    void SetAutosaveInterval(int minutes) {
        minutes = std::clamp(minutes, 1, kMaxAutosaveIntervalMin);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.autosave_interval_min = minutes;
            ResetAutosaveDeadlineLocked();
            SaveLibraryLocked();
        }
        WriteIniConfig();
        WriteViseConfig(0, "none");
    }

    ToastLevel GetToastLevel() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return settings_.toast_level;
    }

    void SetToastLevel(ToastLevel level) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.toast_level = level;
            settings_.show_toast_notifications = (level != ToastLevel::Off);
            if (!pending_toast_.empty() && !ShouldShowToast(pending_toast_level_, level)) {
                pending_toast_.clear();
                pending_toast_level_ = ToastLevel::Off;
            }
            SaveLibraryLocked();
        }
        WriteIniConfig();
        Log("Updated toast_level=" + ToastLevelToString(level));
    }

    int SetGtaAutosaveCap(int cap) {
        cap = (cap <= 0) ? 0 : std::clamp(cap, 1, 500);
        int pruned = 0;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.gta_autosave_cap = cap;
            SyncLegacyAutosaveCapLocked();
            pruned = EvictOriginCapLocked(SaveOrigin::GtaAutosave, cap);
            SaveLibraryLocked();
        }
        WriteIniConfig();
        return pruned;
    }

    int SetModAutosaveCap(int cap) {
        cap = (cap <= 0) ? 0 : std::clamp(cap, 1, 500);
        int pruned = 0;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.mod_autosave_cap = cap;
            SyncLegacyAutosaveCapLocked();
            pruned = EvictOriginCapLocked(SaveOrigin::ModAutosave, cap);
            SaveLibraryLocked();
        }
        WriteIniConfig();
        return pruned;
    }

    int SetManualSaveCap(int cap) {
        cap = (cap <= 0) ? 0 : std::clamp(cap, 1, 1000);
        int pruned = 0;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.manual_save_cap = cap;
            pruned = EvictOriginCapLocked(SaveOrigin::Manual, cap);
            SaveLibraryLocked();
        }
        WriteIniConfig();
        return pruned;
    }

    // Legacy convenience helper: applies the same cap to both GTA 6 and Mod autosaves.
    int SetAutosavePoolCap(int cap) {
        cap = (cap <= 0) ? 0 : std::clamp(cap, 1, 500);
        int pruned = 0;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.gta_autosave_cap = cap;
            settings_.mod_autosave_cap = cap;
            settings_.rotating_pool_cap = cap;
            pruned += EvictOriginCapLocked(SaveOrigin::GtaAutosave, cap);
            pruned += EvictOriginCapLocked(SaveOrigin::ModAutosave, cap);
            SaveLibraryLocked();
        }
        WriteIniConfig();
        return pruned;
    }

    int SetMaxTotalSaves(int cap) {
        cap = (cap <= 0) ? 0 : std::clamp(cap, 1, 2000);
        int pruned = 0;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.max_total_saves = cap;
            pruned = EnforceMaxTotalSavesLocked();
            SaveLibraryLocked();
        }
        WriteIniConfig();
        return pruned;
    }

    OriginCounts GetSaveCounts() const {
        std::lock_guard<std::mutex> lk(mtx_);
        OriginCounts c;
        for (const auto& r : records_) {
            if (r.is_deleted) continue;
            ++c.total_active;
            if (r.is_favorite || r.is_locked) {
                ++c.protected_cnt;
                continue;
            }
            ++c.total_unlocked;
            switch (ClassifySaveOrigin(r)) {
                case SaveOrigin::GtaAutosave: ++c.gta_auto; break;
                case SaveOrigin::ModAutosave: ++c.mod_auto; break;
                case SaveOrigin::Manual:      ++c.manual; break;
                case SaveOrigin::PreSwap:     ++c.pre_swap; break;
            }
        }
        return c;
    }

    int EmptyRestoreBin() {
        std::lock_guard<std::mutex> lk(mtx_);
        int removed = 0;
        std::error_code ec;
        std::vector<SaveRecord> kept;
        for (auto& r : records_) {
            if (r.is_deleted) {
                fs::remove_all(restore_dir_ / r.archive_rel, ec);
                fs::remove_all(archives_dir_ / r.archive_rel, ec);
                DeleteRecordThumbnail(r.id);
                ++removed;
            } else {
                kept.push_back(std::move(r));
            }
        }
        if (removed > 0) {
            records_ = std::move(kept);
            SaveLibraryLocked();
        }
        return removed;
    }

    int64_t GetAutosaveRemainingSec() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!settings_.autosave_enabled) return 0;
        auto now = std::chrono::steady_clock::now();
        if (autosave_next_fire_ == std::chrono::steady_clock::time_point{}) {
            return (int64_t)std::clamp(settings_.autosave_interval_min, 1, kMaxAutosaveIntervalMin) * 60LL;
        }
        if (now >= autosave_next_fire_) return 0;
        auto diff = std::chrono::duration_cast<std::chrono::seconds>(autosave_next_fire_ - now).count();
        return std::max<int64_t>(0, diff);
    }

    std::string GetAutosaveStatus() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return autosave_status_;
    }

    bool GetLastToast(ToastMessage& out) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (pending_toast_.empty()) return false;
        out.text = pending_toast_;
        out.level = pending_toast_level_;
        pending_toast_.clear();
        pending_toast_level_ = ToastLevel::Off;
        return ShouldShowToast(out.level, settings_.toast_level);
    }

    std::string GetLastToast() {
        ToastMessage msg;
        return GetLastToast(msg) ? msg.text : "";
    }

    std::vector<LiveSlotSummary> InspectLiveSlots() const {
        fs::path root = SaveRoot();
        std::vector<LiveSlotSummary> out;
        std::error_code ec;
        if (root.empty() || !fs::is_directory(root, ec)) return out;

        std::set<std::string> known_hashes;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            for (const auto& r : records_) {
                if (!r.is_deleted) known_hashes.insert(r.sha256);
            }
        }

        // Locate SARC* directories anywhere under save_root
        for (const auto& e : fs::recursive_directory_iterator(root, ec)) {
            if (!e.is_directory(ec)) continue;
            std::string name = e.path().filename().string();
            if (name.rfind("SARC", 0) != 0) continue;

            // Find highest v<N> subdir
            int best_v = -1;
            fs::path best_dir;
            for (const auto& sub : fs::directory_iterator(e.path(), ec)) {
                if (!sub.is_directory(ec)) continue;
                std::string sn = sub.path().filename().string();
                if (sn.size() >= 2 && (sn[0] == 'v' || sn[0] == 'V')) {
                    bool all_dig = true;
                    for (size_t k = 1; k < sn.size(); ++k) {
                        if (sn[k] < '0' || sn[k] > '9') { all_dig = false; break; }
                    }
                    if (all_dig) {
                        int vn = std::atoi(sn.c_str() + 1);
                        if (vn > best_v && fs::is_regular_file(sub.path() / "0", ec)) {
                            best_v = vn;
                            best_dir = sub.path();
                        }
                    }
                }
            }
            if (best_v < 0) continue;

            LiveSlotSummary ls;
            ls.sarc_name = name;
            ls.version_name = best_dir.filename().string();
            ls.version_path = best_dir;
            ls.sarc_dir = e.path();
            ls.profile_rel = fs::relative(e.path().parent_path(), root, ec).generic_string();
            ls.version_num = best_v;
            ls.info = asav::ParseSavePath(best_dir);
            ls.sha256 = asav::Sha256Path(best_dir);
            ls.is_archived = known_hashes.count(ls.sha256) > 0;
            out.push_back(std::move(ls));
        }

        std::sort(out.begin(), out.end(), [](const LiveSlotSummary& a, const LiveSlotSummary& b) {
            return a.sarc_name < b.sarc_name;
        });
        return out;
    }

    // Archive all unarchived live story saves (or force a snapshot of newest)
    int SyncLiveSaves(bool force_snapshot = false, const std::string& custom_note = "",
                      const std::string& custom_tag = "", const std::string& force_category = "") {
        auto live = InspectLiveSlots();
        int archived_count = 0;

        // If force_snapshot, pick the most recently modified story save
        if (force_snapshot && !live.empty()) {
            std::error_code ec;
            auto best_it = std::max_element(live.begin(), live.end(), [&](const LiveSlotSummary& a, const LiveSlotSummary& b) {
                return fs::last_write_time(a.version_path / "0", ec) < fs::last_write_time(b.version_path / "0", ec);
            });
            if (best_it != live.end()) {
                if (ArchiveSlotInternal(*best_it, force_category.empty() ? "Manual" : force_category,
                                        custom_note, custom_tag, true)) {
                    archived_count = 1;
                }
            }
            return archived_count;
        }

        for (const auto& ls : live) {
            // Only auto-archive Story Saves (skip profile/settings unless explicitly snapped)
            if (ls.info.save_type_label != "Story Save" && !ls.info.has_completion) continue;
            // CRITICAL: Skip already-archived saves BEFORE checking pending Mod Autosave receipt!
            // Otherwise the 2s watcher burns the receipt on the old SARC0015/v<N> while GTA 6 is
            // still writing SARC0015/v<N+1>, causing real Mod Autosaves to be labeled GTA Autosave.
            if (ls.is_archived) continue;

            std::string cat = force_category;
            std::string note = custom_note;
            std::string tag = custom_tag;
            bool matched_mod_pending = false;
            bool matched_is_manual_snap = false;
            uint64_t matched_receipt_nonce = 0;

            if (cat.empty()) {
                if (ls.info.is_autosave) {
                    if (PeekModAutosavePending(matched_is_manual_snap, matched_receipt_nonce)) {
                        matched_mod_pending = true;
                        if (matched_is_manual_snap) {
                            cat = "Manual";
                            if (note.empty()) note = "Manual Snapshot (Save Now)";
                            if (tag.empty()) tag = "Snapshot";
                        } else {
                            cat = "Mod Autosave";
                            if (note.empty()) note = "Silent Autosave (Mod)";
                            if (tag.empty()) tag = "Mod Autosave";
                        }
                    } else {
                        cat = "GTA Autosave";
                        if (note.empty()) note = "GTA 6 Built-in Autosave";
                        if (tag.empty()) tag = "GTA Autosave";
                    }
                } else {
                    cat = "Manual";
                }
            }
            if (ArchiveSlotInternal(ls, cat, note, tag, false)) {
                ++archived_count;
                if (matched_mod_pending) {
                    CommitModAutosaveConsumed(matched_receipt_nonce, cat, ls.sarc_name + "/" + ls.version_name);
                } else {
                    std::lock_guard<std::mutex> lk(mtx_);
                    last_archived_category_ = cat;
                }
                Log("Archived " + cat + " (" + ls.sarc_name + "/" + ls.version_name + ")");
            }
        }
        return archived_count;
    }

    void MarkModAutosavePending(int window_seconds = 25, bool manual_snapshot = false) {
        std::lock_guard<std::mutex> lk(mtx_);
        mod_autosave_pending_until_ = std::chrono::steady_clock::now() + std::chrono::seconds(window_seconds);
        mod_autosave_is_manual_snap_ = manual_snapshot;
    }

    std::vector<SaveRecord> ListRecords(bool include_deleted = false) const {
        std::lock_guard<std::mutex> lk(mtx_);
        std::vector<SaveRecord> out;
        for (const auto& r : records_) {
            if (r.is_deleted == include_deleted) out.push_back(r);
        }
        std::sort(out.begin(), out.end(), [](const SaveRecord& a, const SaveRecord& b) {
            if (a.is_favorite != b.is_favorite) return a.is_favorite > b.is_favorite;
            return a.slot_number > b.slot_number;
        });
        return out;
    }

    bool GetRecordById(const std::string& id, SaveRecord& out) const {
        std::lock_guard<std::mutex> lk(mtx_);
        for (const auto& r : records_) {
            if (r.id == id) { out = r; return true; }
        }
        return false;
    }

    bool ToggleFavorite(const std::string& id) {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& r : records_) {
            if (r.id == id) {
                r.is_favorite = !r.is_favorite;
                if (r.is_favorite) r.is_locked = true;
                SaveLibraryLocked();
                return true;
            }
        }
        return false;
    }

    bool ToggleLock(const std::string& id) {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& r : records_) {
            if (r.id == id) {
                r.is_locked = !r.is_locked;
                if (!r.is_locked && r.is_favorite) r.is_favorite = false;
                SaveLibraryLocked();
                return true;
            }
        }
        return false;
    }

    bool RenameAndAnnotate(const std::string& id, const std::string& new_name,
                           const std::string& new_notes, const std::string& add_tag = "") {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& r : records_) {
            if (r.id == id) {
                if (!new_name.empty()) r.display_name = new_name;
                r.notes = new_notes;
                if (!add_tag.empty() &&
                    std::find(r.tags.begin(), r.tags.end(), add_tag) == r.tags.end()) {
                    r.tags.push_back(add_tag);
                }
                SaveLibraryLocked();
                return true;
            }
        }
        return false;
    }

    bool SoftDelete(const std::string& id, std::string& err) {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& r : records_) {
            if (r.id == id) {
                if (r.is_locked || r.is_favorite) {
                    err = "Save is locked/favorited. Unlock it first before deleting.";
                    return false;
                }
                r.is_deleted = true;
                r.deleted_at = NowIsoUtc();
                std::error_code ec;
                fs::path src = archives_dir_ / r.archive_rel;
                fs::path dst = restore_dir_ / r.archive_rel;
                if (fs::exists(src, ec)) {
                    fs::create_directories(dst.parent_path(), ec);
                    fs::rename(src, dst, ec);
                }
                PruneRestoreBinLocked();
                SaveLibraryLocked();
                return true;
            }
        }
        err = "Save not found.";
        return false;
    }

    bool RestoreFromBin(const std::string& id) {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& r : records_) {
            if (r.id == id && r.is_deleted) {
                std::error_code ec;
                fs::path src = restore_dir_ / r.archive_rel;
                fs::path dst = archives_dir_ / r.archive_rel;
                if (fs::exists(src, ec)) {
                    fs::create_directories(dst.parent_path(), ec);
                    fs::rename(src, dst, ec);
                }
                r.is_deleted = false;
                r.deleted_at.clear();
                SaveLibraryLocked();
                return true;
            }
        }
        return false;
    }

    // Atomic Load / Swap into GTA 6 live saves (backs up live slot first & records Undo ID!)
    bool LoadIntoGame(const std::string& id, std::string& out_msg, bool record_undo = true) {
        SaveRecord rec;
        if (!GetRecordById(id, rec) || rec.is_deleted) {
            out_msg = "Archived save not found.";
            return false;
        }
        fs::path arch_path = archives_dir_ / rec.archive_rel;
        std::error_code ec;
        if (!fs::is_directory(arch_path, ec)) {
            out_msg = "Archived folder is missing on disk.";
            return false;
        }
        // Verify SHA-256 before writing a single byte to live saves!
        std::string actual_sha = asav::Sha256Path(arch_path);
        if (!rec.sha256.empty() && actual_sha != rec.sha256) {
            out_msg = "Blocked: SHA-256 mismatch! Archive may be corrupted.";
            return false;
        }

        fs::path root = SaveRoot();
        if (root.empty() || !fs::is_directory(root, ec)) {
            out_msg = "Live GTA 6 save directory not found.";
            return false;
        }

        // Find target SARC container in live saves
        auto live = InspectLiveSlots();
        const LiveSlotSummary* target = nullptr;
        for (const auto& ls : live) {
            if (ls.sarc_name == rec.original_slot_dir) { target = &ls; break; }
        }
        if (!target && !live.empty()) {
            for (const auto& ls : live) {
                if (ls.info.save_type_label == "Story Save") { target = &ls; break; }
            }
        }
        if (!target) {
            out_msg = "No live GTA 6 story save slot found to swap into.";
            return false;
        }

        // 1. Always back up the currently active live save FIRST!
        std::string pre_backup_id;
        ArchiveSlotInternal(*target, "Mission Backup",
                            "Automatic Pre-Swap Backup before loading " + rec.slot_label(),
                            "Pre-Swap", true, &pre_backup_id);

        // 2. Atomic staging copy into new v<N+1> folder
        int next_v = target->version_num + 1;
        fs::path staging = target->sarc_dir / ("_staging_v" + std::to_string(next_v));
        fs::path final_v = target->sarc_dir / ("v" + std::to_string(next_v));
        fs::remove_all(staging, ec);
        fs::create_directories(staging, ec);

        for (const auto& e : fs::recursive_directory_iterator(arch_path, ec)) {
            if (!e.is_regular_file(ec)) continue;
            auto rel = fs::relative(e.path(), arch_path, ec);
            fs::create_directories((staging / rel).parent_path(), ec);
            fs::copy_file(e.path(), staging / rel, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                fs::remove_all(staging, ec);
                out_msg = "Copy failed during staging: " + ec.message();
                return false;
            }
        }

        // Verify staged copy matches archive SHA-256
        if (asav::Sha256Path(staging) != actual_sha) {
            fs::remove_all(staging, ec);
            out_msg = "Staged checksum verification failed — live saves untouched.";
            return false;
        }

        // Atomic directory rename into v<N+1>
        fs::rename(staging, final_v, ec);
        if (ec) {
            fs::remove_all(staging, ec);
            out_msg = "Atomic swap rename failed: " + ec.message();
            return false;
        }

        if (record_undo && !pre_backup_id.empty()) {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.last_pre_swap_backup_id = pre_backup_id;
            SaveLibraryLocked();
        }

        out_msg = "Loaded " + rec.slot_label() + " (" + rec.display_name + ") into " +
                  target->sarc_name + "/v" + std::to_string(next_v) +
                  ". Load this slot from GTA 6 pause menu!";
        Log(out_msg);
        return true;
    }

    bool UndoLastLoad(std::string& out_msg) {
        std::string undo_id;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            undo_id = settings_.last_pre_swap_backup_id;
        }
        if (undo_id.empty()) {
            out_msg = "No recent swap to undo.";
            return false;
        }
        bool ok = LoadIntoGame(undo_id, out_msg, false);
        if (ok) {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.last_pre_swap_backup_id.clear();
            SaveLibraryLocked();
            out_msg = "Undo complete! Restored your pre-swap save state.";
        }
        return ok;
    }

    bool HasUndoAvailable() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return !settings_.last_pre_swap_backup_id.empty();
    }

    // Library Health: Verify All SHA-256
    std::string VerifyAllArchives() {
        std::lock_guard<std::mutex> lk(mtx_);
        int ok_cnt = 0, bad_cnt = 0, miss_cnt = 0;
        std::error_code ec;
        for (auto& r : records_) {
            if (r.is_deleted) continue;
            fs::path p = archives_dir_ / r.archive_rel;
            if (!fs::is_directory(p, ec)) {
                r.checksum_status = "Missing";
                ++miss_cnt;
            } else {
                std::string cur = asav::Sha256Path(p);
                if (cur == r.sha256) {
                    r.checksum_status = "Verified";
                    ++ok_cnt;
                } else {
                    r.checksum_status = "Mismatch";
                    ++bad_cnt;
                }
            }
        }
        SaveLibraryLocked();
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Verified %d OK | %d Mismatch | %d Missing", ok_cnt, bad_cnt, miss_cnt);
        return buf;
    }

    // Library Health: Deduplicate Unlocked Non-Favorite Archives
    std::string DeduplicateUnlocked() {
        std::lock_guard<std::mutex> lk(mtx_);
        std::set<std::string> seen;
        int removed = 0;
        uint64_t freed = 0;
        // Keep favorites/locked/newest first
        std::vector<size_t> order(records_.size());
        for (size_t i = 0; i < records_.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            if (records_[a].is_favorite != records_[b].is_favorite)
                return records_[a].is_favorite > records_[b].is_favorite;
            if (records_[a].is_locked != records_[b].is_locked)
                return records_[a].is_locked > records_[b].is_locked;
            return records_[a].slot_number > records_[b].slot_number;
        });

        std::error_code ec;
        for (size_t idx : order) {
            auto& r = records_[idx];
            if (r.is_deleted || r.sha256.empty()) continue;
            if (seen.count(r.sha256) == 0) {
                seen.insert(r.sha256);
                continue;
            }
            if (r.is_favorite || r.is_locked) continue;
            r.is_deleted = true;
            r.deleted_at = NowIsoUtc();
            fs::path src = archives_dir_ / r.archive_rel;
            fs::path dst = restore_dir_ / r.archive_rel;
            if (fs::exists(src, ec)) {
                freed += r.file_size;
                fs::create_directories(dst.parent_path(), ec);
                fs::rename(src, dst, ec);
            }
            ++removed;
        }
        if (removed > 0) {
            PruneRestoreBinLocked();
            SaveLibraryLocked();
        }
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Moved %d duplicate(s) to Restore Bin (%s freed)",
                      removed, FormatBytes(freed).c_str());
        return buf;
    }

    std::string RefreshAllMetadata() {
        std::lock_guard<std::mutex> lk(mtx_);
        int updated = 0;
        std::error_code ec;
        for (auto& r : records_) {
            if (r.is_deleted) continue;
            fs::path p = archives_dir_ / r.archive_rel;
            if (fs::is_directory(p, ec)) {
                r.info = asav::ParseSavePath(p);
                ++updated;
            }
        }
        SaveLibraryLocked();
        return "Refreshed parsed metadata on " + std::to_string(updated) + " archived save(s).";
    }

    // Trigger Silent Autosave immediately (never pauses game, never sends keys!)
    void TriggerSilentAutosaveNow(bool manual_snapshot = false, bool user_initiated = false) {
        if (IsViseInstalled()) {
            uint64_t next_nonce = 0;
            {
                std::lock_guard<std::mutex> lk(mtx_);
                uint64_t now_ts = (uint64_t)std::time(nullptr);
                next_nonce = std::max(settings_.vise_nonce + 1, now_ts);
                settings_.vise_nonce = next_nonce;
                active_vise_nonce_ = next_nonce;
                active_vise_is_manual_snap_ = manual_snapshot;
                auto now = std::chrono::steady_clock::now();
                mod_autosave_pending_until_ = now + std::chrono::seconds(120);
                mod_autosave_is_manual_snap_ = manual_snapshot;
                pending_vise_watch_active_ = true;
                pending_vise_watch_manual_ = manual_snapshot;
                pending_vise_watch_user_ = user_initiated;
                pending_vise_watch_deadline_ = now + std::chrono::seconds(manual_snapshot ? 7 : 10);
                ResetAutosaveDeadlineLocked();
                autosave_status_ = (manual_snapshot ? "Requesting fresh save (" : "Requesting silent autosave (") +
                                   NowIsoUtc().substr(11) + ")...";
                if (manual_snapshot) {
                    QueueToastLocked("Requesting fresh save from GTA 6...", ToastLevel::Info);
                } else if (user_initiated) {
                    QueueToastLocked("Requesting silent autosave from GTA 6...", ToastLevel::Info);
                }
                SaveLibraryLocked();
            }
            WriteViseConfig(next_nonce, manual_snapshot ? "manual_snap" : "mod_auto");
            Log(std::string("Triggered VISE ") + (manual_snapshot ? "Save Now" : "Silent Autosave") +
                " (nonce=" + std::to_string(next_nonce) + ", user=" + (user_initiated ? "1" : "0") +
                ") -> " + ScriptsDir().string());
        } else {
            int n = SyncLiveSaves(true,
                                  manual_snapshot ? "Manual Snapshot" : "Silent Timed Autosave",
                                  manual_snapshot ? "Snapshot" : "Mod Autosave",
                                  manual_snapshot ? "Manual" : "Mod Autosave");
            std::lock_guard<std::mutex> lk(mtx_);
            ResetAutosaveDeadlineLocked();
            autosave_status_ = n > 0 ? ("Saved silently at " + NowIsoUtc().substr(11))
                                     : ("No new save data at " + NowIsoUtc().substr(11));
            if (n > 0) {
                QueueToastLocked(manual_snapshot
                                     ? "Manual Snapshot archived & SHA-256 verified"
                                     : "Silent Background Autosave archived & SHA-256 verified",
                                 ToastLevel::Info);
            }
        }
    }

    void StartBackgroundLoop() {
        if (running_.exchange(true)) return;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            ResetAutosaveDeadlineLocked();
        }
        bg_thread_ = std::thread([this]() {
            // Initial silent sync
            SyncLiveSaves(false);
            int tick = 0;
            while (running_.load()) {
                for (int i = 0; i < 10 && running_.load(); ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                if (!running_.load()) break;
                ++tick;

                bool fast_watch = false;
                {
                    std::lock_guard<std::mutex> lk(mtx_);
                    fast_watch = pending_vise_watch_active_;
                }

                // Watch live saves every 1s while waiting on a VISE trigger, otherwise every 2s
                if (fast_watch || (tick % 2 == 0)) {
                    int added = SyncLiveSaves(false);
                    if (added > 0) {
                        std::lock_guard<std::mutex> lk(mtx_);
                        if (last_archived_category_ == "Mod Autosave") {
                            QueueToastLocked("Mod Autosave saved & SHA-256 verified!", ToastLevel::Info);
                        } else if (last_archived_category_ == "Manual") {
                            QueueToastLocked("Manual save archived & SHA-256 verified!", ToastLevel::Info);
                        } else {
                            QueueToastLocked("Archived " + std::to_string(added) + " new GTA 6 save(s) [SHA-256 OK]",
                                             ToastLevel::Info);
                        }
                    }
                }

                // Check if a pending VISE Save Now / Autosave request timed out without a new disk write
                bool timed_out_manual = false;
                bool timed_out_user_auto = false;
                {
                    std::lock_guard<std::mutex> lk(mtx_);
                    if (pending_vise_watch_active_ &&
                        std::chrono::steady_clock::now() >= pending_vise_watch_deadline_) {
                        pending_vise_watch_active_ = false;
                        if (pending_vise_watch_manual_) {
                            timed_out_manual = true;
                        } else if (pending_vise_watch_user_) {
                            timed_out_user_auto = true;
                            autosave_status_ = "GTA 6 skipped save (cooldown/paused) at " + NowIsoUtc().substr(11);
                            QueueToastLocked("GTA 6 skipped autosave (paused, mission, or ~2m cooldown)",
                                             ToastLevel::Warning);
                        } else {
                            autosave_status_ = "GTA 6 busy/cooldown (" + NowIsoUtc().substr(11) + ")";
                        }
                    }
                }
                if (timed_out_manual) {
                    // Header "+ Save Now" ALWAYS guarantees a verified snapshot appears in the menu!
                    int snap = SyncLiveSaves(true, "Manual Snapshot (Live Save)", "Snapshot", "Manual");
                    std::lock_guard<std::mutex> lk(mtx_);
                    if (snap > 0) {
                        autosave_status_ = "Snapshot archived from live save (" + NowIsoUtc().substr(11) + ")";
                        QueueToastLocked("Snapshot archived from live save (GTA 6 busy/cooldown)",
                                         ToastLevel::Warning);
                    } else {
                        autosave_status_ = "No live save found (" + NowIsoUtc().substr(11) + ")";
                        QueueToastLocked("GTA 6 didn't write a new save & no live save found",
                                         ToastLevel::Error);
                    }
                    Log("VISE Save Now timed out waiting for disk flush -> live snapshot fallback (archived=" +
                        std::to_string(snap) + ")");
                } else if (timed_out_user_auto) {
                    Log("VISE Save Now (Mod Autosave) received no new SARC0015 file within 10s (GTA 6 paused/cooldown/mission; 120s receipt still armed).");
                }

                // Exact wall-clock silent timed autosave check (zero drift from Sleep/disk I/O!)
                bool should_trigger = false;
                {
                    std::lock_guard<std::mutex> lk(mtx_);
                    if (settings_.autosave_enabled) {
                        auto now = std::chrono::steady_clock::now();
                        if (autosave_next_fire_ == std::chrono::steady_clock::time_point{}) {
                            ResetAutosaveDeadlineLocked();
                        } else if (now >= autosave_next_fire_) {
                            ResetAutosaveDeadlineLocked();
                            should_trigger = true;
                        }
                    } else {
                        autosave_next_fire_ = std::chrono::steady_clock::time_point{};
                        autosave_status_ = "Disabled";
                    }
                }
                if (should_trigger) {
                    TriggerSilentAutosaveNow(false, false);
                }
            }
        });
    }

    void StopBackgroundLoop() {
        if (!running_.exchange(false)) return;
        if (bg_thread_.joinable()) bg_thread_.join();
    }

    static void OpenInExplorer(const fs::path& p) {
        std::error_code ec;
        if (!fs::exists(p, ec)) fs::create_directories(p, ec);
        ShellExecuteW(nullptr, L"explore", p.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

private:
    fs::path data_root_;
    fs::path plugin_dir_;
    fs::path host_dir_;
    fs::path archives_dir_;
    fs::path restore_dir_;
    fs::path thumbnails_dir_;
    fs::path mission_art_dir_;
    std::atomic<HWND> overlay_hwnd_{nullptr};
    fs::path db_file_;
    fs::path log_file_;
    fs::path save_root_;
    fs::path runner_dir_;
    fs::path scripts_dir_;
    std::string runner_name_ = "Auto";
    std::string save_root_source_ = "Not Found";
    bool vise_installed_ = false;
    bool custom_runner_bypassed_ = false;
    bool custom_save_bypassed_ = false;
    IniOverrides ini_;
    ttdb::TtdbExtractor ttdb_extractor_;

    mutable std::mutex mtx_;
    std::mutex log_mtx_;
    AppSettings settings_;
    std::vector<SaveRecord> records_;
    std::chrono::steady_clock::time_point autosave_next_fire_{};
    std::chrono::steady_clock::time_point mod_autosave_pending_until_{};
    bool mod_autosave_is_manual_snap_ = false;
    uint64_t active_vise_nonce_ = 0;
    bool active_vise_is_manual_snap_ = false;
    uint64_t consumed_vise_nonce_ = 0;
    bool pending_vise_watch_active_ = false;
    bool pending_vise_watch_manual_ = false;
    bool pending_vise_watch_user_ = false;
    std::chrono::steady_clock::time_point pending_vise_watch_deadline_{};
    std::string last_archived_category_;
    std::atomic<uint64_t> library_revision_{1};
    std::string autosave_status_ = "Disabled";
    std::string pending_toast_;
    ToastLevel pending_toast_level_ = ToastLevel::Off;
    std::atomic<bool> running_{false};
    std::thread bg_thread_;

    void QueueToastLocked(const std::string& text, ToastLevel level) {
        if (!ShouldShowToast(level, settings_.toast_level)) return;
        if (!pending_toast_.empty() &&
            static_cast<int>(level) > static_cast<int>(pending_toast_level_)) {
            return;  // Preserve unread higher-severity Error/Warning over Info
        }
        pending_toast_ = text;
        pending_toast_level_ = level;
    }

    void SyncLegacyAutosaveCapLocked() {
        if (settings_.gta_autosave_cap == 0 || settings_.mod_autosave_cap == 0) {
            settings_.rotating_pool_cap = 0;
        } else {
            settings_.rotating_pool_cap = std::max(settings_.gta_autosave_cap, settings_.mod_autosave_cap);
        }
    }

    void ResetAutosaveDeadlineLocked() {
        if (settings_.autosave_enabled) {
            int mins = std::clamp(settings_.autosave_interval_min, 1, kMaxAutosaveIntervalMin);
            autosave_next_fire_ = std::chrono::steady_clock::now() + std::chrono::minutes(mins);
        } else {
            autosave_next_fire_ = std::chrono::steady_clock::time_point{};
        }
    }

    bool ReadViseSaveReceiptUnlocked(uint64_t& out_nonce, std::string& out_kind) const {
        std::error_code ec;
        fs::path scripts = scripts_dir_;
        if (!settings_.custom_scripts_dir.empty()) scripts = fs::path(settings_.custom_scripts_dir);
        else if (scripts.empty()) {
            fs::path rd = (!settings_.custom_runner_dir.empty() && !custom_runner_bypassed_)
                              ? fs::path(settings_.custom_runner_dir)
                              : runner_dir_;
            if (!rd.empty()) scripts = rd / "scripts";
        }
        if (scripts.empty()) return false;
        fs::path data_json = scripts / ".data" / "gta6_save_manager_autosave.json";
        if (!fs::is_regular_file(data_json, ec)) return false;
        std::ifstream f(data_json);
        if (!f) return false;
        std::stringstream ss;
        ss << f.rdbuf();
        json_mini::Value root;
        if (!json_mini::Parse(ss.str(), root) || !root.is_object()) return false;
        if (auto* v = root.get("last_mod_save_nonce")) {
            out_nonce = (uint64_t)std::max<int64_t>(0, v->as_int());
            if (auto* k = root.get("last_mod_save_kind")) out_kind = k->as_string();
            return out_nonce > 0;
        }
        return false;
    }

    bool PeekModAutosavePending(bool& out_is_manual_snap, uint64_t& out_receipt_nonce) const {
        std::lock_guard<std::mutex> lk(mtx_);
        out_receipt_nonce = 0;
        // 1. Direct deterministic VISE receipt check (works even if game was paused for minutes!)
        uint64_t receipt_nonce = 0;
        std::string receipt_kind;
        if (ReadViseSaveReceiptUnlocked(receipt_nonce, receipt_kind) &&
            receipt_nonce > 0 && receipt_nonce == active_vise_nonce_ &&
            receipt_nonce != consumed_vise_nonce_) {
            out_receipt_nonce = receipt_nonce;
            out_is_manual_snap = (receipt_kind == "manual_snap") || active_vise_is_manual_snap_;
            return true;
        }
        // 2. Fallback active pending window (for non-VISE or before VISE flushes storage JSON)
        auto now = std::chrono::steady_clock::now();
        if (mod_autosave_pending_until_ != std::chrono::steady_clock::time_point{} &&
            now <= mod_autosave_pending_until_) {
            out_receipt_nonce = active_vise_nonce_;
            out_is_manual_snap = mod_autosave_is_manual_snap_;
            return true;
        }
        return false;
    }

    void CommitModAutosaveConsumed(uint64_t receipt_nonce, const std::string& category, const std::string& slot_desc) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (receipt_nonce > 0) consumed_vise_nonce_ = receipt_nonce;
        else if (active_vise_nonce_ > 0) consumed_vise_nonce_ = active_vise_nonce_;
        mod_autosave_pending_until_ = {};
        mod_autosave_is_manual_snap_ = false;
        pending_vise_watch_active_ = false;
        last_archived_category_ = category;
        autosave_status_ = "Saved & verified (" + NowIsoUtc().substr(11) + ") • " + slot_desc;
    }

    static bool HasViseLuauInDir(const fs::path& dir) {
        std::error_code ec;
        if (dir.empty() || !fs::is_directory(dir, ec)) return false;
        return fs::is_regular_file(dir / "plugins" / "vise-luau.asi", ec) ||
               fs::is_regular_file(dir / "mods" / "vise-luau.asi", ec) ||
               fs::is_regular_file(dir / "vise" / "plugins" / "vise-luau.asi", ec);
    }

    static bool FindSavesUnderDataDir(const fs::path& data_dir, fs::path& out_saves) {
        std::error_code ec;
        if (data_dir.empty() || !fs::is_directory(data_dir, ec)) return false;
        // Prefer standard GTA 6 Title ID 7952987A
        fs::path direct = data_dir / "7952987A" / "saves";
        if (fs::is_directory(direct, ec)) {
            out_saves = direct;
            return true;
        }
        // Fallback: check data_dir/saves directly
        fs::path flat = data_dir / "saves";
        if (fs::is_directory(flat, ec)) {
            out_saves = flat;
            return true;
        }
        // Fallback: scan data_dir/*/saves
        for (const auto& e : fs::directory_iterator(data_dir, ec)) {
            if (!e.is_directory(ec)) continue;
            fs::path cand = e.path() / "saves";
            if (fs::is_directory(cand, ec)) {
                out_saves = cand;
                return true;
            }
        }
        return false;
    }

    static std::string InferRunnerName(const fs::path& dir) {
        std::error_code ec;
        if (dir.empty()) return "Unknown";
        std::string leaf = ToUpperAscii(dir.filename().string());
        std::string parent_leaf = ToUpperAscii(dir.parent_path().filename().string());
        if (leaf.find("VODKA") != std::string::npos || fs::is_regular_file(dir / "vodka.exe", ec)) {
            return "VODKA";
        }
        if (leaf.find("LARP") != std::string::npos || parent_leaf.find("LARP") != std::string::npos ||
            fs::is_regular_file(dir / "larp.exe", ec) || fs::is_regular_file(dir / "larp-znver5.exe", ec) ||
            fs::is_regular_file(dir.parent_path() / "lmb.toml", ec)) {
            return "LarpMoreBetter";
        }
        if (fs::is_regular_file(dir / "victory.exe", ec)) return "Victory";
        return dir.filename().string().empty() ? "Custom Runner" : dir.filename().string();
    }

    void ParseIniFile(const fs::path& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return;
        std::string line, section;
        while (std::getline(f, line)) {
            line = Trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;
            if (line.front() == '[' && line.back() == ']') {
                section = ToUpperAscii(Trim(line.substr(1, line.size() - 2)));
                continue;
            }
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = ToUpperAscii(Trim(line.substr(0, eq)));
            std::string val = StripQuotes(line.substr(eq + 1));
            if (section == "PATHS" || section.empty()) {
                if (key == "SAVE_ROOT" && !val.empty()) ini_.save_root = val;
                else if (key == "RUNNER_DIR" && !val.empty()) ini_.runner_dir = val;
                else if (key == "SCRIPTS_DIR" && !val.empty()) ini_.scripts_dir = val;
                else if (key == "GAME_DIR" && !val.empty()) ini_.game_dir = val;
                else if (key == "DATA_DIR" && !val.empty()) ini_.data_dir = val;
            } else if (section == "HOTKEYS") {
                if (key == "TOGGLE" && !val.empty()) ini_.toggle_hotkey = val;
                else if (key == "AUTOSAVE" && !val.empty()) ini_.autosave_hotkey = val;
            } else if (section == "AUTOSAVE") {
                bool bval = false;
                int parsed = 0;
                if (key == "ENABLED" && ParseBoolValue(val, bval)) {
                    ini_.has_autosave_enabled = true;
                    ini_.autosave_enabled = bval;
                } else if ((key == "INTERVAL_MIN" || key == "INTERVAL_MINUTES" || key == "INTERVAL") &&
                           ParseNonNegInt(val, parsed) && parsed >= 1) {
                    ini_.has_autosave_interval_min = true;
                    ini_.autosave_interval_min = std::clamp(parsed, 1, kMaxAutosaveIntervalMin);
                }
            } else if (section == "NOTIFICATIONS") {
                if ((key == "TOAST_LEVEL" || key == "TOASTS" || key == "LEVEL") && !val.empty()) {
                    ini_.has_toast_level = true;
                    ini_.toast_level = ParseToastLevel(val, ToastLevel::Info);
                }
            } else if (section == "RETENTION") {
                int parsed = 0;
                if ((key == "GTA_AUTOSAVE_CAP" || key == "GTA_AUTOSAVES") && ParseNonNegInt(val, parsed)) {
                    ini_.has_gta_autosave_cap = true;
                    ini_.gta_autosave_cap = parsed;
                } else if ((key == "MOD_AUTOSAVE_CAP" || key == "MOD_AUTOSAVES") && ParseNonNegInt(val, parsed)) {
                    ini_.has_mod_autosave_cap = true;
                    ini_.mod_autosave_cap = parsed;
                } else if ((key == "MANUAL_SAVE_CAP" || key == "MANUAL_SAVES" || key == "MANUAL_CAP") && ParseNonNegInt(val, parsed)) {
                    ini_.has_manual_save_cap = true;
                    ini_.manual_save_cap = parsed;
                } else if ((key == "AUTOSAVE_CAP" || key == "AUTOSAVE_POOL_CAP") && ParseNonNegInt(val, parsed)) {
                    ini_.has_legacy_autosave_cap = true;
                    ini_.legacy_autosave_cap = parsed;
                } else if ((key == "MAX_TOTAL_SAVES" || key == "MAX_UNLOCKED_SAVES" ||
                            key == "COMBINED_SAVE_CAP" || key == "COMBINED_CAP") && ParseNonNegInt(val, parsed)) {
                    ini_.has_max_total_saves = true;
                    ini_.max_total_saves = parsed;
                }
            }
        }
        ini_.loaded_from = path.string();
    }

    void LoadIniOverrides(const fs::path& default_data_dir) {
        std::error_code ec;
        std::vector<fs::path> candidates;
        if (!plugin_dir_.empty()) candidates.push_back(plugin_dir_ / "GTA6SaveManager.ini");
        if (!host_dir_.empty()) candidates.push_back(host_dir_ / "GTA6SaveManager.ini");
        if (GetEnvUtf8(L"GTA6_SM_TEST_ISOLATE").empty()) {
            candidates.push_back(default_data_dir / "GTA6SaveManager.ini");
        }

        // Deduplicate & load first existing config (plugin/portable wins over global)
        for (const auto& c : candidates) {
            if (fs::is_regular_file(c, ec)) {
                ParseIniFile(c);
                return;
            }
        }
    }

    void ApplyIniDefaultsToSettingsLocked() {
        // INI overrides fill in settings when the user hasn't explicitly configured library.json
        if (settings_.custom_save_root.empty() && !ini_.save_root.empty()) {
            settings_.custom_save_root = ini_.save_root;
        }
        if (settings_.custom_runner_dir.empty() && !ini_.runner_dir.empty()) {
            settings_.custom_runner_dir = ini_.runner_dir;
        }
        if (settings_.custom_scripts_dir.empty() && !ini_.scripts_dir.empty()) {
            settings_.custom_scripts_dir = ini_.scripts_dir;
        }
        if (settings_.custom_game_dir.empty() && !ini_.game_dir.empty()) {
            settings_.custom_game_dir = ini_.game_dir;
        }
        if (!ini_.toggle_hotkey.empty() && !IsUnboundHotkey(ini_.toggle_hotkey)) {
            settings_.toggle_hotkey = ini_.toggle_hotkey;
        }
        if (!ini_.autosave_hotkey.empty()) {
            settings_.autosave_hotkey = IsUnboundHotkey(ini_.autosave_hotkey) ? "Unbound" : ini_.autosave_hotkey;
        }
        if (ini_.has_autosave_enabled) {
            settings_.autosave_enabled = ini_.autosave_enabled;
        }
        if (ini_.has_autosave_interval_min) {
            settings_.autosave_interval_min = std::clamp(ini_.autosave_interval_min, 1, kMaxAutosaveIntervalMin);
        }
        if (ini_.has_toast_level) {
            settings_.toast_level = ini_.toast_level;
            settings_.show_toast_notifications = (ini_.toast_level != ToastLevel::Off);
        }
        if (ini_.has_legacy_autosave_cap) {
            int norm = (ini_.legacy_autosave_cap <= 0) ? 0 : std::clamp(ini_.legacy_autosave_cap, 1, 500);
            if (!ini_.has_gta_autosave_cap) settings_.gta_autosave_cap = norm;
            if (!ini_.has_mod_autosave_cap) settings_.mod_autosave_cap = norm;
        }
        if (ini_.has_gta_autosave_cap) {
            settings_.gta_autosave_cap = (ini_.gta_autosave_cap <= 0) ? 0 : std::clamp(ini_.gta_autosave_cap, 1, 500);
        }
        if (ini_.has_mod_autosave_cap) {
            settings_.mod_autosave_cap = (ini_.mod_autosave_cap <= 0) ? 0 : std::clamp(ini_.mod_autosave_cap, 1, 500);
        }
        if (ini_.has_manual_save_cap) {
            settings_.manual_save_cap = (ini_.manual_save_cap <= 0) ? 0 : std::clamp(ini_.manual_save_cap, 1, 1000);
        }
        if (ini_.has_max_total_saves) {
            settings_.max_total_saves = (ini_.max_total_saves <= 0) ? 0 : std::clamp(ini_.max_total_saves, 1, 2000);
        }
        SyncLegacyAutosaveCapLocked();
    }

    void DetectEnvironment() {
        std::error_code ec;
        std::string local = ExpandEnvUtf8(L"%LOCALAPPDATA%");
        std::string roaming = ExpandEnvUtf8(L"%APPDATA%");

        std::string custom_runner, custom_save, custom_scripts, custom_game;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            custom_runner = settings_.custom_runner_dir;
            custom_save = settings_.custom_save_root;
            custom_scripts = settings_.custom_scripts_dir;
            custom_game = settings_.custom_game_dir;
        }

        // Identify the active running host runner (e.g., VODKA vs LarpMoreBetter)
        fs::path active_host_runner;
        std::string active_host_kind;
        if (!host_dir_.empty()) {
            std::string hn = InferRunnerName(host_dir_);
            if (hn == "VODKA" || hn == "LarpMoreBetter" || hn == "Victory" || HasViseLuauInDir(host_dir_)) {
                active_host_runner = host_dir_;
                active_host_kind = hn;
            }
        }
        if (active_host_runner.empty() && !plugin_dir_.empty()) {
            fs::path pdir = plugin_dir_.parent_path();
            std::string pn = InferRunnerName(pdir);
            if (pn == "VODKA" || pn == "LarpMoreBetter" || pn == "Victory" || HasViseLuauInDir(pdir)) {
                active_host_runner = pdir;
                active_host_kind = pn;
            }
        }

        // Guard against cross-runner stale overrides when switching between VODKA & LarpMoreBetter!
        bool bypass_runner = false;
        bool bypass_save = false;
        if (!active_host_kind.empty() && (active_host_kind == "VODKA" || active_host_kind == "LarpMoreBetter")) {
            if (!custom_runner.empty()) {
                std::string cr_kind = InferRunnerName(fs::path(custom_runner));
                if ((cr_kind == "VODKA" || cr_kind == "LarpMoreBetter") && cr_kind != active_host_kind) {
                    bypass_runner = true;
                }
            }
            if (!custom_save.empty()) {
                std::string cs_low = custom_save;
                for (auto& ch : cs_low) ch = (char)std::tolower((unsigned char)ch);
                bool looks_vodka = (cs_low.find("app.skuza.vodka") != std::string::npos || cs_low.find("\\vodka\\") != std::string::npos);
                bool looks_lmb = (cs_low.find("larpmorebetter") != std::string::npos || cs_low.find("larp-more-better") != std::string::npos);
                if ((active_host_kind == "VODKA" && looks_lmb) || (active_host_kind == "LarpMoreBetter" && looks_vodka)) {
                    bypass_save = true;
                }
            }
        }

        // --- 1. Detect runner directory (for VISE scripts/plugins) ---
        fs::path detected_runner;
        if (!custom_runner.empty() && !bypass_runner && fs::is_directory(fs::path(custom_runner), ec)) {
            detected_runner = fs::path(custom_runner);
        } else {
            std::vector<fs::path> runner_candidates;
            if (!host_dir_.empty()) runner_candidates.push_back(host_dir_);
            if (!plugin_dir_.empty()) {
                runner_candidates.push_back(plugin_dir_);
                runner_candidates.push_back(plugin_dir_.parent_path());
            }
            // Only probe global install dirs if we are not running in isolated test mode
            bool isolated_test = !GetEnvUtf8(L"GTA6_SM_TEST_ISOLATE").empty();
            if (active_host_runner.empty() && !isolated_test && !local.empty()) {
                runner_candidates.push_back(fs::path(local) / "VODKA");
                runner_candidates.push_back(fs::path(local) / "larp-more-better" / "bin");
                runner_candidates.push_back(fs::path(local) / "larp-more-better");
            }
            // Prefer candidate with VISE installed
            for (const auto& cand : runner_candidates) {
                if (HasViseLuauInDir(cand)) {
                    detected_runner = cand;
                    break;
                }
            }
            // Otherwise fall back to host_dir_ or first existing candidate
            if (detected_runner.empty()) {
                for (const auto& cand : runner_candidates) {
                    if (!cand.empty() && fs::is_directory(cand, ec)) {
                        detected_runner = cand;
                        break;
                    }
                }
            }
        }

        // --- 2. Detect live save root ---
        fs::path detected_saves;
        std::string source = "Not Found";

        // 2a. Explicit environment variables set by runners (LARP, Victory, VODKA)
        const wchar_t* env_vars[] = {L"LARP_DATA_DIR", L"VICTORY_DATA_DIR", L"VODKA_DATA_DIR"};
        for (const wchar_t* ev : env_vars) {
            std::string val = GetEnvUtf8(ev);
            if (!val.empty() && FindSavesUnderDataDir(fs::path(val), detected_saves)) {
                source = "Env: " + Utf8FromWide(ev);
                break;
            }
        }

        // 2b. Runner-relative portable data/ folder (e.g. LarpMoreBetter\bin\..\data\7952987A\saves)
        if (detected_saves.empty()) {
            std::vector<fs::path> base_dirs = {detected_runner, host_dir_, plugin_dir_};
            for (const auto& base : base_dirs) {
                if (base.empty()) continue;
                if (FindSavesUnderDataDir(base / "data", detected_saves)) {
                    source = "Runner-Relative (" + InferRunnerName(base) + ")";
                    break;
                }
                if (FindSavesUnderDataDir(base.parent_path() / "data", detected_saves)) {
                    source = "Runner-Relative (" + InferRunnerName(base) + ")";
                    break;
                }
            }
        }

        // 2c. Standard VODKA v0.8.1+ AppData location
        if (detected_saves.empty() && !roaming.empty()) {
            if (FindSavesUnderDataDir(fs::path(roaming) / "app.skuza.vodka" / "data", detected_saves)) {
                source = "VODKA AppData";
            }
        }

        // 2d. Common LarpMoreBetter AppData locations
        if (detected_saves.empty() && !local.empty()) {
            if (FindSavesUnderDataDir(fs::path(local) / "larp-more-better" / "data", detected_saves) ||
                FindSavesUnderDataDir(fs::path(local) / "LarpMoreBetter" / "data", detected_saves)) {
                source = "LARP LocalAppData";
            }
        }

        // 2e. Check custom_scripts_dir or detected_runner/scripts
        fs::path detected_scripts;
        if (!custom_scripts.empty()) {
            detected_scripts = fs::path(custom_scripts);
        } else if (!detected_runner.empty()) {
            detected_scripts = detected_runner / "scripts";
        }

        bool vise_ok = HasViseLuauInDir(detected_runner) ||
                       (!host_dir_.empty() && HasViseLuauInDir(host_dir_)) ||
                       (!plugin_dir_.empty() && HasViseLuauInDir(plugin_dir_.parent_path()));

        {
            std::lock_guard<std::mutex> lk(mtx_);
            runner_dir_ = detected_runner;
            scripts_dir_ = detected_scripts;
            save_root_ = detected_saves;
            save_root_source_ = source;
            vise_installed_ = vise_ok;
            custom_runner_bypassed_ = bypass_runner;
            custom_save_bypassed_ = bypass_save;
            runner_name_ = InferRunnerName(detected_runner.empty() ? host_dir_ : detected_runner);
        }
        if (bypass_runner || bypass_save) {
            Log("Bypassed stale cross-runner override for active runner '" + active_host_kind +
                "' -> runner_dir=" + detected_runner.string() + ", save_root=" + detected_saves.string());
        }
        ttdb_extractor_.Configure(custom_game.empty() ? fs::path() : fs::path(custom_game),
                                  detected_runner.empty() ? host_dir_ : detected_runner);
    }

    void DeployViseLuauScript() {
        // Cold startup NEVER replays a stale nonce from a previous session (nonce=0 until C++ triggers!)
        WriteViseConfig(0, "none");
    }

    // Rewrites gta6_save_manager_autosave.luau directly with inline CFG_* constants so VISE's
    // enable_luau_watch is 100% guaranteed to detect content changes & reload without require() caching.
    // Single source of truth: C++ steady_clock wall timer issues a unique nonce whenever a save is due,
    // and Luau stamps last_mod_save_nonce + last_mod_save_kind back into .data JSON as a deterministic receipt.
    void WriteViseConfig(uint64_t request_nonce = 0, const std::string& request_kind = "mod_auto") {
        std::error_code ec;
        fs::path scripts = ScriptsDir();
        if (scripts.empty() || !IsViseInstalled()) return;
        fs::path lib = scripts / "lib";
        fs::create_directories(lib, ec);
        AppSettings s = GetSettings();
        int64_t interval_ms = (int64_t)std::clamp(s.autosave_interval_min, 1, kMaxAutosaveIntervalMin) * 60LL * 1000LL;

        // Keep legacy lib/save_mgr_cfg.luau updated for backwards compatibility
        {
            std::ofstream f(lib / "save_mgr_cfg.luau", std::ios::trunc);
            if (f) {
                f << "-- Auto-updated by GTA 6 Enhanced Save Manager v" << kAppVersion << "\n"
                  << "return {\n"
                  << "    enabled = " << (s.autosave_enabled ? "true" : "false") << ",\n"
                  << "    interval_ms = " << interval_ms << ",\n"
                  << "    request_nonce = " << request_nonce << ",\n"
                  << "}\n";
            }
        }

        // Write main watched script atomically with inline config (guaranteed content + mtime hot-reload!)
        fs::path script_file = scripts / "gta6_save_manager_autosave.luau";
        fs::path script_tmp = scripts / "gta6_save_manager_autosave.luau.tmp";
        {
            std::ofstream f(script_tmp, std::ios::binary | std::ios::trunc);
            if (f) {
                f << "-- GTA 6 Enhanced Save Manager v" << kAppVersion << " - 100% Silent Native Autosave + Live Weather (VISE Luau)\n"
                  << "-- Driven deterministically by C++ wall-clock timer (zero FPS/dt drift, 100% accurate Mod vs GTA tagging).\n"
                  << "-- Zero pause menu, zero keyboard inputs, works while moving/driving/in combat.\n"
                  << "local CFG_ENABLED = " << (s.autosave_enabled ? "true" : "false") << "\n"
                  << "local CFG_INTERVAL_MS = " << interval_ms << "\n"
                  << "local CFG_REQUEST_NONCE = " << request_nonce << "\n"
                  << "local CFG_REQUEST_KIND = \"" << request_kind << "\"\n"
                  << "local last_handled_nonce = tonumber(vise.storage.get(\"last_handled_nonce\")) or 0\n"
                  << "local pending_request = (CFG_REQUEST_NONCE > 0 and CFG_REQUEST_NONCE ~= last_handled_nonce)\n"
                  << "local weather_elapsed = 0.0\n"
                  << "local last_weather_hash = tonumber(vise.storage.get(\"live_weather_hash\")) or 0\n"
                  << "local function poll_live_weather()\n"
                  << "    if not vise.native.available() then return end\n"
                  << "    local ok_w, wh = pcall(vise.native.call, \"MISC::GET_PREV_WEATHER_TYPE_HASH_NAME\", \"->u32\")\n"
                  << "    if not ok_w or type(wh) ~= \"number\" or wh == 0 then\n"
                  << "        ok_w, wh = pcall(vise.native.call, \"MISC::GET_PREV_WEATHER_TYPE_HASH_NAME\", \"->i32\")\n"
                  << "    end\n"
                  << "    if ok_w and type(wh) == \"number\" and wh ~= 0 then\n"
                  << "        if wh < 0 then wh = wh + 4294967296 end\n"
                  << "        if wh ~= last_weather_hash then\n"
                  << "            last_weather_hash = wh\n"
                  << "            vise.storage.set(\"live_weather_hash\", wh)\n"
                  << "        end\n"
                  << "    end\n"
                  << "end\n"
                  << "local function try_silent_autosave(reason: string)\n"
                  << "    if not vise.native.available() then return false end\n"
                  << "    poll_live_weather()\n"
                  << "    local ok_p, in_p = pcall(vise.native.call, \"MISC::_IS_SAVE_IN_PROGRESS\", \"->b\")\n"
                  << "    if ok_p and in_p then return false end\n"
                  << "    local ok_q, is_q = pcall(vise.native.call, \"MISC::_IS_AUTO_SAVE_PENDING\", \"->b\")\n"
                  << "    if ok_q and is_q then return false end\n"
                  << "    local ok_aq, is_aq = pcall(vise.native.call, \"MISC::_IS_AUTOSAVE_QUEUED\", \"->b\")\n"
                  << "    if ok_aq and is_aq then return false end\n"
                  << "    local ok_r, res = pcall(vise.native.call, \"MISC::_REQUEST_AUTO_SAVE\", \"->b\")\n"
                  << "    if ok_r then\n"
                  << "        local _, post_p = pcall(vise.native.call, \"MISC::_IS_AUTO_SAVE_PENDING\", \"->b\")\n"
                  << "        local _, post_q = pcall(vise.native.call, \"MISC::_IS_AUTOSAVE_QUEUED\", \"->b\")\n"
                  << "        vise.log(string.format(\"GTA6SaveManager: silent _REQUEST_AUTO_SAVE (%s, nonce=%d) -> %s (pending=%s, queued=%s)\", reason, CFG_REQUEST_NONCE, tostring(res), tostring(post_p), tostring(post_q)))\n"
                  << "        return true\n"
                  << "    end\n"
                  << "    return false\n"
                  << "end\n"
                  << "vise.on_tick(function(dt: number)\n"
                  << "    local step = dt or 0.016\n"
                  << "    weather_elapsed = weather_elapsed + step\n"
                  << "    if weather_elapsed >= 3.0 then\n"
                  << "        weather_elapsed = 0.0\n"
                  << "        poll_live_weather()\n"
                  << "    end\n"
                  << "    if pending_request then\n"
                  << "        if try_silent_autosave(CFG_REQUEST_KIND) then\n"
                  << "            pending_request = false\n"
                  << "            last_handled_nonce = CFG_REQUEST_NONCE\n"
                  << "            vise.storage.set(\"last_handled_nonce\", last_handled_nonce)\n"
                  << "            vise.storage.set(\"last_mod_save_nonce\", last_handled_nonce)\n"
                  << "            vise.storage.set(\"last_mod_save_kind\", CFG_REQUEST_KIND)\n"
                  << "        end\n"
                  << "    end\n"
                  << "end)\n"
                  << "vise.log(string.format(\"GTA6SaveManager: VISE silent autosave v" << kAppVersion << " ready (enabled=%s, interval_ms=%d, nonce=%d, kind=%s, pending=%s)\",\n"
                  << "    tostring(CFG_ENABLED), CFG_INTERVAL_MS, CFG_REQUEST_NONCE, CFG_REQUEST_KIND, tostring(pending_request)))\n";
            }
        }
        fs::rename(script_tmp, script_file, ec);
        if (ec) {
            fs::copy_file(script_tmp, script_file, fs::copy_options::overwrite_existing, ec);
            fs::remove(script_tmp, ec);
        }
    }

    std::string ReadLiveViseWeatherUnlocked() const {
        std::error_code ec;
        fs::path scripts = scripts_dir_;
        if (!settings_.custom_scripts_dir.empty()) scripts = fs::path(settings_.custom_scripts_dir);
        else if (scripts.empty()) {
            fs::path rd = settings_.custom_runner_dir.empty() ? runner_dir_ : fs::path(settings_.custom_runner_dir);
            if (!rd.empty()) scripts = rd / "scripts";
        }
        if (scripts.empty()) return "";
        fs::path data_json = scripts / ".data" / "gta6_save_manager_autosave.json";
        if (!fs::is_regular_file(data_json, ec)) return "";
        std::ifstream f(data_json);
        if (!f) return "";
        std::stringstream ss;
        ss << f.rdbuf();
        json_mini::Value root;
        if (!json_mini::Parse(ss.str(), root) || !root.is_object()) return "";
        if (auto* v = root.get("live_weather_hash")) {
            uint32_t wh = (uint32_t)(v->as_int() & 0xFFFFFFFFLL);
            return asav::ResolveWeatherHash(wh);
        }
        return "";
    }

    bool ArchiveSlotInternal(const LiveSlotSummary& ls, const std::string& category,
                             const std::string& note, const std::string& tag,
                             bool allow_duplicate, std::string* out_id = nullptr) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!allow_duplicate) {
            for (const auto& r : records_) {
                if (!r.is_deleted && r.sha256 == ls.sha256) return false;
            }
        }

        int slot_num = settings_.next_slot_number++;
        char id_buf[64];
        std::snprintf(id_buf, sizeof(id_buf), "slot_%04d_%s", slot_num, NowCompactStamp().c_str());
        std::string rec_id = id_buf;
        std::string arch_rel = rec_id;
        fs::path dst = archives_dir_ / arch_rel;

        std::error_code ec;
        fs::create_directories(dst, ec);
        for (const auto& e : fs::recursive_directory_iterator(ls.version_path, ec)) {
            if (!e.is_regular_file(ec)) continue;
            auto rel = fs::relative(e.path(), ls.version_path, ec);
            fs::create_directories((dst / rel).parent_path(), ec);
            fs::copy_file(e.path(), dst / rel, fs::copy_options::overwrite_existing, ec);
            SetFileAttributesW((dst / rel).c_str(), FILE_ATTRIBUTE_NORMAL);
        }

        std::string verified_sha = asav::Sha256Path(dst);
        if (verified_sha != ls.sha256) {
            fs::remove_all(dst, ec);
            QueueToastLocked("Archive failed SHA-256 verification — live save untouched", ToastLevel::Error);
            return false;
        }

        SaveRecord rec;
        rec.id = rec_id;
        rec.slot_number = slot_num;
        rec.category = category;
        rec.original_slot_dir = ls.sarc_name;
        rec.original_version_dir = ls.version_name;
        rec.live_profile_rel = ls.profile_rel;
        rec.archive_rel = arch_rel;
        rec.sha256 = verified_sha;
        rec.checksum_status = "Verified";
        rec.file_size = DirSizeBytes(dst);
        rec.archived_at = NowIsoUtc();
        rec.notes = note;
        rec.info = ls.info;
        if (rec.info.in_game_weather.empty()) {
            rec.info.in_game_weather = ReadLiveViseWeatherUnlocked();
        }

        std::string base_title = !ls.info.chapter_or_mission.empty() ? ls.info.chapter_or_mission : ls.sarc_name;
        rec.display_name = base_title;
        if (!tag.empty()) rec.tags.push_back(tag);

        // Auto-tag newly reached story missions as Milestone!
        if (settings_.auto_tag_milestones && !ls.info.chapter_or_mission.empty()) {
            bool seen_mission = false;
            for (const auto& r : records_) {
                if (!r.is_deleted && r.info.chapter_or_mission == ls.info.chapter_or_mission) {
                    seen_mission = true;
                    break;
                }
            }
            if (!seen_mission && std::find(rec.tags.begin(), rec.tags.end(), "Milestone") == rec.tags.end()) {
                rec.tags.push_back("Milestone");
            }
        }

        records_.push_back(rec);
        SaveOrigin origin = ClassifySaveOrigin(rec);
        if (origin == SaveOrigin::GtaAutosave) {
            EvictOriginCapLocked(SaveOrigin::GtaAutosave, settings_.gta_autosave_cap);
        } else if (origin == SaveOrigin::ModAutosave) {
            EvictOriginCapLocked(SaveOrigin::ModAutosave, settings_.mod_autosave_cap);
        } else if (origin == SaveOrigin::Manual) {
            EvictOriginCapLocked(SaveOrigin::Manual, settings_.manual_save_cap);
        }
        EnforceMaxTotalSavesLocked();
        SaveLibraryLocked();
        if (out_id) *out_id = rec_id;

        // Best-effort live in-game frame capture (outside raw archive folder; never touches SHA-256!)
        HWND ov = overlay_hwnd_.load();
        fs::path thumb_dst = thumbnails_dir_ / (rec_id + ".jpg");
        std::string mslug = mission_art::Slugify(rec.info.chapter_or_mission);
        fs::path mission_cache = !mslug.empty() ? (mission_art_dir_ / (mslug + ".jpg")) : fs::path();
        mission_art::CaptureGameThumbnail(ov, thumb_dst, mission_cache);
        return true;
    }

    void DeleteRecordThumbnail(const std::string& rec_id) const {
        if (thumbnails_dir_.empty() || rec_id.empty()) return;
        std::error_code ec;
        const char* exts[] = {".jpg", ".jpeg", ".png", ".webp", ".bmp"};
        for (const char* ext : exts) {
            fs::path tp = thumbnails_dir_ / (rec_id + ext);
            if (fs::exists(tp, ec)) fs::remove(tp, ec);
        }
    }

    int EvictOriginCapLocked(SaveOrigin origin, int cap) {
        if (cap <= 0) return 0;  // 0 = unlimited
        std::vector<size_t> idxs;
        for (size_t i = 0; i < records_.size(); ++i) {
            const auto& r = records_[i];
            if (!r.is_deleted && !r.is_favorite && !r.is_locked && ClassifySaveOrigin(r) == origin) {
                idxs.push_back(i);
            }
        }
        if ((int)idxs.size() <= cap) return 0;
        std::sort(idxs.begin(), idxs.end(), [&](size_t a, size_t b) {
            return records_[a].slot_number < records_[b].slot_number;
        });
        int to_drop = (int)idxs.size() - cap;
        std::error_code ec;
        std::set<size_t> drop_set;
        for (int k = 0; k < to_drop; ++k) {
            size_t idx = idxs[(size_t)k];
            fs::remove_all(archives_dir_ / records_[idx].archive_rel, ec);
            DeleteRecordThumbnail(records_[idx].id);
            drop_set.insert(idx);
        }
        std::vector<SaveRecord> kept;
        kept.reserve(records_.size() - drop_set.size());
        for (size_t i = 0; i < records_.size(); ++i) {
            if (!drop_set.count(i)) kept.push_back(std::move(records_[i]));
        }
        records_ = std::move(kept);
        return to_drop;
    }

    int EnforceMaxTotalSavesLocked() {
        if (settings_.max_total_saves <= 0) return 0;  // 0 = unlimited
        std::vector<size_t> unlocked_idxs;
        for (size_t i = 0; i < records_.size(); ++i) {
            const auto& r = records_[i];
            if (!r.is_deleted && !r.is_favorite && !r.is_locked) {
                unlocked_idxs.push_back(i);
            }
        }
        if ((int)unlocked_idxs.size() <= settings_.max_total_saves) return 0;
        std::sort(unlocked_idxs.begin(), unlocked_idxs.end(), [&](size_t a, size_t b) {
            return records_[a].slot_number < records_[b].slot_number;
        });
        int to_drop = (int)unlocked_idxs.size() - settings_.max_total_saves;
        std::error_code ec;
        std::set<size_t> drop_set;
        for (int k = 0; k < to_drop; ++k) {
            size_t idx = unlocked_idxs[(size_t)k];
            fs::remove_all(archives_dir_ / records_[idx].archive_rel, ec);
            DeleteRecordThumbnail(records_[idx].id);
            drop_set.insert(idx);
        }
        std::vector<SaveRecord> kept;
        kept.reserve(records_.size() - drop_set.size());
        for (size_t i = 0; i < records_.size(); ++i) {
            if (!drop_set.count(i)) kept.push_back(std::move(records_[i]));
        }
        records_ = std::move(kept);
        return to_drop;
    }

    void PruneRestoreBinLocked() {
        std::vector<size_t> del_idxs;
        for (size_t i = 0; i < records_.size(); ++i) {
            if (records_[i].is_deleted) del_idxs.push_back(i);
        }
        if (del_idxs.size() <= 20) return;
        std::sort(del_idxs.begin(), del_idxs.end(), [&](size_t a, size_t b) {
            return records_[a].slot_number < records_[b].slot_number;
        });
        size_t drop_n = del_idxs.size() - 20;
        std::error_code ec;
        std::set<size_t> drop_set;
        for (size_t k = 0; k < drop_n; ++k) {
            size_t idx = del_idxs[k];
            fs::remove_all(restore_dir_ / records_[idx].archive_rel, ec);
            DeleteRecordThumbnail(records_[idx].id);
            drop_set.insert(idx);
        }
        std::vector<SaveRecord> kept;
        for (size_t i = 0; i < records_.size(); ++i) {
            if (!drop_set.count(i)) kept.push_back(std::move(records_[i]));
        }
        records_ = std::move(kept);
    }

    void SaveLibraryLocked() {
        using V = json_mini::Value;
        V root = V::Object();
        V st = V::Object();
        st.obj["autosave_enabled"] = V::Bool(settings_.autosave_enabled);
        st.obj["autosave_interval_min"] = V::Int(settings_.autosave_interval_min);
        st.obj["gta_autosave_cap"] = V::Int(settings_.gta_autosave_cap);
        st.obj["mod_autosave_cap"] = V::Int(settings_.mod_autosave_cap);
        st.obj["manual_save_cap"] = V::Int(settings_.manual_save_cap);
        st.obj["rotating_pool_cap"] = V::Int(settings_.rotating_pool_cap);
        st.obj["max_total_saves"] = V::Int(settings_.max_total_saves);
        st.obj["toast_level"] = V::String(ToastLevelToString(settings_.toast_level));
        st.obj["show_toast_notifications"] = V::Bool(settings_.toast_level != ToastLevel::Off);
        st.obj["auto_tag_milestones"] = V::Bool(settings_.auto_tag_milestones);
        st.obj["custom_save_root"] = V::String(settings_.custom_save_root);
        st.obj["custom_runner_dir"] = V::String(settings_.custom_runner_dir);
        st.obj["custom_scripts_dir"] = V::String(settings_.custom_scripts_dir);
        st.obj["custom_game_dir"] = V::String(settings_.custom_game_dir);
        st.obj["toggle_hotkey"] = V::String(settings_.toggle_hotkey);
        st.obj["autosave_hotkey"] = V::String(settings_.autosave_hotkey);
        st.obj["last_pre_swap_backup_id"] = V::String(settings_.last_pre_swap_backup_id);
        st.obj["next_slot_number"] = V::Int(settings_.next_slot_number);
        st.obj["vise_nonce"] = V::Int((int64_t)settings_.vise_nonce);
        root.obj["settings"] = std::move(st);

        V arr = V::Array();
        for (const auto& r : records_) {
            V o = V::Object();
            o.obj["id"] = V::String(r.id);
            o.obj["slot_number"] = V::Int(r.slot_number);
            o.obj["display_name"] = V::String(r.display_name);
            o.obj["category"] = V::String(r.category);
            o.obj["original_slot_dir"] = V::String(r.original_slot_dir);
            o.obj["original_version_dir"] = V::String(r.original_version_dir);
            o.obj["live_profile_rel"] = V::String(r.live_profile_rel);
            o.obj["archive_rel"] = V::String(r.archive_rel);
            o.obj["sha256"] = V::String(r.sha256);
            o.obj["checksum_status"] = V::String(r.checksum_status);
            o.obj["file_size"] = V::Int((int64_t)r.file_size);
            o.obj["archived_at"] = V::String(r.archived_at);
            o.obj["notes"] = V::String(r.notes);
            o.obj["is_favorite"] = V::Bool(r.is_favorite);
            o.obj["is_locked"] = V::Bool(r.is_locked);
            o.obj["is_deleted"] = V::Bool(r.is_deleted);
            o.obj["deleted_at"] = V::String(r.deleted_at);

            V tg = V::Array();
            for (const auto& t : r.tags) tg.arr.push_back(V::String(t));
            o.obj["tags"] = std::move(tg);

            V inf = V::Object();
            inf.obj["format_label"] = V::String(r.info.format_label);
            inf.obj["mission_name"] = V::String(r.info.mission_name);
            inf.obj["chapter_or_mission"] = V::String(r.info.chapter_or_mission);
            inf.obj["progress_flags_hex"] = V::String(r.info.progress_flags_hex);
            inf.obj["compressed_size"] = V::Int((int64_t)r.info.compressed_size);
            inf.obj["uncompressed_size"] = V::Int((int64_t)r.info.uncompressed_size);
            inf.obj["save_timestamp"] = V::String(r.info.save_timestamp);
            inf.obj["has_completion"] = V::Bool(r.info.has_completion);
            inf.obj["completion_pct"] = V::Double(r.info.completion_pct);
            inf.obj["has_money"] = V::Bool(r.info.has_money);
            inf.obj["money"] = V::Int(r.info.money);
            inf.obj["money_pocket"] = V::Int(r.info.money_pocket);
            inf.obj["money_bank"] = V::Int(r.info.money_bank);
            inf.obj["money_stash"] = V::Int(r.info.money_stash);
            inf.obj["money_savings"] = V::Int(r.info.money_savings);
            inf.obj["has_playtime"] = V::Bool(r.info.has_playtime);
            inf.obj["playtime_seconds"] = V::Int(r.info.playtime_seconds);
            inf.obj["kills"] = V::Int(r.info.kills);
            inf.obj["in_game_clock"] = V::String(r.info.in_game_clock);
            inf.obj["in_game_date"] = V::String(r.info.in_game_date);
            inf.obj["in_game_weather"] = V::String(r.info.in_game_weather);
            inf.obj["in_game_location"] = V::String(r.info.in_game_location);
            inf.obj["wanted_status"] = V::String(r.info.wanted_status);
            inf.obj["outfit_loadout"] = V::String(r.info.outfit_loadout);
            V veh = V::Array();
            for (const auto& vn : r.info.garage_vehicles) veh.arr.push_back(V::String(vn));
            inf.obj["garage_vehicles"] = std::move(veh);
            o.obj["info"] = std::move(inf);

            arr.arr.push_back(std::move(o));
        }
        root.obj["records"] = std::move(arr);

        fs::path tmp = db_file_;
        tmp += ".tmp";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (f) f << json_mini::Dump(root, 2);
        }
        std::error_code ec;
        fs::rename(tmp, db_file_, ec);
        library_revision_.fetch_add(1);
    }

    void LoadLibraryLocked() {
        std::ifstream f(db_file_, std::ios::binary);
        if (!f) return;
        std::stringstream ss;
        ss << f.rdbuf();
        json_mini::Value root;
        if (!json_mini::Parse(ss.str(), root) || !root.is_object()) return;

        if (auto* st = root.get("settings"); st && st->is_object()) {
            if (auto* v = st->get("autosave_enabled")) settings_.autosave_enabled = v->as_bool(false);
            if (auto* v = st->get("autosave_interval_min")) {
                settings_.autosave_interval_min = std::clamp((int)v->as_int(5), 1, kMaxAutosaveIntervalMin);
            }
            bool has_gta_cap = false, has_mod_cap = false, has_legacy_auto_cap = false;
            int legacy_auto_cap = 15;
            if (auto* v = st->get("rotating_pool_cap")) {
                legacy_auto_cap = (int)v->as_int(15);
                has_legacy_auto_cap = true;
                settings_.rotating_pool_cap = legacy_auto_cap;
            }
            if (auto* v = st->get("gta_autosave_cap")) {
                settings_.gta_autosave_cap = (int)v->as_int(15);
                has_gta_cap = true;
            }
            if (auto* v = st->get("mod_autosave_cap")) {
                settings_.mod_autosave_cap = (int)v->as_int(15);
                has_mod_cap = true;
            }
            if (has_legacy_auto_cap) {
                int norm_legacy = (legacy_auto_cap <= 0) ? 0 : std::clamp(legacy_auto_cap, 1, 500);
                if (!has_gta_cap) settings_.gta_autosave_cap = norm_legacy;
                if (!has_mod_cap) settings_.mod_autosave_cap = norm_legacy;
            }
            if (auto* v = st->get("manual_save_cap")) settings_.manual_save_cap = (int)v->as_int(0);
            if (auto* v = st->get("max_total_saves")) settings_.max_total_saves = (int)v->as_int(0);
            settings_.gta_autosave_cap = (settings_.gta_autosave_cap <= 0) ? 0 : std::clamp(settings_.gta_autosave_cap, 1, 500);
            settings_.mod_autosave_cap = (settings_.mod_autosave_cap <= 0) ? 0 : std::clamp(settings_.mod_autosave_cap, 1, 500);
            settings_.manual_save_cap  = (settings_.manual_save_cap  <= 0) ? 0 : std::clamp(settings_.manual_save_cap,  1, 1000);
            settings_.max_total_saves  = (settings_.max_total_saves  <= 0) ? 0 : std::clamp(settings_.max_total_saves,  1, 2000);
            SyncLegacyAutosaveCapLocked();

            if (auto* v = st->get("toast_level")) {
                settings_.toast_level = ParseToastLevel(v->as_string(), ToastLevel::Info);
                settings_.show_toast_notifications = (settings_.toast_level != ToastLevel::Off);
            } else if (auto* v = st->get("show_toast_notifications")) {
                settings_.show_toast_notifications = v->as_bool(true);
                settings_.toast_level = settings_.show_toast_notifications ? ToastLevel::Info : ToastLevel::Off;
            }
            if (auto* v = st->get("auto_tag_milestones")) settings_.auto_tag_milestones = v->as_bool(true);
            if (auto* v = st->get("custom_save_root")) settings_.custom_save_root = v->as_string();
            if (auto* v = st->get("custom_runner_dir")) settings_.custom_runner_dir = v->as_string();
            if (auto* v = st->get("custom_scripts_dir")) settings_.custom_scripts_dir = v->as_string();
            if (auto* v = st->get("custom_game_dir")) settings_.custom_game_dir = v->as_string();
            if (auto* v = st->get("toggle_hotkey")) {
                std::string hk = v->as_string();
                if (!hk.empty() && !IsUnboundHotkey(hk)) settings_.toggle_hotkey = hk;
            }
            if (auto* v = st->get("autosave_hotkey")) {
                std::string hk = v->as_string();
                if (!hk.empty()) settings_.autosave_hotkey = IsUnboundHotkey(hk) ? "Unbound" : hk;
            }
            if (auto* v = st->get("last_pre_swap_backup_id")) settings_.last_pre_swap_backup_id = v->as_string();
            if (auto* v = st->get("next_slot_number")) settings_.next_slot_number = (int)v->as_int(1);
            if (auto* v = st->get("vise_nonce")) settings_.vise_nonce = (uint64_t)v->as_int(0);
        }

        if (auto* arr = root.get("records"); arr && arr->is_array()) {
            for (const auto& o : arr->arr) {
                if (!o.is_object()) continue;
                SaveRecord r;
                if (auto* v = o.get("id")) r.id = v->as_string();
                if (auto* v = o.get("slot_number")) r.slot_number = (int)v->as_int();
                if (auto* v = o.get("display_name")) r.display_name = v->as_string();
                if (auto* v = o.get("category")) r.category = v->as_string("Manual");
                if (auto* v = o.get("original_slot_dir")) r.original_slot_dir = v->as_string();
                if (auto* v = o.get("original_version_dir")) r.original_version_dir = v->as_string();
                if (auto* v = o.get("live_profile_rel")) r.live_profile_rel = v->as_string();
                if (auto* v = o.get("archive_rel")) r.archive_rel = v->as_string();
                if (auto* v = o.get("sha256")) r.sha256 = v->as_string();
                if (auto* v = o.get("checksum_status")) r.checksum_status = v->as_string("Verified");
                if (auto* v = o.get("file_size")) r.file_size = (uint64_t)v->as_int();
                if (auto* v = o.get("archived_at")) r.archived_at = v->as_string();
                if (auto* v = o.get("notes")) r.notes = v->as_string();
                if (auto* v = o.get("is_favorite")) r.is_favorite = v->as_bool();
                if (auto* v = o.get("is_locked")) r.is_locked = v->as_bool();
                if (auto* v = o.get("is_deleted")) r.is_deleted = v->as_bool();
                if (auto* v = o.get("deleted_at")) r.deleted_at = v->as_string();
                if (auto* tg = o.get("tags"); tg && tg->is_array()) {
                    for (const auto& t : tg->arr) r.tags.push_back(t.as_string());
                }
                if (auto* inf = o.get("info"); inf && inf->is_object()) {
                    if (auto* v = inf->get("format_label")) r.info.format_label = v->as_string();
                    if (auto* v = inf->get("mission_name")) r.info.mission_name = v->as_string();
                    if (auto* v = inf->get("chapter_or_mission")) r.info.chapter_or_mission = v->as_string();
                    if (auto* v = inf->get("progress_flags_hex")) r.info.progress_flags_hex = v->as_string();
                    if (auto* v = inf->get("compressed_size")) r.info.compressed_size = (uint64_t)v->as_int();
                    if (auto* v = inf->get("uncompressed_size")) r.info.uncompressed_size = (uint64_t)v->as_int();
                    if (auto* v = inf->get("save_timestamp")) r.info.save_timestamp = v->as_string();
                    if (auto* v = inf->get("has_completion")) r.info.has_completion = v->as_bool();
                    if (auto* v = inf->get("completion_pct")) r.info.completion_pct = v->as_double();
                    if (auto* v = inf->get("has_money")) r.info.has_money = v->as_bool();
                    if (auto* v = inf->get("money")) r.info.money = v->as_int();
                    if (auto* v = inf->get("money_pocket")) r.info.money_pocket = v->as_int();
                    if (auto* v = inf->get("money_bank")) r.info.money_bank = v->as_int();
                    if (auto* v = inf->get("money_stash")) r.info.money_stash = v->as_int();
                    if (auto* v = inf->get("money_savings")) r.info.money_savings = v->as_int();
                    if (auto* v = inf->get("has_playtime")) r.info.has_playtime = v->as_bool();
                    if (auto* v = inf->get("playtime_seconds")) r.info.playtime_seconds = v->as_int();
                    if (auto* v = inf->get("kills")) r.info.kills = v->as_int();
                    if (auto* v = inf->get("in_game_clock")) r.info.in_game_clock = v->as_string();
                    if (auto* v = inf->get("in_game_date")) r.info.in_game_date = v->as_string();
                    if (auto* v = inf->get("in_game_weather")) r.info.in_game_weather = v->as_string();
                    if (auto* v = inf->get("in_game_location")) r.info.in_game_location = v->as_string();
                    if (auto* v = inf->get("wanted_status")) r.info.wanted_status = v->as_string();
                    if (auto* v = inf->get("outfit_loadout")) r.info.outfit_loadout = v->as_string();
                    if (auto* veh = inf->get("garage_vehicles"); veh && veh->is_array()) {
                        for (const auto& vn : veh->arr) r.info.garage_vehicles.push_back(vn.as_string());
                    }
                }
                records_.push_back(std::move(r));
            }
        }
    }
};

}  // namespace savemgr
