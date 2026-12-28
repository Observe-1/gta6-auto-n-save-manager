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
    // Isolate unit tests so host VODKA / LarpMoreBetter installations are never touched
    SetEnvironmentVariableW(L"GTA6_SM_TEST_ISOLATE", L"1");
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

    fs::path iso_host = tmp / "mock_host";
    fs::path iso_plugins = iso_host / "plugins";
    fs::create_directories(iso_plugins, ec);

    {
        savemgr::SaveManager mgr(tmp / "mgr_data", iso_plugins, iso_host);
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

    // 3. Test hotkey parsing
    assert(savemgr::ParseVirtualKey("F2", 0) == VK_F2);
    assert(savemgr::ParseVirtualKey("f4", 0) == VK_F4);
    assert(savemgr::ParseVirtualKey("Insert", 0) == VK_INSERT);
    assert(savemgr::ParseVirtualKey("0x73", 0) == 0x73);
    assert(savemgr::ParseVirtualKey("Pause", 0) == VK_PAUSE);
    assert(savemgr::ParseVirtualKey("bogus_key", VK_F6) == VK_F6);
    std::printf("[PASS] Hotkey parser tests!\n");

    // 4. Test portable LarpMoreBetter-style runner-relative save + VISE auto-detection
    {
        fs::path larp_root = tmp / "LarpMoreBetter-0.8.1";
        fs::path larp_bin = larp_root / "bin";
        fs::path larp_plugins = larp_bin / "plugins";
        fs::path larp_saves = larp_root / "data" / "7952987A" / "saves" / "0009000000000001";
        fs::create_directories(larp_plugins, ec);
        fs::create_directories(larp_saves, ec);
        { std::ofstream f(larp_plugins / "vise-luau.asi"); f << "stub"; }
        { std::ofstream f(larp_root / "lmb.toml"); f << "[meta]\n"; }

        savemgr::SaveManager larp_mgr(tmp / "larp_mgr_data", larp_plugins, larp_bin);
        assert(larp_mgr.RunnerName() == "LarpMoreBetter");
        assert(larp_mgr.IsViseInstalled());
        assert(fs::equivalent(larp_mgr.RunnerDir(), larp_bin));
        assert(fs::equivalent(larp_mgr.SaveRoot(), larp_root / "data" / "7952987A" / "saves"));
        assert(fs::is_regular_file(larp_bin / "scripts" / "gta6_save_manager_autosave.luau"));
        std::printf("[PASS] Portable LarpMoreBetter auto-detection + VISE script deployment!\n");
    }

    // 5. Test GTA6SaveManager.ini override & LARP_DATA_DIR env var override
    {
        fs::path ini_plugin_dir = tmp / "portable_plugins";
        fs::path custom_saves = tmp / "custom_saves_dir";
        fs::path custom_runner = tmp / "custom_runner_dir";
        fs::create_directories(ini_plugin_dir, ec);
        fs::create_directories(custom_saves, ec);
        fs::create_directories(custom_runner / "plugins", ec);
        { std::ofstream f(custom_runner / "plugins" / "vise-luau.asi"); f << "stub"; }
        {
            std::ofstream f(ini_plugin_dir / "GTA6SaveManager.ini");
            f << "[paths]\n"
              << "save_root = " << custom_saves.string() << "\n"
              << "runner_dir = " << custom_runner.string() << "\n"
              << "[hotkeys]\n"
              << "toggle = F4\n"
              << "autosave = F7\n";
        }
        savemgr::SaveManager ini_mgr(tmp / "ini_mgr_data", ini_plugin_dir, ini_plugin_dir);
        assert(fs::equivalent(ini_mgr.SaveRoot(), custom_saves));
        assert(fs::equivalent(ini_mgr.RunnerDir(), custom_runner));
        assert(ini_mgr.GetToggleHotkey() == "F4");
        assert(ini_mgr.GetAutosaveHotkey() == "F7");
        assert(ini_mgr.GetToggleHotkeyVk() == VK_F4);
        assert(ini_mgr.GetAutosaveHotkeyVk() == VK_F7);
        assert(ini_mgr.IsViseInstalled());
        std::printf("[PASS] GTA6SaveManager.ini path + hotkey overrides!\n");

        fs::path env_data = tmp / "env_data";
        fs::create_directories(env_data / "7952987A" / "saves", ec);
        SetEnvironmentVariableW(L"LARP_DATA_DIR", env_data.wstring().c_str());
        savemgr::SaveManager env_mgr(tmp / "env_mgr_data", tmp / "empty_p", tmp / "empty_h");
        SetEnvironmentVariableW(L"LARP_DATA_DIR", nullptr);
        assert(fs::equivalent(env_mgr.SaveRoot(), env_data / "7952987A" / "saves"));
        assert(env_mgr.SaveRootSource().find("LARP_DATA_DIR") != std::string::npos);
        std::printf("[PASS] LARP_DATA_DIR env var auto-detection!\n");
    }

    // 6. Test v4.0.0 3-tier mission artwork resolver (thumb -> mission ID / slug -> region -> fallback)
    {
        fs::path th_dir = tmp / "thumbs";
        fs::path ma_dir = tmp / "mission_art";
        fs::create_directories(th_dir, ec);
        fs::create_directories(ma_dir, ec);

        // Fallback to procedural backdrop when no image exists
        auto a0 = mission_art::ResolveArtwork(th_dir, "slot_0001", ma_dir, "Down to Earth", "0x184C8E00", "Leonida Keys (-3668, -4815)");
        assert(a0.path.empty());
        assert(a0.source_label == "Leonida Region Backdrop");

        // Region art match
        { std::ofstream f(ma_dir / "leonida_keys.jpg"); f << "stub"; }
        auto a1 = mission_art::ResolveArtwork(th_dir, "slot_0001", ma_dir, "Down to Earth", "0x184C8E00", "Leonida Keys (-3668, -4815)");
        assert(a1.path.filename() == "leonida_keys.jpg");

        // Mission slug beats region art
        { std::ofstream f(ma_dir / "down_to_earth.jpg"); f << "stub"; }
        auto a2 = mission_art::ResolveArtwork(th_dir, "slot_0001", ma_dir, "Down to Earth", "0x184C8E00", "Leonida Keys (-3668, -4815)");
        assert(a2.path.filename() == "down_to_earth.jpg");

        // Mission progress ID beats slug
        { std::ofstream f(ma_dir / "0x184C8E00.png"); f << "stub"; }
        auto a3 = mission_art::ResolveArtwork(th_dir, "slot_0001", ma_dir, "Down to Earth", "0x184C8E00", "Leonida Keys (-3668, -4815)");
        assert(a3.path.filename() == "0x184C8E00.png");

        // Per-save captured thumbnail beats all
        { std::ofstream f(th_dir / "slot_0001.jpg"); f << "stub"; }
        auto a4 = mission_art::ResolveArtwork(th_dir, "slot_0001", ma_dir, "Down to Earth", "0x184C8E00", "Leonida Keys (-3668, -4815)");
        assert(a4.path.filename() == "slot_0001.jpg");
        assert(a4.source_label == "Captured In-Game Frame");
        std::printf("[PASS] v4.0.0 3-tier Mission Artwork Resolver tests!\n");
    }

    // 7. Test configurable retention caps (Autosave cap + Global Max Saves + Empty Trash) & thumbnail cleanup!
    {
        savemgr::SaveManager ret_mgr(tmp / "ret_mgr_data", iso_plugins, iso_host);
        auto s = ret_mgr.GetSettings();
        s.custom_save_root = (tmp / "mock_saves").string();
        ret_mgr.UpdateSettings(s);

        // Create 4 Autosaves with mock captured thumbnails
        std::vector<std::string> auto_ids;
        for (int i = 0; i < 4; ++i) {
            assert(ret_mgr.SyncLiveSaves(true, "Auto " + std::to_string(i), "", "Autosave") == 1);
            auto recs = ret_mgr.ListRecords(false);
            // Find newest slot
            std::string newest_id;
            int max_slot = -1;
            for (const auto& r : recs) {
                if (r.slot_number > max_slot) { max_slot = r.slot_number; newest_id = r.id; }
            }
            auto_ids.push_back(newest_id);
            std::ofstream tf(ret_mgr.ThumbnailsDir() / (newest_id + ".jpg"));
            tf << "fake_jpg";
        }
        // Cap autosaves to 2 -> oldest 2 must be deleted along with their thumbnails!
        int pruned_auto = ret_mgr.SetAutosavePoolCap(2);
        assert(pruned_auto == 2);
        assert(!fs::exists(ret_mgr.ThumbnailsDir() / (auto_ids[0] + ".jpg")));
        assert(!fs::exists(ret_mgr.ThumbnailsDir() / (auto_ids[1] + ".jpg")));
        assert(fs::exists(ret_mgr.ThumbnailsDir() / (auto_ids[2] + ".jpg")));
        assert(fs::exists(ret_mgr.ThumbnailsDir() / (auto_ids[3] + ".jpg")));

        // Add 2 Manual saves (favorite the first so it is protected)
        assert(ret_mgr.SyncLiveSaves(true, "Manual Fav", "", "Manual") == 1);
        auto recs2 = ret_mgr.ListRecords(false);
        std::string fav_id;
        int ms = -1;
        for (const auto& r : recs2) if (r.slot_number > ms) { ms = r.slot_number; fav_id = r.id; }
        assert(ret_mgr.ToggleFavorite(fav_id));
        { std::ofstream tf(ret_mgr.ThumbnailsDir() / (fav_id + ".jpg")); tf << "fav_jpg"; }

        assert(ret_mgr.SyncLiveSaves(true, "Manual Normal", "", "Manual") == 1);
        auto recs3 = ret_mgr.ListRecords(false);
        std::string norm_id;
        ms = -1;
        for (const auto& r : recs3) if (r.slot_number > ms) { ms = r.slot_number; norm_id = r.id; }
        { std::ofstream tf(ret_mgr.ThumbnailsDir() / (norm_id + ".jpg")); tf << "norm_jpg"; }

        // Global cap = 1 unlocked save -> deletes the 2 remaining autosaves + thumbs, keeps norm_id + fav_id!
        int pruned_glob = ret_mgr.SetMaxTotalSaves(1);
        assert(pruned_glob == 2);
        assert(!fs::exists(ret_mgr.ThumbnailsDir() / (auto_ids[2] + ".jpg")));
        assert(!fs::exists(ret_mgr.ThumbnailsDir() / (auto_ids[3] + ".jpg")));
        assert(fs::exists(ret_mgr.ThumbnailsDir() / (fav_id + ".jpg")));
        assert(fs::exists(ret_mgr.ThumbnailsDir() / (norm_id + ".jpg")));

        // Soft-delete norm_id -> thumbnail stays until EmptyRestoreBin(), then thumbnail is deleted!
        std::string derr;
        assert(ret_mgr.SoftDelete(norm_id, derr));
        assert(fs::exists(ret_mgr.ThumbnailsDir() / (norm_id + ".jpg")));
        assert(ret_mgr.EmptyRestoreBin() == 1);
        assert(!fs::exists(ret_mgr.ThumbnailsDir() / (norm_id + ".jpg")));
        std::printf("[PASS] Retention caps (Autosave + Max Total + Empty Trash) & thumbnail cleanup tests!\n");
    }

    // 8. Test SaveOrigin classification (GTA Autosave vs Mod Autosave vs Manual vs Pre-Swap + legacy migration)
    {
        savemgr::SaveRecord r_mod;
        r_mod.category = "Mod Autosave";
        assert(savemgr::ClassifySaveOrigin(r_mod) == savemgr::SaveOrigin::ModAutosave);

        savemgr::SaveRecord r_gta;
        r_gta.category = "GTA Autosave";
        assert(savemgr::ClassifySaveOrigin(r_gta) == savemgr::SaveOrigin::GtaAutosave);

        savemgr::SaveRecord r_legacy_mod;
        r_legacy_mod.category = "Autosave";
        r_legacy_mod.notes = "Silent Timed Autosave";
        assert(savemgr::ClassifySaveOrigin(r_legacy_mod) == savemgr::SaveOrigin::ModAutosave);

        savemgr::SaveRecord r_legacy_gta;
        r_legacy_gta.category = "Autosave";
        assert(savemgr::ClassifySaveOrigin(r_legacy_gta) == savemgr::SaveOrigin::GtaAutosave);

        savemgr::SaveRecord r_man;
        r_man.category = "Manual";
        assert(savemgr::ClassifySaveOrigin(r_man) == savemgr::SaveOrigin::Manual);

        savemgr::SaveRecord r_pre;
        r_pre.category = "Mission Backup";
        assert(savemgr::ClassifySaveOrigin(r_pre) == savemgr::SaveOrigin::PreSwap);

        // Verify pending Mod Autosave window routes incoming autosave slot to "Mod Autosave"
        // and non-pending autosave slot to "GTA Autosave", while rotating cap evicts both!
        fs::path auto_mock_root = tmp / "mock_auto_saves";
        fs::path auto_sarc = auto_mock_root / "0009000000000001" / "profile" / "SARC000F~auto" / "v1";
        fs::create_directories(auto_sarc, ec);
        {
            std::vector<uint8_t> hdr(0x200, 0);
            std::memcpy(hdr.data(), "ASAV", 4);
            uint32_t ver = 2, stype = 1, hsz = 0x170, slot_idx = 15, auto_flags = 0x00010000u;
            std::memcpy(hdr.data() + 0x04, &ver, 4);
            std::memcpy(hdr.data() + 0x08, &stype, 4);
            std::memcpy(hdr.data() + 0x14, &hsz, 4);
            std::memcpy(hdr.data() + 0x150, &auto_flags, 4);
            std::memcpy(hdr.data() + 0x15C, &slot_idx, 4);
            std::ofstream f(auto_sarc / "0", std::ios::binary);
            f.write((const char*)hdr.data(), (std::streamsize)hdr.size());
        }

        // Case A: Mod Autosave pending window active -> classified as Mod Autosave
        {
            savemgr::SaveManager orig_mgr(tmp / "orig_mgr_data_a", iso_plugins, iso_host);
            auto os = orig_mgr.GetSettings();
            os.custom_save_root = auto_mock_root.string();
            orig_mgr.UpdateSettings(os);

            orig_mgr.MarkModAutosavePending(30);
            assert(orig_mgr.SyncLiveSaves(false) == 1);
            auto olist = orig_mgr.ListRecords(false);
            assert(olist.size() == 1);
            assert(savemgr::ClassifySaveOrigin(olist[0]) == savemgr::SaveOrigin::ModAutosave);

            assert(orig_mgr.SyncLiveSaves(true, "GTA 6 Built-in Autosave", "GTA Autosave", "GTA Autosave") == 1);
            assert(orig_mgr.SyncLiveSaves(true, "Manual Save", "", "Manual") == 1);
            // Independent caps: 1 Mod Auto + 1 GTA Auto + 1 Manual all kept when each autosave cap is 1!
            assert(orig_mgr.SetAutosavePoolCap(1) == 0);
            auto after_cap = orig_mgr.ListRecords(false);
            assert(after_cap.size() == 3);
        }

        // Case B: No Mod Autosave pending -> built-in game autosave classified as GTA Autosave
        {
            savemgr::SaveManager orig_mgr_b(tmp / "orig_mgr_data_b", iso_plugins, iso_host);
            auto os = orig_mgr_b.GetSettings();
            os.custom_save_root = auto_mock_root.string();
            orig_mgr_b.UpdateSettings(os);

            assert(orig_mgr_b.SyncLiveSaves(false) == 1);
            auto olist = orig_mgr_b.ListRecords(false);
            assert(olist.size() == 1);
            assert(savemgr::ClassifySaveOrigin(olist[0]) == savemgr::SaveOrigin::GtaAutosave);
        }
        std::printf("[PASS] SaveOrigin classification (GTA Auto / Mod Auto / Manual) & rotating cap tests!\n");
    }

    // 9. Test Native C++ RDS5/ETPF + Zlib + BCPack BC1/BC7 + Gfx10 Mission Artwork Extractor
    {
        assert(ttdb::Mm3_64("lock") == 0x0373E435F5094AC8ULL);
        assert(ttdb::Mm3_64("phone_home_background_01") == 0xC58E8A5D46542B25ULL);
        assert(ttdb::Mm3_64("grid_sml_l_ch1_int_bank") == 0x3F19400D1DAA9DEBULL);

        mission_art::GdiplusSession gdip;
        assert(gdip.ok);
        ttdb::TtdbExtractor ext;
        ext.Configure({}, {});
        if (ext.IsAvailable()) {
            fs::path art_out = tmp / "official_art_test";
            const char* test_missions[] = {
                "Down to Earth",  // ZLIB BC7
                "Buck Me",        // BCPack BC1
                "Lab Fees",       // BCPack BC7
                "Island Dreams"   // ZLIB BC1
            };
            for (const char* m : test_missions) {
                fs::path jpg = ext.EnsureMissionArtwork(m, art_out);
                assert(!jpg.empty() && fs::is_regular_file(jpg, ec));
                assert(fs::file_size(jpg, ec) >= 20000);
            }
            auto r = mission_art::ResolveArtwork(tmp / "empty_thumbs", "slot_9999", art_out,
                                                 "Down to Earth", "0x184C8E00", "Leonida Keys", false);
            assert(r.path.filename() == "official_down_to_earth.jpg");
            assert(r.showing_official && r.has_official_art);
            std::printf("[PASS] Native RDS5/BCPack/Gfx10 official mission artwork extraction (all 4 codecs)!\n");
        } else {
            std::printf("[PASS] Native TTPF mm3_64 hash tests (ttdb_ui.ttpf not present on host)!\n");
        }
    }

    // 10. v4.1.0 Split Artwork (Mission Art + Live Capture independently), Weather Hash & Clock helpers
    {
        fs::path s_thumbs = tmp / "v41_thumbs";
        fs::path s_art = tmp / "v41_art";
        fs::create_directories(s_thumbs, ec);
        fs::create_directories(s_art, ec);

        // Write a 12 KB mock live capture + 12 KB official mission art
        std::string mock_jpg(12288, 'X');
        { std::ofstream f(s_thumbs / "slot_001.jpg", std::ios::binary); f.write(mock_jpg.data(), (std::streamsize)mock_jpg.size()); }
        { std::ofstream f(s_art / "official_down_to_earth.jpg", std::ios::binary); f.write(mock_jpg.data(), (std::streamsize)mock_jpg.size()); }

        // List primary art prefers In-Game Capture first
        auto list_art = mission_art::ResolveArtwork(s_thumbs, "slot_001", s_art, "Down to Earth", "0x184C8E00", "Leonida Keys", false);
        assert(list_art.path.filename() == "slot_001.jpg");
        assert(list_art.has_live_capture && list_art.has_official_art);

        // Expanded view gets BOTH images simultaneously
        auto split = mission_art::ResolveSplitArtwork(s_thumbs, "slot_001", s_art, "Down to Earth", "0x184C8E00");
        assert(split.has_live_capture() && split.live_capture_path.filename() == "slot_001.jpg");
        assert(split.has_mission_art() && split.mission_art_path.filename() == "official_down_to_earth.jpg");

        // Weather hash lookup & clock formatting
        assert(asav::ResolveWeatherHash(asav::Joaat("AM_Sunny")) == "Sunny");
        assert(asav::ResolveWeatherHash(asav::Joaat("AM_Thunder_Storm_Su")) == "Thunderstorm");
        assert(asav::ResolveWeatherHash(asav::Joaat("AM_Hurricane")) == "Hurricane");
        assert(asav::ResolveWeatherHash(asav::Joaat("AM_Fog_W")) == "Foggy");
        assert(mission_art::FormatClock12h("08:34") == "8:34 AM");
        assert(mission_art::FormatClock12h("14:02") == "2:02 PM");
        assert(mission_art::FormatClock12h("00:15") == "12:15 AM");
        assert(mission_art::TimeOfDayPeriod("10:32") == "Morning");
        assert(mission_art::TimeOfDayPeriod("18:45") == "Sunset");
        assert(mission_art::TimeOfDayPeriod("23:10") == "Night");
        assert(std::string(savemgr::kAppVersion) == "4.3.0");
        std::printf("[PASS] v4.3.0 Split artwork, GTA 6 weather hash resolver & 12h clock helpers!\n");
    }

    // 11. Regression test: Cross-runner stale override guard + Inline VISE Luau hot-reload
    {
        fs::path fake_vodka = tmp / "FakeVODKA";
        fs::path fake_vodka_plugins = fake_vodka / "plugins";
        fs::path fake_vodka_saves = tmp / "fake_vodka_data" / "7952987A" / "saves";
        fs::path fake_lmb_root = tmp / "xr_LarpMoreBetter-0.8.1";
        fs::path fake_lmb = fake_lmb_root / "bin";
        fs::path fake_lmb_saves = fake_lmb_root / "data" / "7952987A" / "saves";
        fs::create_directories(fake_vodka_plugins, ec);
        fs::create_directories(fake_vodka_saves, ec);
        fs::create_directories(fake_lmb / "plugins", ec);
        fs::create_directories(fake_lmb_saves, ec);
        { std::ofstream f(fake_vodka / "vodka.exe"); f << "stub"; }
        { std::ofstream f(fake_vodka_plugins / "vise-luau.asi"); f << "stub"; }
        { std::ofstream f(fake_lmb / "plugins" / "vise-luau.asi"); f << "stub"; }
        { std::ofstream f(fake_lmb_root / "lmb.toml"); f << "[meta]\n"; }

        // Pre-seed library.json with stale LarpMoreBetter overrides
        fs::path xr_data = tmp / "xr_data";
        fs::create_directories(xr_data / "data", ec);
        {
            using V = json_mini::Value;
            V root = V::Object();
            V st = V::Object();
            st.obj["autosave_enabled"] = V::Bool(true);
            st.obj["custom_runner_dir"] = V::String(fake_lmb.string());
            st.obj["custom_save_root"] = V::String(fake_lmb_saves.string());
            root.obj["settings"] = std::move(st);
            root.obj["records"] = V::Array();
            std::ofstream f(xr_data / "data" / "library.json");
            f << json_mini::Dump(root, 2);
        }

        // Launch inside VODKA with LARP_DATA_DIR pointing to VODKA's data dir
        SetEnvironmentVariableW(L"LARP_DATA_DIR", (tmp / "fake_vodka_data").wstring().c_str());
        savemgr::SaveManager xr_mgr(xr_data, fake_vodka_plugins, fake_vodka);
        SetEnvironmentVariableW(L"LARP_DATA_DIR", nullptr);

        // Active VODKA runner MUST bypass stale LarpMoreBetter overrides!
        assert(xr_mgr.RunnerName() == "VODKA");
        assert(fs::equivalent(xr_mgr.RunnerDir(), fake_vodka));
        assert(fs::equivalent(xr_mgr.SaveRoot(), fake_vodka_saves));

        // Cold start MUST write nonce=0 (never replay stale nonces on game launch)
        fs::path vscript = fake_vodka / "scripts" / "gta6_save_manager_autosave.luau";
        assert(fs::is_regular_file(vscript));
        {
            std::ifstream sf0(vscript);
            std::stringstream sss0; sss0 << sf0.rdbuf();
            assert(sss0.str().find("local CFG_REQUEST_NONCE = 0\n") != std::string::npos);
            assert(sss0.str().find("\"->u32\"") != std::string::npos);
            assert(sss0.str().find("timed_interval") == std::string::npos);
        }

        // TriggerSilentAutosaveNow MUST write inline CFG_REQUEST_NONCE & ~= directly into VODKA's watched .luau!
        xr_mgr.TriggerSilentAutosaveNow(false);
        std::ifstream sf(vscript);
        std::stringstream sss;
        sss << sf.rdbuf();
        std::string luau = sss.str();
        assert(luau.find("local CFG_ENABLED = true") != std::string::npos);
        assert(luau.find("CFG_REQUEST_NONCE ~= last_handled_nonce") != std::string::npos);
        assert(luau.find("local CFG_REQUEST_NONCE = 0\n") == std::string::npos);
        assert(luau.find("last_mod_save_nonce") != std::string::npos);
        // Must NOT have touched LarpMoreBetter's scripts!
        assert(!fs::exists(fake_lmb / "scripts" / "gta6_save_manager_autosave.luau"));
        std::printf("[PASS] Cross-runner stale override guard + single-clock VISE receipt handshake!\n");
    }

    // 12. Regression test: already-archived SARC0015/v1 MUST NOT burn pending Mod Autosave receipt,
    //     and LibraryRevision() MUST increment even when rotating autosave pool is at cap!
    {
        fs::path r_data = tmp / "reg_data";
        fs::path r_saves = tmp / "reg_saves" / "0009000000000001" / "00000000-0000-0000-0000-00007952987a";
        fs::path r_sarc15 = r_saves / "SARC0015~f3ad35e1a05a7da0";
        auto write_mock_autosave = [&](const fs::path& dir, const std::string& extra_payload) {
            fs::create_directories(dir, ec);
            std::vector<uint8_t> buf;
            {
                std::ifstream in(sarc0 / "0", std::ios::binary | std::ios::ate);
                auto sz = (size_t)in.tellg();
                in.seekg(0);
                buf.resize(sz);
                in.read((char*)buf.data(), (std::streamsize)sz);
            }
            // Mark ASAV header as autosave slot (auto_flags=1 @ 0x150, slot_idx=15 @ 0x15C)
            if (buf.size() >= 0x160) {
                uint32_t af = 1, sidx = 15;
                std::memcpy(buf.data() + 0x150, &af, 4);
                std::memcpy(buf.data() + 0x15C, &sidx, 4);
                std::memcpy(buf.data() + 0x128, "SARC0015", 9);
            }
            {
                std::ofstream out(dir / "0", std::ios::binary);
                out.write((const char*)buf.data(), (std::streamsize)buf.size());
            }
            if (!extra_payload.empty()) {
                std::ofstream extra(dir / "1", std::ios::binary);
                extra << extra_payload;
            }
        };
        write_mock_autosave(r_sarc15 / "v1", "");

        savemgr::SaveManager rmgr(r_data, iso_plugins, iso_host);
        rmgr.SetCustomSaveRoot((tmp / "reg_saves").string());
        rmgr.SetGtaAutosaveCap(1);
        rmgr.SetModAutosaveCap(1);

        // Initial sync archives v1 as GTA Autosave
        assert(rmgr.SyncLiveSaves(false) == 1);
        auto recs1 = rmgr.ListRecords(false);
        assert(recs1.size() == 1);
        assert(savemgr::ClassifySaveOrigin(recs1[0]) == savemgr::SaveOrigin::GtaAutosave);

        // Arm pending Mod Autosave (as TriggerSilentAutosaveNow does)
        rmgr.MarkModAutosavePending(120, false);

        // Poll SyncLiveSaves 3 times while ONLY old v1 exists on disk (simulates 6s before GTA 6 flushes v2!)
        assert(rmgr.SyncLiveSaves(false) == 0);
        assert(rmgr.SyncLiveSaves(false) == 0);
        assert(rmgr.SyncLiveSaves(false) == 0);

        // Now GTA 6 writes v2 with distinct bytes -> MUST still be classified as ModAutosave!
        write_mock_autosave(r_sarc15 / "v2", "v2_mod_auto_payload");
        uint64_t rev_before_v2 = rmgr.LibraryRevision();
        assert(rmgr.SyncLiveSaves(false) == 1);
        assert(rmgr.LibraryRevision() > rev_before_v2);
        auto recs2 = rmgr.ListRecords(false);
        assert(recs2.size() == 2);
        assert(savemgr::ClassifySaveOrigin(recs2[0]) == savemgr::SaveOrigin::ModAutosave);

        // Next save v3 WITHOUT triggering Mod Autosave -> MUST be GtaAutosave,
        // and because gta_autosave_cap == 1, TotalRecordCount() stays 2 while LibraryRevision() STILL increases!
        write_mock_autosave(r_sarc15 / "v3", "v3_gta_auto_payload");
        size_t count_before_v3 = rmgr.TotalRecordCount();
        uint64_t rev_before_v3 = rmgr.LibraryRevision();
        assert(rmgr.SyncLiveSaves(false) == 1);
        assert(rmgr.TotalRecordCount() == count_before_v3);  // pool cap evicted oldest, count unchanged!
        assert(rmgr.LibraryRevision() > rev_before_v3);       // monotonic revision STILL advanced!
        auto recs3 = rmgr.ListRecords(false);
        assert(savemgr::ClassifySaveOrigin(recs3[0]) == savemgr::SaveOrigin::GtaAutosave);

        std::printf("[PASS] Mod Autosave delayed-flush classification & full-pool LibraryRevision auto-refresh!\n");
    }

    // 13. v4.2.0 tests: Toast levels, granular storage limits (GTA/Mod/Manual/Combined),
    //     Unbound autosave hotkey, INI round-trip, and legacy library.json migration
    {
        using TL = savemgr::ToastLevel;
        assert(savemgr::ParseToastLevel("off") == TL::Off);
        assert(savemgr::ParseToastLevel("NONE") == TL::Off);
        assert(savemgr::ParseToastLevel("errors") == TL::Error);
        assert(savemgr::ParseToastLevel("Error") == TL::Error);
        assert(savemgr::ParseToastLevel("warnings") == TL::Warning);
        assert(savemgr::ParseToastLevel("warn") == TL::Warning);
        assert(savemgr::ParseToastLevel("info") == TL::Info);
        assert(savemgr::ParseToastLevel("all") == TL::Info);
        assert(savemgr::ParseToastLevel("invalid_val", TL::Warning) == TL::Warning);

        assert(!savemgr::ShouldShowToast(TL::Error, TL::Off));
        assert(!savemgr::ShouldShowToast(TL::Warning, TL::Off));
        assert(!savemgr::ShouldShowToast(TL::Info, TL::Off));
        assert(savemgr::ShouldShowToast(TL::Error, TL::Error));
        assert(!savemgr::ShouldShowToast(TL::Warning, TL::Error));
        assert(!savemgr::ShouldShowToast(TL::Info, TL::Error));
        assert(savemgr::ShouldShowToast(TL::Error, TL::Warning));
        assert(savemgr::ShouldShowToast(TL::Warning, TL::Warning));
        assert(!savemgr::ShouldShowToast(TL::Info, TL::Warning));
        assert(savemgr::ShouldShowToast(TL::Error, TL::Info));
        assert(savemgr::ShouldShowToast(TL::Warning, TL::Info));
        assert(savemgr::ShouldShowToast(TL::Info, TL::Info));

        // Unbound hotkey parsing & guards
        assert(savemgr::IsUnboundHotkey("Unbound"));
        assert(savemgr::IsUnboundHotkey("none"));
        assert(savemgr::IsUnboundHotkey("OFF"));
        assert(savemgr::IsUnboundHotkey("disabled"));
        assert(!savemgr::IsUnboundHotkey("F8"));
        assert(savemgr::ParseVirtualKey("Unbound", VK_F8) == 0);
        assert(savemgr::ParseVirtualKey("none", VK_F8) == 0);

        // Granular per-origin caps + thumbnail cleanup + Pre-Swap / Favorite protection
        fs::path g_data = tmp / "v42_gran_data";
        {
            savemgr::SaveManager gmgr(g_data, iso_plugins, iso_host);
            gmgr.SetCustomSaveRoot((tmp / "mock_saves").string());

            auto add_save = [&](const std::string& note, const std::string& cat) {
                assert(gmgr.SyncLiveSaves(true, note, "", cat) == 1);
                auto recs = gmgr.ListRecords(false);
                std::string nid;
                int max_slot = -1;
                for (const auto& r : recs) {
                    if (r.slot_number > max_slot) { max_slot = r.slot_number; nid = r.id; }
                }
                std::ofstream tf(gmgr.ThumbnailsDir() / (nid + ".jpg"));
                tf << "thumb";
                return nid;
            };

            std::string g1 = add_save("GTA 1", "GTA Autosave");
            std::string g2 = add_save("GTA 2", "GTA Autosave");
            std::string m1 = add_save("Mod 1", "Mod Autosave");
            std::string m2 = add_save("Mod 2", "Mod Autosave");
            std::string mn1 = add_save("Manual 1", "Manual");
            std::string mn2 = add_save("Manual 2", "Manual");
            std::string fav = add_save("Fav Manual", "Manual");
            assert(gmgr.ToggleFavorite(fav));
            std::string pre = add_save("PreSwap 1", "Mission Backup");

            auto c0 = gmgr.GetSaveCounts();
            assert(c0.gta_auto == 2 && c0.mod_auto == 2 && c0.manual == 2 &&
                   c0.pre_swap == 1 && c0.protected_cnt == 1 && c0.total_unlocked == 7 && c0.total_active == 8);

            // Cap GTA Autosaves to 1 -> evicts only g1 (+ thumb)
            assert(gmgr.SetGtaAutosaveCap(1) == 1);
            assert(!fs::exists(gmgr.ThumbnailsDir() / (g1 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (g2 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (m1 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (mn1 + ".jpg")));

            // Cap Mod Autosaves to 1 -> evicts only m1 (+ thumb)
            assert(gmgr.SetModAutosaveCap(1) == 1);
            assert(!fs::exists(gmgr.ThumbnailsDir() / (m1 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (m2 + ".jpg")));

            // Cap Manual Saves to 1 -> evicts only mn1 (+ thumb), never PreSwap or Favorite!
            assert(gmgr.SetManualSaveCap(1) == 1);
            assert(!fs::exists(gmgr.ThumbnailsDir() / (mn1 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (mn2 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (pre + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (fav + ".jpg")));

            // Combined cap = 2 unlocked -> evicts oldest 2 unlocked (g2, m2), keeps mn2 + pre + fav
            assert(gmgr.SetMaxTotalSaves(2) == 2);
            auto c1 = gmgr.GetSaveCounts();
            assert(c1.total_unlocked == 2 && c1.protected_cnt == 1 && c1.total_active == 3);
            assert(!fs::exists(gmgr.ThumbnailsDir() / (g2 + ".jpg")));
            assert(!fs::exists(gmgr.ThumbnailsDir() / (m2 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (mn2 + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (pre + ".jpg")));
            assert(fs::exists(gmgr.ThumbnailsDir() / (fav + ".jpg")));

            // Toast level & Unbound autosave hotkey (and refusal to unbind menu toggle)
            gmgr.SetToastLevel(TL::Warning);
            assert(gmgr.GetToastLevel() == TL::Warning);
            gmgr.SetHotkeys("Unbound", "Unbound");
            assert(gmgr.GetToggleHotkey() == "F2");
            assert(gmgr.GetAutosaveHotkey() == "Unbound");
            assert(gmgr.GetAutosaveHotkeyVk() == 0);
        }

        // Reload from persisted library.json & verify settings survived + INI contents match
        {
            std::ifstream ini_f(g_data / "GTA6SaveManager.ini");
            std::stringstream iss; iss << ini_f.rdbuf();
            std::string ini_txt = iss.str();
            assert(ini_txt.find("autosave = Unbound") != std::string::npos);
            assert(ini_txt.find("toast_level = warnings") != std::string::npos);
            assert(ini_txt.find("gta_autosave_cap = 1") != std::string::npos);
            assert(ini_txt.find("mod_autosave_cap = 1") != std::string::npos);
            assert(ini_txt.find("manual_save_cap = 1") != std::string::npos);
            assert(ini_txt.find("max_total_saves = 2") != std::string::npos);

            savemgr::SaveManager gmgr2(g_data, iso_plugins, iso_host);
            auto s = gmgr2.GetSettings();
            assert(s.gta_autosave_cap == 1);
            assert(s.mod_autosave_cap == 1);
            assert(s.manual_save_cap == 1);
            assert(s.max_total_saves == 2);
            assert(s.toast_level == TL::Warning);
            assert(s.show_toast_notifications == true);
            assert(gmgr2.GetAutosaveHotkey() == "Unbound");
            assert(gmgr2.GetAutosaveHotkeyVk() == 0);
        }

        // Legacy library.json migration (rotating_pool_cap + show_toast_notifications bool)
        fs::path leg_data = tmp / "v42_legacy_data";
        fs::create_directories(leg_data / "data", ec);
        {
            using V = json_mini::Value;
            V root = V::Object();
            V st = V::Object();
            st.obj["rotating_pool_cap"] = V::Int(7);
            st.obj["show_toast_notifications"] = V::Bool(false);
            root.obj["settings"] = std::move(st);
            root.obj["records"] = V::Array();
            std::ofstream f(leg_data / "data" / "library.json");
            f << json_mini::Dump(root, 2);
        }
        {
            savemgr::SaveManager lmgr(leg_data, iso_plugins, iso_host);
            auto ls = lmgr.GetSettings();
            assert(ls.gta_autosave_cap == 7);
            assert(ls.mod_autosave_cap == 7);
            assert(ls.manual_save_cap == 0);
            assert(ls.toast_level == TL::Off);
            assert(!ls.show_toast_notifications);
        }

        // INI parsing for [notifications], [retention], and [hotkeys] autosave = Unbound
        fs::path ini42_dir = tmp / "v42_ini_plugin";
        fs::create_directories(ini42_dir, ec);
        {
            std::ofstream f(ini42_dir / "GTA6SaveManager.ini");
            f << "[hotkeys]\n"
              << "toggle = F5\n"
              << "autosave = none\n"
              << "[notifications]\n"
              << "toast_level = errors\n"
              << "[retention]\n"
              << "gta_autosave_cap = 8\n"
              << "mod_autosave_cap = 12\n"
              << "manual_save_cap = 20\n"
              << "max_total_saves = 40\n";
        }
        {
            savemgr::SaveManager imgr(tmp / "v42_ini_data", ini42_dir, ini42_dir);
            auto is = imgr.GetSettings();
            assert(imgr.GetToggleHotkey() == "F5");
            assert(imgr.GetAutosaveHotkey() == "Unbound");
            assert(imgr.GetAutosaveHotkeyVk() == 0);
            assert(is.toast_level == TL::Error);
            assert(is.gta_autosave_cap == 8);
            assert(is.mod_autosave_cap == 12);
            assert(is.manual_save_cap == 20);
            assert(is.max_total_saves == 40);
        }
        std::printf("[PASS] v4.2.0 Toast levels, granular storage caps, Unbound hotkey, INI & legacy migration!\n");
    }

    // 14. v4.3.0 tests: Extended autosave intervals (>30m up to 1 year), 64-bit ms safety,
    //     countdown/label formatting, and [autosave] INI round-trip
    {
        assert(savemgr::FormatIntervalLabel(45) == "45 min");
        assert(savemgr::FormatIntervalLabel(60) == "1h");
        assert(savemgr::FormatIntervalLabel(90) == "1h 30m");
        assert(savemgr::FormatIntervalLabel(240) == "4h");
        assert(savemgr::FormatIntervalLabel(1440) == "1d");
        assert(savemgr::FormatIntervalLabel(1500) == "1d 1h");
        assert(savemgr::FormatCountdown(45) == "00:45");
        assert(savemgr::FormatCountdown(3661) == "1:01:01");
        assert(savemgr::FormatCountdown(90061) == "1d 01:01:01");

        // Verify 50,000 min (> 35,791 min 32-bit int ms overflow threshold!) works cleanly & persists
        fs::path ext_data = tmp / "v43_ext_data";
        fs::path ext_runner = tmp / "v43_runner";
        fs::create_directories(ext_runner / "plugins", ec);
        { std::ofstream f(ext_runner / "plugins" / "vise-luau.asi"); f << "stub"; }
        {
            savemgr::SaveManager emgr(ext_data, ext_runner / "plugins", ext_runner);
            emgr.SetAutosaveEnabled(true);
            emgr.SetAutosaveInterval(50000);
            assert(emgr.GetSettings().autosave_interval_min == 50000);
            int64_t rem = emgr.GetAutosaveRemainingSec();
            assert(rem > 2999900LL && rem <= 3000000LL);

            // Check VISE Luau script got exact 64-bit ms (3000000000), not signed 32-bit overflow
            std::ifstream sf(ext_runner / "scripts" / "gta6_save_manager_autosave.luau");
            std::stringstream sss; sss << sf.rdbuf();
            assert(sss.str().find("local CFG_INTERVAL_MS = 3000000000\n") != std::string::npos);

            // Check INI round-trip
            std::ifstream ini_f(ext_data / "GTA6SaveManager.ini");
            std::stringstream iss; iss << ini_f.rdbuf();
            assert(iss.str().find("[autosave]") != std::string::npos);
            assert(iss.str().find("enabled = true") != std::string::npos);
            assert(iss.str().find("interval_min = 50000") != std::string::npos);

            // Clamp above 1 year (525,600 min)
            emgr.SetAutosaveInterval(999999);
            assert(emgr.GetSettings().autosave_interval_min == savemgr::kMaxAutosaveIntervalMin);
        }

        // Reload via [autosave] INI override
        fs::path ext_ini_dir = tmp / "v43_ini_plugin";
        fs::create_directories(ext_ini_dir, ec);
        {
            std::ofstream f(ext_ini_dir / "GTA6SaveManager.ini");
            f << "[autosave]\n"
              << "enabled = true\n"
              << "interval_min = 240\n";
        }
        {
            savemgr::SaveManager imgr(tmp / "v43_ini_data", ext_ini_dir, ext_ini_dir);
            assert(imgr.GetSettings().autosave_enabled == true);
            assert(imgr.GetSettings().autosave_interval_min == 240);
        }
        std::printf("[PASS] v4.3.0 Extended autosave intervals (64-bit ms, up to 1 year), formatting & [autosave] INI!\n");
    }

    fs::remove_all(tmp, ec);
    std::printf("ALL_NATIVE_ASI_TESTS_PASSED\n");
    return 0;
}
