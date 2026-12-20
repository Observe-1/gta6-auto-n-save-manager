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

namespace fs = std::filesystem;

namespace savemgr {

inline const char* kAppVersion = "3.1.0";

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
    std::string category = "Manual";  // Manual | Mission Backup | Autosave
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

struct AppSettings {
    bool autosave_enabled = false;
    int autosave_interval_min = 5;
    int rotating_pool_cap = 15;
    bool show_toast_notifications = true;
    bool auto_tag_milestones = true;
    std::string custom_save_root;
    std::string last_pre_swap_backup_id;
    int next_slot_number = 1;
    uint64_t vise_nonce = 0;
};

class SaveManager {
public:
    explicit SaveManager(const fs::path& custom_data_dir = fs::path()) {
        if (!custom_data_dir.empty()) {
            data_root_ = custom_data_dir;
        } else {
            std::string local = ExpandEnvUtf8(L"%LOCALAPPDATA%");
            data_root_ = fs::path(local) / "GTA6SaveManager";
        }
        archives_dir_ = data_root_ / "archives";
        restore_dir_ = data_root_ / "restore_bin";
        db_file_ = data_root_ / "data" / "library.json";
        log_file_ = data_root_ / "logs" / "native_asi.log";

        std::error_code ec;
        fs::create_directories(archives_dir_, ec);
        fs::create_directories(restore_dir_, ec);
        fs::create_directories(db_file_.parent_path(), ec);
        fs::create_directories(log_file_.parent_path(), ec);

        DetectEnvironment();
        LoadLibraryLocked();
        DeployViseLuauScript();
        Log("Initialized GTA 6 Enhanced Save Manager v" + std::string(kAppVersion) +
            " | save_root=" + save_root_.string() + " | vodka_dir=" + vodka_dir_.string());
    }

    ~SaveManager() { StopBackgroundLoop(); }

    void Log(const std::string& msg) {
        std::lock_guard<std::mutex> lk(log_mtx_);
        std::ofstream f(log_file_, std::ios::app);
        if (f) f << NowIsoUtc() << " [INFO] " << msg << "\n";
    }

