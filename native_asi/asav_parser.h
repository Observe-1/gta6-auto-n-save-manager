#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "json_mini.h"
#include "vehicle_catalog.h"

namespace fs = std::filesystem;

namespace asav {

struct SaveInfo {
    std::string format_label = "Unknown";
    uint32_t asav_version = 0;
    std::string save_type_label;
    std::string mission_name;
    std::string chapter_or_mission;
    std::string container_slot_name;
    uint32_t slot_index = 0;
    bool is_autosave = false;
    bool has_completion = false;
    double completion_pct = 0.0;
    std::string save_timestamp;
    uint64_t compressed_size = 0;
    uint64_t uncompressed_size = 0;
    std::string internal_checksum_hex;
    std::string progress_flags_hex;

    bool is_decoded = false;
    bool has_money = false;
    int64_t money = 0;
    int64_t money_pocket = 0;
    int64_t money_bank = 0;
    int64_t money_stash = 0;
    int64_t money_savings = 0;

    bool has_playtime = false;
    int64_t playtime_seconds = 0;
    int64_t kills = 0;

    std::string in_game_location;
    std::string wanted_status;
    std::string in_game_clock;
    std::string in_game_date;
    std::string in_game_weather;
    std::vector<std::string> garage_vehicles;
    std::string outfit_loadout;
    std::string warning;
};

// Maps GTA 6 weather JOAAT hashes (from VISE MISC::GET_PREV_WEATHER_TYPE_HASH_NAME or JSAV)
// to clean player-friendly weather names. Weather type names derived from MIT ViceHook weatherlist.h.
inline std::string ResolveWeatherHash(uint32_t h) {
    if (h == 0) return "";
    static const std::unordered_map<uint32_t, std::string> kMap = []() {
        std::unordered_map<uint32_t, std::string> m;
        auto add_group = [&](const char* label, std::initializer_list<const char*> names) {
            for (const char* n : names) {
                uint32_t j = 0;
                for (const unsigned char* p = (const unsigned char*)n; *p; ++p) {
                    unsigned char c = *p;
                    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
                    j += c; j += (j << 10); j ^= (j >> 6);
                }
                j += (j << 3); j ^= (j >> 11); j += (j << 15);
                m[j] = label;
            }
        };
        add_group("Sunny", {"SUNNY", "EXTRASUNNY", "AM_Sunny", "AM_Sunny_W", "AM_Sunny_Sp", "AM_Sunny_Su", "AM_Sunny_Au"});
        add_group("Clear & Bright", {"HIGHPRESSURE", "AM_HighPressure", "AM_HighPressure_cool",
            "AM_HighPressure_W", "AM_HighPressure_coolN_W", "AM_HighPressure_Sp",
            "AM_HighPressure_CoolN_Sp", "AM_HighPressure_Su", "AM_HighPressure_Au"});
        add_group("Clear Skies", {"CLEAR", "AM_Clear", "AM_Clear_cool", "AM_Clear_W", "AM_Clear_coolN_W",
            "AM_Clear_Sp", "AM_Clear_Su", "AM_Clear_Cool_Su", "AM_Clear_Au", "AM_Clear_Cool_Au"});
        add_group("Partly Cloudy", {"AM_Scattered_Clouds", "AM_Scattered_Clouds_W", "AM_Scattered_Clouds_Sp",
            "AM_Scattered_Clouds_Su", "AM_Scattered_Cool_Clouds_Su", "AM_Scattered_Clouds_Au",
            "AM_Scattered_Clouds_Cool_Au", "AM_Mixed", "AM_Mixed_W", "AM_Mixed_Sp", "AM_Mixed_Su",
            "AM_Mixed_Cool_Su", "AM_Mixed_Au"});
        add_group("Cloudy", {"CLOUDS", "AM_Clouds", "AM_clouds", "AM_Clouds_Sp", "AM_Clouds_Su", "AM_Clouds_Au",
            "AM_Mixed_Heavy", "AM_MIXED_HEAVY", "AM_Mixed_Heavy_Su", "AM_Mixed_Heavy_Au",
            "AM_Convection", "AM_Convection_W", "AM_Convection_Sp", "AM_Convection_Su", "AM_Convection_Au"});
        add_group("Overcast", {"OVERCAST", "OVERCASTDARK", "AM_Overcast", "AM_OVERCAST", "AM_OVERCAST_LIGHT",
            "AM_Overcast_Bright", "AM_Overcast_Bright_W", "AM_Overcast_Bright_Sp",
            "AM_Overcast_Bright_Su", "AM_Overcast_Bright_Cool_Su", "AM_Overcast_Su",
            "AM_Overcast_Bright_Au", "AM_Overcast_Au"});
        add_group("Misty", {"MISTY", "AM_Misty", "AM_misty", "AM_PatchyMist", "AM_Misty_W", "AM_PatchyMist_W",
            "AM_Misty_Sp", "AM_PatchyMist_Sp", "AM_Misty_Au", "AM_PatchyMist_Au"});
        add_group("Foggy", {"FOG", "FOGGY", "AM_Fog", "AM_VeryFoggy", "AM_Fog_W", "AM_VeryFoggy_W",
            "AM_Fog_Sp", "AM_VeryFoggy_Sp", "AM_Fog_Au", "AM_VeryFoggy_Au"});
        add_group("Sea Fog", {"AM_Seafog", "AM_Seafog_W", "AM_Seafog_Sp", "AM_Seafog_Au"});
        add_group("Hazy", {"SMOG", "AM_Haze", "AM_Haze_Cool", "AM_VeryHaze", "AM_Haze_Su",
            "AM_Haze_Cool_Su", "AM_VeryHaze_Su", "AM_Haze_Au"});
        add_group("Light Drizzle", {"DRIZZLE", "AM_Drizzle", "AM_Drizzle_W", "AM_Drizzle_Sp",
            "AM_Drizzle_Su", "AM_Drizzle_Au"});
        add_group("Passing Showers", {"SHOWER", "AM_Shower", "AM_HeavyShowerA", "AM_HeavyShowerB",
            "AM_Shower_W", "AM_Shower_Sp", "AM_Shower_Clear_Sp", "AM_Shower_Mixed_Sp",
            "AM_Shower_MixedH_Sp", "AM_Shower_Thin_Sp", "AM_Shower_Thick_Sp",
            "AM_Shower_Su", "AM_Shower_Clear_Su", "AM_Shower_Mixed_Su", "AM_Shower_MixedH_Su",
            "AM_Shower_Thin_Su", "AM_Shower_Thick_Su", "AM_HeavyShowerA_Su", "AM_HeavyShowerB_Su",
            "AM_Shower_Au", "AM_Shower_Clear_Au", "AM_Shower_Mixed_Au", "AM_Shower_MixedH_Au",
            "AM_Shower_Thin_Au", "AM_Shower_Thick_Au", "AM_HeavyShowerA_Au", "AM_HeavyShowerB_Au"});
        add_group("Rain", {"RAIN", "AM_Rain", "AM_Rain_Sp", "AM_Rain_Su", "AM_Rain_Au"});
        add_group("Heavy Rain", {"AM_HeavyRain", "AM_HeavyRain_Sp", "AM_HeavyRain_Su", "AM_HeavyRain_Au"});
        add_group("Thunderstorm", {"THUNDER", "THUNDERSTORM", "AM_Thunder", "AM_Thunder_Lightning",
            "AM_Thunder_Storm", "AM_Thunder_Su", "AM_Thunder_Thick_Su", "AM_Thunder_Lightning_Su",
            "AM_Thunder_Storm_Su", "AM_Thunder_Au", "AM_Thunder_Thick_Au", "AM_Thunder_Lightning_Au",
            "AM_Thunder_Storm_Au"});
        add_group("Tropical Storm", {"AM_Tropical_Storm", "AM_Tropical_Storm_Su", "AM_Tropical_Storm_Au"});
        add_group("Hurricane", {"HURRICANE", "AM_Hurricane", "AM_Hurricane_Au"});
        add_group("Sandstorm", {"SandStorm"});
        return m;
    }();
    auto it = kMap.find(h);
    return (it != kMap.end()) ? it->second : "";
}

inline uint32_t ReadU32(const uint8_t* p) {
    uint32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}
inline uint64_t ReadU64(const uint8_t* p) {
    uint64_t v = 0;
    std::memcpy(&v, p, 8);
    return v;
}
inline float ReadF32(const uint8_t* p) {
    float v = 0.0f;
    std::memcpy(&v, p, 4);
    return v;
}

inline uint32_t Joaat(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        h += c;
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

inline std::string Sha256Bytes(const uint8_t* data, size_t len) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return "";
    DWORD objLen = 0, cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cbData, 0);
    std::vector<uint8_t> hashObj(objLen);
    uint8_t digest[32] = {};
    if (BCryptCreateHash(hAlg, &hHash, hashObj.data(), objLen, nullptr, 0, 0) == 0) {
        if (len > 0) BCryptHashData(hHash, (PUCHAR)data, (ULONG)len, 0);
        BCryptFinishHash(hHash, digest, 32, 0);
        BCryptDestroyHash(hHash);
    }
    BCryptCloseAlgorithmProvider(hAlg, 0);
    static const char* kHex = "0123456789abcdef";
    std::string out(64, '0');
    for (int i = 0; i < 32; ++i) {
        out[i * 2] = kHex[(digest[i] >> 4) & 0xF];
        out[i * 2 + 1] = kHex[digest[i] & 0xF];
    }
    return out;
}

