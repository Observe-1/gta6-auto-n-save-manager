// Native C++20 unit test suite for GTA6SaveManager.asi core & ASAV/JSAV parser.
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "asav_parser.h"
#include "save_manager.h"

namespace fs = std::filesystem;

int main() {
    // 1. Verify read-only ASAV v2 + AES-256-CTR + LZ4 + JSAV v3 decode against local safety backup (if present)
    fs::path backup_dir;
    if (const char* env_dir = std::getenv("GTA6_SAFETY_BACKUP_DIR"); env_dir && *env_dir) {
        backup_dir = fs::path(env_dir);
    } else {
        fs::path cand_parent = fs::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "GTA6_Backup";
        std::error_code ec0;
        if (fs::is_directory(cand_parent, ec0)) {
            for (const auto& e : fs::directory_iterator(cand_parent, ec0)) {
                if (e.is_directory(ec0) && e.path().filename().string().rfind("GTA6_LiveSaves_ReadOnlyBackup_", 0) == 0) {
                    fs::path p = e.path() / "saves" / "0009000000000001" / "00000000-0000-0000-0000-00007952987a" / "SARC0000~f3a9b4e1a0576c96" / "v7";
                    if (fs::is_directory(p, ec0)) backup_dir = p;
                }
            }
        }
    }
    if (fs::is_directory(backup_dir)) {
        auto info = asav::ParseSavePath(backup_dir);
        std::printf("Parsed real backup: mission='%s' pct=%.2f%% money=%lld playtime=%llds loc='%s' status='%s' veh=%zu outfits='%s'\n",
                    info.mission_name.c_str(), info.completion_pct, (long long)info.money,
                    (long long)info.playtime_seconds, info.in_game_location.c_str(),
                    info.wanted_status.c_str(), info.garage_vehicles.size(),
                    info.outfit_loadout.c_str());
        assert(info.is_decoded);
        assert(info.mission_name == "Buck Me");
        assert(info.completion_pct > 13.80 && info.completion_pct < 13.90);
        assert(info.has_money && info.money == 10020);
        assert(info.has_playtime && info.playtime_seconds > 20000);
        assert(info.in_game_location.find("Leonida Keys") != std::string::npos);
        assert(!info.garage_vehicles.empty());
        assert(info.outfit_loadout.find("Jason:") != std::string::npos);
        std::printf("[PASS] Real VODKA v0.8.1 ASAV/JSAV full native C++ decode!\n");
    }

    // 2. Test SaveManager core operations against isolated mock copies in %TEMP%
    fs::path tmp = fs::temp_directory_path() / ("gta6_native_test_" + std::to_string(GetTickCount64()));
    std::error_code ec;
    fs::path mock_saves = tmp / "mock_saves" / "0009000000000001" / "profile";
    fs::path sarc0 = mock_saves / "SARC0000~test" / "v1";
    fs::create_directories(sarc0, ec);

    // Copy real save blob or synthetic ASAV header into isolated mock folder (and clear ReadOnly on mock copy)
    if (fs::is_directory(backup_dir)) {
        fs::copy(backup_dir, sarc0, fs::copy_options::recursive, ec);
        for (const auto& e : fs::recursive_directory_iterator(sarc0, ec)) {
            SetFileAttributesW(e.path().c_str(), FILE_ATTRIBUTE_NORMAL);
        }
    } else {
        std::vector<uint8_t> hdr(0x200, 0);
        std::memcpy(hdr.data(), "ASAV", 4);
        uint32_t ver = 2, stype = 1, hsz = 0x170;
        std::memcpy(hdr.data() + 4, &ver, 4);
        std::memcpy(hdr.data() + 8, &stype, 4);
        std::memcpy(hdr.data() + 20, &hsz, 4);
        std::ofstream f(sarc0 / "0", std::ios::binary);
        f.write((const char*)hdr.data(), (std::streamsize)hdr.size());
    }

    {
        savemgr::SaveManager mgr(tmp / "mgr_data");
        auto s = mgr.GetSettings();
        s.custom_save_root = (tmp / "mock_saves").string();
        mgr.UpdateSettings(s);

        int synced = mgr.SyncLiveSaves(false);
        assert(synced == 1);
        auto recs = mgr.ListRecords(false);
        assert(recs.size() == 1);
        std::string id1 = recs[0].id;

        // Favorite & Lock blocks delete
        assert(mgr.ToggleFavorite(id1));
        std::string err;
        assert(!mgr.SoftDelete(id1, err));

        // Force second snapshot -> test Load + Undo Last Load
        assert(mgr.SyncLiveSaves(true, "Snapshot 2", "Free Roam") == 1);
        recs = mgr.ListRecords(false);
        assert(recs.size() == 2);

        std::string msg;
        assert(mgr.LoadIntoGame(id1, msg));
        assert(mgr.HasUndoAvailable());
        assert(fs::is_directory(mock_saves / "SARC0000~test" / "v2"));

        assert(mgr.UndoLastLoad(msg));
        assert(!mgr.HasUndoAvailable());
        assert(fs::is_directory(mock_saves / "SARC0000~test" / "v3"));

        // Verify All & Deduplicate
        std::string vres = mgr.VerifyAllArchives();
        assert(vres.find("0 Mismatch") != std::string::npos);
        std::string dres = mgr.DeduplicateUnlocked();
        assert(dres.find("Moved") != std::string::npos);
        std::printf("[PASS] Native SaveManager core: %s | %s\n", vres.c_str(), dres.c_str());
    }

    fs::remove_all(tmp, ec);
    std::printf("ALL_NATIVE_ASI_TESTS_PASSED\n");
    return 0;
}