    fs::path DataRoot() const { return data_root_; }
    fs::path ArchivesDir() const { return archives_dir_; }
    fs::path SaveRoot() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return settings_.custom_save_root.empty() ? save_root_ : fs::path(settings_.custom_save_root);
    }
    fs::path VodkaDir() const { return vodka_dir_; }
    bool IsViseInstalled() const { return vise_installed_; }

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
        WriteViseConfig();
    }

    void SetAutosaveEnabled(bool enabled) {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.autosave_enabled = enabled;
            autosave_elapsed_sec_ = 0;
            SaveLibraryLocked();
        }
        WriteViseConfig();
    }

    void SetAutosaveInterval(int minutes) {
        minutes = std::clamp(minutes, 1, 120);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            settings_.autosave_interval_min = minutes;
            autosave_elapsed_sec_ = 0;
            SaveLibraryLocked();
        }
        WriteViseConfig();
    }

    int GetAutosaveRemainingSec() const {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!settings_.autosave_enabled) return 0;
        int total = settings_.autosave_interval_min * 60;
        int rem = total - autosave_elapsed_sec_;
        return rem > 0 ? rem : 0;
    }

    std::string GetAutosaveStatus() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return autosave_status_;
    }

    std::string GetLastToast() {
        std::lock_guard<std::mutex> lk(mtx_);
        std::string t = pending_toast_;
        pending_toast_.clear();
        return t;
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
            std::string cat = !force_category.empty() ? force_category
                              : (ls.info.is_autosave ? "Autosave" : "Manual");
            if (ArchiveSlotInternal(ls, cat, custom_note, custom_tag, false)) {
                ++archived_count;
            }
        }
        return archived_count;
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
    void TriggerSilentAutosaveNow() {
        if (vise_installed_) {
            {
                std::lock_guard<std::mutex> lk(mtx_);
                ++settings_.vise_nonce;
                autosave_status_ = "Triggered VISE Silent Save (" + NowIsoUtc().substr(11) + ")";
                pending_toast_ = "Silent Autosave triggered via VISE (_REQUEST_AUTO_SAVE)";
                SaveLibraryLocked();
            }
            WriteViseConfig();
        } else {
            int n = SyncLiveSaves(true, "Silent Timed Autosave", "Autosave", "Autosave");
            std::lock_guard<std::mutex> lk(mtx_);
            autosave_status_ = n > 0 ? ("Saved silently at " + NowIsoUtc().substr(11))
                                     : ("No new save data at " + NowIsoUtc().substr(11));
            if (n > 0 && settings_.show_toast_notifications) {
                pending_toast_ = "Silent Background Autosave archived & SHA-256 verified";
            }
        }
    }

    void StartBackgroundLoop() {
        if (running_.exchange(true)) return;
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
                // Watch live saves every 2s
                if (tick % 2 == 0) {
                    int added = SyncLiveSaves(false);
                    if (added > 0) {
                        std::lock_guard<std::mutex> lk(mtx_);
                        if (settings_.show_toast_notifications) {
                            pending_toast_ = "Archived " + std::to_string(added) + " new GTA 6 save(s) [SHA-256 OK]";
                        }
                    }
                }
                // Silent timed autosave countdown (every 1s)
                bool should_trigger = false;
                {
                    std::lock_guard<std::mutex> lk(mtx_);
                    if (settings_.autosave_enabled) {
                        ++autosave_elapsed_sec_;
                        int target = settings_.autosave_interval_min * 60;
                        if (autosave_elapsed_sec_ >= target) {
                            autosave_elapsed_sec_ = 0;
                            should_trigger = true;
                        }
                    } else {
                        autosave_elapsed_sec_ = 0;
                        autosave_status_ = "Disabled";
                    }
                }
                if (should_trigger) {
                    TriggerSilentAutosaveNow();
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
    fs::path archives_dir_;
    fs::path restore_dir_;
    fs::path db_file_;
    fs::path log_file_;
    fs::path save_root_;
    fs::path vodka_dir_;
    bool vise_installed_ = false;

    mutable std::mutex mtx_;
    std::mutex log_mtx_;
    AppSettings settings_;
    std::vector<SaveRecord> records_;
    int autosave_elapsed_sec_ = 0;
    std::string autosave_status_ = "Disabled";
    std::string pending_toast_;
    std::atomic<bool> running_{false};
    std::thread bg_thread_;

    void DetectEnvironment() {
        std::error_code ec;
        std::string local = ExpandEnvUtf8(L"%LOCALAPPDATA%");
        std::string roaming = ExpandEnvUtf8(L"%APPDATA%");

        fs::path v_cand = fs::path(local) / "VODKA";
        if (fs::is_directory(v_cand, ec)) {
            vodka_dir_ = v_cand;
            vise_installed_ = fs::is_regular_file(vodka_dir_ / "plugins" / "vise-luau.asi", ec) ||
                              fs::is_regular_file(vodka_dir_ / "mods" / "vise-luau.asi", ec) ||
                              fs::is_regular_file(vodka_dir_ / "vise" / "plugins" / "vise-luau.asi", ec);
        }

        // Standard VODKA v0.8.1 GTA 6 Connected Storage root
        fs::path s_cand = fs::path(roaming) / "app.skuza.vodka" / "data" / "7952987A" / "saves";
        if (fs::is_directory(s_cand, ec)) {
            save_root_ = s_cand;
        } else {
            // Fallback: scan app.skuza.vodka/data/*/saves
            fs::path vdata = fs::path(roaming) / "app.skuza.vodka" / "data";
            if (fs::is_directory(vdata, ec)) {
                for (const auto& e : fs::directory_iterator(vdata, ec)) {
                    if (fs::is_directory(e.path() / "saves", ec)) {
                        save_root_ = e.path() / "saves";
                        break;
                    }
                }
            }
        }
    }

    void DeployViseLuauScript() {
        std::error_code ec;
        if (vodka_dir_.empty()) return;
        fs::path scripts = vodka_dir_ / "scripts";
        fs::path lib = scripts / "lib";
        fs::create_directories(lib, ec);
        fs::path script_file = scripts / "gta6_save_manager_autosave.luau";
        if (!fs::is_regular_file(script_file, ec)) {
            std::ofstream f(script_file);
            if (f) {
                f << "-- GTA 6 Enhanced Save Manager v3.1.0 - 100% Silent Native Autosave (VISE Luau)\n"
                  << "-- Calls GTA VI native MISC::_REQUEST_AUTO_SAVE on the game script tick thread.\n"
                  << "-- Zero pause menu, zero keyboard inputs, works while moving/driving/in combat.\n"
                  << "local cfg_ok, cfg = pcall(require, \"save_mgr_cfg\")\n"
                  << "if not cfg_ok or type(cfg) ~= \"table\" then\n"
                  << "    cfg = { enabled = false, interval_ms = 300000, request_nonce = 0 }\n"
                  << "end\n"
                  << "local last_handled_nonce = tonumber(vise.storage.get(\"last_handled_nonce\")) or 0\n"
                  << "local pending_request = (type(cfg.request_nonce) == \"number\" and cfg.request_nonce > last_handled_nonce)\n"
                  << "local elapsed_sec = 0.0\n"
                  << "local function try_silent_autosave(reason: string)\n"
                  << "    if not vise.native.available() then return false end\n"
                  << "    local ok_p, in_p = pcall(vise.native.call, \"MISC::_IS_SAVE_IN_PROGRESS\", \"->b\")\n"
                  << "    if ok_p and in_p then return false end\n"
                  << "    local ok_q, is_q = pcall(vise.native.call, \"MISC::_IS_AUTO_SAVE_PENDING\", \"->b\")\n"
                  << "    if ok_q and is_q then return false end\n"
                  << "    local ok_r, res = pcall(vise.native.call, \"MISC::_REQUEST_AUTO_SAVE\", \"->b\")\n"
                  << "    if ok_r then\n"
                  << "        vise.log(string.format(\"GTA6SaveManager: silent _REQUEST_AUTO_SAVE (%s) -> %s\", reason, tostring(res)))\n"
                  << "        return true\n"
                  << "    end\n"
                  << "    return false\n"
                  << "end\n"
                  << "vise.on_tick(function(dt: number)\n"
                  << "    if pending_request then\n"
                  << "        if try_silent_autosave(\"manager_trigger\") then\n"
                  << "            pending_request = false\n"
                  << "            elapsed_sec = 0.0\n"
                  << "            last_handled_nonce = tonumber(cfg.request_nonce) or last_handled_nonce\n"
                  << "            vise.storage.set(\"last_handled_nonce\", last_handled_nonce)\n"
                  << "        end\n"
                  << "        return\n"
                  << "    end\n"
                  << "    if cfg.enabled then\n"
                  << "        elapsed_sec = elapsed_sec + (dt or 0.016)\n"
                  << "        local target_sec = (tonumber(cfg.interval_ms) or 300000) / 1000.0\n"
                  << "        if elapsed_sec >= target_sec then\n"
                  << "            if try_silent_autosave(\"timed_interval\") then\n"
                  << "                elapsed_sec = 0.0\n"
                  << "            end\n"
                  << "        end\n"
                  << "    end\n"
                  << "end)\n"
                  << "vise.log(string.format(\"GTA6SaveManager: VISE silent autosave ready (enabled=%s, interval_ms=%d, nonce=%d)\",\n"
                  << "    tostring(cfg.enabled), tonumber(cfg.interval_ms) or 300000, tonumber(cfg.request_nonce) or 0))\n";
            }
        }
        WriteViseConfig();
    }

    void WriteViseConfig() {
        std::error_code ec;
        if (vodka_dir_.empty()) return;
        fs::path scripts = vodka_dir_ / "scripts";
        fs::path lib = scripts / "lib";
        fs::create_directories(lib, ec);
        AppSettings s = GetSettings();
        {
            std::ofstream f(lib / "save_mgr_cfg.luau");
            if (f) {
                f << "-- Auto-updated by GTA 6 Enhanced Save Manager v" << kAppVersion << "\n"
                  << "return {\n"
                  << "    enabled = " << (s.autosave_enabled ? "true" : "false") << ",\n"
                  << "    interval_ms = " << (s.autosave_interval_min * 60 * 1000) << ",\n"
                  << "    request_nonce = " << s.vise_nonce << ",\n"
                  << "}\n";
            }
        }
        // Touch main watched script so VISE's enable_luau_watch hot-reloads config immediately
        fs::path script_file = scripts / "gta6_save_manager_autosave.luau";
        if (fs::is_regular_file(script_file, ec)) {
            fs::last_write_time(script_file, fs::file_time_type::clock::now(), ec);
        }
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
        if (category == "Autosave") EvictRotatingAutosavesLocked();
        SaveLibraryLocked();
        if (out_id) *out_id = rec_id;
        return true;
    }

    void EvictRotatingAutosavesLocked() {
        std::vector<size_t> auto_idxs;
        for (size_t i = 0; i < records_.size(); ++i) {
            const auto& r = records_[i];
            if (!r.is_deleted && r.category == "Autosave" && !r.is_favorite && !r.is_locked) {
                auto_idxs.push_back(i);
            }
        }
        if ((int)auto_idxs.size() <= settings_.rotating_pool_cap) return;
        std::sort(auto_idxs.begin(), auto_idxs.end(), [&](size_t a, size_t b) {
            return records_[a].slot_number < records_[b].slot_number;
        });
        int to_drop = (int)auto_idxs.size() - settings_.rotating_pool_cap;
        std::error_code ec;
        for (int k = 0; k < to_drop; ++k) {
            auto& r = records_[auto_idxs[(size_t)k]];
            fs::remove_all(archives_dir_ / r.archive_rel, ec);
            r.is_deleted = true;
            r.deleted_at = NowIsoUtc();
        }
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
            fs::remove_all(restore_dir_ / records_[del_idxs[k]].archive_rel, ec);
            drop_set.insert(del_idxs[k]);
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
        st.obj["rotating_pool_cap"] = V::Int(settings_.rotating_pool_cap);
        st.obj["show_toast_notifications"] = V::Bool(settings_.show_toast_notifications);
        st.obj["auto_tag_milestones"] = V::Bool(settings_.auto_tag_milestones);
        st.obj["custom_save_root"] = V::String(settings_.custom_save_root);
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
            inf.obj["save_timestamp"] = V::String(r.info.save_timestamp);
            inf.obj["has_completion"] = V::Bool(r.info.has_completion);
            inf.obj["completion_pct"] = V::Double(r.info.completion_pct);
            inf.obj["has_money"] = V::Bool(r.info.has_money);
            inf.obj["money"] = V::Int(r.info.money);
            inf.obj["has_playtime"] = V::Bool(r.info.has_playtime);
            inf.obj["playtime_seconds"] = V::Int(r.info.playtime_seconds);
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
            if (auto* v = st->get("autosave_interval_min")) settings_.autosave_interval_min = (int)v->as_int(5);
            if (auto* v = st->get("rotating_pool_cap")) settings_.rotating_pool_cap = (int)v->as_int(15);
            if (auto* v = st->get("show_toast_notifications")) settings_.show_toast_notifications = v->as_bool(true);
            if (auto* v = st->get("auto_tag_milestones")) settings_.auto_tag_milestones = v->as_bool(true);
            if (auto* v = st->get("custom_save_root")) settings_.custom_save_root = v->as_string();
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
                    if (auto* v = inf->get("save_timestamp")) r.info.save_timestamp = v->as_string();
                    if (auto* v = inf->get("has_completion")) r.info.has_completion = v->as_bool();
                    if (auto* v = inf->get("completion_pct")) r.info.completion_pct = v->as_double();
                    if (auto* v = inf->get("has_money")) r.info.has_money = v->as_bool();
                    if (auto* v = inf->get("money")) r.info.money = v->as_int();
                    if (auto* v = inf->get("has_playtime")) r.info.has_playtime = v->as_bool();
                    if (auto* v = inf->get("playtime_seconds")) r.info.playtime_seconds = v->as_int();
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