inline std::string Sha256Path(const fs::path& p) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return "";
    DWORD objLen = 0, cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cbData, 0);
    std::vector<uint8_t> hashObj(objLen);
    uint8_t digest[32] = {};
    if (BCryptCreateHash(hAlg, &hHash, hashObj.data(), objLen, nullptr, 0, 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return "";
    }

    auto feed_file = [&](const fs::path& fp, const std::string& rel_label) {
        if (!rel_label.empty()) {
            BCryptHashData(hHash, (PUCHAR)rel_label.data(), (ULONG)rel_label.size(), 0);
        }
        std::ifstream f(fp, std::ios::binary);
        std::vector<uint8_t> buf(65536);
        while (f) {
            f.read((char*)buf.data(), (std::streamsize)buf.size());
            std::streamsize got = f.gcount();
            if (got > 0) BCryptHashData(hHash, buf.data(), (ULONG)got, 0);
        }
    };

    std::error_code ec;
    if (fs::is_directory(p, ec)) {
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(p, ec)) {
            if (entry.is_regular_file(ec)) {
                auto name = entry.path().filename().string();
                if (name == "_save_manager_sidecar.json") continue;
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto& fp : files) {
            auto rel = fs::relative(fp, p, ec).generic_string();
            feed_file(fp, rel + "\n");
        }
    } else if (fs::is_regular_file(p, ec)) {
        feed_file(p, "");
    }

    BCryptFinishHash(hHash, digest, 32, 0);
    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    static const char* kHex = "0123456789abcdef";
    std::string out(64, '0');
    for (int i = 0; i < 32; ++i) {
        out[i * 2] = kHex[(digest[i] >> 4) & 0xF];
        out[i * 2 + 1] = kHex[digest[i] & 0xF];
    }
    return out;
}

