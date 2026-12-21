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

// 3-Tier Mission Artwork Resolver:
//   1. Per-save captured thumbnail (`<archive_dir>/thumb.jpg` or `thumb.png`)
//   2. Mission-matched image in `<mission_art_dir>/` by progress ID (`0x184C8E00.jpg`),
//      mission slug (`down_to_earth.jpg`), or region slug (`leonida_keys.jpg`)
//   3. Empty path -> caller renders bespoke GDI+ Leonida region & time-of-day art backdrop
struct ResolvedArt {
    fs::path path;
    std::string source_label = "Leonida Region Backdrop";
};

inline ResolvedArt ResolveArtwork(
    const fs::path& thumbnails_dir,
    const std::string& record_id,
    const fs::path& mission_art_dir,
    const std::string& mission_title,
    const std::string& progress_flags_hex,
    const std::string& in_game_location) {
    std::error_code ec;
    const char* exts[] = {".jpg", ".jpeg", ".png", ".webp", ".bmp"};

    // Tier 1: Per-save live captured thumbnail (<thumbnails_dir>/<record_id>.jpg)
    if (!thumbnails_dir.empty() && !record_id.empty()) {
        for (const char* ext : exts) {
            fs::path p = thumbnails_dir / (record_id + ext);
            if (fs::is_regular_file(p, ec)) {
                return {p, "Captured In-Game Frame"};
            }
        }
    }

    // Tier 2: Mission-matched artwork folder
    if (!mission_art_dir.empty() && fs::is_directory(mission_art_dir, ec)) {
        std::vector<std::pair<std::string, std::string>> candidates;
        if (!progress_flags_hex.empty() && progress_flags_hex != "0x00000000") {
            candidates.push_back({progress_flags_hex, "Mission Art (ID)"});
            std::string lower_pf = progress_flags_hex;
            for (auto& c : lower_pf) c = (char)std::tolower((unsigned char)c);
            candidates.push_back({lower_pf, "Mission Art (ID)"});
        }
        std::string mslug = Slugify(mission_title);
        if (!mslug.empty()) {
            candidates.push_back({mslug, "Mission Art"});
        }
        std::string rslug = Slugify(ExtractRegionName(in_game_location));
        if (!rslug.empty()) {
            candidates.push_back({rslug, "Region Art"});
        }
        for (const auto& [stem, label] : candidates) {
            for (const char* ext : exts) {
                fs::path p = mission_art_dir / (stem + ext);
                if (fs::is_regular_file(p, ec)) {
                    return {p, label};
                }
            }
        }
    }

    return {fs::path(), "Leonida Region Backdrop"};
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

// Safely captures a 480x270 JPEG thumbnail of the active game window (ONLY if the foreground
// window belongs to the current game process and is NOT our own overlay window!).
inline bool CaptureGameThumbnail(HWND overlay_hwnd, const fs::path& dst_jpg,
                                 const fs::path& mission_cache_jpg = fs::path()) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == overlay_hwnd) return false;
    DWORD fg_pid = 0;
    GetWindowThreadProcessId(fg, &fg_pid);
    if (fg_pid != GetCurrentProcessId()) return false;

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
                // Quick sanity check: skip completely solid-black frames (e.g., loading screens)
                Gdiplus::Color c1, c2, c3;
                full->GetPixel(sw / 4, sh / 4, &c1);
                full->GetPixel(sw / 2, sh / 2, &c2);
                full->GetPixel((sw * 3) / 4, (sh * 3) / 4, &c3);
                int luma = (int)c1.GetR() + c1.GetG() + c1.GetB() +
                           c2.GetR() + c2.GetG() + c2.GetB() +
                           c3.GetR() + c3.GetG() + c3.GetB();
                if (luma > 24) {
                    const int tw = 480, th = 270;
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
                        saved = true;
                        if (!mission_cache_jpg.empty() && !fs::exists(mission_cache_jpg, ec)) {
                            fs::create_directories(mission_cache_jpg.parent_path(), ec);
                            fs::copy_file(dst_jpg, mission_cache_jpg, fs::copy_options::skip_existing, ec);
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

// Renders a curated, matte, atmospheric Leonida region backdrop tailored to Region + In-Game Clock
inline void PaintProceduralMissionArt(Gdiplus::Graphics& g, RECT rc,
                                      const std::string& location,
                                      const std::string& clock_str,
                                      bool small_thumb) {
    std::string region = ExtractRegionName(location);
    int hour = ParseClockHour(clock_str);
    bool is_night = (hour < 6 || hour >= 20);
    bool is_sunset = (hour >= 17 && hour < 20) || (hour >= 6 && hour < 8);

    Gdiplus::Color top_col(255, 22, 34, 52);
    Gdiplus::Color bot_col(255, 16, 20, 28);
    Gdiplus::Color glow_col(75, 56, 189, 248);

    if (region == "Leonida Keys") {
        if (is_sunset) {
            top_col = Gdiplus::Color(255, 58, 36, 56);
            bot_col = Gdiplus::Color(255, 18, 38, 48);
            glow_col = Gdiplus::Color(95, 249, 115, 130);
        } else if (is_night) {
            top_col = Gdiplus::Color(255, 13, 28, 44);
            bot_col = Gdiplus::Color(255, 11, 18, 28);
            glow_col = Gdiplus::Color(70, 20, 184, 166);
        } else {
            top_col = Gdiplus::Color(255, 18, 56, 72);
            bot_col = Gdiplus::Color(255, 16, 26, 36);
            glow_col = Gdiplus::Color(80, 45, 212, 191);
        }
    } else if (region == "Vice City") {
        if (is_night) {
            top_col = Gdiplus::Color(255, 32, 22, 54);
            bot_col = Gdiplus::Color(255, 15, 20, 34);
            glow_col = Gdiplus::Color(95, 236, 72, 153);
        } else {
            top_col = Gdiplus::Color(255, 48, 30, 62);
            bot_col = Gdiplus::Color(255, 18, 28, 46);
            glow_col = Gdiplus::Color(85, 56, 189, 248);
        }
    } else if (region == "Port Gellhorn") {
        top_col = Gdiplus::Color(255, 52, 38, 28);
        bot_col = Gdiplus::Color(255, 20, 22, 28);
        glow_col = Gdiplus::Color(80, 245, 158, 11);
    } else if (region == "North Leonida" || region == "West Leonida") {
        top_col = Gdiplus::Color(255, 22, 44, 38);
        bot_col = Gdiplus::Color(255, 15, 20, 26);
        glow_col = Gdiplus::Color(70, 34, 197, 94);
    }

    Gdiplus::RectF rf((float)rc.left, (float)rc.top,
                      (float)(rc.right - rc.left), (float)(rc.bottom - rc.top));
    Gdiplus::LinearGradientBrush bg(
        Gdiplus::PointF(rf.X, rf.Y),
        Gdiplus::PointF(rf.X + rf.Width * 0.6f, rf.Y + rf.Height),
        top_col, bot_col);
    g.FillRectangle(&bg, rf);

    // Subtle atmospheric sun/horizon glow
    Gdiplus::GraphicsPath glowPath;
    float gx = rf.X + rf.Width * 0.72f;
    float gy = rf.Y + rf.Height * 0.32f;
    float gr = rf.Height * 0.85f;
    glowPath.AddEllipse(gx - gr, gy - gr, gr * 2.0f, gr * 2.0f);
    Gdiplus::PathGradientBrush pgb(&glowPath);
    pgb.SetCenterColor(glow_col);
    Gdiplus::Color trans(0, glow_col.GetR(), glow_col.GetG(), glow_col.GetB());
    INT cnt = 1;
    pgb.SetSurroundColors(&trans, &cnt);
    g.FillPath(&pgb, &glowPath);

    // Subtle horizon skyline / coastal hills silhouette
    Gdiplus::SolidBrush sil(Gdiplus::Color(115, 10, 12, 18));
    float baseY = rf.Y + rf.Height;
    float horY = rf.Y + rf.Height * (small_thumb ? 0.68f : 0.64f);
    if (region == "Vice City") {
        // Clean minimal skyline blocks
        float bw = rf.Width / 14.0f;
        const float hs[] = {0.14f, 0.24f, 0.18f, 0.34f, 0.22f, 0.40f, 0.28f, 0.16f, 0.30f, 0.20f, 0.14f, 0.26f, 0.18f, 0.12f};
        for (int i = 0; i < 14; ++i) {
            float bh = rf.Height * hs[i];
            g.FillRectangle(&sil, rf.X + i * bw, baseY - bh, bw - 2.0f, bh);
        }
    } else {
        // Smooth coastal wave / key silhouette
        Gdiplus::GraphicsPath hill;
        hill.AddLine(rf.X, baseY, rf.X, horY + 10.0f);
        hill.AddBezier(
            rf.X, horY + 10.0f,
            rf.X + rf.Width * 0.28f, horY - 14.0f,
            rf.X + rf.Width * 0.64f, horY + 18.0f,
            rf.X + rf.Width, horY - 6.0f);
        hill.AddLine(rf.X + rf.Width, horY - 6.0f, rf.X + rf.Width, baseY);
        hill.CloseFigure();
        g.FillPath(&sil, &hill);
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

// Draw either a cached bitmap (center-cropped 16:9 cover fit) OR procedural Leonida art clipped to rounded rect
inline void DrawMissionArtClipped(
    Gdiplus::Graphics& g,
    ImageCache& cache,
    RECT rc,
    float radius,
    const ResolvedArt& art,
    const std::string& location,
    const std::string& clock_str,
    bool small_thumb) {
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
        PaintProceduralMissionArt(g, rc, location, clock_str, small_thumb);
    }

    g.Restore(st);
}

}  // namespace mission_art
