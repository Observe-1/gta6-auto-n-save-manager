#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace mission_art {

// RAII GDI+ initializer (safe to create once on UI thread)
struct GdiplusSession {
    ULONG_PTR token = 0;
    bool ok = false;
    GdiplusSession() {
        Gdiplus::GdiplusStartupInput in;
        ok = (Gdiplus::GdiplusStartup(&token, &in, nullptr) == Gdiplus::Ok);
    }
    ~GdiplusSession() {
        if (ok && token) Gdiplus::GdiplusShutdown(token);
    }
};

inline std::string Slugify(const std::string& raw) {
    std::string out;
    bool prev_us = false;
    for (unsigned char c : raw) {
        if (std::isalnum(c)) {
            out.push_back((char)std::tolower(c));
            prev_us = false;
        } else if (!out.empty() && !prev_us) {
            out.push_back('_');
            prev_us = true;
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

inline std::string ExtractRegionName(const std::string& location) {
    if (location.empty()) return "Leonida";
    auto paren = location.find('(');
    std::string r = (paren == std::string::npos) ? location : location.substr(0, paren);
    while (!r.empty() && r.back() == ' ') r.pop_back();
    return r.empty() ? "Leonida" : r;
}

inline int ParseClockHour(const std::string& clock_or_status) {
    // Matches "08:34" or "Clock 08:34"
    auto pos = clock_or_status.find(':');
    if (pos == std::string::npos || pos < 2) return 14;
    if (std::isdigit((unsigned char)clock_or_status[pos - 2]) &&
        std::isdigit((unsigned char)clock_or_status[pos - 1])) {
        return (clock_or_status[pos - 2] - '0') * 10 + (clock_or_status[pos - 1] - '0');
    }
    return 14;
}

// 4-Tier Mission Artwork Resolver:
//   1. Per-save captured thumbnail (`<thumbnails_dir>/<record_id>.jpg`)
//   2. Custom user-assigned mission artwork (`<mission_art_dir>/<progress_id|slug>.*`)
//   3. Official GTA 6 mission artwork auto-extracted on demand from `ttdb_ui.ttpf`
//      (`<mission_art_dir>/official_<slug>.jpg`)
//   4. Curated GDI+ Leonida region & time-of-day art backdrop
struct ResolvedArt {
    fs::path path;
    std::string source_label = "Leonida Region Backdrop";
    bool has_live_capture = false;
    bool has_official_art = false;
    bool showing_official = false;
};

struct SplitArt {
    fs::path live_capture_path;
    fs::path mission_art_path;
    std::string mission_art_source = "Official GTA 6 Mission Art";
    bool has_live_capture() const { return !live_capture_path.empty(); }
    bool has_mission_art() const { return !mission_art_path.empty(); }
};

inline SplitArt ResolveSplitArtwork(
    const fs::path& thumbnails_dir,
    const std::string& record_id,
    const fs::path& mission_art_dir,
    const std::string& mission_title,
    const std::string& progress_flags_hex) {
    SplitArt out;
    std::error_code ec;
    const char* exts[] = {".jpg", ".jpeg", ".png", ".webp", ".bmp"};
    std::string mslug = Slugify(mission_title);

    // 1. Live in-game capture for this specific save
    if (!thumbnails_dir.empty() && !record_id.empty()) {
        for (const char* ext : exts) {
            fs::path p = thumbnails_dir / (record_id + ext);
            if (fs::is_regular_file(p, ec)) {
                auto fsz = fs::file_size(p, ec);
                if (!ec && (std::string(ext) != ".jpg" || fsz >= 8192 || fsz < 64)) {
                    out.live_capture_path = p;
                    break;
                }
            }
        }
    }

    // 2. Mission art: Custom user-assigned override first, then Official GTA 6 ttdb_ui.ttpf still
    if (!mission_art_dir.empty() && fs::is_directory(mission_art_dir, ec)) {
        std::vector<std::pair<std::string, std::string>> candidates;
        if (!progress_flags_hex.empty() && progress_flags_hex != "0x00000000") {
            candidates.push_back({progress_flags_hex, "Custom Mission Art (ID)"});
            std::string lower_pf = progress_flags_hex;
            for (auto& c : lower_pf) c = (char)std::tolower((unsigned char)c);
            candidates.push_back({lower_pf, "Custom Mission Art (ID)"});
        }
        if (!mslug.empty()) {
            candidates.push_back({mslug, "Custom Mission Art"});
        }
        for (const auto& [stem, label] : candidates) {
            for (const char* ext : exts) {
                fs::path p = mission_art_dir / (stem + ext);
                if (fs::is_regular_file(p, ec)) {
                    auto fsz = fs::file_size(p, ec);
                    if (!ec && (std::string(ext) != ".jpg" || fsz >= 8192 || fsz < 64)) {
                        out.mission_art_path = p;
                        out.mission_art_source = label;
                        break;
                    }
                }
            }
            if (!out.mission_art_path.empty()) break;
        }
        if (out.mission_art_path.empty() && !mslug.empty()) {
            fs::path p = mission_art_dir / ("official_" + mslug + ".jpg");
            if (fs::is_regular_file(p, ec) && fs::file_size(p, ec) >= 8192) {
                out.mission_art_path = p;
                out.mission_art_source = "Official GTA 6 Mission Art";
            }
        }
    }
    return out;
}

inline ResolvedArt ResolveArtwork(
    const fs::path& thumbnails_dir,
    const std::string& record_id,
    const fs::path& mission_art_dir,
    const std::string& mission_title,
    const std::string& progress_flags_hex,
    const std::string& in_game_location,
    bool prefer_official_art = false) {
    std::error_code ec;
    const char* exts[] = {".jpg", ".jpeg", ".png", ".webp", ".bmp"};
    std::string mslug = Slugify(mission_title);

    // Check availability of Live Capture & Official Mission Art independently
    fs::path live_path;
    if (!thumbnails_dir.empty() && !record_id.empty()) {
        for (const char* ext : exts) {
            fs::path p = thumbnails_dir / (record_id + ext);
            if (fs::is_regular_file(p, ec)) {
                auto fsz = fs::file_size(p, ec);
                // Ignore legacy flat pause-menu captures (< 8 KB JPEGs)
                if (!ec && (std::string(ext) != ".jpg" || fsz >= 8192 || fsz < 64)) {
                    live_path = p;
                    break;
                }
            }
        }
    }

    fs::path official_path;
    if (!mission_art_dir.empty() && !mslug.empty()) {
        fs::path p = mission_art_dir / ("official_" + mslug + ".jpg");
        if (fs::is_regular_file(p, ec) && fs::file_size(p, ec) >= 8192) {
            official_path = p;
        }
    }

    bool has_live = !live_path.empty();
    bool has_off = !official_path.empty();

    if (prefer_official_art && has_off) {
        return {official_path, "Official GTA 6 Mission Art", has_live, has_off, true};
    }
    if (has_live) {
        return {live_path, "Captured In-Game Frame", has_live, has_off, false};
    }

    // Tier 2: Custom user-assigned mission artwork
    if (!mission_art_dir.empty() && fs::is_directory(mission_art_dir, ec)) {
        std::vector<std::pair<std::string, std::string>> candidates;
        if (!progress_flags_hex.empty() && progress_flags_hex != "0x00000000") {
            candidates.push_back({progress_flags_hex, "Mission Art (ID)"});
            std::string lower_pf = progress_flags_hex;
            for (auto& c : lower_pf) c = (char)std::tolower((unsigned char)c);
            candidates.push_back({lower_pf, "Mission Art (ID)"});
        }
        if (!mslug.empty()) {
            candidates.push_back({mslug, "Custom Mission Art"});
        }
        for (const auto& [stem, label] : candidates) {
            for (const char* ext : exts) {
                fs::path p = mission_art_dir / (stem + ext);
                if (fs::is_regular_file(p, ec)) {
                    auto fsz = fs::file_size(p, ec);
                    if (!ec && (std::string(ext) != ".jpg" || fsz >= 8192 || fsz < 64)) {
                        return {p, label, has_live, has_off, false};
                    }
                }
            }
        }
    }

    // Tier 3: Official GTA 6 Mission Artwork extracted from local ttdb_ui.ttpf
    if (has_off) {
        return {official_path, "Official GTA 6 Mission Art", has_live, has_off, true};
    }

    // Optional Region Art override in mission_art/
    if (!mission_art_dir.empty() && fs::is_directory(mission_art_dir, ec)) {
        std::string rslug = Slugify(ExtractRegionName(in_game_location));
        if (!rslug.empty()) {
            for (const char* ext : exts) {
                fs::path p = mission_art_dir / (rslug + ext);
                if (fs::is_regular_file(p, ec)) {
                    auto fsz = fs::file_size(p, ec);
                    if (!ec && (std::string(ext) != ".jpg" || fsz >= 8192 || fsz < 64)) {
                        return {p, "Region Art", has_live, has_off, false};
                    }
                }
            }
        }
    }

    return {fs::path(), "Leonida Region Backdrop", has_live, has_off, false};
}

inline bool GetJpegEncoderClsid(CLSID* out_clsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return false;
    std::vector<uint8_t> buf(size);
    auto* info = (Gdiplus::ImageCodecInfo*)buf.data();
    if (Gdiplus::GetImageEncoders(num, size, info) != Gdiplus::Ok) return false;
    for (UINT i = 0; i < num; ++i) {
        if (info[i].MimeType && wcscmp(info[i].MimeType, L"image/jpeg") == 0) {
            *out_clsid = info[i].Clsid;
            return true;
        }
    }
    return false;
}

// Find the active game render window in our process (even when our overlay is currently focused,
// such as when the user clicks "+ Save Now" inside the overlay!).
inline HWND FindGameWindowForCapture(HWND overlay_hwnd) {
    DWORD my_pid = GetCurrentProcessId();
    HWND fg = GetForegroundWindow();
    if (fg && fg != overlay_hwnd) {
        DWORD fg_pid = 0;
        GetWindowThreadProcessId(fg, &fg_pid);
        if (fg_pid == my_pid) return fg;
    }
    struct Finder {
        DWORD pid;
        HWND skip;
        HWND best = nullptr;
        int64_t best_area = 0;
    } ctx{my_pid, overlay_hwnd};

    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        auto* c = (Finder*)lp;
        if (!h || h == c->skip || !IsWindowVisible(h)) return TRUE;
        DWORD p = 0;
        GetWindowThreadProcessId(h, &p);
        if (p != c->pid) return TRUE;
        if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
        RECT r{};
        if (!GetClientRect(h, &r)) return TRUE;
        int64_t w = r.right - r.left, ht = r.bottom - r.top;
        if (w >= 640 && ht >= 360 && w * ht > c->best_area) {
            c->best = h;
            c->best_area = w * ht;
        }
        return TRUE;
    }, (LPARAM)&ctx);
    return ctx.best;
}

// Safely captures a 640x360 JPEG thumbnail of the active game window (process-scoped; never
// captures outside GTA 6). Works both during background autosaves and manual "+ Save Now".
inline bool CaptureGameThumbnail(HWND overlay_hwnd, const fs::path& dst_jpg,
                                 const fs::path& mission_cache_jpg = fs::path()) {
    HWND fg = FindGameWindowForCapture(overlay_hwnd);
    if (!fg || fg == overlay_hwnd) return false;

    RECT wr{};
    if (!GetClientRect(fg, &wr)) return false;
    int sw = wr.right - wr.left;
    int sh = wr.bottom - wr.top;
    if (sw < 320 || sh < 180) return false;

    HDC src_dc = GetDC(fg);
    if (!src_dc) return false;
    HDC mem_dc = CreateCompatibleDC(src_dc);
    HBITMAP raw_bmp = CreateCompatibleBitmap(src_dc, sw, sh);
    HGDIOBJ old_bmp = SelectObject(mem_dc, raw_bmp);

    // Prefer PrintWindow (works even with DWM composition), fall back to BitBlt
    constexpr UINT kPwRenderFullContent = 0x00000002u;
    BOOL copied = PrintWindow(fg, mem_dc, PW_CLIENTONLY | kPwRenderFullContent);
    if (!copied) {
        copied = BitBlt(mem_dc, 0, 0, sw, sh, src_dc, 0, 0, SRCCOPY);
    }
    SelectObject(mem_dc, old_bmp);
    DeleteDC(mem_dc);
    ReleaseDC(fg, src_dc);

    bool saved = false;
    if (copied && raw_bmp) {
        GdiplusSession gdip;
        CLSID jpg_clsid{};
        if (gdip.ok && GetJpegEncoderClsid(&jpg_clsid)) {
            std::unique_ptr<Gdiplus::Bitmap> full(Gdiplus::Bitmap::FromHBITMAP(raw_bmp, nullptr));
            if (full && full->GetLastStatus() == Gdiplus::Ok) {
                // Sample an 8x6 grid across the frame to reject loading screens & GTA 6's flat purple Pause Menu
                double sum_r = 0.0, sum_g = 0.0, sum_b = 0.0;
                double sum_sq = 0.0;
                int purple_hits = 0;
                int samples = 0;
                for (int gy = 1; gy <= 6; ++gy) {
                    int py = (sh * gy) / 7;
                    for (int gx = 1; gx <= 8; ++gx) {
                        int px = (sw * gx) / 9;
                        Gdiplus::Color c;
                        full->GetPixel(px, py, &c);
                        double r = c.GetR(), gv = c.GetG(), b = c.GetB();
                        double lum = 0.299 * r + 0.587 * gv + 0.114 * b;
                        sum_r += r; sum_g += gv; sum_b += b;
                        sum_sq += lum * lum;
                        // GTA 6 Pause Menu lavender/purple wash detection
                        if (r >= 110.0 && r <= 215.0 && b >= 125.0 && b <= 220.0 &&
                            gv >= 65.0 && gv <= 160.0 && (b - gv) >= 18.0 && (r - gv) >= 12.0) {
                            ++purple_hits;
                        }
                        ++samples;
                    }
                }
                double avg_luma = (0.299 * sum_r + 0.587 * sum_g + 0.114 * sum_b) / std::max(1, samples);
                double variance = (sum_sq / std::max(1, samples)) - (avg_luma * avg_luma);
                bool is_pause_purple = (purple_hits * 100 / std::max(1, samples)) >= 45;
                bool is_rich_gameplay = (avg_luma > 20.0 && variance > 350.0 && !is_pause_purple);

                if (is_rich_gameplay) {
                    const int tw = 640, th = 360;
                    Gdiplus::Bitmap scaled(tw, th, PixelFormat24bppRGB);
                    Gdiplus::Graphics g(&scaled);
                    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                    g.DrawImage(full.get(), Gdiplus::Rect(0, 0, tw, th));

                    ULONG quality = 86;
                    Gdiplus::EncoderParameters eps{};
                    eps.Count = 1;
                    eps.Parameter[0].Guid = Gdiplus::EncoderQuality;
                    eps.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
                    eps.Parameter[0].NumberOfValues = 1;
                    eps.Parameter[0].Value = &quality;

                    std::error_code ec;
                    fs::create_directories(dst_jpg.parent_path(), ec);
                    if (scaled.Save(dst_jpg.wstring().c_str(), &jpg_clsid, &eps) == Gdiplus::Ok) {
                        // Guard against low-entropy menu frames (< 10 KB)
                        if (fs::file_size(dst_jpg, ec) >= 10240) {
                            saved = true;
                        } else {
                            fs::remove(dst_jpg, ec);
                        }
                    }
                }
            }
        }
    }
    if (raw_bmp) DeleteObject(raw_bmp);
    return saved;
}

// ---- Smooth GDI+ Drawing Helpers ----

inline void AddRoundedRectPath(Gdiplus::GraphicsPath& path, Gdiplus::RectF r, float radius) {
    float d = std::min(radius * 2.0f, std::min(r.Width, r.Height));
    if (d <= 0.5f) {
        path.AddRectangle(r);
        return;
    }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

inline void FillRoundedRect(Gdiplus::Graphics& g, RECT rc, float radius,
                            Gdiplus::Color fill, Gdiplus::Color border = Gdiplus::Color(0, 0, 0, 0),
                            float border_w = 1.0f) {
    Gdiplus::GraphicsPath path;
    AddRoundedRectPath(path, Gdiplus::RectF((float)rc.left, (float)rc.top,
                                            (float)(rc.right - rc.left),
                                            (float)(rc.bottom - rc.top)), radius);
    Gdiplus::SolidBrush br(fill);
    g.FillPath(&br, &path);
    if (border.GetAlpha() > 0 && border_w > 0.0f) {
        Gdiplus::Pen pen(border, border_w);
        g.DrawPath(&pen, &path);
    }
}

// Helper: friendly time-of-day label ("Morning", "Afternoon", "Sunset", "Night", etc.)
inline std::string TimeOfDayPeriod(const std::string& clock_str) {
    int h = ParseClockHour(clock_str);
    if (h >= 5 && h < 8) return "Dawn";
    if (h >= 8 && h < 12) return "Morning";
    if (h >= 12 && h < 17) return "Afternoon";
    if (h >= 17 && h < 20) return "Sunset";
    if (h >= 20 && h < 23) return "Evening";
    return "Night";
}

// Formats "14:02" -> "2:02 PM", "08:34" -> "8:34 AM"
inline std::string FormatClock12h(const std::string& clock_str) {
    auto pos = clock_str.find(':');
    if (pos == std::string::npos || pos < 2 || pos + 2 >= clock_str.size()) {
        return clock_str.empty() ? "—" : clock_str;
    }
    int hh = (clock_str[pos - 2] - '0') * 10 + (clock_str[pos - 1] - '0');
    int mm = (clock_str[pos + 1] - '0') * 10 + (clock_str[pos + 2] - '0');
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59) return clock_str;
    bool pm = (hh >= 12);
    int h12 = hh % 12;
    if (h12 == 0) h12 = 12;
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%d:%02d %s", h12, mm, pm ? "PM" : "AM");
    return buf;
}

// Renders a curated, matte, atmospheric Leonida region backdrop tailored to Region + In-Game Clock + Weather
inline void PaintProceduralMissionArt(Gdiplus::Graphics& g, RECT rc,
                                      const std::string& location,
                                      const std::string& clock_str,
                                      bool small_thumb,
                                      const std::string& weather_str = "") {
    std::string region = ExtractRegionName(location);
    int hour = ParseClockHour(clock_str);
    bool is_night = (hour < 6 || hour >= 20);
    bool is_sunset = (hour >= 17 && hour < 20) || (hour >= 6 && hour < 8);

    std::string wl = weather_str;
    for (auto& c : wl) c = (char)std::tolower((unsigned char)c);
    bool is_storm = (wl.find("thunder") != std::string::npos || wl.find("hurricane") != std::string::npos || wl.find("tropical") != std::string::npos);
    bool is_rain  = is_storm || (wl.find("rain") != std::string::npos || wl.find("shower") != std::string::npos || wl.find("drizzle") != std::string::npos);
    bool is_fog   = (wl.find("fog") != std::string::npos || wl.find("mist") != std::string::npos || wl.find("haze") != std::string::npos || wl.find("sand") != std::string::npos);
    bool is_cloud = is_rain || (wl.find("cloud") != std::string::npos || wl.find("overcast") != std::string::npos);

    Gdiplus::Color top_col(255, 22, 34, 52);
    Gdiplus::Color bot_col(255, 16, 20, 28);
    Gdiplus::Color glow_col(75, 56, 189, 248);

    if (region == "Leonida Keys") {
        if (is_sunset) {
            top_col = Gdiplus::Color(255, 68, 38, 60);
            bot_col = Gdiplus::Color(255, 18, 42, 54);
            glow_col = Gdiplus::Color(115, 251, 136, 120);
        } else if (is_night) {
            top_col = Gdiplus::Color(255, 12, 26, 46);
            bot_col = Gdiplus::Color(255, 10, 18, 28);
            glow_col = Gdiplus::Color(85, 20, 184, 166);
        } else {
            top_col = Gdiplus::Color(255, 20, 68, 92);
            bot_col = Gdiplus::Color(255, 16, 30, 42);
            glow_col = Gdiplus::Color(100, 45, 212, 191);
        }
    } else if (region == "Vice City") {
        if (is_night) {
            top_col = Gdiplus::Color(255, 36, 22, 60);
            bot_col = Gdiplus::Color(255, 15, 20, 34);
            glow_col = Gdiplus::Color(110, 236, 72, 153);
        } else {
            top_col = Gdiplus::Color(255, 56, 32, 70);
            bot_col = Gdiplus::Color(255, 18, 30, 48);
            glow_col = Gdiplus::Color(95, 56, 189, 248);
        }
    } else if (region == "Port Gellhorn") {
        top_col = Gdiplus::Color(255, 58, 42, 30);
        bot_col = Gdiplus::Color(255, 20, 22, 28);
        glow_col = Gdiplus::Color(90, 245, 158, 11);
    } else if (region == "North Leonida" || region == "West Leonida") {
        top_col = Gdiplus::Color(255, 22, 48, 40);
        bot_col = Gdiplus::Color(255, 15, 20, 26);
        glow_col = Gdiplus::Color(85, 34, 197, 94);
    }

    if (is_storm) {
        top_col = Gdiplus::Color(255, 24, 28, 42);
        bot_col = Gdiplus::Color(255, 14, 17, 24);
        glow_col = Gdiplus::Color(95, 129, 140, 248);
    } else if (is_rain) {
        top_col = Gdiplus::Color(255, 26, 36, 50);
        bot_col = Gdiplus::Color(255, 15, 20, 28);
        glow_col = Gdiplus::Color(70, 96, 165, 250);
    }

    Gdiplus::RectF rf((float)rc.left, (float)rc.top,
                      (float)(rc.right - rc.left), (float)(rc.bottom - rc.top));
    Gdiplus::LinearGradientBrush bg(
        Gdiplus::PointF(rf.X, rf.Y),
        Gdiplus::PointF(rf.X + rf.Width * 0.5f, rf.Y + rf.Height),
        top_col, bot_col);
    g.FillRectangle(&bg, rf);

    // Subtle atmospheric sun/moon/horizon glow
    Gdiplus::GraphicsPath glowPath;
    float gx = rf.X + rf.Width * 0.74f;
    float gy = rf.Y + rf.Height * (is_sunset ? 0.46f : 0.30f);
    float gr = rf.Height * 0.90f;
    glowPath.AddEllipse(gx - gr, gy - gr, gr * 2.0f, gr * 2.0f);
    Gdiplus::PathGradientBrush pgb(&glowPath);
    pgb.SetCenterColor(glow_col);
    Gdiplus::Color trans(0, glow_col.GetR(), glow_col.GetG(), glow_col.GetB());
    INT cnt = 1;
    pgb.SetSurroundColors(&trans, &cnt);
    g.FillPath(&pgb, &glowPath);

    // Crisp sun / crescent moon orb + stars when clear/partly cloudy
    if (!small_thumb && !is_storm && !is_rain) {
        if (is_night) {
            Gdiplus::SolidBrush starBr(Gdiplus::Color(120, 226, 232, 240));
            const float sx[] = {0.14f, 0.24f, 0.36f, 0.48f, 0.58f, 0.65f, 0.88f, 0.92f};
            const float sy[] = {0.16f, 0.28f, 0.12f, 0.22f, 0.15f, 0.30f, 0.14f, 0.26f};
            for (int i = 0; i < 8; ++i) {
                g.FillEllipse(&starBr, rf.X + rf.Width * sx[i], rf.Y + rf.Height * sy[i], 2.2f, 2.2f);
            }
            float mr = std::max(8.0f, rf.Height * 0.085f);
            Gdiplus::SolidBrush moonBr(Gdiplus::Color(185, 226, 232, 240));
            g.FillEllipse(&moonBr, gx - mr, gy - mr, mr * 2.0f, mr * 2.0f);
        } else if (!is_fog) {
            float sr = std::max(9.0f, rf.Height * (is_sunset ? 0.11f : 0.085f));
            Gdiplus::SolidBrush sunBr(is_sunset ? Gdiplus::Color(185, 253, 186, 116)
                                                : Gdiplus::Color(150, 254, 249, 195));
            g.FillEllipse(&sunBr, gx - sr, gy - sr, sr * 2.0f, sr * 2.0f);
        }
    }

    // Soft layered clouds for cloudy / overcast / rainy / stormy skies
    if (!small_thumb && (is_cloud || is_fog)) {
        Gdiplus::SolidBrush cbr(is_storm ? Gdiplus::Color(70, 148, 163, 184)
                                         : Gdiplus::Color(46, 226, 232, 240));
        g.FillEllipse(&cbr, rf.X + rf.Width * 0.46f, rf.Y + rf.Height * 0.10f, rf.Width * 0.26f, rf.Height * 0.22f);
        g.FillEllipse(&cbr, rf.X + rf.Width * 0.56f, rf.Y + rf.Height * 0.05f, rf.Width * 0.22f, rf.Height * 0.24f);
        g.FillEllipse(&cbr, rf.X + rf.Width * 0.68f, rf.Y + rf.Height * 0.14f, rf.Width * 0.24f, rf.Height * 0.20f);
    }

    // Subtle horizon skyline / coastal hills + palm silhouette
    Gdiplus::SolidBrush sil(Gdiplus::Color(170, 10, 14, 22));
    float baseY = rf.Y + rf.Height;
    float horY = rf.Y + rf.Height * (small_thumb ? 0.66f : 0.60f);

    // Subtle ocean water shimmer bands for coastal regions
    if (region == "Leonida Keys" || region == "Vice City") {
        Gdiplus::LinearGradientBrush water(
            Gdiplus::PointF(rf.X, horY),
            Gdiplus::PointF(rf.X, baseY),
            Gdiplus::Color(100, glow_col.GetR(), glow_col.GetG(), glow_col.GetB()),
            Gdiplus::Color(200, 12, 16, 24));
        g.FillRectangle(&water, rf.X, horY, rf.Width, baseY - horY);
        Gdiplus::Pen shimPen(Gdiplus::Color(60, 255, 255, 255), small_thumb ? 1.0f : 1.5f);
        for (int s = 1; s <= 4; ++s) {
            float sy = horY + (baseY - horY) * (0.18f * s);
            float sw_line = rf.Width * (0.28f - 0.04f * s);
            g.DrawLine(&shimPen, gx - sw_line * 0.5f, sy, gx + sw_line * 0.5f, sy);
        }
    }

    if (region == "Vice City") {
        float bw = rf.Width / 14.0f;
        const float hs[] = {0.14f, 0.24f, 0.18f, 0.36f, 0.22f, 0.44f, 0.30f, 0.16f, 0.32f, 0.20f, 0.14f, 0.28f, 0.18f, 0.12f};
        for (int i = 0; i < 14; ++i) {
            float bh = rf.Height * hs[i];
            g.FillRectangle(&sil, rf.X + i * bw, baseY - bh, bw - 2.0f, bh);
        }
    } else {
        Gdiplus::GraphicsPath hill;
        hill.AddLine(rf.X, baseY, rf.X, horY + 10.0f);
        hill.AddBezier(
            rf.X, horY + 10.0f,
            rf.X + rf.Width * 0.28f, horY - 12.0f,
            rf.X + rf.Width * 0.64f, horY + 14.0f,
            rf.X + rf.Width, horY - 6.0f);
        hill.AddLine(rf.X + rf.Width, horY - 6.0f, rf.X + rf.Width, baseY);
        hill.CloseFigure();
        g.FillPath(&sil, &hill);
    }

    // Stylized palm tree silhouette on right for Leonida Keys / Vice City / Central Leonida
    if (!small_thumb || region == "Leonida Keys" || region == "Vice City") {
        float px = rf.X + rf.Width * 0.86f;
        float py_top = rf.Y + rf.Height * 0.24f;
        Gdiplus::Pen trunkPen(Gdiplus::Color(195, 9, 12, 18), small_thumb ? 2.2f : 5.0f);
        trunkPen.SetStartCap(Gdiplus::LineCapRound);
        trunkPen.SetEndCap(Gdiplus::LineCapRound);
        g.DrawBezier(&trunkPen,
                     px + rf.Width * 0.04f, baseY,
                     px + rf.Width * 0.02f, horY,
                     px - rf.Width * 0.01f, py_top + rf.Height * 0.18f,
                     px, py_top);
        Gdiplus::Pen frondPen(Gdiplus::Color(185, 9, 12, 18), small_thumb ? 1.5f : 3.2f);
        frondPen.SetEndCap(Gdiplus::LineCapRound);
        float fl = rf.Height * (small_thumb ? 0.24f : 0.24f);
        const float dx[] = {-1.0f, -0.75f, -0.35f, 0.35f, 0.80f, 1.05f};
        const float dy[] = { 0.18f, -0.25f, -0.45f, -0.42f, -0.18f, 0.24f};
        for (int f = 0; f < 6; ++f) {
            g.DrawBezier(&frondPen,
                         px, py_top,
                         px + dx[f] * fl * 0.55f, py_top + dy[f] * fl * 0.55f - fl * 0.18f,
                         px + dx[f] * fl * 0.85f, py_top + dy[f] * fl * 0.85f,
                         px + dx[f] * fl, py_top + dy[f] * fl + fl * 0.22f);
        }
    }

    // Dynamic weather atmospheric overlays (rain streaks, lightning glint, or fog mist)
    if (!small_thumb && is_rain) {
        Gdiplus::Pen rainPen(Gdiplus::Color(70, 186, 230, 253), 1.2f);
        for (int r = 0; r < 18; ++r) {
            float rx = rf.X + rf.Width * (0.06f + 0.052f * r);
            float ry = rf.Y + rf.Height * (0.10f + 0.18f * (r % 4));
            g.DrawLine(&rainPen, rx, ry, rx - 8.0f, ry + 22.0f);
        }
    }
    if (!small_thumb && is_storm) {
        Gdiplus::Pen boltPen(Gdiplus::Color(165, 224, 242, 254), 2.0f);
        float bx = rf.X + rf.Width * 0.68f, by = rf.Y + rf.Height * 0.16f;
        g.DrawLine(&boltPen, bx, by, bx - 7.0f, by + 18.0f);
        g.DrawLine(&boltPen, bx - 7.0f, by + 18.0f, bx + 2.0f, by + 18.0f);
        g.DrawLine(&boltPen, bx + 2.0f, by + 18.0f, bx - 6.0f, by + 38.0f);
    }
    if (!small_thumb && is_fog) {
        Gdiplus::LinearGradientBrush fogBr(
            Gdiplus::PointF(rf.X, horY - rf.Height * 0.15f),
            Gdiplus::PointF(rf.X, baseY),
            Gdiplus::Color(55, 203, 213, 225),
            Gdiplus::Color(15, 203, 213, 225));
        g.FillRectangle(&fogBr, rf.X, horY - rf.Height * 0.15f, rf.Width, baseY - (horY - rf.Height * 0.15f));
    }
}

class ImageCache {
public:
    Gdiplus::Bitmap* Get(const fs::path& p) {
        if (p.empty()) return nullptr;
        std::string key = p.string();
        auto it = cache_.find(key);
        if (it != cache_.end()) return it->second.get();
        if (cache_.size() > 64) cache_.clear();
        auto bmp = std::make_unique<Gdiplus::Bitmap>(p.wstring().c_str());
        if (!bmp || bmp->GetLastStatus() != Gdiplus::Ok) {
            cache_[key] = nullptr;
            return nullptr;
        }
        Gdiplus::Bitmap* raw = bmp.get();
        cache_[key] = std::move(bmp);
        return raw;
    }

    void Clear() { cache_.clear(); }

private:
    std::unordered_map<std::string, std::unique_ptr<Gdiplus::Bitmap>> cache_;
};

// Draw either a cached bitmap (center-cropped cover fit) OR procedural Leonida art clipped to rounded rect
inline void DrawMissionArtClipped(
    Gdiplus::Graphics& g,
    ImageCache& cache,
    RECT rc,
    float radius,
    const ResolvedArt& art,
    const std::string& location,
    const std::string& clock_str,
    bool small_thumb,
    const std::string& weather_str = "") {
    Gdiplus::GraphicsState st = g.Save();
    Gdiplus::GraphicsPath clip;
    AddRoundedRectPath(clip, Gdiplus::RectF((float)rc.left, (float)rc.top,
                                            (float)(rc.right - rc.left),
                                            (float)(rc.bottom - rc.top)), radius);
    g.SetClip(&clip, Gdiplus::CombineModeIntersect);

    Gdiplus::Bitmap* bmp = cache.Get(art.path);
    if (bmp && bmp->GetWidth() > 0 && bmp->GetHeight() > 0) {
        float dstW = (float)(rc.right - rc.left);
        float dstH = (float)(rc.bottom - rc.top);
        float srcW = (float)bmp->GetWidth();
        float srcH = (float)bmp->GetHeight();
        float scale = std::max(dstW / srcW, dstH / srcH);
        float drawW = srcW * scale;
        float drawH = srcH * scale;
        float dx = (float)rc.left + (dstW - drawW) * 0.5f;
        float dy = (float)rc.top + (dstH - drawH) * 0.5f;
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.DrawImage(bmp, Gdiplus::RectF(dx, dy, drawW, drawH));
    } else {
        PaintProceduralMissionArt(g, rc, location, clock_str, small_thumb, weather_str);
    }

    g.Restore(st);
}

// Draw a cached bitmap with aspect-ratio-preserving CONTAIN fit (for full-view expanded Lightbox!)
inline bool DrawImageContained(Gdiplus::Graphics& g, ImageCache& cache, RECT rc, float radius, const fs::path& p) {
    Gdiplus::Bitmap* bmp = cache.Get(p);
    if (!bmp || bmp->GetWidth() == 0 || bmp->GetHeight() == 0) return false;
    Gdiplus::GraphicsState st = g.Save();
    Gdiplus::GraphicsPath clip;
    AddRoundedRectPath(clip, Gdiplus::RectF((float)rc.left, (float)rc.top,
                                            (float)(rc.right - rc.left),
                                            (float)(rc.bottom - rc.top)), radius);
    g.SetClip(&clip, Gdiplus::CombineModeIntersect);
    float dstW = (float)(rc.right - rc.left);
    float dstH = (float)(rc.bottom - rc.top);
    float srcW = (float)bmp->GetWidth();
    float srcH = (float)bmp->GetHeight();
    float scale = std::min(dstW / srcW, dstH / srcH);
    float drawW = srcW * scale;
    float drawH = srcH * scale;
    float dx = (float)rc.left + (dstW - drawW) * 0.5f;
    float dy = (float)rc.top + (dstH - drawH) * 0.5f;
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.DrawImage(bmp, Gdiplus::RectF(dx, dy, drawW, drawH));
    g.Restore(st);
    return true;
}

// Draw procedural Leonida Region + Time + Weather backdrop clipped cleanly to a rounded rect
inline void DrawLeonidaBackdropClipped(
    Gdiplus::Graphics& g, RECT rc, float radius,
    const std::string& location, const std::string& clock_str,
    const std::string& weather_str, bool small_thumb = false) {
    Gdiplus::GraphicsState st = g.Save();
    Gdiplus::GraphicsPath clip;
    AddRoundedRectPath(clip, Gdiplus::RectF((float)rc.left, (float)rc.top,
                                            (float)(rc.right - rc.left),
                                            (float)(rc.bottom - rc.top)), radius);
    g.SetClip(&clip, Gdiplus::CombineModeIntersect);
    PaintProceduralMissionArt(g, rc, location, clock_str, small_thumb, weather_str);
    g.Restore(st);
}

}  // namespace mission_art