// AES-256-CTR via Windows native CNG (BCrypt ECB keystream + 128-bit BE counter increment)
inline bool Aes256CtrDecrypt(const uint8_t* key32, const uint8_t* iv16,
                             const uint8_t* ct, size_t len, std::vector<uint8_t>& out) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_KEY_HANDLE hKey = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0) return false;
    if (BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE,
                          (PUCHAR)BCRYPT_CHAIN_MODE_ECB, sizeof(BCRYPT_CHAIN_MODE_ECB), 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }
    DWORD objLen = 0, cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cbData, 0);
    std::vector<uint8_t> keyObj(objLen);
    if (BCryptGenerateSymmetricKey(hAlg, &hKey, keyObj.data(), objLen, (PUCHAR)key32, 32, 0) != 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    size_t blocks = (len + 15) / 16;
    std::vector<uint8_t> ctrBlocks(blocks * 16);
    uint8_t ctr[16];
    std::memcpy(ctr, iv16, 16);
    for (size_t b = 0; b < blocks; ++b) {
        std::memcpy(ctrBlocks.data() + b * 16, ctr, 16);
        for (int k = 15; k >= 0; --k) {
            if (++ctr[k] != 0) break;
        }
    }

    std::vector<uint8_t> keystream(blocks * 16);
    ULONG cbOut = 0;
    NTSTATUS st = BCryptEncrypt(hKey, ctrBlocks.data(), (ULONG)ctrBlocks.size(),
                                nullptr, nullptr, 0,
                                keystream.data(), (ULONG)keystream.size(), &cbOut, 0);
    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    if (st != 0 || cbOut < len) return false;

    out.resize(len);
    for (size_t i = 0; i < len; ++i) out[i] = ct[i] ^ keystream[i];
    return true;
}

