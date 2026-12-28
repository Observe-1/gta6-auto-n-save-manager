#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "mission_art.h"
#include "save_manager.h"

namespace ui_overlay {

// v4.0.0 Clean Matte Tactical Dark Palette (restrained, modern, high-contrast)
inline Gdiplus::Color C_BG()        { return Gdiplus::Color(255, 17, 19, 24); }      // #111318
inline Gdiplus::Color C_HEADER()    { return Gdiplus::Color(255, 21, 24, 31); }      // #15181F
inline Gdiplus::Color C_CARD()      { return Gdiplus::Color(255, 24, 27, 34); }      // #181B22
inline Gdiplus::Color C_CARD_SUB()  { return Gdiplus::Color(255, 29, 33, 42); }      // #1D212A
inline Gdiplus::Color C_CARD_HOV()  { return Gdiplus::Color(255, 34, 39, 50); }      // #222732
inline Gdiplus::Color C_CARD_SEL()  { return Gdiplus::Color(255, 30, 38, 52); }      // #1E2634
inline Gdiplus::Color C_HAIRLINE()  { return Gdiplus::Color(255, 42, 47, 58); }      // #2A2F3A
inline Gdiplus::Color C_ACCENT()    { return Gdiplus::Color(255, 56, 189, 248); }    // #38BDF8
inline Gdiplus::Color C_ACCENT_BG() { return Gdiplus::Color(36,  56, 189, 248); }
inline Gdiplus::Color C_GREEN()     { return Gdiplus::Color(255, 34, 197, 94); }     // #22C55E
inline Gdiplus::Color C_GREEN_BTN() { return Gdiplus::Color(255, 22, 163, 74); }     // #16A34A
inline Gdiplus::Color C_GREEN_HOV() { return Gdiplus::Color(255, 28, 184, 86); }
inline Gdiplus::Color C_AMBER()     { return Gdiplus::Color(255, 245, 158, 11); }    // #F59E0B
inline Gdiplus::Color C_RED()       { return Gdiplus::Color(255, 239, 68, 68); }     // #EF4444
inline Gdiplus::Color C_RED_HOV()   { return Gdiplus::Color(255, 153, 27, 27); }

constexpr COLORREF T_PRIMARY   = RGB(244, 246, 250);
constexpr COLORREF T_SECONDARY = RGB(196, 204, 218);
constexpr COLORREF T_MUTED     = RGB(132, 142, 160);
constexpr COLORREF T_ACCENT    = RGB(56, 189, 248);
constexpr COLORREF T_GREEN     = RGB(74, 222, 128);
constexpr COLORREF T_AMBER     = RGB(251, 191, 36);
constexpr COLORREF T_RED       = RGB(248, 113, 113);
constexpr COLORREF T_VIOLET    = RGB(216, 180, 254);

struct OriginBadge {
    const char* short_label;
    const char* long_label;
    const char* meta_label;
    Gdiplus::Color fill;
    Gdiplus::Color fill_solid;
    Gdiplus::Color border;
    Gdiplus::Color dot;
    COLORREF text;
};

inline OriginBadge GetOriginBadge(savemgr::SaveOrigin o) {
    switch (o) {
        case savemgr::SaveOrigin::ModAutosave:
            return {"MOD AUTO", "MOD AUTOSAVE", "Mod Autosave (Silent Background)",
                    Gdiplus::Color(46, 34, 197, 94), Gdiplus::Color(215, 16, 46, 28),
                    Gdiplus::Color(165, 34, 197, 94), C_GREEN(), T_GREEN};
        case savemgr::SaveOrigin::GtaAutosave:
            return {"GTA AUTO", "GTA AUTOSAVE", "GTA 6 Built-in Autosave",
                    Gdiplus::Color(48, 245, 158, 11), Gdiplus::Color(215, 48, 34, 10),
                    Gdiplus::Color(165, 245, 158, 11), C_AMBER(), T_AMBER};
        case savemgr::SaveOrigin::PreSwap:
            return {"PRE-SWAP", "PRE-SWAP BACKUP", "Automatic Pre-Swap Backup",
                    Gdiplus::Color(48, 168, 85, 247), Gdiplus::Color(215, 38, 22, 54),
                    Gdiplus::Color(165, 168, 85, 247), Gdiplus::Color(255, 192, 132, 252), T_VIOLET};
        default:
            return {"MANUAL", "MANUAL SAVE", "Manual Save / Snapshot",
                    Gdiplus::Color(42, 56, 189, 248), Gdiplus::Color(215, 14, 36, 52),
                    Gdiplus::Color(155, 56, 189, 248), C_ACCENT(), T_ACCENT};
    }
}

enum class Tab { Saves = 0, Autosave, History, Settings };
enum class ExpandedArt { None = 0, MissionArt, LiveCapture, LocationBackdrop };

struct HitButton {
    RECT rc{};
    std::string id;
    std::string tooltip;
};

// Format "2026-12-20 14:11:41" -> friendly "Dec 20, 14:11"
inline std::string FriendlyDate(const std::string& iso) {
    if (iso.size() < 16) return iso.empty() ? "Recent" : iso;
    static const char* kMonths[] = {
        "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"
    };
    int mo = std::atoi(iso.substr(5, 2).c_str());
    int dy = std::atoi(iso.substr(8, 2).c_str());
    std::string hm = iso.substr(11, 5);
    if (mo >= 1 && mo <= 12 && dy >= 1 && dy <= 31) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%s %d, %s", kMonths[mo - 1], dy, hm.c_str());
        return buf;
    }
    return iso.substr(0, 16);
}

inline std::string ShortPlaytime(int64_t secs) {
    if (secs <= 0) return "—";
    int64_t h = secs / 3600;
    int64_t m = (secs % 3600) / 60;
    char buf[32];
    if (h > 0) std::snprintf(buf, sizeof(buf), "%lldh %02lldm", (long long)h, (long long)m);
    else std::snprintf(buf, sizeof(buf), "%lldm", (long long)std::max<int64_t>(1, m));
    return buf;
}

class NativeOverlayUI {
public:
    NativeOverlayUI(savemgr::SaveManager& mgr, HINSTANCE hInst)
        : mgr_(mgr), hInst_(hInst) {}

    ~NativeOverlayUI() { Stop(); }

    void RunMessageLoop(std::atomic<bool>& keep_running) {
        mission_art::GdiplusSession gdip;

        HMODULE hXinput = LoadLibraryW(L"xinput1_4.dll");
        if (!hXinput) hXinput = LoadLibraryW(L"xinput9_1_0.dll");
        using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
        auto pXInputGetState = hXinput ? (XInputGetStateFn)GetProcAddress(hXinput, "XInputGetState") : nullptr;

        LoadAppIconBitmap();
        RegisterClasses();
        CreateMainWindow();
        CreateToastWindow();
        mgr_.SetOverlayHwnd(hwnd_);

        SetTimer(hwnd_, 1, 250, nullptr);
        SetTimer(hwnd_, 2, 1000, nullptr);

        bool prev_toggle = false;
        bool prev_auto = false;
        bool prev_combo = false;

        MSG msg;
        while (keep_running.load()) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    keep_running.store(false);
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (!keep_running.load()) break;

            int toggle_vk = mgr_.GetToggleHotkeyVk();
            int auto_vk = mgr_.GetAutosaveHotkeyVk();
            bool tk = (toggle_vk > 0) && ((GetAsyncKeyState(toggle_vk) & 0x8000) != 0);
            bool ak = (auto_vk > 0) && ((GetAsyncKeyState(auto_vk) & 0x8000) != 0);
            bool combo = false;
            if (pXInputGetState) {
                for (DWORD i = 0; i < 4; ++i) {
                    XINPUT_STATE st{};
                    if (pXInputGetState(i, &st) == ERROR_SUCCESS) {
                        WORD b = st.Gamepad.wButtons;
                        if ((b & XINPUT_GAMEPAD_LEFT_SHOULDER) && (b & XINPUT_GAMEPAD_DPAD_DOWN)) {
                            combo = true;
                            break;
                        }
                    }
                }
            }

            if ((tk && !prev_toggle) || (combo && !prev_combo)) ToggleVisible();
            if (ak && !prev_auto) {
                auto s = mgr_.GetSettings();
                mgr_.SetAutosaveEnabled(!s.autosave_enabled);
                ShowToast(s.autosave_enabled ? "Silent Autosave paused" : "Silent Autosave enabled",
                          savemgr::ToastLevel::Info);
                if (visible_) InvalidateRect(hwnd_, nullptr, FALSE);
            }
            prev_toggle = tk;
            prev_auto = ak;
            prev_combo = combo;

            savemgr::ToastMessage toast;
            if (mgr_.GetLastToast(toast)) ShowToast(toast.text, toast.level);

            Sleep(25);
        }

