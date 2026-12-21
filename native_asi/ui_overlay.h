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
            bool tk = (GetAsyncKeyState(toggle_vk) & 0x8000) != 0;
            bool ak = (GetAsyncKeyState(auto_vk) & 0x8000) != 0;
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
                ShowToast(s.autosave_enabled ? "Silent Autosave paused" : "Silent Autosave enabled");
                if (visible_) InvalidateRect(hwnd_, nullptr, FALSE);
            }
            prev_toggle = tk;
            prev_auto = ak;
            prev_combo = combo;

            std::string toast = mgr_.GetLastToast();
            if (!toast.empty()) ShowToast(toast);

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
            int sw = GetSystemMetrics(SM_CXSCREEN);
            int sh = GetSystemMetrics(SM_CYSCREEN);
            int w = std::min(1120, sw - 80);
            int h = std::min(700, sh - 80);
            SetWindowPos(hwnd_, HWND_TOPMOST, (sw - w) / 2, (sh - h) / 2, w, h, SWP_SHOWWINDOW);
            HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, 20, 20);
            SetWindowRgn(hwnd_, rgn, TRUE);
            SetForegroundWindow(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else {
            ShowWindow(hwnd_, SW_HIDE);
        }
    }

    void ShowToast(const std::string& text) {
        if (!toast_hwnd_) return;
        toast_text_ = text;
        toast_ticks_left_ = 4;
        int sw = GetSystemMetrics(SM_CXSCREEN);
        const int tw = 380, th = 44;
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
    bool hero_prefer_official_art_ = false;
    bool history_show_deleted_ = false;

    std::vector<savemgr::SaveRecord> records_;
    std::vector<savemgr::SaveRecord> bin_records_;
    std::vector<savemgr::LiveSlotSummary> live_slots_;
    std::string selected_id_;
    std::string compare_id_;
    int scroll_offset_ = 0;
    std::string status_banner_;
    std::string hovered_btn_;
    std::string active_tooltip_;
    std::vector<HitButton> buttons_;

    std::string toast_text_;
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
            L"GTA 6 Save Manager v4.0.0",
            WS_POPUP,
            100, 100, 1120, 700,
            nullptr, nullptr, hInst_, this);
    }

    void CreateToastWindow() {
        toast_hwnd_ = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            L"GTA6SaveMgrNativeToastV4",
            L"",
            WS_POPUP,
            0, 0, 380, 44,
            nullptr, nullptr, hInst_, this);
    }

    void RefreshData() {
        records_ = mgr_.ListRecords(false);
        bin_records_ = mgr_.ListRecords(true);
        live_slots_ = mgr_.InspectLiveSlots();
        if (selected_id_.empty() && !records_.empty()) {
            selected_id_ = records_[0].id;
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
            DrawTextUtf8(hdc, "v4.0  •  " + mgr_.RunnerName(), {lx, 35, lx + 190, 52}, T_MUTED, f_small_);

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
            RECT autoPill{rx - 104, 17, rx, 43};
            mission_art::FillRoundedRect(g, autoPill, 13.0f,
                                         st.autosave_enabled ? Gdiplus::Color(28, 34, 197, 94) : C_CARD_SUB());
            Gdiplus::SolidBrush dotBr(st.autosave_enabled ? C_GREEN() : Gdiplus::Color(255, 100, 110, 128));
            g.FillEllipse(&dotBr, (float)autoPill.left + 11.0f, (float)autoPill.top + 9.0f, 8.0f, 8.0f);
            DrawTextUtf8(hdc, st.autosave_enabled ? "Auto ON" : "Auto OFF",
                         {autoPill.left + 24, autoPill.top, autoPill.right - 8, autoPill.bottom},
                         st.autosave_enabled ? T_GREEN : T_MUTED, f_small_, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            buttons_.push_back({autoPill, "toggle_auto", "Quick-toggle silent background autosaving (" + mgr_.GetAutosaveHotkey() + ")."});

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
                                     mgr_.GetAutosaveHotkey() + " toggles Silent Autosave"));
            DrawTextUtf8(hdc, foot, {20, H - 28, W - 20, H - 2},
                         !active_tooltip_.empty() ? T_ACCENT : T_MUTED, f_small_);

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
        int leftW = (area.right - area.left) * 43 / 100;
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
        int rowH = 76;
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

                // 108x60 rounded mission thumbnail
                RECT thumbRc{card.left + 10, card.top + 8, card.left + 118, card.bottom - 8};
                auto art = ArtForRecord(r);
                mission_art::DrawMissionArtClipped(
                    g, img_cache_, thumbRc, 7.0f, art,
                    r.info.in_game_location,
                    r.info.in_game_clock.empty() ? r.info.wanted_status : r.info.in_game_clock,
                    true);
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
                DrawTextUtf8(hdc, stats, {tx, card.top + 31, card.right - 12, card.top + 50}, T_SECONDARY, f_small_);

                // Line 3: Friendly date + location
                std::string reg = mission_art::ExtractRegionName(r.info.in_game_location);
                DrawTextUtf8(hdc, FriendlyDate(r.archived_at) + "   •   " + reg,
                             {tx, card.top + 51, card.right - 12, card.top + 68}, T_MUTED, f_small_);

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

        // ---- Right Column: Visual Hero Save Inspector ----
        mission_art::FillRoundedRect(g, right, 12.0f, C_CARD(), C_HAIRLINE());

        savemgr::SaveRecord rec;
        if (!mgr_.GetRecordById(selected_id_, rec)) {
            DrawTextUtf8(hdc, "Select a save on the left", {right.left + 24, right.top + 36, right.right - 24, right.top + 64},
                         T_PRIMARY, f_title_);
            DrawTextUtf8(hdc, "Your mission preview, stats, and quick load controls appear here.",
                         {right.left + 24, right.top + 68, right.right - 24, right.top + 94}, T_MUTED, f_body_);
            return;
        }

        // 1. Mission Artwork Hero Banner (192px tall)
        RECT hero{right.left + 12, right.top + 12, right.right - 12, right.top + 204};
        auto art = ArtForRecord(rec, hero_prefer_official_art_);
        mission_art::DrawMissionArtClipped(
            g, img_cache_, hero, 10.0f, art,
            rec.info.in_game_location,
            rec.info.in_game_clock.empty() ? rec.info.wanted_status : rec.info.in_game_clock,
            false);

        // Smooth bottom gradient scrim for legible overlaid typography
        {
            Gdiplus::GraphicsState gs = g.Save();
            Gdiplus::GraphicsPath clip;
            mission_art::AddRoundedRectPath(clip, Gdiplus::RectF((float)hero.left, (float)hero.top,
                                                                 (float)(hero.right - hero.left),
                                                                 (float)(hero.bottom - hero.top)), 10.0f);
            g.SetClip(&clip, Gdiplus::CombineModeIntersect);
            Gdiplus::LinearGradientBrush scrim(
                Gdiplus::PointF((float)hero.left, (float)hero.top + 40.0f),
                Gdiplus::PointF((float)hero.left, (float)hero.bottom),
                Gdiplus::Color(0, 17, 19, 24),
                Gdiplus::Color(235, 17, 19, 24));
            g.FillRectangle(&scrim, (float)hero.left, (float)hero.top + 40.0f,
                            (float)(hero.right - hero.left), (float)(hero.bottom - hero.top - 40));
            g.Restore(gs);
        }

        // Top-right quiet Verified badge (+ optional Official Art / In-Game Cap switcher when both exist!)
        bool verified = (rec.checksum_status == "Verified");
        RECT verRc{hero.right - 92, hero.top + 12, hero.right - 12, hero.top + 36};
        mission_art::FillRoundedRect(g, verRc, 12.0f, Gdiplus::Color(190, 17, 22, 30),
                                     verified ? Gdiplus::Color(130, 34, 197, 94) : Gdiplus::Color(150, 239, 68, 68));
        DrawTextUtf8(hdc, verified ? "✓ Verified" : "! Check", verRc,
                     verified ? T_GREEN : T_RED, f_small_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (art.has_live_capture && art.has_official_art) {
            RECT swRc{verRc.left - 102, hero.top + 12, verRc.left - 8, hero.top + 36};
            DrawPillBtn(g, hdc, swRc, "toggle_hero_art",
                        art.showing_official ? "In-Game Cap" : "Official Art",
                        art.showing_official
                            ? "Switch hero preview back to your live captured in-game screenshot."
                            : "Switch hero preview to GTA 6's official mission still from ttdb_ui.ttpf.",
                        Gdiplus::Color(200, 17, 22, 30), Gdiplus::Color(230, 30, 42, 58),
                        T_ACCENT, Gdiplus::Color(130, 56, 189, 248), 12.0f, f_badge_);
        }

        // Top-left obvious Origin Tag (+ Protected pill if favorited)
        auto recOrig = savemgr::ClassifySaveOrigin(rec);
        auto recBadge = GetOriginBadge(recOrig);
        int pillX = hero.left + 12;
        int origW = (recOrig == savemgr::SaveOrigin::PreSwap) ? 132 : 118;
        DrawOriginTag(g, hdc, {pillX, hero.top + 12, pillX + origW, hero.top + 36}, recOrig, true, true);
        pillX += origW + 8;

        if (rec.is_favorite) {
            RECT favPill{pillX, hero.top + 12, pillX + 96, hero.top + 36};
            mission_art::FillRoundedRect(g, favPill, 12.0f, Gdiplus::Color(210, 38, 28, 12),
                                         Gdiplus::Color(160, 245, 158, 11));
            DrawTextUtf8(hdc, "★ Protected", favPill, T_AMBER, f_badge_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // Bottom-left Mission Name + Human Subtitle
        std::string regName = mission_art::ExtractRegionName(rec.info.in_game_location);
        DrawTextUtf8(hdc, rec.display_name, {hero.left + 16, hero.bottom - 62, hero.right - 140, hero.bottom - 30},
                     T_PRIMARY, f_hero_);
        DrawTextUtf8(hdc, regName + "  •  " + savemgr::SaveOriginLabel(recOrig) + "  •  " + FriendlyDate(rec.archived_at),
                     {hero.left + 16, hero.bottom - 28, hero.right - 140, hero.bottom - 10},
                     T_SECONDARY, f_small_);

        // Bottom-right Completion % + sleek progress bar
        char pctTxt[24];
        std::snprintf(pctTxt, sizeof(pctTxt), "%.2f%%", rec.info.completion_pct);
        DrawTextUtf8(hdc, pctTxt, {hero.right - 126, hero.bottom - 48, hero.right - 16, hero.bottom - 24},
                     T_PRIMARY, f_stat_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        RECT pbar{hero.right - 126, hero.bottom - 18, hero.right - 16, hero.bottom - 12};
        mission_art::FillRoundedRect(g, pbar, 3.0f, Gdiplus::Color(140, 255, 255, 255));
        int pw = (int)((pbar.right - pbar.left) * std::clamp(rec.info.completion_pct, 0.0, 100.0) / 100.0);
        if (pw > 3) mission_art::FillRoundedRect(g, {pbar.left, pbar.top, pbar.left + pw, pbar.bottom}, 3.0f, C_ACCENT());

        // 2. Clean Action Row
        int rx = right.left + 16, rw = right.right - right.left - 32;
        int ry = hero.bottom + 14;

        DrawPillBtn(g, hdc, {rx, ry, rx + 126, ry + 36}, "load_sel", "Load Save",
                    "Loads this save into GTA 6 (automatically backs up your current live save first).",
                    C_GREEN_BTN(), C_GREEN_HOV(), T_PRIMARY, Gdiplus::Color(0, 0, 0, 0), 8.0f, f_bold_);

        DrawPillBtn(g, hdc, {rx + 134, ry, rx + 234, ry + 36}, "fav_sel",
                    rec.is_favorite ? "★ Favorited" : "☆ Favorite",
                    "Pin to top and lock against deletion or autosave rotation.",
                    rec.is_favorite ? Gdiplus::Color(44, 245, 158, 11) : C_CARD_SUB(), C_CARD_HOV(),
                    rec.is_favorite ? T_AMBER : T_SECONDARY, C_HAIRLINE(), 8.0f, f_bold_);

        DrawPillBtn(g, hdc, {rx + 242, ry, rx + 324, ry + 36}, "cmp_sel",
                    compare_id_ == rec.id ? "Comparing" : "Compare",
                    "Pin this save, then click another save to see the differences.",
                    compare_id_ == rec.id ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                    compare_id_ == rec.id ? T_ACCENT : T_SECONDARY, C_HAIRLINE(), 8.0f, f_body_);

        DrawPillBtn(g, hdc, {rx + 332, ry, rx + 398, ry + 36}, "del_sel", "Delete",
                    "Move to History -> Deleted Saves (recoverable anytime).",
                    C_CARD_SUB(), C_RED_HOV(), T_MUTED, C_HAIRLINE(), 8.0f, f_body_);

        // Right-aligned Progressive Disclosure Toggle ("Save Metadata ▾")
        DrawPillBtn(g, hdc, {rx + rw - 134, ry, rx + rw, ry + 36}, "toggle_meta",
                    show_metadata_ ? "Overview ▴" : "Save Metadata ▾",
                    "Show or hide technical metadata (SHA-256 hash, save slot, coordinates, file size).",
                    show_metadata_ ? C_ACCENT_BG() : C_CARD_SUB(), C_CARD_HOV(),
                    show_metadata_ ? T_ACCENT : T_SECONDARY,
                    show_metadata_ ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 8.0f, f_small_);

        ry += 48;

        // 3A vs 3B: Progressive Disclosure Content
        if (!show_metadata_) {
            // ---- Default Player-Friendly Overview ----
            int kw = (rw - 10) / 2;
            int kh = 68;
            auto draw_stat = [&](int x, int y0, const char* label, const std::string& val,
                                 const std::string& sub, COLORREF val_col) {
                RECT tr{x, y0, x + kw, y0 + kh};
                mission_art::FillRoundedRect(g, tr, 10.0f, C_CARD_SUB());
                DrawTextUtf8(hdc, label, {x + 14, y0 + 8, x + kw - 12, y0 + 24}, T_MUTED, f_small_);
                DrawTextUtf8(hdc, val, {x + 14, y0 + 23, x + kw - 12, y0 + 48}, val_col, f_stat_);
                DrawTextUtf8(hdc, sub, {x + 14, y0 + 47, x + kw - 12, y0 + 64}, T_MUTED, f_small_);
            };

            std::string moneySub = "Total balance";
            if (rec.info.money_pocket > 0 || rec.info.money_bank > 0) {
                moneySub = "Pocket " + asav::FormatMoney(rec.info.money_pocket) +
                           "  •  Bank " + asav::FormatMoney(rec.info.money_bank);
            }
            draw_stat(rx, ry, "MONEY",
                      rec.info.has_money ? asav::FormatMoney(rec.info.money) : "Unavailable",
                      moneySub, T_GREEN);

            std::string statusClean = rec.info.wanted_status.empty() ? "Free Roam" : rec.info.wanted_status;
            // Strip raw "Clear (0*) | " prefix for cleaner display
            if (auto p = statusClean.find("| "); p != std::string::npos) statusClean = statusClean.substr(p + 2);
            draw_stat(rx + kw + 10, ry, "PLAYTIME",
                      rec.info.has_playtime ? ShortPlaytime(rec.info.playtime_seconds) : "Unavailable",
                      statusClean, T_PRIMARY);

            ry += kh + 10;

            std::string clockSub = rec.info.in_game_clock.empty() ? "Leonida" : ("In-game clock " + rec.info.in_game_clock);
            draw_stat(rx, ry, "LOCATION", regName, clockSub, T_ACCENT);

            std::string vehCount = rec.info.garage_vehicles.empty()
                                       ? "No vehicles"
                                       : (std::to_string(rec.info.garage_vehicles.size()) + " Vehicles");
            std::string outfitSub = rec.info.outfit_loadout.empty() ? "Wardrobe synced" : rec.info.outfit_loadout;
            if (auto p = outfitSub.find(" ("); p != std::string::npos) outfitSub = outfitSub.substr(0, p);
            draw_stat(rx + kw + 10, ry, "GARAGE & OUTFITS", vehCount, outfitSub, T_PRIMARY);

            ry += kh + 12;

            // Owned Vehicles Strip
            if (!rec.info.garage_vehicles.empty() && ry + 42 <= right.bottom - 44) {
                std::string vehs;
                for (size_t i = 0; i < rec.info.garage_vehicles.size(); ++i) {
                    if (i) vehs += "  •  ";
                    vehs += rec.info.garage_vehicles[i];
                }
                RECT vrc{rx, ry, rx + rw, ry + 38};
                mission_art::FillRoundedRect(g, vrc, 8.0f, C_CARD_SUB());
                DrawTextUtf8(hdc, "Garage:  " + vehs, {vrc.left + 12, vrc.top, vrc.right - 12, vrc.bottom},
                             T_SECONDARY, f_small_);
                ry += 46;
            }

            // Inline Compare Diff Card (only when pinned)
            savemgr::SaveRecord cmp;
            if (!compare_id_.empty() && compare_id_ != rec.id && mgr_.GetRecordById(compare_id_, cmp) &&
                ry + 54 <= right.bottom - 38) {
                RECT drc{rx, ry, rx + rw, ry + 52};
                mission_art::FillRoundedRect(g, drc, 9.0f, C_ACCENT_BG(), Gdiplus::Color(110, 56, 189, 248));
                DrawTextUtf8(hdc, "Comparing against \"" + cmp.display_name + "\" (" + FriendlyDate(cmp.archived_at) + ")",
                             {drc.left + 12, drc.top + 6, drc.right - 12, drc.top + 24}, T_ACCENT, f_small_);
                char dbuf[160];
                std::snprintf(dbuf, sizeof(dbuf), "Progress %+.2f%%    •    Money %s    •    Playtime %+lldm",
                              rec.info.completion_pct - cmp.info.completion_pct,
                              asav::FormatMoney(rec.info.money - cmp.info.money).c_str(),
                              (long long)((rec.info.playtime_seconds - cmp.info.playtime_seconds) / 60));
                DrawTextUtf8(hdc, dbuf, {drc.left + 12, drc.top + 25, drc.right - 12, drc.bottom - 6},
                             T_PRIMARY, f_bold_);
            }

            // Quiet Live Status line at bottom of inspector
            if (!live_slots_.empty()) {
                const auto& ls = live_slots_[0];
                std::string lm = ls.info.chapter_or_mission.empty() ? "Active Save" : ls.info.chapter_or_mission;
                char lbuf[160];
                std::snprintf(lbuf, sizeof(lbuf), "Live in GTA 6: %s (%.1f%%)  •  %s",
                              lm.c_str(), ls.info.completion_pct,
                              ls.is_archived ? "Backed up" : "New save ready");
                DrawTextUtf8(hdc, lbuf, {rx, right.bottom - 30, rx + rw, right.bottom - 10},
                             ls.is_archived ? T_MUTED : T_AMBER, f_small_);
            }
        } else {
            // ---- Power-User Technical Save Metadata Drawer ----
            RECT mbox{rx, ry, rx + rw, right.bottom - 52};
            mission_art::FillRoundedRect(g, mbox, 10.0f, C_CARD_SUB());
            int mx = mbox.left + 14, my = mbox.top + 12, mw = mbox.right - mbox.left - 28;

            auto meta_row = [&](const char* k, const std::string& v, COLORREF vc = T_PRIMARY) {
                if (my + 22 > mbox.bottom - 8) return;
                DrawTextUtf8(hdc, k, {mx, my, mx + 138, my + 20}, T_MUTED, f_small_);
                DrawTextUtf8(hdc, v, {mx + 142, my, mx + mw, my + 20}, vc, f_small_);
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
            meta_row("Artwork Source:", art.source_label + (art.path.empty() ? "" : (" (" + art.path.filename().string() + ")")));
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

    // ==================== TAB 2: AUTOSAVE ====================
    void PaintAutosave(Gdiplus::Graphics& g, HDC hdc, RECT area) {
        auto st = mgr_.GetSettings();
        int cw = std::min(760, (int)(area.right - area.left));
        int cx = area.left + ((area.right - area.left) - cw) / 2;
        int y = area.top + 18;

        // Main Calm Control Card
        RECT card{cx, y, cx + cw, y + 394};
        mission_art::FillRoundedRect(g, card, 14.0f, C_CARD(), C_HAIRLINE());

        int x = card.left + 28, innerW = cw - 56, cy = card.top + 24;
        DrawTextUtf8(hdc, "Silent Background Autosave", {x, cy, x + innerW - 80, cy + 28}, T_PRIMARY, f_hero_);
        DrawTextUtf8(hdc, "Saves quietly in the background without pausing GTA 6 — works while driving or in combat.",
                     {x, cy + 32, x + innerW - 80, cy + 52}, T_MUTED, f_body_);

        // Modern Pill Toggle Switch (top right of card)
        DrawToggleSwitch(g, {card.right - 28 - 58, cy + 8, card.right - 28, cy + 38},
                         st.autosave_enabled, "toggle_auto",
                         "Turn silent timed autosaving ON or OFF (" + mgr_.GetAutosaveHotkey() + ").");

        cy += 72;
        Gdiplus::Pen divPen(C_HAIRLINE(), 1.0f);
        g.DrawLine(&divPen, x, cy, x + innerW, cy);
        cy += 18;

        // Interval Picker
        DrawTextUtf8(hdc, "Save every", {x, cy, x + 160, cy + 20}, T_SECONDARY, f_bold_);
        cy += 26;
        int presets[] = {2, 5, 10, 15, 30};
        int px = x;
        for (int m : presets) {
            bool act = (st.autosave_interval_min == m);
            DrawPillBtn(g, hdc, {px, cy, px + 96, cy + 36}, "int_" + std::to_string(m),
                        std::to_string(m) + " min",
                        "Trigger a silent autosave every " + std::to_string(m) + " minutes.",
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 9.0f, f_bold_);
            px += 106;
        }

        cy += 50;

        // Autosave Retention Cap ("How many autosaves to keep")
        DrawTextUtf8(hdc, "How many autosaves to keep (auto-deletes oldest & screenshots)",
                     {x, cy, x + innerW, cy + 20}, T_SECONDARY, f_bold_);
        cy += 26;
        int caps[] = {5, 10, 15, 25, 50, 0};
        int rx = x;
        for (int c : caps) {
            bool act = (st.rotating_pool_cap == c);
            std::string lbl = (c == 0) ? "Keep All" : (std::to_string(c) + " saves");
            std::string tip = (c == 0)
                                  ? "Never auto-delete old autosaves."
                                  : ("Keep the newest " + std::to_string(c) + " unlocked autosaves; older ones & screenshots are deleted automatically.");
            int bw = (c == 0) ? 94 : 84;
            DrawPillBtn(g, hdc, {rx, cy, rx + bw, cy + 34}, "acap_" + std::to_string(c), lbl, tip,
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(130, 56, 189, 248) : C_HAIRLINE(), 9.0f, f_small_);
            rx += bw + 8;
        }

        cy += 50;
        g.DrawLine(&divPen, x, cy, x + innerW, cy);
        cy += 18;

        // Live Countdown + Save Now CTA
        int rem = mgr_.GetAutosaveRemainingSec();
        char cbuf[96];
        if (st.autosave_enabled) {
            std::snprintf(cbuf, sizeof(cbuf), "Next silent autosave in %02d:%02d", rem / 60, rem % 60);
        } else {
            std::snprintf(cbuf, sizeof(cbuf), "Autosave is currently paused");
        }
        DrawTextUtf8(hdc, cbuf, {x, cy, x + innerW - 150, cy + 24},
                     st.autosave_enabled ? T_GREEN : T_MUTED, f_title_);
        std::string capDesc = (st.rotating_pool_cap == 0)
                                  ? "Keeping all autosaves — Manual & ★ Favorites are never touched."
                                  : ("Keeping your last " + std::to_string(st.rotating_pool_cap) + " autosaves — Manual & ★ Favorites are never touched.");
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
        int w = area.right - area.left;
        int y = area.top;

        // Card 1: Folders & Runner (Save Folder + Runner Folder + Game Folder for official ttdb_ui artwork)
        RECT c1{area.left, y, area.right, y + 194};
        mission_art::FillRoundedRect(g, c1, 12.0f, C_CARD(), C_HAIRLINE());
        int x = c1.left + 20, cw = w - 40, cy = c1.top + 14;

        DrawTextUtf8(hdc, "Folders & Game Runner", {x, cy, x + 280, cy + 22}, T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, "Detected: " + mgr_.RunnerName() + (mgr_.IsViseInstalled() ? " (VISE Active)" : ""),
                     {x + 280, cy, x + cw, cy + 22}, T_ACCENT, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        cy += 28;

        // Save Root row
        DrawTextUtf8(hdc, "Save Folder", {x, cy, x + 110, cy + 26}, T_MUTED, f_small_);
        DrawTextUtf8(hdc, mgr_.SaveRoot().empty() ? "Not detected" : mgr_.SaveRoot().string(),
                     {x + 112, cy, x + cw - 246, cy + 26}, T_PRIMARY, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 238, cy, x + cw - 158, cy + 26}, "cfg_pick_saves", "Change",
                    "Pick a custom GTA 6 saves folder.", C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 152, cy, x + cw - 82, cy + 26}, "cfg_reset_saves", "Auto",
                    "Reset save folder to auto-detect.", C_CARD_SUB(), C_CARD_HOV(), T_MUTED, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 76, cy, x + cw, cy + 26}, "open_saves", "Open",
                    "Open live GTA 6 saves folder in Explorer.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 7.0f, f_small_);
        cy += 34;

        // Runner Dir row
        DrawTextUtf8(hdc, "Runner Folder", {x, cy, x + 110, cy + 26}, T_MUTED, f_small_);
        DrawTextUtf8(hdc, mgr_.RunnerDir().empty() ? "Auto-detected" : mgr_.RunnerDir().string(),
                     {x + 112, cy, x + cw - 246, cy + 26}, T_PRIMARY, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 238, cy, x + cw - 158, cy + 26}, "cfg_pick_runner", "Change",
                    "Pick your VODKA / LarpMoreBetter / VISE folder.", C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 152, cy, x + cw - 82, cy + 26}, "cfg_reset_runner", "Auto",
                    "Reset runner folder to auto-detect.", C_CARD_SUB(), C_CARD_HOV(), T_MUTED, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 76, cy, x + cw, cy + 26}, "cfg_open_ini", "INI",
                    "Open folder containing GTA6SaveManager.ini.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 7.0f, f_small_);
        cy += 34;

        // GTA 6 Game Dir row (for direct read-only official mission artwork from ttdb_ui.ttpf)
        fs::path ttdbP = mgr_.TtdbUiPath();
        DrawTextUtf8(hdc, "GTA 6 Game Art", {x, cy, x + 110, cy + 26}, T_MUTED, f_small_);
        DrawTextUtf8(hdc, ttdbP.empty() ? "Not found — click Change to point at your GTA 6 game folder" : ("✓ Official ttdb_ui.ttpf (" + ttdbP.parent_path().parent_path().parent_path().parent_path().string() + ")"),
                     {x + 112, cy, x + cw - 246, cy + 26}, ttdbP.empty() ? T_AMBER : T_GREEN, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 238, cy, x + cw - 158, cy + 26}, "cfg_pick_game", "Change",
                    "Pick your GTA 6 install folder (reads official mission artwork from data/ttdb/ui/ttdb_ui.ttpf).",
                    C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 152, cy, x + cw - 82, cy + 26}, "cfg_reset_game", "Auto",
                    "Auto-detect GTA 6 install folder for official mission artwork.", C_CARD_SUB(), C_CARD_HOV(), T_MUTED, C_HAIRLINE(), 7.0f, f_small_);
        DrawPillBtn(g, hdc, {x + cw - 76, cy, x + cw, cy + 26}, "open_art", "Cache",
                    "Open cached official & custom mission artwork folder.", C_CARD_SUB(), C_CARD_HOV(), T_ACCENT, C_HAIRLINE(), 7.0f, f_small_);
        cy += 36;

        DrawTextUtf8(hdc, "Official mission art is read directly from your local ttdb_ui.ttpf (zero game assets bundled) and cached in mission_art.",
                     {x, cy, x + cw, cy + 20}, T_MUTED, f_small_);

        // Card 2: Hotkeys
        y = c1.bottom + 12;
        RECT c2{area.left, y, area.right, y + 124};
        mission_art::FillRoundedRect(g, c2, 12.0f, C_CARD(), C_HAIRLINE());
        int hy = c2.top + 14;
        DrawTextUtf8(hdc, "Hotkeys", {x, hy, x + 220, hy + 22}, T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, "Tip: Switch from F2 if your runner uses F2 for cursor lock",
                     {x + 220, hy, x + cw, hy + 22}, T_MUTED, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        hy += 30;

        DrawTextUtf8(hdc, "Open Menu", {x, hy, x + 110, hy + 28}, T_SECONDARY, f_small_);
        const char* toggle_opts[] = {"F2", "F4", "F5", "F6", "F7", "F11", "Insert", "Home", "End"};
        int tx = x + 114;
        for (const char* k : toggle_opts) {
            bool act = (savemgr::ToUpperAscii(st.toggle_hotkey) == savemgr::ToUpperAscii(k));
            DrawPillBtn(g, hdc, {tx, hy, tx + 62, hy + 28}, std::string("hk_t_") + k, k,
                        std::string("Set menu hotkey to ") + k,
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 7.0f, f_small_);
            tx += 68;
        }
        hy += 38;

        DrawTextUtf8(hdc, "Autosave", {x, hy, x + 110, hy + 28}, T_SECONDARY, f_small_);
        const char* auto_opts[] = {"F8", "F6", "F7", "F11", "Pause", "ScrollLock"};
        int ax = x + 114;
        for (const char* k : auto_opts) {
            bool act = (savemgr::ToUpperAscii(st.autosave_hotkey) == savemgr::ToUpperAscii(k));
            int bw = (std::string(k).size() > 6) ? 84 : 62;
            DrawPillBtn(g, hdc, {ax, hy, ax + bw, hy + 28}, std::string("hk_a_") + k, k,
                        std::string("Set silent autosave toggle key to ") + k,
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 7.0f, f_small_);
            ax += bw + 6;
        }

        // Card 3: Storage Retention, Maintenance & Artwork
        y = c2.bottom + 12;
        RECT c3{area.left, y, area.right, y + 190};
        mission_art::FillRoundedRect(g, c3, 12.0f, C_CARD(), C_HAIRLINE());
        int my = c3.top + 14;
        uint64_t usage = savemgr::DirSizeBytes(mgr_.ArchivesDir()) + savemgr::DirSizeBytes(mgr_.ThumbnailsDir());
        DrawTextUtf8(hdc, "Storage Limit, Maintenance & Artwork", {x, my, x + 320, my + 22}, T_PRIMARY, f_head_);
        DrawTextUtf8(hdc, std::to_string(records_.size()) + " saves  •  " + savemgr::FormatBytes(usage) + " on disk",
                     {x + 320, my, x + cw, my + 22}, T_MUTED, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        my += 30;

        // Global Save Limit ("Max unlocked saves to keep")
        DrawTextUtf8(hdc, "Max Unlocked Saves", {x, my, x + 136, my + 28}, T_SECONDARY, f_small_);
        int max_opts[] = {25, 50, 100, 0};
        int mx = x + 142;
        for (int mc : max_opts) {
            bool act = (st.max_total_saves == mc);
            std::string lbl = (mc == 0) ? "Unlimited" : (std::to_string(mc) + " saves");
            std::string tip = (mc == 0)
                                  ? "Keep unlimited manual & backup saves (only autosaves rotate)."
                                  : ("Keep at most " + std::to_string(mc) + " unlocked saves total; oldest saves & screenshots auto-delete (★ Favorites always safe).");
            int bw = (mc == 0) ? 90 : 80;
            DrawPillBtn(g, hdc, {mx, my, mx + bw, my + 28}, "mcap_" + std::to_string(mc), lbl, tip,
                        act ? C_ACCENT_BG() : C_CARD_SUB(), act ? C_ACCENT_BG() : C_CARD_HOV(),
                        act ? T_ACCENT : T_SECONDARY,
                        act ? Gdiplus::Color(110, 56, 189, 248) : C_HAIRLINE(), 7.0f, f_small_);
            mx += bw + 6;
        }
        DrawTextUtf8(hdc, "★ Favorites are always protected", {mx + 10, my, x + cw, my + 28}, T_MUTED, f_small_);

        my += 42;

        DrawPillBtn(g, hdc, {x, my, x + 156, my + 34}, "hlth_verify", "Verify All Saves",
                    "Re-verify SHA-256 checksums across all archived saves.", C_CARD_SUB(), C_CARD_HOV(), T_PRIMARY, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 164, my, x + 314, my + 34}, "hlth_dedup", "Clean Duplicates",
                    "Move identical unlocked duplicates to Deleted Saves (never touches Favorites).", C_CARD_SUB(), C_CARD_HOV(), T_AMBER, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 322, my, x + 468, my + 34}, "hlth_reparse", "Refresh Save Info",
                    "Re-read mission, money, location, and vehicle info across all saves.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 476, my, x + 618, my + 34}, "open_arch", "Open Archives",
                    "Open your archived saves folder in Windows Explorer.", C_CARD_SUB(), C_CARD_HOV(), T_SECONDARY, C_HAIRLINE(), 8.0f, f_small_);
        DrawPillBtn(g, hdc, {x + 626, my, x + 780, my + 34}, "open_art", "Mission Art Folder",
                    "Open mission_art folder to view captured mission images or drop custom JPG/PNG art.", C_CARD_SUB(), C_CARD_HOV(), T_ACCENT, C_HAIRLINE(), 8.0f, f_small_);

        my += 48;
        DrawTextUtf8(hdc, "GTA 6 Enhanced Save Manager v4.0.0  •  Native C++20 Single-File .ASI  •  MIT Open Source  •  github.com/Observe-1/gta6-auto-n-save-manager",
                     {x, my, x + cw, my + 22}, T_MUTED, f_small_);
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
        if (id == "tab_saves") { tab_ = Tab::Saves; RefreshData(); }
        else if (id == "tab_auto") { tab_ = Tab::Autosave; }
        else if (id == "tab_hist") { tab_ = Tab::History; RefreshData(); }
        else if (id == "tab_cfg") { tab_ = Tab::Settings; RefreshData(); }
        else if (id == "hist_tl") { history_show_deleted_ = false; }
        else if (id == "hist_bin") { history_show_deleted_ = true; RefreshData(); }
        else if (id == "toggle_meta") { show_metadata_ = !show_metadata_; }
        else if (id == "toggle_hero_art") { hero_prefer_official_art_ = !hero_prefer_official_art_; }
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
            status_banner_ = "Silent Autosave hotkey set to " + k + ".";
        } else if (id.rfind("flt_", 0) == 0) {
            filter_ = id.substr(4);
            scroll_offset_ = 0;
        } else if (id.rfind("sel_", 0) == 0) {
            selected_id_ = id.substr(4);
        } else if (id == "sync_now") {
            int n = mgr_.SyncLiveSaves(false);
            status_banner_ = n > 0 ? ("Synced " + std::to_string(n) + " new save(s).") : "All saves are up to date.";
            RefreshData();
        } else if (id == "snapshot") {
            int n = mgr_.SyncLiveSaves(true, "Manual Snapshot");
            status_banner_ = n > 0 ? "Snapshot saved & verified." : "No live save found to snapshot.";
            RefreshData();
        } else if (id == "toggle_auto") {
            auto s = mgr_.GetSettings();
            mgr_.SetAutosaveEnabled(!s.autosave_enabled);
            status_banner_ = s.autosave_enabled ? "Silent Autosave paused." : "Silent Autosave enabled.";
        } else if (id == "auto_now") {
            mgr_.TriggerSilentAutosaveNow();
            status_banner_ = "Silent autosave triggered.";
            RefreshData();
        } else if (id.rfind("int_", 0) == 0) {
            int mins = std::atoi(id.c_str() + 4);
            mgr_.SetAutosaveInterval(mins);
            status_banner_ = "Autosave interval set to " + std::to_string(mins) + " min.";
        } else if (id.rfind("acap_", 0) == 0) {
            int cap = std::atoi(id.c_str() + 5);
            int pruned = mgr_.SetAutosavePoolCap(cap);
            status_banner_ = (cap == 0)
                                 ? "Autosave limit set to Keep All."
                                 : ("Keeping last " + std::to_string(cap) + " autosaves" +
                                    (pruned > 0 ? (" (" + std::to_string(pruned) + " old autosave(s) & screenshots removed).") : "."));
            img_cache_.Clear();
            RefreshData();
        } else if (id.rfind("mcap_", 0) == 0) {
            int cap = std::atoi(id.c_str() + 5);
            int pruned = mgr_.SetMaxTotalSaves(cap);
            status_banner_ = (cap == 0)
                                 ? "Global save limit set to Unlimited."
                                 : ("Keeping max " + std::to_string(cap) + " unlocked saves" +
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
            mgr_.LoadIntoGame(selected_id_, msg);
            status_banner_ = msg;
            RefreshData();
        } else if (id == "undo_load") {
            std::string msg;
            mgr_.UndoLastLoad(msg);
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
                if (wp == VK_ESCAPE) { self->ToggleVisible(); return 0; }
                break;
            case WM_TIMER:
                if (wp == 2) {
                    if (self->toast_ticks_left_ > 0) {
                        if (--self->toast_ticks_left_ == 0 && self->toast_hwnd_) {
                            ShowWindow(self->toast_hwnd_, SW_HIDE);
                        }
                    }
                    if (self->visible_ && self->tab_ == Tab::Autosave) {
                        InvalidateRect(h, nullptr, FALSE);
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
                mission_art::FillRoundedRect(g, rc, 10.0f, C_HEADER(), C_HAIRLINE());
                Gdiplus::SolidBrush dot(C_GREEN());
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