inline bool Lz4DecompressBlock(const uint8_t* src, size_t n, std::vector<uint8_t>& out) {
    out.clear();
    out.reserve(n * 4);
    size_t i = 0;
    while (i < n) {
        uint8_t tok = src[i++];
        size_t lit = tok >> 4;
        if (lit == 15) {
            while (i < n) {
                uint8_t b = src[i++];
                lit += b;
                if (b != 255) break;
            }
        }
        if (i + lit > n) return false;
        out.insert(out.end(), src + i, src + i + lit);
        i += lit;
        if (i >= n) break;
        if (i + 2 > n) break;
        size_t off = (size_t)src[i] | ((size_t)src[i + 1] << 8);
        i += 2;
        if (off == 0 || off > out.size()) return false;
        size_t mlen = (tok & 0x0F) + 4;
        if ((tok & 0x0F) == 15) {
            while (i < n) {
                uint8_t b = src[i++];
                mlen += b;
                if (b != 255) break;
            }
        }
        size_t start = out.size() - off;
        for (size_t k = 0; k < mlen; ++k) {
            out.push_back(out[start + k]);
        }
    }
    return true;
}

inline std::string AreaOf(double x, double y) {
    if (y < -4500.0) return "Leonida Keys";
    if (x < -5400.0 && y > 2200.0 && y < 4600.0) return "Port Gellhorn";
    if (x > -3000.0 && y > -2600.0 && y < 1700.0) return "Vice City";
    if (y >= 4600.0) return "North Leonida";
    if (x <= -4500.0) return "West Leonida";
    return "Central Leonida";
}

inline std::string DecodeUtf16Z(const uint8_t* buf, size_t bytes) {
    std::wstring ws;
    for (size_t i = 0; i + 1 < bytes; i += 2) {
        wchar_t ch = (wchar_t)(buf[i] | (buf[i + 1] << 8));
        if (ch == 0) break;
        ws.push_back(ch);
    }
    if (ws.empty()) return "";
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return "";
    std::string out((size_t)needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), out.data(), needed, nullptr, nullptr);
    while (!out.empty() && (out.back() == ' ' || out.back() == '\r' || out.back() == '\n')) out.pop_back();
    return out;
}