        mgr_.SetOverlayHwnd(nullptr);
        img_cache_.Clear();
        app_icon_bmp_.reset();
        if (hwnd_) { DestroyWindow(hwnd_); hwnd_ = nullptr; }
        if (toast_hwnd_) { DestroyWindow(toast_hwnd_); toast_hwnd_ = nullptr; }
        if (hXinput) FreeLibrary(hXinput);
    }

    void Stop() {
        if (hwnd_) PostMessageW(hwnd_, WM_QUIT, 0, 0);
    }

    void ToggleVisible() {
        if (!hwnd_) return;
        visible_ = !visible_;
        if (visible_) {
            RefreshData();
            RECT work{};
            if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
                work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
            }
            int sw = work.right - work.left;
            int sh = work.bottom - work.top;
            int w = std::min(1340, std::max(980, sw - 48));
            int h = std::min(840, std::max(680, sh - 48));
            SetWindowPos(hwnd_, HWND_TOPMOST, work.left + (sw - w) / 2, work.top + (sh - h) / 2, w, h, SWP_SHOWWINDOW);
            HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, 20, 20);
            SetWindowRgn(hwnd_, rgn, TRUE);
            SetForegroundWindow(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else {
            expanded_art_ = ExpandedArt::None;
            ShowWindow(hwnd_, SW_HIDE);
        }
    }

    void ShowToast(const std::string& text, savemgr::ToastLevel level = savemgr::ToastLevel::Info) {
        if (!toast_hwnd_) return;
        if (!savemgr::ShouldShowToast(level, mgr_.GetToastLevel())) return;
        toast_text_ = text;
        toast_level_ = level;
        toast_ticks_left_ = 4;
        int sw = GetSystemMetrics(SM_CXSCREEN);
        const int tw = 450, th = 44;
        SetWindowPos(toast_hwnd_, HWND_TOPMOST, sw - tw - 24, 24, tw, th,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        HRGN rgn = CreateRoundRectRgn(0, 0, tw + 1, th + 1, 14, 14);
        SetWindowRgn(toast_hwnd_, rgn, TRUE);
        InvalidateRect(toast_hwnd_, nullptr, FALSE);
    }

private:
    savemgr::SaveManager& mgr_;
    HINSTANCE hInst_;
    HWND hwnd_ = nullptr;
    HWND toast_hwnd_ = nullptr;
    bool visible_ = false;
    Tab tab_ = Tab::Saves;
    std::string filter_ = "All";  // All | Favorites | Manual | GtaAuto | ModAuto
    bool show_metadata_ = false;
    ExpandedArt expanded_art_ = ExpandedArt::None;
    bool history_show_deleted_ = false;

    std::vector<savemgr::SaveRecord> records_;
    std::vector<savemgr::SaveRecord> bin_records_;
    std::vector<savemgr::LiveSlotSummary> live_slots_;
    std::string selected_id_;
    std::string compare_id_;
    uint64_t last_seen_revision_ = 0;
    int scroll_offset_ = 0;
    std::string status_banner_;
    std::string hovered_btn_;
    std::string active_tooltip_;
    std::vector<HitButton> buttons_;

    std::string toast_text_;
    savemgr::ToastLevel toast_level_ = savemgr::ToastLevel::Info;
    int toast_ticks_left_ = 0;

    mission_art::ImageCache img_cache_;
    std::unique_ptr<Gdiplus::Bitmap> app_icon_bmp_;

    HFONT f_hero_  = nullptr;
    HFONT f_title_ = nullptr;
    HFONT f_head_  = nullptr;
    HFONT f_bold_  = nullptr;
    HFONT f_body_  = nullptr;
    HFONT f_small_ = nullptr;
    HFONT f_badge_ = nullptr;
    HFONT f_stat_  = nullptr;

    void LoadAppIconBitmap() {
        HICON hIcon = (HICON)LoadImageW(hInst_, MAKEINTRESOURCEW(101), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
        if (hIcon) {
            app_icon_bmp_.reset(Gdiplus::Bitmap::FromHICON(hIcon));
            DestroyIcon(hIcon);
        }
    }

    void EnsureFonts() {
        if (f_body_) return;
        f_hero_  = CreateFontW(-23, 0, 0, 0, FW_BOLD,     0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_title_ = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_stat_  = CreateFontW(-18, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_head_  = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_bold_  = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_body_  = CreateFontW(-13, 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_small_ = CreateFontW(-11, 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_badge_ = CreateFontW(-10, 0, 0, 0, FW_BOLD,     0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }

    void RegisterClasses() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MainWndProc;
        wc.hInstance = hInst_;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hIcon = LoadIconW(hInst_, MAKEINTRESOURCEW(101));
        wc.lpszClassName = L"GTA6SaveMgrNativeOverlayV4";
        RegisterClassExW(&wc);

        WNDCLASSEXW tc{};
        tc.cbSize = sizeof(tc);
        tc.lpfnWndProc = ToastWndProc;
        tc.hInstance = hInst_;
        tc.lpszClassName = L"GTA6SaveMgrNativeToastV4";
        RegisterClassExW(&tc);
    }

    void CreateMainWindow() {
        EnsureFonts();
        hwnd_ = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_APPWINDOW,
            L"GTA6SaveMgrNativeOverlayV4",
            L"GTA 6 Save Manager v4.3.0",
            WS_POPUP,
            80, 60, 1340, 840,
            nullptr, nullptr, hInst_, this);
    }

    void CreateToastWindow() {
        toast_hwnd_ = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            L"GTA6SaveMgrNativeToastV4",
            L"",
            WS_POPUP,
            0, 0, 450, 44,
            nullptr, nullptr, hInst_, this);
    }

    void RefreshData() {
        records_ = mgr_.ListRecords(false);
        bin_records_ = mgr_.ListRecords(true);
        live_slots_ = mgr_.InspectLiveSlots();
        last_seen_revision_ = mgr_.LibraryRevision();
        bool sel_valid = false;
        for (const auto& r : records_) {
            if (r.id == selected_id_) { sel_valid = true; break; }
        }
        if (!sel_valid) {
            selected_id_ = records_.empty() ? "" : records_[0].id;
        }
    }

    std::vector<savemgr::SaveRecord> FilteredRecords() const {
        std::vector<savemgr::SaveRecord> out;
        for (const auto& r : records_) {
            auto orig = savemgr::ClassifySaveOrigin(r);
            if (filter_ == "Favorites" && !r.is_favorite) continue;
            if (filter_ == "Manual" && orig != savemgr::SaveOrigin::Manual && orig != savemgr::SaveOrigin::PreSwap) continue;
            if (filter_ == "GtaAuto" && orig != savemgr::SaveOrigin::GtaAutosave) continue;
            if (filter_ == "ModAuto" && orig != savemgr::SaveOrigin::ModAutosave) continue;
            out.push_back(r);
        }
        return out;
    }

    void DrawOriginTag(Gdiplus::Graphics& g, HDC hdc, RECT rc, savemgr::SaveOrigin orig,
                       bool long_label = false, bool solid_bg = false) {
        auto b = GetOriginBadge(orig);
        float radius = (float)(rc.bottom - rc.top) * 0.5f;
        mission_art::FillRoundedRect(g, rc, radius, solid_bg ? b.fill_solid : b.fill, b.border, 1.0f);
        float dot_sz = 6.0f;
        float dot_y = (float)rc.top + ((float)(rc.bottom - rc.top) - dot_sz) * 0.5f;
        Gdiplus::SolidBrush dotBr(b.dot);
        g.FillEllipse(&dotBr, (float)rc.left + 7.0f, dot_y, dot_sz, dot_sz);
        RECT txtRc{rc.left + 16, rc.top, rc.right - 5, rc.bottom};
        DrawTextUtf8(hdc, long_label ? b.long_label : b.short_label, txtRc, b.text, f_badge_,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void DrawTextUtf8(HDC hdc, const std::string& text, RECT rc, COLORREF col, HFONT font,
                      UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
        SetTextColor(hdc, col);
        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, font);
        std::wstring ws = savemgr::WideFromUtf8(text);
        DrawTextW(hdc, ws.c_str(), (int)ws.size(), &rc, fmt | DT_NOPREFIX);
    }

    void DrawPillBtn(Gdiplus::Graphics& g, HDC hdc, RECT rc, const std::string& id,
                     const std::string& label, const std::string& tip,
                     Gdiplus::Color bg, Gdiplus::Color bg_hov, COLORREF fg,
                     Gdiplus::Color border = Gdiplus::Color(0, 0, 0, 0),
                     float radius = 8.0f, HFONT font = nullptr) {
        bool hov = (hovered_btn_ == id);
        mission_art::FillRoundedRect(g, rc, radius, hov ? bg_hov : bg, border, 1.0f);
        DrawTextUtf8(hdc, label, rc, fg, font ? font : f_bold_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        buttons_.push_back({rc, id, tip});
    }

    // Modern pill toggle switch (ON = emerald right thumb, OFF = matte slate left thumb)
    void DrawToggleSwitch(Gdiplus::Graphics& g, RECT rc, bool is_on,
                          const std::string& id, const std::string& tip) {
        float h = (float)(rc.bottom - rc.top);
        Gdiplus::Color track = is_on ? C_GREEN_BTN() : Gdiplus::Color(255, 52, 58, 72);
        mission_art::FillRoundedRect(g, rc, h * 0.5f, track);
        float pad = 3.0f;
        float knob = h - pad * 2.0f;
        float kx = is_on ? ((float)rc.right - pad - knob) : ((float)rc.left + pad);
        Gdiplus::SolidBrush kb(Gdiplus::Color(255, 248, 250, 252));
        g.FillEllipse(&kb, kx, (float)rc.top + pad, knob, knob);
        buttons_.push_back({rc, id, tip});
    }

    mission_art::ResolvedArt ArtForRecord(const savemgr::SaveRecord& r, bool prefer_official = false) const {
        std::string mtitle = r.info.chapter_or_mission.empty() ? r.display_name : r.info.chapter_or_mission;
        // On-demand lazy extraction from local GTA 6 ttdb_ui.ttpf (cached to mission_art/official_<slug>.jpg)
        mgr_.EnsureOfficialMissionArt(mtitle);
        return mission_art::ResolveArtwork(
            mgr_.ThumbnailsDir(),
            r.id,
            mgr_.MissionArtDir(),
            mtitle,
            r.info.progress_flags_hex,
            r.info.in_game_location,
            prefer_official);
    }

    mission_art::SplitArt SplitArtForRecord(const savemgr::SaveRecord& r) const {
        std::string mtitle = r.info.chapter_or_mission.empty() ? r.display_name : r.info.chapter_or_mission;
        mgr_.EnsureOfficialMissionArt(mtitle);
        return mission_art::ResolveSplitArtwork(
            mgr_.ThumbnailsDir(),
            r.id,
            mgr_.MissionArtDir(),
            mtitle,
            r.info.progress_flags_hex);
    }

    static std::string ExtractCoordsOnly(const std::string& loc) {
        auto p = loc.find('(');
        auto q = loc.find(')');
        if (p != std::string::npos && q != std::string::npos && q > p + 1) {
            return loc.substr(p + 1, q - p - 1);
        }
        return "";
    }

    void PaintMain(HDC screenDc) {
        RECT cr{};
        GetClientRect(hwnd_, &cr);
        int W = cr.right, H = cr.bottom;
        HDC hdc = CreateCompatibleDC(screenDc);
        HBITMAP bmp = CreateCompatibleBitmap(screenDc, W, H);
        HGDIOBJ oldBmp = SelectObject(hdc, bmp);

        buttons_.clear();

        {
            Gdiplus::Graphics g(hdc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

            // Base matte canvas
            Gdiplus::SolidBrush bgBr(C_BG());
            g.FillRectangle(&bgBr, 0, 0, W, H);

            // ---- Clean 60px Top Navigation Bar ----
            Gdiplus::SolidBrush hdrBr(C_HEADER());
            g.FillRectangle(&hdrBr, 0, 0, W, 60);
            Gdiplus::Pen sepPen(C_HAIRLINE(), 1.0f);
            g.DrawLine(&sepPen, 0, 60, W, 60);

            // Brand + custom icon (left)
            int lx = 20;
            if (app_icon_bmp_) {
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.DrawImage(app_icon_bmp_.get(), Gdiplus::Rect(lx, 15, 30, 30));
                lx += 40;
            }
            DrawTextUtf8(hdc, "Save Manager", {lx, 12, lx + 140, 36}, T_PRIMARY, f_title_);
            DrawTextUtf8(hdc, "v4.3.0  •  " + mgr_.RunnerName(), {lx, 35, lx + 210, 52}, T_MUTED, f_small_);

            // 4 Clean Center Navigation Tabs with crisp underline indicator
            struct NavItem { Tab t; const char* id; const char* lbl; const char* tip; };
            NavItem navs[] = {
                {Tab::Saves,    "tab_saves", "Saves",    "Browse your saves, view mission details, and load or compare."},
                {Tab::Autosave, "tab_auto",  "Autosave", "Configure silent background autosaving without pausing GTA 6."},
                {Tab::History,  "tab_hist",  "History",  "View your story progression timeline and recover deleted saves."},
                {Tab::Settings, "tab_cfg",   "Settings", "Manage folders, hotkeys, integrity checks, and mission artwork."},
            };
            int tx = 290;
            for (const auto& n : navs) {
                bool active = (tab_ == n.t);
                bool hov = (hovered_btn_ == n.id);
                RECT tr{tx, 10, tx + 96, 52};
                if (hov && !active) {
                    mission_art::FillRoundedRect(g, {tr.left, tr.top + 4, tr.right, tr.bottom - 4}, 8.0f, C_CARD_HOV());
                }
                DrawTextUtf8(hdc, n.lbl, tr, active ? T_PRIMARY : (hov ? T_SECONDARY : T_MUTED),
                             active ? f_head_ : f_body_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (active) {
                    mission_art::FillRoundedRect(g, {tr.left + 16, 57, tr.right - 16, 60}, 1.5f, C_ACCENT());
                }
                buttons_.push_back({tr, n.id, n.tip});
                tx += 104;
            }

            // Right utility actions (clean, minimal: + Save Now, optional Undo, Close)
            int rx = W - 18;
            // Close X
            RECT closeRc{rx - 34, 14, rx, 46};
            DrawPillBtn(g, hdc, closeRc, "hide", "×", "Close overlay (" + mgr_.GetToggleHotkey() + " / Esc)",
                        C_HEADER(), C_CARD_HOV(), T_MUTED, Gdiplus::Color(0, 0, 0, 0), 8.0f, f_title_);
            rx -= 44;

            // + Save Now
            RECT snapRc{rx - 108, 14, rx, 46};
            DrawPillBtn(g, hdc, snapRc, "snapshot", "+ Save Now",
                        "Snapshot your current GTA 6 save immediately.",
                        C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 8.0f, f_bold_);
            rx -= 118;

            // Undo (only visible when an undo backup exists)
            if (mgr_.HasUndoAvailable()) {
                RECT undoRc{rx - 94, 14, rx, 46};
                DrawPillBtn(g, hdc, undoRc, "undo_load", "Undo Load",
                            "Restore your previous live save from before your last Load.",
                            Gdiplus::Color(48, 245, 158, 11), Gdiplus::Color(76, 245, 158, 11),
                            T_AMBER, Gdiplus::Color(90, 245, 158, 11), 8.0f, f_bold_);
                rx -= 104;
            }

            // Quiet Autosave status dot pill in header
            auto st = mgr_.GetSettings();
            std::string auto_hk = mgr_.GetAutosaveHotkey();
            bool auto_unbound = savemgr::IsUnboundHotkey(auto_hk);
            RECT autoPill{rx - 104, 17, rx, 43};
            mission_art::FillRoundedRect(g, autoPill, 13.0f,
                                         st.autosave_enabled ? Gdiplus::Color(28, 34, 197, 94) : C_CARD_SUB());
            Gdiplus::SolidBrush dotBr(st.autosave_enabled ? C_GREEN() : Gdiplus::Color(255, 100, 110, 128));
            g.FillEllipse(&dotBr, (float)autoPill.left + 11.0f, (float)autoPill.top + 9.0f, 8.0f, 8.0f);
            DrawTextUtf8(hdc, st.autosave_enabled ? "Auto ON" : "Auto OFF",
                         {autoPill.left + 24, autoPill.top, autoPill.right - 8, autoPill.bottom},
                         st.autosave_enabled ? T_GREEN : T_MUTED, f_small_, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            buttons_.push_back({autoPill, "toggle_auto",
                                auto_unbound ? "Quick-toggle silent background autosaving."
                                             : ("Quick-toggle silent background autosaving (" + auto_hk + ").")});

            // ---- Main Workspace ----
            RECT content{20, 76, W - 20, H - 38};
            if (tab_ == Tab::Saves) PaintSaves(g, hdc, content);
            else if (tab_ == Tab::Autosave) PaintAutosave(g, hdc, content);
            else if (tab_ == Tab::History) PaintHistory(g, hdc, content);
            else PaintSettings(g, hdc, content);

            // ---- Quiet Bottom Bar ----
            Gdiplus::SolidBrush botBr(C_HEADER());
            g.FillRectangle(&botBr, 0, H - 30, W, 30);
            g.DrawLine(&sepPen, 0, H - 30, W, H - 30);
            std::string foot = !active_tooltip_.empty() ? active_tooltip_
                               : (!status_banner_.empty() ? status_banner_
                                  : (mgr_.GetToggleHotkey() + " or LB + Down to toggle  •  " +
                                     (auto_unbound ? "Autosave hotkey unbound"
                                                   : (auto_hk + " toggles Silent Autosave"))));
            DrawTextUtf8(hdc, foot, {20, H - 28, W - 20, H - 2},
                         !active_tooltip_.empty() ? T_ACCENT : T_MUTED, f_small_);

            // ---- Click-to-Expand Artwork Lightbox Modal (renders on top; blocks background clicks) ----
            if (expanded_art_ != ExpandedArt::None) {
                PaintLightbox(g, hdc, W, H);
            }

            // Crisp outer 1px rounded frame
            Gdiplus::GraphicsPath frame;
            mission_art::AddRoundedRectPath(frame, Gdiplus::RectF(0.5f, 0.5f, (float)W - 1.0f, (float)H - 1.0f), 10.0f);
            g.DrawPath(&sepPen, &frame);
        }

        BitBlt(screenDc, 0, 0, W, H, hdc, 0, 0, SRCCOPY);
        SelectObject(hdc, oldBmp);
        DeleteObject(bmp);
        DeleteDC(hdc);
    }

    // ==================== TAB 1: SAVES ====================
    void PaintSaves(Gdiplus::Graphics& g, HDC hdc, RECT area) {
        int leftW = (area.right - area.left) * 41 / 100;
        RECT left{area.left, area.top, area.left + leftW - 10, area.bottom};
        RECT right{area.left + leftW + 6, area.top, area.right, area.bottom};

        // Filter Pills Row (All | ★ Fav | Manual | GTA Auto | Mod Auto | ↻)
        struct Flt {
            const char* id;
            const char* lbl;
            const char* tip;
            int w;
            bool has_dot;
            Gdiplus::Color dot_col;
            Gdiplus::Color act_bg;
            Gdiplus::Color act_bdr;
            COLORREF act_fg;
        };
        Flt flts[] = {
            {"All",       "All",      "Show all archived saves.", 42, false,
             C_ACCENT(), C_ACCENT_BG(), Gdiplus::Color(130, 56, 189, 248), T_ACCENT},
            {"Favorites", "★ Fav",    "Show only protected ★ Favorite saves.", 62, false,
             C_AMBER(), Gdiplus::Color(44, 245, 158, 11), Gdiplus::Color(150, 245, 158, 11), T_AMBER},
            {"Manual",    "Manual",   "Show only Manual saves & Pre-Swap backups.", 76, true,
             C_ACCENT(), Gdiplus::Color(42, 56, 189, 248), Gdiplus::Color(150, 56, 189, 248), T_ACCENT},
            {"GtaAuto",   "GTA Auto", "Show only GTA 6's built-in autosaves.", 88, true,
             C_AMBER(), Gdiplus::Color(46, 245, 158, 11), Gdiplus::Color(155, 245, 158, 11), T_AMBER},
            {"ModAuto",   "Mod Auto", "Show only silent autosaves created by Save Manager.", 90, true,
             C_GREEN(), Gdiplus::Color(44, 34, 197, 94), Gdiplus::Color(155, 34, 197, 94), T_GREEN},
        };
        int fx = left.left;
        for (const auto& f : flts) {
            bool act = (filter_ == f.id);
            std::string bid = std::string("flt_") + f.id;
            bool hov = (hovered_btn_ == bid);
            RECT frc{fx, left.top, fx + f.w, left.top + 30};
            mission_art::FillRoundedRect(g, frc, 15.0f,
                                         act ? f.act_bg : (hov ? C_CARD_HOV() : C_CARD()),
                                         act ? f.act_bdr : C_HAIRLINE(), 1.0f);
            if (f.has_dot) {
                Gdiplus::SolidBrush db(f.dot_col);
                g.FillEllipse(&db, (float)frc.left + 9.0f, (float)frc.top + 11.5f, 7.0f, 7.0f);
                DrawTextUtf8(hdc, f.lbl, {frc.left + 18, frc.top, frc.right - 5, frc.bottom},
                             act ? f.act_fg : T_SECONDARY, act ? f_badge_ : f_small_,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                DrawTextUtf8(hdc, f.lbl, frc, act ? f.act_fg : T_SECONDARY,
                             act ? f_badge_ : f_small_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            buttons_.push_back({frc, bid, f.tip});
            fx += f.w + 5;
        }
        DrawPillBtn(g, hdc, {left.right - 32, left.top, left.right, left.top + 30},
                    "sync_now", "↻", "Check live GTA 6 saves for new entries.",
                    C_CARD(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 15.0f, f_head_);

        // Visual Save Cards List
        auto items = FilteredRecords();
        int y = left.top + 42;
        int rowH = 78;
        int gap = 8;
        int visibleRows = std::max(1, (int)(left.bottom - y) / (rowH + gap));
        scroll_offset_ = std::clamp(scroll_offset_, 0, std::max(0, (int)items.size() - visibleRows));

        if (items.empty()) {
            mission_art::FillRoundedRect(g, {left.left, y, left.right, y + 96}, 10.0f, C_CARD(), C_HAIRLINE());
            DrawTextUtf8(hdc, "No saves here yet", {left.left + 18, y + 20, left.right - 18, y + 44}, T_PRIMARY, f_head_);
            DrawTextUtf8(hdc, "Click '+ Save Now' or save in-game and it will appear automatically.",
                         {left.left + 18, y + 46, left.right - 18, y + 72}, T_MUTED, f_small_);
        } else {
            int listRight = ((int)items.size() > visibleRows) ? (left.right - 10) : left.right;
            for (int i = scroll_offset_; i < (int)items.size() && y + rowH <= left.bottom; ++i) {
                const auto& r = items[(size_t)i];
                bool sel = (r.id == selected_id_);
                bool hov = (hovered_btn_ == ("sel_" + r.id));
                RECT card{left.left, y, listRight, y + rowH};

                mission_art::FillRoundedRect(
                    g, card, 10.0f,
                    sel ? C_CARD_SEL() : (hov ? C_CARD_HOV() : C_CARD()),
                    sel ? Gdiplus::Color(110, 56, 189, 248) : Gdiplus::Color(0, 0, 0, 0), 1.0f);

                // Subtle 3px left selection bar
                if (sel) {
                    mission_art::FillRoundedRect(g, {card.left + 1, card.top + 14, card.left + 4, card.bottom - 14},
                                                 1.5f, C_ACCENT());
                }

                // 114x62 rounded thumbnail — ALWAYS prefers In-Game Capture as primary list visual
                RECT thumbRc{card.left + 10, card.top + 8, card.left + 124, card.bottom - 8};
                auto art = ArtForRecord(r, false);
                mission_art::DrawMissionArtClipped(
                    g, img_cache_, thumbRc, 7.0f, art,
                    r.info.in_game_location,
                    r.info.in_game_clock.empty() ? r.info.wanted_status : r.info.in_game_clock,
                    true, r.info.in_game_weather);
                // Quiet region micro-badge inside bottom of thumb if using procedural backdrop
                if (art.path.empty()) {
                    std::string reg = mission_art::ExtractRegionName(r.info.in_game_location);
                    DrawTextUtf8(hdc, reg, {thumbRc.left + 6, thumbRc.bottom - 18, thumbRc.right - 4, thumbRc.bottom - 3},
                                 T_SECONDARY, f_small_);
                }

                // Card text (clean, human-readable — zero SARC0000 / SHA hex noise!)
                int tx = thumbRc.right + 12;
                auto orig = savemgr::ClassifySaveOrigin(r);
                std::string mtitle = (r.is_favorite ? "★ " : "") + r.display_name;
                DrawTextUtf8(hdc, mtitle, {tx, card.top + 9, card.right - 96, card.top + 30},
                             r.is_favorite ? T_AMBER : T_PRIMARY, f_head_);

                // Obvious color-coded origin badge (GTA AUTO / MOD AUTO / MANUAL / PRE-SWAP)
                RECT chipRc{card.right - 92, card.top + 10, card.right - 8, card.top + 30};
                DrawOriginTag(g, hdc, chipRc, orig, false, false);

                // Line 2: Completion • Money • Playtime
                char stats[128];
                std::snprintf(stats, sizeof(stats), "%.1f%%   •   %s   •   %s",
                              r.info.completion_pct,
                              r.info.has_money ? asav::FormatMoney(r.info.money).c_str() : "—",
                              r.info.has_playtime ? ShortPlaytime(r.info.playtime_seconds).c_str() : "—");
                DrawTextUtf8(hdc, stats, {tx, card.top + 32, card.right - 12, card.top + 51}, T_SECONDARY, f_small_);

                // Line 3: Friendly date + location
                std::string reg = mission_art::ExtractRegionName(r.info.in_game_location);
                DrawTextUtf8(hdc, FriendlyDate(r.archived_at) + "   •   " + reg,
                             {tx, card.top + 52, card.right - 12, card.top + 70}, T_MUTED, f_small_);

                buttons_.push_back({card, "sel_" + r.id, "Select \"" + r.display_name + "\" to inspect or load."});
                y += rowH + gap;
            }

            // Slim modern scrollbar indicator
            if ((int)items.size() > visibleRows) {
                int trackTop = left.top + 42, trackH = left.bottom - trackTop;
                mission_art::FillRoundedRect(g, {left.right - 4, trackTop, left.right, left.bottom}, 2.0f, C_CARD_SUB());
                int thumbH = std::max(32, trackH * visibleRows / (int)items.size());
                int maxOff = std::max(1, (int)items.size() - visibleRows);
                int thumbY = trackTop + (trackH - thumbH) * scroll_offset_ / maxOff;
                mission_art::FillRoundedRect(g, {left.right - 4, thumbY, left.right, thumbY + thumbH},
                                             2.0f, Gdiplus::Color(255, 92, 104, 124));
            }
        }

        // ---- Right Column: v4.1.0 Dual-Visual Inspector + Expanded Leonida Location Banner ----
        mission_art::FillRoundedRect(g, right, 12.0f, C_CARD(), C_HAIRLINE());

        savemgr::SaveRecord rec;
        if (!mgr_.GetRecordById(selected_id_, rec)) {
            DrawTextUtf8(hdc, "Select a save on the left", {right.left + 24, right.top + 36, right.right - 24, right.top + 64},
                         T_PRIMARY, f_title_);
            DrawTextUtf8(hdc, "Your mission art, in-game capture, stats, and Leonida atmosphere appear here.",
                         {right.left + 24, right.top + 68, right.right - 24, right.top + 94}, T_MUTED, f_body_);
            return;
        }

        int rx = right.left + 16;
        int rw = right.right - right.left - 32;
        bool verified = (rec.checksum_status == "Verified");
        auto recOrig = savemgr::ClassifySaveOrigin(rec);
        auto recBadge = GetOriginBadge(recOrig);
        std::string regName = mission_art::ExtractRegionName(rec.info.in_game_location);
        std::string clockRaw = rec.info.in_game_clock.empty() ? rec.info.wanted_status : rec.info.in_game_clock;
        auto split = SplitArtForRecord(rec);

        // 1. Clean Top Header Strip (Mission Title + Origin Pill + Protected Pill + Verified + Completion %)
        int hy = right.top + 12;
        DrawTextUtf8(hdc, rec.display_name, {rx, hy, rx + rw - 240, hy + 30}, T_PRIMARY, f_hero_);

        // Right side of header: Verified pill + Completion % + progress bar
        RECT verRc{rx + rw - 86, hy + 2, rx + rw, hy + 24};
        mission_art::FillRoundedRect(g, verRc, 11.0f, Gdiplus::Color(180, 17, 22, 30),
                                     verified ? Gdiplus::Color(135, 34, 197, 94) : Gdiplus::Color(150, 239, 68, 68));
        DrawTextUtf8(hdc, verified ? "✓ Verified" : "! Check", verRc,
                     verified ? T_GREEN : T_RED, f_badge_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        char pctTxt[24];
        std::snprintf(pctTxt, sizeof(pctTxt), "%.2f%%", rec.info.completion_pct);
        DrawTextUtf8(hdc, pctTxt, {rx + rw - 220, hy, rx + rw - 94, hy + 26},
                     T_PRIMARY, f_stat_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        RECT pbar{rx + rw - 220, hy + 34, rx + rw, hy + 40};
        mission_art::FillRoundedRect(g, pbar, 3.0f, C_CARD_SUB());
        int pw = (int)((pbar.right - pbar.left) * std::clamp(rec.info.completion_pct, 0.0, 100.0) / 100.0);
        if (pw > 3) mission_art::FillRoundedRect(g, {pbar.left, pbar.top, pbar.left + pw, pbar.bottom}, 3.0f, C_ACCENT());

        // Sub-row under mission title: Origin Tag + optional Protected badge + Friendly Date
        int pillX = rx;
        int origW = (recOrig == savemgr::SaveOrigin::PreSwap) ? 128 : 114;
        DrawOriginTag(g, hdc, {pillX, hy + 32, pillX + origW, hy + 53}, recOrig, true, false);
        pillX += origW + 8;
        if (rec.is_favorite) {
            RECT favPill{pillX, hy + 32, pillX + 92, hy + 53};
            mission_art::FillRoundedRect(g, favPill, 10.5f, Gdiplus::Color(46, 245, 158, 11),
                                         Gdiplus::Color(150, 245, 158, 11));
            DrawTextUtf8(hdc, "★ Protected", favPill, T_AMBER, f_badge_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            pillX += 100;
        }
        DrawTextUtf8(hdc, "Saved " + FriendlyDate(rec.archived_at),
                     {pillX + 2, hy + 32, rx + rw - 230, hy + 53}, T_MUTED, f_small_);

        // 2. Side-by-Side Dual Visual Artwork Cards (Mission Art + In-Game Capture — both clickable to expand!)
        int artY = hy + 62;
        int artH = 190;
        int cardW = (rw - 12) / 2;
        RECT missionRc{rx, artY, rx + cardW, artY + artH};
        RECT capRc{rx + cardW + 12, artY, rx + rw, artY + artH};

        auto draw_art_panel = [&](RECT rc, const fs::path& img_path, const char* tag_lbl,
                                  const std::string& caption_lbl, const char* empty_title,
                                  const char* empty_sub, const std::string& btn_id,
                                  const std::string& tip) {
            bool has_img = !img_path.empty() && img_cache_.Get(img_path) != nullptr;
            bool hov = (hovered_btn_ == btn_id);
            mission_art::FillRoundedRect(g, rc, 10.0f, C_CARD_SUB());
            if (has_img) {
                mission_art::ResolvedArt ra{img_path, caption_lbl, false, false, false};
                mission_art::DrawMissionArtClipped(g, img_cache_, rc, 10.0f, ra,
                                                   rec.info.in_game_location, clockRaw, false, rec.info.in_game_weather);
                // Bottom subtle scrim for clean micro-caption
                Gdiplus::GraphicsState gs = g.Save();
                Gdiplus::GraphicsPath clip;
                mission_art::AddRoundedRectPath(clip, Gdiplus::RectF((float)rc.left, (float)rc.top,
                                                                     (float)(rc.right - rc.left),
                                                                     (float)(rc.bottom - rc.top)), 10.0f);
                g.SetClip(&clip, Gdiplus::CombineModeIntersect);
                Gdiplus::LinearGradientBrush sc(
                    Gdiplus::PointF((float)rc.left, (float)rc.bottom - 52.0f),
                    Gdiplus::PointF((float)rc.left, (float)rc.bottom),
                    Gdiplus::Color(0, 14, 17, 22),
                    Gdiplus::Color(225, 14, 17, 22));
                g.FillRectangle(&sc, (float)rc.left, (float)rc.bottom - 52.0f,
                                (float)(rc.right - rc.left), 52.0f);
                g.Restore(gs);
                DrawTextUtf8(hdc, caption_lbl, {rc.left + 12, rc.bottom - 26, rc.right - 12, rc.bottom - 8},
                             T_SECONDARY, f_small_);
            } else {
                DrawTextUtf8(hdc, empty_title, {rc.left + 16, rc.top + 74, rc.right - 16, rc.top + 98},
                             T_SECONDARY, f_bold_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                DrawTextUtf8(hdc, empty_sub, {rc.left + 16, rc.top + 98, rc.right - 16, rc.top + 120},
                             T_MUTED, f_small_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            // Top-left category pill
            RECT tagRc{rc.left + 10, rc.top + 10, rc.left + 124, rc.top + 30};
            mission_art::FillRoundedRect(g, tagRc, 10.0f, Gdiplus::Color(200, 14, 17, 24),
                                         Gdiplus::Color(110, 148, 163, 184));
            DrawTextUtf8(hdc, tag_lbl, tagRc, T_PRIMARY, f_badge_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            // Top-right Expand chip (only when image exists)
            if (has_img) {
                RECT expRc{rc.right - 78, rc.top + 10, rc.right - 10, rc.top + 30};
                mission_art::FillRoundedRect(g, expRc, 10.0f,
                                             hov ? Gdiplus::Color(235, 22, 42, 62) : Gdiplus::Color(185, 14, 17, 24),
                                             hov ? C_ACCENT() : Gdiplus::Color(110, 148, 163, 184));
                DrawTextUtf8(hdc, "⤢ Expand", expRc, hov ? T_ACCENT : T_SECONDARY, f_badge_,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                buttons_.push_back({rc, btn_id, tip});
            }

            // Crisp border (accent highlight on hover)
            Gdiplus::GraphicsPath brd;
            mission_art::AddRoundedRectPath(brd, Gdiplus::RectF((float)rc.left + 0.5f, (float)rc.top + 0.5f,
                                                                (float)(rc.right - rc.left) - 1.0f,
                                                                (float)(rc.bottom - rc.top) - 1.0f), 10.0f);
            Gdiplus::Pen bp((has_img && hov) ? C_ACCENT() : C_HAIRLINE(), (has_img && hov) ? 1.6f : 1.0f);
            g.DrawPath(&bp, &brd);
        };

        draw_art_panel(missionRc, split.mission_art_path, "MISSION ART",
                       split.mission_art_source + "  •  " + rec.display_name,
                       "No official mission art",
                       "Use Save Metadata -> Set Mission Art...",
                       "expand_mission_art",
                       "Click to expand full-size Official Mission Artwork with caption.");

        draw_art_panel(capRc, split.live_capture_path, "IN-GAME CAPTURE",
                       "Captured live  •  " + FriendlyDate(rec.archived_at),
                       "No in-game capture for this save",
                       "Auto-captured when saving during live gameplay",
                       "expand_live_cap",
                       "Click to expand full-size In-Game Capture screenshot with caption.");

        // 3. Clean Action Row
        int ry = artY + artH + 14;

        DrawPillBtn(g, hdc, {rx, ry, rx + 128, ry + 36}, "load_sel", "Load Save",
                    "Loads this save into GTA 6 (automatically backs up your current live save first).",
                    C_GREEN_BTN(), C_GREEN_HOV(), T_PRIMARY, Gdiplus::Color(0, 0, 0, 0), 8.0f, f_bold_);

        DrawPillBtn(g, hdc, {rx + 136, ry, rx + 240, ry + 36}, "fav_sel",
                    rec.is_favorite ? "★ Favorited" : "☆ Favorite",
                    "Pin to top and lock against deletion or autosave rotation.",
                    rec.is_favorite ? Gdiplus::Color(44, 245, 158, 11) : C_CARD_SUB(), C_CARD_HOV(),
                    rec.is_favorite ? T_AMBER : T_SECONDARY, C_HAIRLINE(), 8.0f, f_bold_);

        DrawPillBtn(g, hdc, {rx + 248, ry, rx + 334, ry + 36}, "cmp_sel",
                    compare_id_ == rec.id ? "Comparing" : "Compare",
                    "Pin this save, then click another save to see the differences.",
                    compare_id_ == rec.id ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                    compare_id_ == rec.id ? T_ACCENT : T_SECONDARY, C_HAIRLINE(), 8.0f, f_body_);

        DrawPillBtn(g, hdc, {rx + 342, ry, rx + 412, ry + 36}, "del_sel", "Delete",
                    "Move to History -> Deleted Saves (recoverable anytime).",
                    C_CARD_SUB(), C_RED_HOV(), T_MUTED, C_HAIRLINE(), 8.0f, f_body_);

        // Right-aligned Progressive Disclosure Toggle ("Save Metadata ▾")
        DrawPillBtn(g, hdc, {rx + rw - 142, ry, rx + rw, ry + 36}, "toggle_meta",
                    show_metadata_ ? "Overview ▴" : "Save Metadata ▾",
                    "Show or hide technical metadata (SHA-256 hash, save slot, coordinates, file size).",
                    show_metadata_ ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                    show_metadata_ ? T_ACCENT : T_SECONDARY,
                    show_metadata_ ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_small_);

        ry += 48;

        // 4A vs 4B: Progressive Disclosure Content
        if (!show_metadata_) {
            // ---- Row A: 3 Clean Player Stat Cards (MONEY | PLAYTIME | GARAGE & OUTFITS) ----
            int gap3 = 10;
            int w3 = (rw - gap3 * 2) / 3;
            int kh = 72;
            auto draw_stat3 = [&](int x, int y0, int w_box, const char* label, const std::string& val,
                                  const std::string& sub, COLORREF val_col) {
                RECT tr{x, y0, x + w_box, y0 + kh};
                mission_art::FillRoundedRect(g, tr, 10.0f, C_CARD_SUB());
                DrawTextUtf8(hdc, label, {x + 14, y0 + 8, x + w_box - 12, y0 + 24}, T_MUTED, f_badge_);
                DrawTextUtf8(hdc, val, {x + 14, y0 + 24, x + w_box - 12, y0 + 50}, val_col, f_stat_);
                DrawTextUtf8(hdc, sub, {x + 14, y0 + 50, x + w_box - 12, y0 + 67}, T_MUTED, f_small_);
            };

            std::string moneySub = "Total balance";
            if (rec.info.money_pocket > 0 || rec.info.money_bank > 0) {
                moneySub = "Pocket " + asav::FormatMoney(rec.info.money_pocket) +
                           "  •  Bank " + asav::FormatMoney(rec.info.money_bank);
            }
            draw_stat3(rx, ry, w3, "MONEY",
                       rec.info.has_money ? asav::FormatMoney(rec.info.money) : "Unavailable",
                       moneySub, T_GREEN);

            std::string statusClean = rec.info.wanted_status.empty() ? "Free Roam" : rec.info.wanted_status;
            if (auto p = statusClean.find("| "); p != std::string::npos) statusClean = statusClean.substr(p + 2);
            if (auto p = statusClean.find(" | Clock"); p != std::string::npos) statusClean = statusClean.substr(0, p);
            draw_stat3(rx + w3 + gap3, ry, w3, "PLAYTIME",
                       rec.info.has_playtime ? ShortPlaytime(rec.info.playtime_seconds) : "Unavailable",
                       statusClean, T_PRIMARY);

            std::string vehCount = rec.info.garage_vehicles.empty()
                                       ? "No vehicles"
                                       : (std::to_string(rec.info.garage_vehicles.size()) + " Vehicles");
            std::string outfitSub = rec.info.outfit_loadout.empty() ? "Wardrobe synced" : rec.info.outfit_loadout;
            if (auto p = outfitSub.find(" ("); p != std::string::npos) outfitSub = outfitSub.substr(0, p);
            draw_stat3(rx + (w3 + gap3) * 2, ry, rw - (w3 + gap3) * 2, "GARAGE & OUTFITS",
                       vehCount, outfitSub, T_PRIMARY);

            ry += kh + 10;

            // ---- Row B: Compact Owned Vehicles Strip ----
            if (!rec.info.garage_vehicles.empty()) {
                std::string vehs;
                for (size_t i = 0; i < rec.info.garage_vehicles.size(); ++i) {
                    if (i) vehs += "  •  ";
                    vehs += rec.info.garage_vehicles[i];
                }
                RECT vrc{rx, ry, rx + rw, ry + 34};
                mission_art::FillRoundedRect(g, vrc, 8.0f, C_CARD_SUB());
                DrawTextUtf8(hdc, "Garage:  " + vehs, {vrc.left + 12, vrc.top, vrc.right - 12, vrc.bottom},
                             T_SECONDARY, f_small_);
                ry += 42;
            }

            // ---- Optional Inline Compare Diff Card ----
            savemgr::SaveRecord cmp;
            if (!compare_id_.empty() && compare_id_ != rec.id && mgr_.GetRecordById(compare_id_, cmp)) {
                RECT drc{rx, ry, rx + rw, ry + 48};
                mission_art::FillRoundedRect(g, drc, 9.0f, C_ACCENT_BG(), Gdiplus::Color(110, 56, 189, 248));
                DrawTextUtf8(hdc, "Comparing against \"" + cmp.display_name + "\" (" + FriendlyDate(cmp.archived_at) + ")",
                             {drc.left + 12, drc.top + 5, drc.right - 12, drc.top + 22}, T_ACCENT, f_small_);
                char dbuf[160];
                std::snprintf(dbuf, sizeof(dbuf), "Progress %+.2f%%    •    Money %s    •    Playtime %+lldm",
                              rec.info.completion_pct - cmp.info.completion_pct,
                              asav::FormatMoney(rec.info.money - cmp.info.money).c_str(),
                              (long long)((rec.info.playtime_seconds - cmp.info.playtime_seconds) / 60));
                DrawTextUtf8(hdc, dbuf, {drc.left + 12, drc.top + 23, drc.right - 12, drc.bottom - 5},
                             T_PRIMARY, f_bold_);
                ry += 56;
            }

            // ---- Row C: Expanded Bottom Location, In-Game Time & Weather Card with Leonida Region Backdrop ----
            int locBottom = right.bottom - 32;
            if (locBottom - ry >= 110) {
                RECT locRc{rx, ry, rx + rw, locBottom};
                bool locHov = (hovered_btn_ == "expand_location_art");
                mission_art::DrawLeonidaBackdropClipped(
                    g, locRc, 12.0f, rec.info.in_game_location, clockRaw, rec.info.in_game_weather, false);

                // Smooth left + bottom dark readability scrim (leaves right skyline & palm art vivid!)
                {
                    Gdiplus::GraphicsState gs = g.Save();
                    Gdiplus::GraphicsPath clip;
                    mission_art::AddRoundedRectPath(clip, Gdiplus::RectF((float)locRc.left, (float)locRc.top,
                                                                         (float)(locRc.right - locRc.left),
                                                                         (float)(locRc.bottom - locRc.top)), 12.0f);
                    g.SetClip(&clip, Gdiplus::CombineModeIntersect);
                    Gdiplus::LinearGradientBrush vScrim(
                        Gdiplus::PointF((float)locRc.left, (float)locRc.top + 24.0f),
                        Gdiplus::PointF((float)locRc.left, (float)locRc.bottom),
                        Gdiplus::Color(25, 12, 15, 22),
                        Gdiplus::Color(225, 12, 15, 22));
                    g.FillRectangle(&vScrim, (float)locRc.left, (float)locRc.top,
                                    (float)(locRc.right - locRc.left), (float)(locRc.bottom - locRc.top));
                    Gdiplus::LinearGradientBrush hScrim(
                        Gdiplus::PointF((float)locRc.left, (float)locRc.top),
                        Gdiplus::PointF((float)locRc.left + (float)(locRc.right - locRc.left) * 0.65f, (float)locRc.top),
                        Gdiplus::Color(125, 12, 15, 22),
                        Gdiplus::Color(0, 12, 15, 22));
                    g.FillRectangle(&hScrim, (float)locRc.left, (float)locRc.top,
                                    (float)(locRc.right - locRc.left) * 0.65f, (float)(locRc.bottom - locRc.top));
                    g.Restore(gs);
                }

                // Top-left pill & top-right Expand chip
                RECT ltag{locRc.left + 12, locRc.top + 12, locRc.left + 218, locRc.top + 32};
                mission_art::FillRoundedRect(g, ltag, 10.0f, Gdiplus::Color(195, 14, 17, 24),
                                             Gdiplus::Color(110, 148, 163, 184));
                DrawTextUtf8(hdc, "LOCATION  •  TIME  •  WEATHER", ltag, T_PRIMARY, f_badge_,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                RECT lexp{locRc.right - 78, locRc.top + 12, locRc.right - 12, locRc.top + 32};
                mission_art::FillRoundedRect(g, lexp, 10.0f,
                                             locHov ? Gdiplus::Color(235, 22, 42, 62) : Gdiplus::Color(185, 14, 17, 24),
                                             locHov ? C_ACCENT() : Gdiplus::Color(110, 148, 163, 184));
                DrawTextUtf8(hdc, "⤢ Expand", lexp, locHov ? T_ACCENT : T_SECONDARY, f_badge_,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                // 3-Column Location / In-Game Time / Weather Readout along bottom of Leonida backdrop
                int colW = (rw - 36) / 3;
                int infoY = locRc.bottom - 72;
                std::string coords = ExtractCoordsOnly(rec.info.in_game_location);
                std::string timeVal = rec.info.in_game_clock.empty() ? "—" : mission_art::FormatClock12h(rec.info.in_game_clock);
                std::string timeSub = mission_art::TimeOfDayPeriod(clockRaw);
                if (!rec.info.in_game_date.empty()) timeSub += "  •  " + rec.info.in_game_date;
                std::string weatherVal = rec.info.in_game_weather.empty() ? "Clear / Dynamic" : rec.info.in_game_weather;
                std::string weatherSub = rec.info.in_game_weather.empty()
                                             ? (mgr_.IsViseInstalled() ? "Captured live on next save" : "Leonida dynamic weather")
                                             : "Recorded live in-game";

                // Column 1: Location
                DrawTextUtf8(hdc, "LOCATION", {locRc.left + 16, infoY, locRc.left + 16 + colW, infoY + 16}, T_MUTED, f_badge_);
                DrawTextUtf8(hdc, regName, {locRc.left + 16, infoY + 16, locRc.left + 16 + colW, infoY + 42}, T_ACCENT, f_stat_);
                DrawTextUtf8(hdc, coords.empty() ? "State of Leonida" : ("Coords " + coords),
                             {locRc.left + 16, infoY + 43, locRc.left + 16 + colW, infoY + 60}, T_SECONDARY, f_small_);

                // Column 2: In-Game Time
                int c2x = locRc.left + 18 + colW;
                DrawTextUtf8(hdc, "IN-GAME TIME", {c2x, infoY, c2x + colW, infoY + 16}, T_MUTED, f_badge_);
                DrawTextUtf8(hdc, timeVal, {c2x, infoY + 16, c2x + colW, infoY + 42}, T_PRIMARY, f_stat_);
                DrawTextUtf8(hdc, timeSub, {c2x, infoY + 43, c2x + colW, infoY + 60}, T_SECONDARY, f_small_);

                // Column 3: Weather
                int c3x = locRc.left + 20 + colW * 2;
                DrawTextUtf8(hdc, "WEATHER", {c3x, infoY, locRc.right - 16, infoY + 16}, T_MUTED, f_badge_);
                DrawTextUtf8(hdc, weatherVal, {c3x, infoY + 16, locRc.right - 16, infoY + 42},
                             rec.info.in_game_weather.empty() ? T_SECONDARY : T_AMBER, f_stat_);
                DrawTextUtf8(hdc, weatherSub, {c3x, infoY + 43, locRc.right - 16, infoY + 60}, T_MUTED, f_small_);

                // Outer border
                Gdiplus::GraphicsPath brd;
                mission_art::AddRoundedRectPath(brd, Gdiplus::RectF((float)locRc.left + 0.5f, (float)locRc.top + 0.5f,
                                                                    (float)(locRc.right - locRc.left) - 1.0f,
                                                                    (float)(locRc.bottom - locRc.top) - 1.0f), 12.0f);
                Gdiplus::Pen bp(locHov ? C_ACCENT() : C_HAIRLINE(), locHov ? 1.6f : 1.0f);
                g.DrawPath(&bp, &brd);

                buttons_.push_back({locRc, "expand_location_art",
                                    "Click to expand full Leonida Region Backdrop with Location, Time & Weather details."});
            }

            // Quiet Live Status line at bottom of inspector
            if (!live_slots_.empty()) {
                const auto& ls = live_slots_[0];
                std::string lm = ls.info.chapter_or_mission.empty() ? "Active Save" : ls.info.chapter_or_mission;
                char lbuf[160];
                std::snprintf(lbuf, sizeof(lbuf), "Live in GTA 6: %s (%.1f%%)  •  %s",
                              lm.c_str(), ls.info.completion_pct,
                              ls.is_archived ? "Backed up" : "New save ready");
                DrawTextUtf8(hdc, lbuf, {rx, right.bottom - 26, rx + rw, right.bottom - 8},
                             ls.is_archived ? T_MUTED : T_AMBER, f_small_);
            }
        } else {
            // ---- Power-User Technical Save Metadata Drawer ----
            RECT mbox{rx, ry, rx + rw, right.bottom - 52};
            mission_art::FillRoundedRect(g, mbox, 10.0f, C_CARD_SUB());
            int mx = mbox.left + 14, my = mbox.top + 12, mw = mbox.right - mbox.left - 28;

            auto meta_row = [&](const char* k, const std::string& v, COLORREF vc = T_PRIMARY) {
                if (my + 22 > mbox.bottom - 8) return;
                DrawTextUtf8(hdc, k, {mx, my, mx + 148, my + 20}, T_MUTED, f_small_);
                DrawTextUtf8(hdc, v, {mx + 152, my, mx + mw, my + 20}, vc, f_small_);
                my += 23;
            };

            meta_row("Save Type:", recBadge.meta_label, recBadge.text);
            meta_row("SHA-256 Integrity:", rec.checksum_status + "  (" + rec.sha256 + ")",
                     verified ? T_GREEN : T_RED);
            meta_row("Format & Slot:", rec.info.format_label + "  •  " + rec.original_slot_dir + " / " + rec.original_version_dir);
            meta_row("Mission Progress ID:", rec.info.progress_flags_hex.empty() ? "N/A" : rec.info.progress_flags_hex, T_ACCENT);
            meta_row("Storage Size:", savemgr::FormatBytes(rec.file_size) + " archived  •  " +
                                      savemgr::FormatBytes(rec.info.uncompressed_size) + " uncompressed");
            meta_row("Saved (UTC):", rec.info.save_timestamp.empty() ? rec.archived_at : rec.info.save_timestamp);
            meta_row("Exact Coordinates:", rec.info.in_game_location.empty() ? "Unavailable" : rec.info.in_game_location);
            meta_row("In-Game Time / Weather:",
                     (rec.info.in_game_clock.empty() ? "—" : (mission_art::FormatClock12h(rec.info.in_game_clock) + " (" + mission_art::TimeOfDayPeriod(clockRaw) + ")")) +
                     (rec.info.in_game_date.empty() ? "" : ("  •  " + rec.info.in_game_date)) +
                     "  •  " + (rec.info.in_game_weather.empty() ? "Dynamic" : rec.info.in_game_weather));
            meta_row("Mission Art:", split.has_mission_art()
                                         ? (split.mission_art_source + " (" + split.mission_art_path.filename().string() + ")")
                                         : "Unavailable");
            meta_row("In-Game Capture:", split.has_live_capture()
                                             ? split.live_capture_path.filename().string()
                                             : "None for this save");
            if (rec.info.kills > 0) meta_row("Total Kills:", std::to_string(rec.info.kills));
            if (!rec.notes.empty()) meta_row("Notes:", rec.notes);

            // Quick utility buttons below metadata panel
            int by = mbox.bottom + 10;
            DrawPillBtn(g, hdc, {rx, by, rx + 144, by + 32}, "open_arch", "Archive Folder",
                        "Open the verified archive storage folder in Windows Explorer.",
                        C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 8.0f, f_small_);
            DrawPillBtn(g, hdc, {rx + 152, by, rx + 306, by + 32}, "pick_mission_art", "Set Mission Art...",
                        "Assign a custom JPG/PNG image to all saves for \"" + rec.display_name + "\".",
                        C_CARD_SUB(), C_CARD_HOV(), T_ACCENT, C_HAIRLINE(), 8.0f, f_small_);
            DrawPillBtn(g, hdc, {rx + 314, by, rx + 468, by + 32}, "open_art", "Mission Art Folder",
                        "Open mission_art folder to manage custom mission images.",
                        C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 8.0f, f_small_);
        }
    }

    // ==================== EXPANDED ARTWORK LIGHTBOX MODAL ====================
    void PaintLightbox(Gdiplus::Graphics& g, HDC hdc, int W, int H) {
        savemgr::SaveRecord rec;
        if (!mgr_.GetRecordById(selected_id_, rec)) {
            expanded_art_ = ExpandedArt::None;
            return;
        }
        auto split = SplitArtForRecord(rec);
        std::string regName = mission_art::ExtractRegionName(rec.info.in_game_location);
        std::string clockRaw = rec.info.in_game_clock.empty() ? rec.info.wanted_status : rec.info.in_game_clock;
        std::string coords = ExtractCoordsOnly(rec.info.in_game_location);

        // Replace hit list so clicks only interact with the lightbox (no background click-through)
        buttons_.clear();

        // Dimmed backdrop covering entire window (clicking outside modal minimizes)
        Gdiplus::SolidBrush dimBr(Gdiplus::Color(224, 9, 11, 16));
        g.FillRectangle(&dimBr, 0, 0, W, H);
        buttons_.push_back({{0, 0, W, H}, "close_lightbox", "Click outside or press Esc to minimize preview."});

        int padX = std::max(36, W / 16);
        int padY = std::max(28, H / 16);
        RECT modal{padX, padY, W - padX, H - padY};
        mission_art::FillRoundedRect(g, modal, 14.0f, C_HEADER(), Gdiplus::Color(150, 56, 189, 248), 1.2f);
        // Swallow clicks inside modal body so only explicit buttons / outside backdrop minimize
        buttons_.push_back({modal, "lightbox_noop", ""});

        // Header Bar (54px)
        int hx = modal.left + 20;
        int hy = modal.top + 12;
        const char* pillLbl = "OFFICIAL MISSION ART";
        COLORREF pillCol = T_ACCENT;
        Gdiplus::Color pillBg = C_ACCENT_BG();
        Gdiplus::Color pillBdr(140, 56, 189, 248);
        if (expanded_art_ == ExpandedArt::LiveCapture) {
            pillLbl = "IN-GAME CAPTURE";
            pillCol = T_GREEN;
            pillBg = Gdiplus::Color(40, 34, 197, 94);
            pillBdr = Gdiplus::Color(145, 34, 197, 94);
        } else if (expanded_art_ == ExpandedArt::LocationBackdrop) {
            pillLbl = "LEONIDA REGION BACKDROP";
            pillCol = T_AMBER;
            pillBg = Gdiplus::Color(44, 245, 158, 11);
            pillBdr = Gdiplus::Color(150, 245, 158, 11);
        }

        RECT pRc{hx, hy + 2, hx + 186, hy + 28};
        mission_art::FillRoundedRect(g, pRc, 13.0f, pillBg, pillBdr);
        DrawTextUtf8(hdc, pillLbl, pRc, pillCol, f_badge_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextUtf8(hdc, rec.display_name, {pRc.right + 14, hy, modal.right - 410, hy + 30}, T_PRIMARY, f_title_);

        // Right side of modal header: quick view switcher pills + prominent Minimize button
        int bx = modal.right - 20;
        RECT minRc{bx - 114, hy, bx, hy + 32};
        DrawPillBtn(g, hdc, minRc, "close_lightbox", "− Minimize",
                    "Return to Save Manager (Esc).",
                    C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 8.0f, f_bold_);
        bx = minRc.left - 12;

        // Switcher pills so user can flip directly between all available visuals while expanded
        RECT swLoc{bx - 102, hy + 2, bx, hy + 30};
        bool actLoc = (expanded_art_ == ExpandedArt::LocationBackdrop);
        DrawPillBtn(g, hdc, swLoc, "expand_location_art", "Location Art",
                    "View Leonida Region, Time & Weather backdrop.",
                    actLoc ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                    actLoc ? T_ACCENT : T_SECONDARY,
                    actLoc ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_small_);
        bx = swLoc.left - 6;

        if (split.has_live_capture()) {
            RECT swCap{bx - 104, hy + 2, bx, hy + 30};
            bool actCap = (expanded_art_ == ExpandedArt::LiveCapture);
            DrawPillBtn(g, hdc, swCap, "expand_live_cap", "In-Game Cap",
                        "View full-size captured in-game screenshot.",
                        actCap ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                        actCap ? T_ACCENT : T_SECONDARY,
                        actCap ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_small_);
            bx = swCap.left - 6;
        }
        if (split.has_mission_art()) {
            RECT swMis{bx - 96, hy + 2, bx, hy + 30};
            bool actMis = (expanded_art_ == ExpandedArt::MissionArt);
            DrawPillBtn(g, hdc, swMis, "expand_mission_art", "Mission Art",
                        "View full-size Official GTA 6 Mission Artwork.",
                        actMis ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                        actMis ? T_ACCENT : T_SECONDARY,
                        actMis ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_small_);
        }

        // Large Enlarged Image Viewport
        RECT imgRc{modal.left + 20, modal.top + 56, modal.right - 20, modal.bottom - 94};
        mission_art::FillRoundedRect(g, imgRc, 10.0f, Gdiplus::Color(255, 11, 13, 18), C_HAIRLINE());

        if (expanded_art_ == ExpandedArt::MissionArt) {
            if (!mission_art::DrawImageContained(g, img_cache_, imgRc, 10.0f, split.mission_art_path)) {
                DrawTextUtf8(hdc, "Mission artwork unavailable for this save.", imgRc, T_MUTED, f_title_,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        } else if (expanded_art_ == ExpandedArt::LiveCapture) {
            if (!mission_art::DrawImageContained(g, img_cache_, imgRc, 10.0f, split.live_capture_path)) {
                DrawTextUtf8(hdc, "No in-game capture available for this save.", imgRc, T_MUTED, f_title_,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        } else {
            mission_art::DrawLeonidaBackdropClipped(
                g, imgRc, 10.0f, rec.info.in_game_location, clockRaw, rec.info.in_game_weather, false);
        }

        // Rich Descriptive Caption Area at Bottom of Modal
        RECT capBox{modal.left + 20, imgRc.bottom + 12, modal.right - 20, modal.bottom - 14};
        mission_art::FillRoundedRect(g, capBox, 10.0f, C_CARD_SUB(), C_HAIRLINE());

        std::string capTitle, capSub;
        char pctStr[32];
        std::snprintf(pctStr, sizeof(pctStr), "%.2f%%", rec.info.completion_pct);
        if (expanded_art_ == ExpandedArt::MissionArt) {
            capTitle = split.mission_art_source + "  —  " + rec.display_name + " (" + pctStr + " story completion)";
            capSub = "What's shown: Official Rockstar GTA 6 mission still read directly from your local ttdb_ui.ttpf texture store  •  Saved " +
                     FriendlyDate(rec.archived_at) + " in " + regName;
        } else if (expanded_art_ == ExpandedArt::LiveCapture) {
            capTitle = "Live In-Game Capture  —  " + rec.display_name + " (" + FriendlyDate(rec.archived_at) + ")";
            capSub = "What's shown: Exact gameplay frame captured when this save was archived  •  " + regName +
                     (rec.info.in_game_clock.empty() ? "" : ("  •  In-game time " + mission_art::FormatClock12h(rec.info.in_game_clock))) +
                     (rec.info.has_money ? ("  •  " + asav::FormatMoney(rec.info.money)) : "");
        } else {
            std::string tDisp = rec.info.in_game_clock.empty() ? "Unknown time"
                                                               : (mission_art::FormatClock12h(rec.info.in_game_clock) + " (" + mission_art::TimeOfDayPeriod(clockRaw) + ")");
            std::string wDisp = rec.info.in_game_weather.empty() ? "Clear / Dynamic" : rec.info.in_game_weather;
            capTitle = regName + "  —  Leonida Region & Atmosphere Preview";
            capSub = "What's shown: Stylized " + regName + " backdrop matched to save time & weather  •  Time: " + tDisp +
                     (rec.info.in_game_date.empty() ? "" : (", " + rec.info.in_game_date)) +
                     "  •  Weather: " + wDisp +
                     (coords.empty() ? "" : ("  •  Coords: " + coords));
        }

        DrawTextUtf8(hdc, capTitle, {capBox.left + 16, capBox.top + 10, capBox.right - 200, capBox.top + 34},
                     T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, capSub, {capBox.left + 16, capBox.top + 36, capBox.right - 16, capBox.bottom - 8},
                     T_SECONDARY, f_small_);
        DrawTextUtf8(hdc, "Esc or Minimize to return", {capBox.right - 190, capBox.top + 12, capBox.right - 16, capBox.top + 32},
                     T_MUTED, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    // ==================== TAB 2: AUTOSAVE ====================
    void PaintAutosave(Gdiplus::Graphics& g, HDC hdc, RECT area) {
        auto st = mgr_.GetSettings();
        auto counts = mgr_.GetSaveCounts();
        std::string auto_hk = mgr_.GetAutosaveHotkey();
        bool auto_unbound = savemgr::IsUnboundHotkey(auto_hk);
        int cw = std::min(760, (int)(area.right - area.left));
        int cx = area.left + ((area.right - area.left) - cw) / 2;
        int y = area.top + 16;

        // Main Calm Control Card
        RECT card{cx, y, cx + cw, y + 454};
        mission_art::FillRoundedRect(g, card, 14.0f, C_CARD(), C_HAIRLINE());

        int x = card.left + 28, innerW = cw - 56, cy = card.top + 24;
        DrawTextUtf8(hdc, "Silent Background Autosave", {x, cy, x + innerW - 80, cy + 28}, T_PRIMARY, f_hero_);
        DrawTextUtf8(hdc, "Saves quietly in the background without pausing GTA 6 — works while driving or in combat.",
                     {x, cy + 32, x + innerW - 80, cy + 52}, T_MUTED, f_body_);

        // Modern Pill Toggle Switch (top right of card)
        DrawToggleSwitch(g, {card.right - 28 - 58, cy + 8, card.right - 28, cy + 38},
                         st.autosave_enabled, "toggle_auto",
                         auto_unbound ? "Turn silent timed autosaving ON or OFF."
                                      : ("Turn silent timed autosaving ON or OFF (" + auto_hk + ")."));

        cy += 70;
        Gdiplus::Pen divPen(C_HAIRLINE(), 1.0f);
        g.DrawLine(&divPen, x, cy, x + innerW, cy);
        cy += 16;

        // Interval Picker (presets 2m..4h + custom steppers up to 1 year / 525,600 min)
        DrawTextUtf8(hdc, "Save every", {x, cy, x + 120, cy + 22}, T_SECONDARY, f_bold_);
        std::string curIntLbl = "Current: " + savemgr::FormatIntervalLabel(st.autosave_interval_min);
        DrawTextUtf8(hdc, curIntLbl, {x + innerW - 390, cy, x + innerW - 236, cy + 22},
                     T_ACCENT, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        struct IntStep { int delta; const char* lbl; int w; const char* tip; };
        IntStep steps[] = {
            {-15, "-15m", 46, "Decrease autosave interval by 15 minutes."},
            {-1,  "-1m",  40, "Decrease autosave interval by 1 minute."},
            {1,   "+1m",  40, "Increase autosave interval by 1 minute."},
            {15,  "+15m", 46, "Increase autosave interval by 15 minutes."},
            {60,  "+1h",  40, "Increase autosave interval by 1 hour (or edit [autosave] interval_min in INI for up to 525,600 min)."},
        };
        int sx = x + innerW - 228;
        for (const auto& sp : steps) {
            DrawPillBtn(g, hdc, {sx, cy, sx + sp.w, cy + 22},
                        "int_adj_" + std::to_string(sp.delta), sp.lbl, sp.tip,
                        C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 6.0f, f_small_);
            sx += sp.w + 4;
        }
        cy += 28;
        int presets[] = {2, 5, 10, 15, 30, 45, 60, 120, 240};
        int px = x;
        for (int m : presets) {
            bool act = (st.autosave_interval_min == m);
            std::string plbl = (m >= 60) ? (std::to_string(m / 60) + "h") : (std::to_string(m) + "m");
            DrawPillBtn(g, hdc, {px, cy, px + 72, cy + 32}, "int_" + std::to_string(m), plbl,
                        "Trigger a silent autosave every " + savemgr::FormatIntervalLabel(m) + ".",
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_bold_);
            px += 79;
        }

        cy += 46;

        auto draw_cap_row = [&](const char* label, const char* id_prefix, const char* kind_name,
                                int current_cap, int current_cnt) {
            DrawTextUtf8(hdc, label, {x, cy, x + innerW - 180, cy + 20}, T_SECONDARY, f_bold_);
            std::string cnt_str = std::to_string(current_cnt) + " / " +
                                  (current_cap == 0 ? "Unlimited" : std::to_string(current_cap)) + " unlocked";
            DrawTextUtf8(hdc, cnt_str, {x + innerW - 180, cy, x + innerW, cy + 20}, T_MUTED, f_small_,
                         DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            cy += 24;
            int caps[] = {5, 10, 15, 25, 50, 0};
            int rx = x;
            for (int c : caps) {
                bool act = (current_cap == c);
                std::string lbl = (c == 0) ? "Unlimited" : std::to_string(c);
                std::string tip = (c == 0)
                                      ? (std::string("Never auto-delete unlocked ") + kind_name + ".")
                                      : ("Keep the newest " + std::to_string(c) + " unlocked " + kind_name +
                                         "; older ones & screenshots delete automatically.");
                int bw = (c == 0) ? 84 : 64;
                DrawPillBtn(g, hdc, {rx, cy, rx + bw, cy + 32}, std::string(id_prefix) + std::to_string(c), lbl, tip,
                            act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                            act ? T_ACCENT : T_SECONDARY,
                            act ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_small_);
                rx += bw + 6;
            }
            cy += 44;
        };

        draw_cap_row("Mod Autosaves to keep", "macap_", "Mod Autosaves", st.mod_autosave_cap, counts.mod_auto);
        draw_cap_row("GTA 6 Autosaves to keep", "gcap_", "GTA 6 Autosaves", st.gta_autosave_cap, counts.gta_auto);

        cy += 4;
        g.DrawLine(&divPen, x, cy, x + innerW, cy);
        cy += 16;

        // Live Countdown + Save Now CTA
        int64_t rem = mgr_.GetAutosaveRemainingSec();
        std::string cbuf = st.autosave_enabled
                               ? ("Next silent autosave in " + savemgr::FormatCountdown(rem))
                               : "Autosave is currently paused";
        DrawTextUtf8(hdc, cbuf, {x, cy, x + innerW - 150, cy + 24},
                     st.autosave_enabled ? T_GREEN : T_MUTED, f_title_);
        std::string capDesc = "Mod Auto: " + (st.mod_autosave_cap == 0 ? "∞" : std::to_string(st.mod_autosave_cap)) +
                              "  •  GTA Auto: " + (st.gta_autosave_cap == 0 ? "∞" : std::to_string(st.gta_autosave_cap)) +
                              "  •  Manual & Combined limits in Settings  •  ★ Favorites safe";
        std::string stLine = mgr_.GetAutosaveStatus();
        if (!stLine.empty() && stLine != "Disabled") {
            capDesc = "Status: " + stLine + "  •  " + capDesc;
        }
        DrawTextUtf8(hdc, capDesc, {x, cy + 28, x + innerW - 150, cy + 48}, T_MUTED, f_small_);

        DrawPillBtn(g, hdc, {x + innerW - 130, cy + 4, x + innerW, cy + 42}, "auto_now", "Save Now",
                    "Trigger a silent background autosave right now.",
                    C_GREEN_BTN(), C_GREEN_HOV(), T_PRIMARY, Gdiplus::Color(0, 0, 0, 0), 9.0f, f_bold_);

        // Quiet Engine Status Card below
        RECT engCard{cx, card.bottom + 16, cx + cw, card.bottom + 82};
        mission_art::FillRoundedRect(g, engCard, 12.0f, C_CARD(), C_HAIRLINE());
        bool vise = mgr_.IsViseInstalled();
        Gdiplus::SolidBrush dotBr(vise ? C_GREEN() : C_AMBER());
        g.FillEllipse(&dotBr, (float)engCard.left + 24.0f, (float)engCard.top + 27.0f, 10.0f, 10.0f);
        DrawTextUtf8(hdc, vise ? "VISE Silent Engine Active" : "Background Save Archiver Mode",
                     {engCard.left + 44, engCard.top + 13, engCard.right - 20, engCard.top + 35},
                     T_PRIMARY, f_bold_);
        DrawTextUtf8(hdc, vise ? "Directly triggers GTA 6's built-in silent autosave on your timer with zero menu interruption."
                               : "Archives every game save automatically. Install VISE (option 4: None) for direct timed engine saves.",
                     {engCard.left + 44, engCard.top + 36, engCard.right - 20, engCard.top + 56},
                     T_MUTED, f_small_);
    }

    // ==================== TAB 3: HISTORY (TIMELINE + DELETED) ====================
    void PaintHistory(Gdiplus::Graphics& g, HDC hdc, RECT area) {
        // Sub-tab segmented switch
        DrawPillBtn(g, hdc, {area.left, area.top, area.left + 148, area.top + 34}, "hist_tl",
                    "Story Timeline", "Chronological view of your story progress & milestones.",
                    !history_show_deleted_ ? C_ACCENT_BG() : C_CARD(),
                    !history_show_deleted_ ? C_ACCENT_BG() : C_CARD_HOV(),
                    !history_show_deleted_ ? T_ACCENT : T_SECONDARY,
                    !history_show_deleted_ ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 17.0f, f_bold_);

        std::string delLbl = "Deleted Saves (" + std::to_string(bin_records_.size()) + ")";
        DrawPillBtn(g, hdc, {area.left + 158, area.top, area.left + 324, area.top + 34}, "hist_bin",
                    delLbl, "Soft-deleted saves kept safely recoverable (last 20 / 30 days).",
                    history_show_deleted_ ? C_ACCENT_BG() : C_CARD(),
                    history_show_deleted_ ? C_ACCENT_BG() : C_CARD_HOV(),
                    history_show_deleted_ ? T_ACCENT : T_SECONDARY,
                    history_show_deleted_ ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 17.0f, f_bold_);

        if (history_show_deleted_ && !bin_records_.empty()) {
            DrawPillBtn(g, hdc, {area.right - 136, area.top, area.right, area.top + 34}, "empty_bin",
                        "Empty Trash", "Permanently delete all items here along with their captured screenshots.",
                        C_CARD_SUB(), C_RED_HOV(), T_RED, C_HAIRLINE(), 8.0f, f_small_);
        }

        int y = area.top + 48;
        if (!history_show_deleted_) {
            auto items = mgr_.ListRecords(false);
            std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.slot_number < b.slot_number; });
            if (items.empty()) {
                mission_art::FillRoundedRect(g, {area.left, y, area.right, y + 76}, 10.0f, C_CARD(), C_HAIRLINE());
                DrawTextUtf8(hdc, "Your story timeline will build automatically as you play and save.",
                             {area.left + 20, y + 24, area.right - 20, y + 52}, T_MUTED, f_body_);
                return;
            }
            double prev_pct = 0.0;
            int64_t prev_money = 0;
            bool first = true;
            int rowH = 62;
            for (const auto& r : items) {
                if (y + rowH > area.bottom) break;
                RECT card{area.left, y, area.right, y + rowH};
                mission_art::FillRoundedRect(g, card, 10.0f, C_CARD());

                RECT tr{card.left + 10, card.top + 7, card.left + 94, card.bottom - 7};
                mission_art::DrawMissionArtClipped(g, img_cache_, tr, 6.0f, ArtForRecord(r),
                                                   r.info.in_game_location, r.info.in_game_clock, true);

                DrawTextUtf8(hdc, r.display_name, {tr.right + 14, card.top + 9, card.left + 355, card.top + 31},
                             T_PRIMARY, f_head_);
                DrawOriginTag(g, hdc, {card.left + 362, card.top + 11, card.left + 446, card.top + 31},
                              savemgr::ClassifySaveOrigin(r), false, false);
                DrawTextUtf8(hdc, FriendlyDate(r.archived_at) + "  •  " + mission_art::ExtractRegionName(r.info.in_game_location),
                             {tr.right + 14, card.top + 33, card.left + 446, card.top + 53}, T_MUTED, f_small_);

                char dline[160];
                if (first) {
                    std::snprintf(dline, sizeof(dline), "%.2f%%    •    %s",
                                  r.info.completion_pct, asav::FormatMoney(r.info.money).c_str());
                } else {
                    std::snprintf(dline, sizeof(dline), "%.2f%% (%+.2f%%)    •    %s (%s)",
                                  r.info.completion_pct, r.info.completion_pct - prev_pct,
                                  asav::FormatMoney(r.info.money).c_str(),
                                  asav::FormatMoney(r.info.money - prev_money).c_str());
                }
                DrawTextUtf8(hdc, dline, {card.left + 450, card.top + 16, card.right - 18, card.bottom - 16},
                             T_ACCENT, f_bold_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

                prev_pct = r.info.completion_pct;
                prev_money = r.info.money;
                first = false;
                y += rowH + 8;
            }
        } else {
            if (bin_records_.empty()) {
                mission_art::FillRoundedRect(g, {area.left, y, area.right, y + 76}, 10.0f, C_CARD(), C_HAIRLINE());
                DrawTextUtf8(hdc, "No deleted saves. Anything you delete stays recoverable here.",
                             {area.left + 20, y + 24, area.right - 20, y + 52}, T_MUTED, f_body_);
                return;
            }
            for (const auto& r : bin_records_) {
                if (y + 56 > area.bottom) break;
                RECT card{area.left, y, area.right, y + 54};
                mission_art::FillRoundedRect(g, card, 10.0f, C_CARD());
                DrawTextUtf8(hdc, r.display_name, {card.left + 16, card.top + 8, card.right - 140, card.top + 28},
                             T_PRIMARY, f_bold_);
                DrawTextUtf8(hdc, "Deleted " + FriendlyDate(r.deleted_at),
                             {card.left + 16, card.top + 28, card.right - 140, card.top + 46}, T_MUTED, f_small_);
                DrawPillBtn(g, hdc, {card.right - 110, card.top + 11, card.right - 14, card.bottom - 11},
                            "rest_" + r.id, "Restore", "Move this save back to your Saves list.",
                            C_GREEN_BTN(), C_GREEN_HOV(), T_PRIMARY, Gdiplus::Color(0, 0, 0, 0), 8.0f, f_bold_);
                y += 62;
            }
        }
    }

    // ==================== TAB 4: SETTINGS ====================
    static std::string BrowseForImage(HWND owner) {
        wchar_t path[MAX_PATH * 2] = {};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"Images (*.jpg;*.jpeg;*.png;*.bmp)\0*.jpg;*.jpeg;*.png;*.bmp\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = path;
        ofn.nMaxFile = MAX_PATH * 2;
        ofn.lpstrTitle = L"Choose Mission Artwork Image";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn)) return savemgr::Utf8FromWide(path);
        return "";
    }

    static std::string BrowseForFolder(HWND owner, const wchar_t* title) {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool did_init = SUCCEEDED(hr);
        BROWSEINFOW bi{};
        bi.hwndOwner = owner;
        bi.lpszTitle = title;
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;
        std::string result;
        if (PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi)) {
            wchar_t path[MAX_PATH * 2] = {};
            if (SHGetPathFromIDListW(pidl, path)) result = savemgr::Utf8FromWide(path);
            CoTaskMemFree(pidl);
        }
        if (did_init) CoUninitialize();
        return result;
    }

    void PaintSettings(Gdiplus::Graphics& g, HDC hdc, RECT area) {
        auto st = mgr_.GetSettings();
        auto counts = mgr_.GetSaveCounts();
        std::string auto_hk = mgr_.GetAutosaveHotkey();
        int w = area.right - area.left;
        int y = area.top;

        // Card 1: Folders & Runner (158px)
        RECT c1{area.left, y, area.right, y + 158};
        mission_art::FillRoundedRect(g, c1, 12.0f, C_CARD(), C_HAIRLINE());
        int x = c1.left + 20, cw = w - 40, cy = c1.top + 10;

        DrawTextUtf8(hdc, "Folders & Game Runner", {x, cy, x + 280, cy + 20}, T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, "Detected: " + mgr_.RunnerName() + (mgr_.IsViseInstalled() ? " (VISE Active)" : ""),
                     {x + 280, cy, x + cw, cy + 20}, T_ACCENT, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        cy += 24;

        // Save Root row
        DrawTextUtf8(hdc, "Save Folder", {x, cy, x + 110, cy + 24}, T_MUTED, f_small_);
        DrawTextUtf8(hdc, mgr_.SaveRoot().empty() ? "Not detected" : mgr_.SaveRoot().string(),
                     {x + 112, cy, x + cw - 246, cy + 24}, T_PRIMARY, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 238, cy, x + cw - 158, cy + 24}, "cfg_pick_saves", "Change",
                    "Pick a custom GTA 6 saves folder.", C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 152, cy, x + cw - 82, cy + 24}, "cfg_reset_saves", "Auto",
                    "Reset save folder to auto-detect.", C_CARD_SUB(), C_CARD_HOV(), T_MUTED, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 76, cy, x + cw, cy + 24}, "open_saves", "Open",
                    "Open live GTA 6 saves folder in Explorer.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 7.0f, f_small_);
        cy += 30;

        // Runner Dir row
        DrawTextUtf8(hdc, "Runner Folder", {x, cy, x + 110, cy + 24}, T_MUTED, f_small_);
        DrawTextUtf8(hdc, mgr_.RunnerDir().empty() ? "Auto-detected" : mgr_.RunnerDir().string(),
                     {x + 112, cy, x + cw - 246, cy + 24}, T_PRIMARY, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 238, cy, x + cw - 158, cy + 24}, "cfg_pick_runner", "Change",
                    "Pick your VODKA / LarpMoreBetter / VISE folder.", C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 152, cy, x + cw - 82, cy + 24}, "cfg_reset_runner", "Auto",
                    "Reset runner folder to auto-detect.", C_CARD_SUB(), C_CARD_HOV(), T_MUTED, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 76, cy, x + cw, cy + 24}, "cfg_open_ini", "INI",
                    "Open folder containing GTA6SaveManager.ini.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 7.0f, f_small_);
        cy += 30;

        // GTA 6 Game Dir row (for direct read-only official mission artwork from ttdb_ui.ttpf)
        fs::path ttdbP = mgr_.TtdbUiPath();
        DrawTextUtf8(hdc, "GTA 6 Game Art", {x, cy, x + 110, cy + 24}, T_MUTED, f_small_);
        DrawTextUtf8(hdc, ttdbP.empty() ? "Not found — click Change to point at your GTA 6 game folder" : ("✓ Official ttdb_ui.ttpf (" + ttdbP.parent_path().parent_path().parent_path().parent_path().string() + ")"),
                     {x + 112, cy, x + cw - 246, cy + 24}, ttdbP.empty() ? T_AMBER : T_GREEN, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 238, cy, x + cw - 158, cy + 24}, "cfg_pick_game", "Change",
                    "Pick your GTA 6 install folder (reads official mission artwork from data/ttdb/ui/ttdb_ui.ttpf).",
                    C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 152, cy, x + cw - 82, cy + 24}, "cfg_reset_game", "Auto",
                    "Auto-detect GTA 6 install folder for official mission artwork.", C_CARD_SUB(), C_CARD_HOV(), T_MUTED, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 76, cy, x + cw, cy + 24}, "open_art", "Cache",
                    "Open cached official & custom mission artwork folder.", C_CARD_SUB(), C_CARD_HOV(), T_ACCENT, C_HAIRLINE(), 7.0f, f_small_);
        cy += 32;

        DrawTextUtf8(hdc, "Official mission art is read directly from your local ttdb_ui.ttpf (zero game assets bundled) and cached in mission_art.",
                     {x, cy, x + cw, cy + 18}, T_MUTED, f_small_);

        // Card 2: Hotkeys & Toast Notifications (142px)
        y = c1.bottom + 8;
        RECT c2{area.left, y, area.right, y + 142};
        mission_art::FillRoundedRect(g, c2, 12.0f, C_CARD(), C_HAIRLINE());
        int hy = c2.top + 10;
        DrawTextUtf8(hdc, "Hotkeys & Notifications", {x, hy, x + 260, hy + 20}, T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, "Tip: Switch from F2 if your runner uses F2 for cursor lock",
                     {x + 260, hy, x + cw, hy + 20}, T_MUTED, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        hy += 24;

        DrawTextUtf8(hdc, "Open Menu", {x, hy, x + 110, hy + 26}, T_SECONDARY, f_small_);
        const char* toggle_opts[] = {"F2", "F4", "F5", "F6", "F7", "F11", "Insert", "Home", "End"};
        int tx = x + 114;
        for (const char* k : toggle_opts) {
            bool act = (savemgr::ToUpperAscii(st.toggle_hotkey) == savemgr::ToUpperAscii(k));
            DrawPillBtn(g, hdc, {tx, hy, tx + 62, hy + 26}, std::string("hk_t_") + k, k,
                        std::string("Set menu hotkey to ") + k,
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 7.0f, f_small_);
            tx += 68;
        }
        hy += 34;

        DrawTextUtf8(hdc, "Autosave", {x, hy, x + 110, hy + 26}, T_SECONDARY, f_small_);
        const char* auto_opts[] = {"F8", "F6", "F7", "F11", "Pause", "ScrollLock", "Unbound"};
        int ax = x + 114;
        for (const char* k : auto_opts) {
            bool is_unb = (std::string(k) == "Unbound");
            bool act = is_unb ? savemgr::IsUnboundHotkey(auto_hk)
                              : (savemgr::ToUpperAscii(auto_hk) == savemgr::ToUpperAscii(k));
            int bw = (std::string(k).size() > 7) ? 84 : (is_unb ? 76 : 62);
            std::string tip = is_unb ? "Disable the autosave toggle hotkey (use the menu toggle instead)."
                                     : (std::string("Set silent autosave toggle key to ") + k);
            DrawPillBtn(g, hdc, {ax, hy, ax + bw, hy + 26}, std::string("hk_a_") + k, k, tip,
                        act ? (is_unb ? Gdiplus::Color(46, 245, 158, 11) : C_ACCENT_BG()) : C_CARD_SUB(),
                        act ? (is_unb ? Gdiplus::Color(46, 245, 158, 11) : C_ACCENT_BG()) : C_CARD_HOV(),
                        act ? (is_unb ? T_AMBER : T_ACCENT) : T_SECONDARY,
                        act ? (is_unb ? Gdiplus::Color(145, 245, 158, 11) : Gdiplus::Color(110, 56, 189, 248)) : C_HAIRLINE(),
                        7.0f, f_small_);
            ax += bw + 6;
        }
        hy += 34;

        // Toast Alerts row (Off / Errors / Warnings / Info)
        DrawTextUtf8(hdc, "Toast Alerts", {x, hy, x + 110, hy + 26}, T_SECONDARY, f_small_);
        struct ToastOpt {
            savemgr::ToastLevel lvl;
            const char* id;
            const char* lbl;
            int w;
            const char* tip;
            Gdiplus::Color act_bg;
            Gdiplus::Color act_bdr;
            COLORREF act_fg;
        };
        ToastOpt topts[] = {
            {savemgr::ToastLevel::Off, "toast_off", "Off", 64,
             "Hide all popup toast notifications.",
             Gdiplus::Color(60, 100, 116, 139), Gdiplus::Color(150, 148, 163, 184), T_PRIMARY},
            {savemgr::ToastLevel::Error, "toast_errors", "Errors", 72,
             "Show popup toasts only for critical errors (failed saves/loads).",
             Gdiplus::Color(48, 239, 68, 68), Gdiplus::Color(155, 239, 68, 68), T_RED},
            {savemgr::ToastLevel::Warning, "toast_warnings", "Warnings", 84,
             "Show popup toasts for warnings (skipped/fallback saves) and errors.",
             Gdiplus::Color(48, 245, 158, 11), Gdiplus::Color(155, 245, 158, 11), T_AMBER},
            {savemgr::ToastLevel::Info, "toast_info", "Info", 64,
             "Show all popup toasts: save confirmations, warnings, and errors.",
             Gdiplus::Color(44, 34, 197, 94), Gdiplus::Color(155, 34, 197, 94), T_GREEN},
        };
        int ntx = x + 114;
        for (const auto& t : topts) {
            bool act = (st.toast_level == t.lvl);
            DrawPillBtn(g, hdc, {ntx, hy, ntx + t.w, hy + 26}, t.id, t.lbl, t.tip,
                        act ? t.act_bg : C_CARD_SUB(), act ? t.act_bg : C_CARD_HOV(),
                        act ? t.act_fg : T_SECONDARY,
                        act ? t.act_bdr : C_HAIRLINE(), 7.0f, f_small_);
            ntx += t.w + 6;
        }
        const char* toast_desc = "All alerts shown (saves, warnings, and errors)";
        if (st.toast_level == savemgr::ToastLevel::Off) toast_desc = "All popup toast alerts disabled";
        else if (st.toast_level == savemgr::ToastLevel::Error) toast_desc = "Only critical error alerts shown";
        else if (st.toast_level == savemgr::ToastLevel::Warning) toast_desc = "Warnings (skips/fallbacks) and errors shown";
        DrawTextUtf8(hdc, toast_desc, {ntx + 10, hy, x + cw, hy + 26}, T_MUTED, f_small_);

        // Card 3: Granular Storage Limits, Maintenance & Artwork (244px)
        y = c2.bottom + 8;
        RECT c3{area.left, y, area.right, y + 244};
        mission_art::FillRoundedRect(g, c3, 12.0f, C_CARD(), C_HAIRLINE());
        int my = c3.top + 10;
        uint64_t usage = savemgr::DirSizeBytes(mgr_.ArchivesDir()) + savemgr::DirSizeBytes(mgr_.ThumbnailsDir());
        DrawTextUtf8(hdc, "Storage Limits, Maintenance & Artwork", {x, my, x + 360, my + 20}, T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, std::to_string(counts.total_active) + " saves (" +
                          std::to_string(counts.protected_cnt) + " ★ protected)  •  " +
                          savemgr::FormatBytes(usage) + " on disk",
                     {x + 360, my, x + cw, my + 20}, T_MUTED, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        my += 26;

        auto draw_limit_row = [&](const char* label, const char* id_prefix, const char* kind_name,
                                  int current_cap, int current_cnt, const int* opts, int n_opts,
                                  const char* extra_note) {
            DrawTextUtf8(hdc, label, {x, my, x + 132, my + 26}, T_SECONDARY, f_small_);
            int mx = x + 136;
            for (int i = 0; i < n_opts; ++i) {
                int mc = opts[i];
                bool act = (current_cap == mc);
                std::string lbl = (mc == 0) ? "Unlimited" : std::to_string(mc);
                std::string tip = (mc == 0)
                                      ? (std::string("No limit on unlocked ") + kind_name + ".")
                                      : ("Keep at most " + std::to_string(mc) + " unlocked " + kind_name +
                                         "; oldest & screenshots auto-delete (★ Favorites always safe).");
                int bw = (mc == 0) ? 78 : 58;
                DrawPillBtn(g, hdc, {mx, my, mx + bw, my + 26}, std::string(id_prefix) + std::to_string(mc), lbl, tip,
                            act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                            act ? T_ACCENT : T_SECONDARY,
                            act ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 7.0f, f_small_);
                mx += bw + 5;
            }
            std::string status_txt = std::to_string(current_cnt) + " / " +
                                     (current_cap == 0 ? "Unlimited" : std::to_string(current_cap)) +
                                     " unlocked" + (extra_note ? extra_note : "");
            DrawTextUtf8(hdc, status_txt, {mx + 10, my, x + cw, my + 26}, T_MUTED, f_small_);
            my += 32;
        };

        const int auto_lim_opts[]   = {5, 10, 15, 25, 50, 0};
        const int manual_lim_opts[] = {5, 10, 25, 50, 100, 0};
        const int total_lim_opts[]  = {10, 25, 50, 100, 200, 0};

        draw_limit_row("GTA 6 Autosaves", "gcap_", "GTA 6 built-in autosaves",
                       st.gta_autosave_cap, counts.gta_auto, auto_lim_opts, 6, "");
        draw_limit_row("Mod Autosaves", "macap_", "Mod silent autosaves",
                       st.mod_autosave_cap, counts.mod_auto, auto_lim_opts, 6, "");
        draw_limit_row("Manual Saves", "mancap_", "manual saves (excludes Pre-Swap)",
                       st.manual_save_cap, counts.manual, manual_lim_opts, 6, "  •  Pre-Swap kept for Undo");
        draw_limit_row("Combined Total", "tcap_", "combined saves across all types",
                       st.max_total_saves, counts.total_unlocked, total_lim_opts, 6, "  •  ★ Favorites always safe");

        my += 6;

        DrawPillBtn(g, hdc, {x, my, x + 156, my + 32}, "hlth_verify", "Verify All Saves",
                    "Re-verify SHA-256 checksums across all archived saves.", C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 164, my, x + 314, my + 32}, "hlth_dedup", "Clean Duplicates",
                    "Move identical unlocked duplicates to Deleted Saves (never touches Favorites).", C_CARD_SUB(), C_CARD_HOV(), T_AMBER, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 322, my, x + 468, my + 32}, "hlth_reparse", "Refresh Save Info",
                    "Re-read mission, money, location, and vehicle info across all saves.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 476, my, x + 618, my + 32}, "open_arch", "Open Archives",
                    "Open your archived saves folder in Windows Explorer.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 626, my, x + 780, my + 32}, "open_art", "Mission Art Folder",
                    "Open mission_art folder to view captured mission images or drop custom JPG/PNG art.", C_CARD_SUB(), C_CARD_HOV(), T_ACCENT, C_HAIRLINE(), 8.0f, f_small_);

        my += 42;
        DrawTextUtf8(hdc, "GTA 6 Enhanced Save Manager v4.3.0  •  Native C++20 Single-File .ASI  •  MIT Open Source  •  github.com/Observe-1/gta6-auto-n-save-manager",
                     {x, my, x + cw, my + 20}, T_MUTED, f_small_);
    }

    void HandleClick(const std::string& id) {
        if (id == "hide") { ToggleVisible(); return; }
        if (id == "open_saves") { savemgr::SaveManager::OpenInExplorer(mgr_.SaveRoot()); return; }
        if (id == "open_arch") { savemgr::SaveManager::OpenInExplorer(mgr_.ArchivesDir()); return; }
        if (id == "open_art") { savemgr::SaveManager::OpenInExplorer(mgr_.MissionArtDir()); return; }
        if (id == "pick_mission_art" && !selected_id_.empty()) {
            savemgr::SaveRecord rec;
            if (mgr_.GetRecordById(selected_id_, rec)) {
                std::string img = BrowseForImage(hwnd_);
                if (!img.empty()) {
                    fs::path src(img);
                    std::string ext = src.extension().string();
                    if (ext.empty()) ext = ".jpg";
                    std::string slug = mission_art::Slugify(rec.info.chapter_or_mission.empty() ? rec.display_name : rec.info.chapter_or_mission);
                    if (!slug.empty()) {
                        std::error_code ec;
                        fs::create_directories(mgr_.MissionArtDir(), ec);
                        fs::path dst = mgr_.MissionArtDir() / (slug + ext);
                        fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
                        if (!ec) {
                            img_cache_.Clear();
                            status_banner_ = "Saved mission artwork for \"" + rec.display_name + "\".";
                        }
                    }
                }
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (id == "tab_saves") { tab_ = Tab::Saves; expanded_art_ = ExpandedArt::None; RefreshData(); }
        else if (id == "tab_auto") { tab_ = Tab::Autosave; expanded_art_ = ExpandedArt::None; }
        else if (id == "tab_hist") { tab_ = Tab::History; expanded_art_ = ExpandedArt::None; RefreshData(); }
        else if (id == "tab_cfg") { tab_ = Tab::Settings; expanded_art_ = ExpandedArt::None; RefreshData(); }
        else if (id == "hist_tl") { history_show_deleted_ = false; }
        else if (id == "hist_bin") { history_show_deleted_ = true; RefreshData(); }
        else if (id == "toggle_meta") { show_metadata_ = !show_metadata_; }
        else if (id == "expand_mission_art") { expanded_art_ = ExpandedArt::MissionArt; }
        else if (id == "expand_live_cap") { expanded_art_ = ExpandedArt::LiveCapture; }
        else if (id == "expand_location_art") { expanded_art_ = ExpandedArt::LocationBackdrop; }
        else if (id == "close_lightbox") { expanded_art_ = ExpandedArt::None; }
        else if (id == "lightbox_noop") { return; }
        else if (id == "cfg_pick_game") {
            std::string picked = BrowseForFolder(hwnd_, L"Select your GTA 6 install folder (containing game\\data\\ttdb\\ui\\ttdb_ui.ttpf)");
            if (!picked.empty()) {
                mgr_.SetCustomGameDir(picked);
                img_cache_.Clear();
                status_banner_ = mgr_.HasOfficialArtStore()
                                     ? "Official GTA 6 mission artwork enabled (ttdb_ui.ttpf found!)."
                                     : "ttdb_ui.ttpf not found in that folder.";
            }
        } else if (id == "cfg_reset_game") {
            mgr_.SetCustomGameDir("");
            img_cache_.Clear();
            status_banner_ = mgr_.HasOfficialArtStore()
                                 ? "Auto-detected official GTA 6 mission artwork (ttdb_ui.ttpf)."
                                 : "GTA 6 game folder not auto-detected.";
        }
        else if (id == "cfg_pick_saves") {
            std::string picked = BrowseForFolder(hwnd_, L"Select your GTA 6 saves folder");
            if (!picked.empty()) {
                mgr_.SetCustomSaveRoot(picked);
                status_banner_ = "Save folder updated.";
                RefreshData();
            }
        } else if (id == "cfg_reset_saves") {
            mgr_.SetCustomSaveRoot("");
            status_banner_ = "Save folder reset to auto-detect (" + mgr_.SaveRootSource() + ").";
            RefreshData();
        } else if (id == "cfg_pick_runner") {
            std::string picked = BrowseForFolder(hwnd_, L"Select your runner / VISE folder");
            if (!picked.empty()) {
                mgr_.SetCustomRunnerDir(picked);
                status_banner_ = "Runner folder updated.";
            }
        } else if (id == "cfg_reset_runner") {
            mgr_.SetCustomRunnerDir("");
            status_banner_ = "Runner folder reset to auto-detect (" + mgr_.RunnerName() + ").";
        } else if (id == "cfg_open_ini") {
            mgr_.WriteIniConfig();
            savemgr::SaveManager::OpenInExplorer(mgr_.IniConfigPath().parent_path());
        } else if (id.rfind("hk_t_", 0) == 0) {
            std::string k = id.substr(5);
            mgr_.SetHotkeys(k, "");
            status_banner_ = "Open Menu hotkey set to " + k + ".";
        } else if (id.rfind("hk_a_", 0) == 0) {
            std::string k = id.substr(5);
            mgr_.SetHotkeys("", k);
            status_banner_ = savemgr::IsUnboundHotkey(k)
                                 ? "Autosave hotkey unbound."
                                 : ("Silent Autosave hotkey set to " + k + ".");
        } else if (id.rfind("toast_", 0) == 0) {
            savemgr::ToastLevel lvl = savemgr::ParseToastLevel(id.substr(6), savemgr::ToastLevel::Info);
            mgr_.SetToastLevel(lvl);
            status_banner_ = "Toast notifications set to " + savemgr::ToastLevelLabel(lvl) + ".";
        } else if (id.rfind("flt_", 0) == 0) {
            filter_ = id.substr(4);
            scroll_offset_ = 0;
        } else if (id.rfind("sel_", 0) == 0) {
            selected_id_ = id.substr(4);
            expanded_art_ = ExpandedArt::None;
        } else if (id == "sync_now") {
            int n = mgr_.SyncLiveSaves(false);
            status_banner_ = n > 0 ? ("Synced " + std::to_string(n) + " new save(s).") : "All saves are up to date.";
            RefreshData();
        } else if (id == "snapshot") {
            int synced = mgr_.SyncLiveSaves(false);
            if (mgr_.IsViseInstalled()) {
                mgr_.TriggerSilentAutosaveNow(true, true);
                status_banner_ = synced > 0
                                     ? ("Synced " + std::to_string(synced) + " save(s) + requested fresh save via VISE (falls back to live snapshot if busy).")
                                     : "Requested fresh save via VISE (appears in menu automatically; falls back to live snapshot if paused/cooldown).";
            } else {
                int n = synced > 0 ? synced : mgr_.SyncLiveSaves(true, "Manual Snapshot");
                status_banner_ = n > 0 ? "Snapshot saved & verified." : "No live save found to snapshot.";
            }
            RefreshData();
        } else if (id == "toggle_auto") {
            auto s = mgr_.GetSettings();
            mgr_.SetAutosaveEnabled(!s.autosave_enabled);
            status_banner_ = s.autosave_enabled ? "Silent Autosave paused." : "Silent Autosave enabled.";
        } else if (id == "auto_now") {
            mgr_.TriggerSilentAutosaveNow(false, true);
            status_banner_ = mgr_.IsViseInstalled()
                                 ? "Requested silent autosave via VISE (GTA 6 may skip if paused, mid-mission, or within ~2m of last autosave)."
                                 : "Silent background snapshot archived.";
            RefreshData();
        } else if (id.rfind("int_adj_", 0) == 0) {
            int delta = std::atoi(id.c_str() + 8);
            int cur = mgr_.GetSettings().autosave_interval_min;
            int next = std::clamp(cur + delta, 1, savemgr::kMaxAutosaveIntervalMin);
            mgr_.SetAutosaveInterval(next);
            status_banner_ = "Autosave interval set to " + savemgr::FormatIntervalLabel(next) + ".";
        } else if (id.rfind("int_", 0) == 0) {
            int mins = std::atoi(id.c_str() + 4);
            mgr_.SetAutosaveInterval(mins);
            status_banner_ = "Autosave interval set to " + savemgr::FormatIntervalLabel(mins) + ".";
        } else if (id.rfind("gcap_", 0) == 0) {
            int cap = std::atoi(id.c_str() + 5);
            int pruned = mgr_.SetGtaAutosaveCap(cap);
            status_banner_ = (cap == 0)
                                 ? "GTA 6 Autosave limit set to Unlimited."
                                 : ("Keeping last " + std::to_string(cap) + " GTA 6 autosaves" +
                                    (pruned > 0 ? (" (" + std::to_string(pruned) + " old save(s) & screenshots removed).") : "."));
            img_cache_.Clear();
            RefreshData();
        } else if (id.rfind("macap_", 0) == 0) {
            int cap = std::atoi(id.c_str() + 6);
            int pruned = mgr_.SetModAutosaveCap(cap);
            status_banner_ = (cap == 0)
                                 ? "Mod Autosave limit set to Unlimited."
                                 : ("Keeping last " + std::to_string(cap) + " Mod autosaves" +
                                    (pruned > 0 ? (" (" + std::to_string(pruned) + " old save(s) & screenshots removed).") : "."));
            img_cache_.Clear();
            RefreshData();
        } else if (id.rfind("mancap_", 0) == 0) {
            int cap = std::atoi(id.c_str() + 7);
            int pruned = mgr_.SetManualSaveCap(cap);
            status_banner_ = (cap == 0)
                                 ? "Manual save limit set to Unlimited."
                                 : ("Keeping last " + std::to_string(cap) + " manual saves" +
                                    (pruned > 0 ? (" (" + std::to_string(pruned) + " old save(s) & screenshots removed).") : "."));
            img_cache_.Clear();
            RefreshData();
        } else if (id.rfind("tcap_", 0) == 0) {
            int cap = std::atoi(id.c_str() + 5);
            int pruned = mgr_.SetMaxTotalSaves(cap);
            status_banner_ = (cap == 0)
                                 ? "Combined save limit set to Unlimited."
                                 : ("Keeping max " + std::to_string(cap) + " unlocked saves combined" +
                                    (pruned > 0 ? (" (" + std::to_string(pruned) + " old save(s) & screenshots removed).") : "."));
            img_cache_.Clear();
            RefreshData();
        } else if (id == "empty_bin") {
            int removed = mgr_.EmptyRestoreBin();
            status_banner_ = "Permanently deleted " + std::to_string(removed) + " save(s) & their screenshots.";
            img_cache_.Clear();
            RefreshData();
        } else if (id == "load_sel" && !selected_id_.empty()) {
            std::string msg;
            if (!mgr_.LoadIntoGame(selected_id_, msg)) ShowToast(msg, savemgr::ToastLevel::Error);
            status_banner_ = msg;
            RefreshData();
        } else if (id == "undo_load") {
            std::string msg;
            if (!mgr_.UndoLastLoad(msg)) ShowToast(msg, savemgr::ToastLevel::Error);
            status_banner_ = msg;
            RefreshData();
        } else if (id == "fav_sel" && !selected_id_.empty()) {
            mgr_.ToggleFavorite(selected_id_);
            RefreshData();
        } else if (id == "cmp_sel" && !selected_id_.empty()) {
            compare_id_ = (compare_id_ == selected_id_) ? "" : selected_id_;
        } else if (id == "del_sel" && !selected_id_.empty()) {
            std::string err;
            if (mgr_.SoftDelete(selected_id_, err)) {
                status_banner_ = "Moved to History -> Deleted Saves.";
                selected_id_.clear();
                RefreshData();
            } else {
                status_banner_ = err;
            }
        } else if (id.rfind("rest_", 0) == 0) {
            mgr_.RestoreFromBin(id.substr(5));
            status_banner_ = "Save restored to your Saves list.";
            RefreshData();
        } else if (id == "hlth_verify") {
            status_banner_ = mgr_.VerifyAllArchives();
            RefreshData();
        } else if (id == "hlth_dedup") {
            status_banner_ = mgr_.DeduplicateUnlocked();
            RefreshData();
        } else if (id == "hlth_reparse") {
            status_banner_ = mgr_.RefreshAllMetadata();
            img_cache_.Clear();
            RefreshData();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    static LRESULT CALLBACK MainWndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        NativeOverlayUI* self = nullptr;
        if (m == WM_NCCREATE) {
            auto* cs = (CREATESTRUCTW*)lp;
            self = (NativeOverlayUI*)cs->lpCreateParams;
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
        } else {
            self = (NativeOverlayUI*)GetWindowLongPtrW(h, GWLP_USERDATA);
        }
        if (!self) return DefWindowProcW(h, m, wp, lp);

        switch (m) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(h, &ps);
                self->PaintMain(dc);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_MOUSEMOVE: {
                POINT pt{(short)LOWORD(lp), (short)HIWORD(lp)};
                std::string new_hov, new_tip;
                for (auto it = self->buttons_.rbegin(); it != self->buttons_.rend(); ++it) {
                    if (PtInRect(&it->rc, pt)) {
                        new_hov = it->id;
                        new_tip = it->tooltip;
                        break;
                    }
                }
                if (new_hov != self->hovered_btn_ || new_tip != self->active_tooltip_) {
                    self->hovered_btn_ = new_hov;
                    self->active_tooltip_ = new_tip;
                    InvalidateRect(h, nullptr, FALSE);
                }
                return 0;
            }
            case WM_LBUTTONDOWN: {
                POINT pt{(short)LOWORD(lp), (short)HIWORD(lp)};
                for (auto it = self->buttons_.rbegin(); it != self->buttons_.rend(); ++it) {
                    if (PtInRect(&it->rc, pt)) {
                        self->HandleClick(it->id);
                        return 0;
                    }
                }
                if (pt.y < 60) {
                    ReleaseCapture();
                    SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                }
                return 0;
            }
            case WM_MOUSEWHEEL: {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                self->scroll_offset_ += (delta > 0 ? -1 : 1);
                InvalidateRect(h, nullptr, FALSE);
                return 0;
            }
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) {
                    if (self->expanded_art_ != ExpandedArt::None) {
                        self->expanded_art_ = ExpandedArt::None;
                        InvalidateRect(h, nullptr, FALSE);
                    } else {
                        self->ToggleVisible();
                    }
                    return 0;
                }
                break;
            case WM_TIMER:
                if (wp == 2) {
                    if (self->toast_ticks_left_ > 0) {
                        if (--self->toast_ticks_left_ == 0 && self->toast_hwnd_) {
                            ShowWindow(self->toast_hwnd_, SW_HIDE);
                        }
                    }
                    if (self->visible_) {
                        if (self->mgr_.LibraryRevision() != self->last_seen_revision_) {
                            self->RefreshData();
                            InvalidateRect(h, nullptr, FALSE);
                        } else if (self->tab_ == Tab::Autosave) {
                            InvalidateRect(h, nullptr, FALSE);
                        }
                    }
                }
                return 0;
            case WM_CLOSE:
                self->ToggleVisible();
                return 0;
        }
        return DefWindowProcW(h, m, wp, lp);
    }

    static LRESULT CALLBACK ToastWndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        NativeOverlayUI* self = nullptr;
        if (m == WM_NCCREATE) {
            auto* cs = (CREATESTRUCTW*)lp;
            self = (NativeOverlayUI*)cs->lpCreateParams;
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
        } else {
            self = (NativeOverlayUI*)GetWindowLongPtrW(h, GWLP_USERDATA);
        }
        if (m == WM_PAINT && self) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc{};
            GetClientRect(h, &rc);
            {
                Gdiplus::Graphics g(dc);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                Gdiplus::Color dot_col = C_GREEN();
                Gdiplus::Color border_col = C_HAIRLINE();
                if (self->toast_level_ == savemgr::ToastLevel::Error) {
                    dot_col = C_RED();
                    border_col = Gdiplus::Color(150, 239, 68, 68);
                } else if (self->toast_level_ == savemgr::ToastLevel::Warning) {
                    dot_col = C_AMBER();
                    border_col = Gdiplus::Color(150, 245, 158, 11);
                }
                mission_art::FillRoundedRect(g, rc, 10.0f, C_HEADER(), border_col);
                Gdiplus::SolidBrush dot(dot_col);
                g.FillEllipse(&dot, 14.0f, 17.0f, 10.0f, 10.0f);
            }
            self->DrawTextUtf8(dc, self->toast_text_, {32, 4, rc.right - 14, rc.bottom - 4},
                               T_PRIMARY, self->f_bold_);
            EndPaint(h, &ps);
            return 0;
        }
        return DefWindowProcW(h, m, wp, lp);
    }
};

}  // namespace ui_overlay