inline std::string DecodeAsciiZ(const uint8_t* buf, size_t bytes) {
    std::string s;
    for (size_t i = 0; i < bytes; ++i) {
        if (buf[i] == 0) break;
        if (buf[i] >= 0x20 && buf[i] < 0x7F) s.push_back((char)buf[i]);
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

inline std::string FormatMoney(int64_t v) {
    bool neg = v < 0;
    std::string digits = std::to_string(neg ? -v : v);
    std::string res;
    int cnt = 0;
    for (int i = (int)digits.size() - 1; i >= 0; --i) {
        if (cnt && cnt % 3 == 0) res.push_back(',');
        res.push_back(digits[(size_t)i]);
        ++cnt;
    }
    std::reverse(res.begin(), res.end());
    return (neg ? "-$" : "$") + res;
}

inline std::string FormatPlaytime(int64_t secs) {
    int64_t h = secs / 3600;
    int64_t m = (secs % 3600) / 60;
    int64_t s = secs % 60;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%lldh %02lldm %02llds", (long long)h, (long long)m, (long long)s);
    return buf;
}

inline SaveInfo ParseSavePath(const fs::path& path) {
    SaveInfo info;
    std::error_code ec;
    fs::path b0;
    if (fs::is_directory(path, ec)) {
        if (fs::is_regular_file(path / "0", ec)) b0 = path / "0";
        else {
            for (const auto& e : fs::directory_iterator(path, ec)) {
                if (!e.is_regular_file(ec)) continue;
                std::ifstream f(e.path(), std::ios::binary);
                char magic[4] = {};
                if (f.read(magic, 4) && std::memcmp(magic, "ASAV", 4) == 0) {
                    b0 = e.path();
                    break;
                }
            }
        }
    } else if (fs::is_regular_file(path, ec)) {
        b0 = path;
    }

    if (b0.empty()) {
        info.warning = "ASAV blob not found";
        return info;
    }

    std::ifstream f(b0, std::ios::binary | std::ios::ate);
    if (!f) {
        info.warning = "Could not open save file";
        return info;
    }
    auto fsz = (size_t)f.tellg();
    f.seekg(0);
    std::vector<uint8_t> data(fsz);
    if (!f.read((char*)data.data(), (std::streamsize)fsz) || fsz < 0x170 ||
        std::memcmp(data.data(), "ASAV", 4) != 0) {
        info.warning = "Not an ASAV save file";
        return info;
    }

    uint32_t ver = ReadU32(data.data() + 4);
    uint32_t save_type = ReadU32(data.data() + 8);
    uint32_t storage_flags = ReadU32(data.data() + 16);
    uint32_t hdr_sz = ReadU32(data.data() + 20);
    uint32_t comp_end = ReadU32(data.data() + 24);
    uint32_t uncomp_end = ReadU32(data.data() + 28);
    uint64_t unix_ts = ReadU64(data.data() + 0x20);
    std::string raw_title = DecodeUtf16Z(data.data() + 0x28, 0x100);
    std::string slot_name = DecodeAsciiZ(data.data() + 0x128, 0x28);
    uint32_t auto_flags = ReadU32(data.data() + 0x150);
    uint32_t progress_flags = ReadU32(data.data() + 0x154);
    float comp_pct = ReadF32(data.data() + 0x158);
    uint32_t slot_idx = ReadU32(data.data() + 0x15C);
    uint32_t internal_crc = ReadU32(data.data() + 0x160);
    uint64_t declared_total_sz = ReadU64(data.data() + 0x168);

    info.asav_version = ver;
    info.save_type_label = (save_type == 1 ? "Story Save" : save_type == 2 ? "Profile Settings" : "Player Profile");
    info.format_label = "ASAV v" + std::to_string(ver) + " (" + info.save_type_label + ")";
    info.compressed_size = (comp_end > hdr_sz) ? (comp_end - hdr_sz) : comp_end;
    info.uncompressed_size = (uncomp_end > hdr_sz) ? (uncomp_end - hdr_sz) : uncomp_end;
    info.container_slot_name = slot_name;
    info.slot_index = slot_idx;

    char crcBuf[16];
    std::snprintf(crcBuf, sizeof(crcBuf), "0x%08X", internal_crc);
    info.internal_checksum_hex = crcBuf;

    char pfBuf[16];
    std::snprintf(pfBuf, sizeof(pfBuf), "0x%08X", progress_flags);
    info.progress_flags_hex = pfBuf;

    info.is_autosave = ((auto_flags & 0x00010000u) != 0) || (slot_idx == 15) ||
                       (raw_title.rfind("(Autosave)", 0) == 0);

    if (unix_ts >= 946684800ULL && unix_ts <= 4102444800ULL) {
        std::time_t tt = (std::time_t)unix_ts;
        std::tm gmt = {};
        gmtime_s(&gmt, &tt);
        char tbuf[32];
        std::strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S UTC", &gmt);
        info.save_timestamp = tbuf;
    }

    if (!raw_title.empty()) {
        info.mission_name = raw_title;
        std::string clean = raw_title;
        if (clean.rfind("(Autosave)", 0) == 0) {
            clean = clean.substr(10);
            while (!clean.empty() && clean.front() == ' ') clean.erase(clean.begin());
        }
        info.chapter_or_mission = clean.empty() ? raw_title : clean;
    }

    if (save_type == 1 && !std::isnan(comp_pct) && !std::isinf(comp_pct) && comp_pct >= 0.0f && comp_pct <= 100.0f) {
        info.has_completion = true;
        info.completion_pct = std::round((double)comp_pct * 100.0) / 100.0;
    }

    // Full read-only AES-256-CTR + LZ4 + JSAV v3 decode
    static const uint8_t kSaveKey[32] = {
        0x76,0xa1,0x50,0x74,0xd1,0xda,0xee,0xa8,0x7a,0x1d,0x19,0xef,0xac,0x61,0xe8,0xba,
        0xb3,0xcc,0xe5,0xa1,0x96,0x58,0xc5,0xf5,0xcb,0x99,0x8d,0x22,0x61,0x91,0x9e,0xb2
    };
    static const uint8_t kInitialCtr[16] = {
        0x63,0x70,0xed,0xc3,0xc5,0x8a,0xa5,0x6e,0xaa,0xc4,0x55,0x0b,0x68,0x55,0x6e,0x06
    };

    if (save_type == 1 && (storage_flags & 0x80u) && hdr_sz < data.size()) {
        size_t end_pos = (declared_total_sz > hdr_sz && declared_total_sz <= data.size())
                             ? (size_t)declared_total_sz
                             : data.size();
        size_t ct_end = (storage_flags & 0x100u) && end_pos > hdr_sz + 32 ? (end_pos - 32) : end_pos;
        size_t ct_len = ct_end > hdr_sz ? (ct_end - hdr_sz) : 0;
        if (ct_len >= 16 && (ct_len % 16) == 0) {
            std::vector<uint8_t> pt;
            if (Aes256CtrDecrypt(kSaveKey, kInitialCtr, data.data() + hdr_sz, ct_len, pt) && !pt.empty()) {
                uint8_t pad = pt.back();
                bool valid_pad = (pad >= 1 && pad <= 16 && pt.size() >= pad);
                if (valid_pad) {
                    for (size_t k = 0; k < pad; ++k) {
                        if (pt[pt.size() - 1 - k] != pad) { valid_pad = false; break; }
                    }
                }
                if (valid_pad) {
                    std::vector<uint8_t> jsav;
                    if (Lz4DecompressBlock(pt.data(), pt.size() - pad, jsav) &&
                        jsav.size() >= 16 && std::memcmp(jsav.data(), "JSAV", 4) == 0) {
                        uint32_t count = ReadU32(jsav.data() + 8);
                        if (count > 0 && 16 + (size_t)count * 20 <= jsav.size()) {
                            info.is_decoded = true;
                            info.format_label = "ASAV v" + std::to_string(ver) + " / JSAV v3 (Decoded)";
                            const uint32_t SEC_STATS = 0x0635CBD9u;
                            const uint32_t SEC_PED = 0xE528FE31u;
                            const uint32_t SEC_SVARS = 0x765FB4E3u;
                            const uint32_t SEC_VEH = 0x7E56D644u;
                            const uint32_t SEC_APP = 0x9653B39Du;

                            std::unordered_map<uint32_t, json_mini::Value> secs;
                            for (uint32_t idx = 0; idx < count; ++idx) {
                                const uint8_t* e = jsav.data() + 16 + idx * 20;
                                uint32_t h = ReadU32(e);
                                uint32_t off = ReadU32(e + 12);
                                uint32_t sz = ReadU32(e + 16);
                                if ((h == SEC_STATS || h == SEC_PED || h == SEC_SVARS ||
                                     h == SEC_VEH || h == SEC_APP) &&
                                    (size_t)off + sz <= jsav.size()) {
                                    std::string chunk((const char*)jsav.data() + off, sz);
                                    json_mini::Value v;
                                    if (json_mini::Parse(chunk, v)) {
                                        secs.emplace(h, std::move(v));
                                    }
                                }
                            }

                            // 1. Stats
                            if (auto it = secs.find(SEC_STATS); it != secs.end()) {
                                auto* w1 = it->second.get("$0x7a47cb05");
                                auto* sw = w1 ? w1->get("$0x0635cbd9") : nullptr;
                                if (sw && sw->is_object()) {
                                    std::unordered_map<uint32_t, int> idx_by_hash;
                                    if (auto* sn = sw->get("$0x50983a95")) {
                                        if (auto* arr = sn->get("$data"); arr && arr->is_array()) {
                                            for (size_t i = 0; i < arr->arr.size(); ++i) {
                                                idx_by_hash[(uint32_t)arr->arr[i].as_int()] = (int)i;
                                            }
                                        }
                                    }
                                    auto find_idx = [&](const char* name) -> int {
                                        auto f_it = idx_by_hash.find(Joaat(name));
                                        return f_it == idx_by_hash.end() ? -1 : f_it->second;
                                    };
                                    int i_tot = find_idx("moneyownednow");
                                    int i_pock = find_idx("moneyownednowpocket");
                                    int i_bank = find_idx("moneyownednowbank");
                                    int i_sav = find_idx("moneyownednowsavings");
                                    int i_stash = find_idx("moneyownednowstash");
                                    int i_pt = find_idx("totalplayingtimems");
                                    int i_kills = find_idx("kills");

                                    if (auto* i64 = sw->get("$0x97232209")) {
                                        auto* b64 = i64->get("$0x92f37a48") ? i64->get("$0x92f37a48")->get("$data") : nullptr;
                                        auto* q64 = i64->get("$0x4d20ff5b") ? i64->get("$0x4d20ff5b")->get("$data") : nullptr;
                                        auto* o64 = i64->get("$0x46be9d78") ? i64->get("$0x46be9d78")->get("$data") : nullptr;
                                        auto* v64 = i64->get("$0x450ce2f0") ? i64->get("$0x450ce2f0")->get("$data") : nullptr;
                                        if (b64 && q64 && o64 && v64) {
                                            size_t nmin = std::min({b64->arr.size(), q64->arr.size(), o64->arr.size(), v64->arr.size()});
                                            int64_t m_tot = 0, m_pock = 0, m_bank = 0, m_sav = 0, m_stash = 0;
                                            int64_t pt_glob = 0, pt_max = 0;
                                            for (size_t k = 0; k < nmin; ++k) {
                                                int64_t b = b64->arr[k].as_int();
                                                int64_t q = q64->arr[k].as_int();
                                                int64_t o = o64->arr[k].as_int();
                                                int64_t v = v64->arr[k].as_int();
                                                if (v <= 0) continue;
                                                if (b == i_tot && q == 0) m_tot = std::max(m_tot, v);
                                                else if (b == i_pock && q == 0) m_pock += v;
                                                else if (b == i_bank && q == 0) m_bank = std::max(m_bank, v);
                                                else if (b == i_sav && q == 0) m_sav = std::max(m_sav, v);
                                                else if (b == i_stash && q == 0) m_stash = std::max(m_stash, v);
                                                else if (b == i_pt && q == 0) {
                                                    if (o == 0) pt_glob = std::max(pt_glob, v);
                                                    pt_max = std::max(pt_max, v);
                                                }
                                            }
                                            info.has_money = true;
                                            info.money = m_tot ? m_tot : (m_pock + m_bank + m_stash);
                                            info.money_pocket = m_pock;
                                            info.money_bank = m_bank;
                                            info.money_stash = m_stash;
                                            info.money_savings = m_sav;
                                            int64_t best_pt = pt_glob ? pt_glob : pt_max;
                                            if (best_pt > 0) {
                                                info.has_playtime = true;
                                                info.playtime_seconds = best_pt / 1000;
                                            }
                                        }
                                    }
                                    if (auto* i32 = sw->get("$0x085ee24c")) {
                                        auto* b32 = i32->get("$0x92f37a48") ? i32->get("$0x92f37a48")->get("$data") : nullptr;
                                        auto* q32 = i32->get("$0x4d20ff5b") ? i32->get("$0x4d20ff5b")->get("$data") : nullptr;
                                        auto* o32 = i32->get("$0x46be9d78") ? i32->get("$0x46be9d78")->get("$data") : nullptr;
                                        auto* v32 = i32->get("$0x450ce2f0") ? i32->get("$0x450ce2f0")->get("$data") : nullptr;
                                        if (b32 && q32 && o32 && v32) {
                                            size_t nmin = std::min({b32->arr.size(), q32->arr.size(), o32->arr.size(), v32->arr.size()});
                                            for (size_t k = 0; k < nmin; ++k) {
                                                if (b32->arr[k].as_int() == i_kills && q32->arr[k].as_int() == 0 && o32->arr[k].as_int() == 0) {
                                                    info.kills = std::max(info.kills, v32->arr[k].as_int());
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // 2. SimpleVariables (clock, date, optional weather hash)
                            if (auto it = secs.find(SEC_SVARS); it != secs.end()) {
                                auto* w1 = it->second.get("$0x7a47cb05");
                                auto* sv = w1 ? w1->get("$0x765fb4e3") : nullptr;
                                if (sv && sv->is_object()) {
                                    if (sv->get("$0xc8893d05")) {
                                        int hh = (int)sv->get("$0xc8893d05")->as_int();
                                        int mm = sv->get("$0xfb8c5018") ? (int)sv->get("$0xfb8c5018")->as_int() : 0;
                                        char cbuf[16];
                                        std::snprintf(cbuf, sizeof(cbuf), "%02d:%02d", hh, mm);
                                        info.in_game_clock = cbuf;
                                    }
                                    if (sv->get("$0xbb64a995") && sv->get("$0xdbcb068b")) {
                                        static const char* kMo[] = {
                                            "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
                                        };
                                        int mo = (int)sv->get("$0xbb64a995")->as_int();
                                        int dy = (int)sv->get("$0xdbcb068b")->as_int();
                                        if (mo >= 1 && mo <= 12 && dy >= 1 && dy <= 31) {
                                            char dbuf[24];
                                            std::snprintf(dbuf, sizeof(dbuf), "%s %d", kMo[mo - 1], dy);
                                            info.in_game_date = dbuf;
                                        }
                                    }
                                    // Check candidate weather hash slots if present
                                    const char* wkeys[] = {"$0xab38329c", "$0xd0186cd3", "$0x48981adb"};
                                    for (const char* wk : wkeys) {
                                        if (auto* wv = sv->get(wk)) {
                                            std::string wn = ResolveWeatherHash((uint32_t)wv->as_int());
                                            if (!wn.empty()) {
                                                info.in_game_weather = wn;
                                                break;
                                            }
                                        }
                                    }
                                }
                            }

                            // 3. PlayerPed (location, HP, armor)
                            if (auto it = secs.find(SEC_PED); it != secs.end()) {
                                auto* w1 = it->second.get("$0x7a47cb05");
                                auto* pp = w1 ? w1->get("$0xe528fe31") : nullptr;
                                if (pp && pp->is_object()) {
                                    if (auto* coords = pp->get("$0x0c928991"); coords && coords->get("$x") && coords->get("$y")) {
                                        double x = coords->get("$x")->as_double();
                                        double y = coords->get("$y")->as_double();
                                        char lbuf[128];
                                        std::snprintf(lbuf, sizeof(lbuf), "%s (%.0f, %.0f)", AreaOf(x, y).c_str(), x, y);
                                        info.in_game_location = lbuf;
                                    }
                                    std::string st = "Clear (0*)";
                                    if (auto* hp = pp->get("$0x0834e1d0")) {
                                        st += " | HP " + std::to_string((int)std::llround(hp->as_double()));
                                    }
                                    if (auto* ar = pp->get("$0x4802abf7")) {
                                        st += " | Armor " + std::to_string((int)std::llround(ar->as_double()));
                                    }
                                    if (!info.in_game_clock.empty()) {
                                        st += " | Clock " + info.in_game_clock;
                                    }
                                    info.wanted_status = st;
                                }
                            }

                            // 4. Vehicles
                            if (auto it = secs.find(SEC_VEH); it != secs.end()) {
                                auto* w1 = it->second.get("$0x7a47cb05");
                                auto* vw = w1 ? w1->get("$0x7e56d644") : nullptr;
                                auto* vl = vw ? vw->get("$0x74b31be3") : nullptr;
                                if (vl && vl->is_array()) {
                                    const auto& cat = GetVehicleCatalog();
                                    for (const auto& vi : vl->arr) {
                                        auto* raw = vi.get("$0x08ccb621") ? vi.get("$0x08ccb621")->get("$data") : nullptr;
                                        if (raw && raw->is_array() && raw->arr.size() >= 24) {
                                            uint32_t mh = (uint32_t)(raw->arr[20].as_int() & 0xFF) |
                                                          ((uint32_t)(raw->arr[21].as_int() & 0xFF) << 8) |
                                                          ((uint32_t)(raw->arr[22].as_int() & 0xFF) << 16) |
                                                          ((uint32_t)(raw->arr[23].as_int() & 0xFF) << 24);
                                            std::string vname;
                                            if (auto cit = cat.find(mh); cit != cat.end()) {
                                                vname = cit->second;
                                            } else {
                                                char vbuf[32];
                                                std::snprintf(vbuf, sizeof(vbuf), "Vehicle 0x%08X", mh);
                                                vname = vbuf;
                                            }
                                            if (std::find(info.garage_vehicles.begin(), info.garage_vehicles.end(), vname) == info.garage_vehicles.end()) {
                                                info.garage_vehicles.push_back(vname);
                                            }
                                        }
                                    }
                                }
                            }

                            // 5. Outfits
                            if (auto it = secs.find(SEC_APP); it != secs.end()) {
                                auto* w1 = it->second.get("$0x7a47cb05");
                                auto* pa = w1 ? w1->get("$0x9653b39d") : nullptr;
                                auto* pl = pa ? pa->get("$0x32fe6867") : nullptr;
                                if (pl && pl->is_array()) {
                                    std::string summary;
                                    size_t max_worn = 0;
                                    for (size_t idx_p = 0; idx_p < pl->arr.size(); ++idx_p) {
                                        auto* outfits = pl->arr[idx_p].get("$0x05d6ce7c");
                                        if (!outfits || !outfits->is_array()) continue;
                                        size_t cnt = 0;
                                        for (const auto& o : outfits->arr) {
                                            auto* items = o.get("$0xfb5bb20d");
                                            if (items && items->is_array() && !items->arr.empty()) {
                                                ++cnt;
                                                if (cnt == 1) max_worn = std::max(max_worn, items->arr.size());
                                            }
                                        }
                                        if (!summary.empty()) summary += " / ";
                                        summary += (idx_p == 0 ? "Jason: " : "Lucia: ") + std::to_string(cnt) + " outfits";
                                    }
                                    if (!summary.empty()) {
                                        info.outfit_loadout = summary + " (" + std::to_string(max_worn) + " worn items)";
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return info;
}

}  // namespace asav
