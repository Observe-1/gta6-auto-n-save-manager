#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

#include "save_manager.h"

namespace ui_overlay {

// Dark Fluent Palette (matches V3 Vice/Leonida theme)
constexpr COLORREF kBg        = RGB(14, 17, 23);
constexpr COLORREF kSidebar   = RGB(18, 22, 30);
constexpr COLORREF kSurface   = RGB(24, 29, 39);
constexpr COLORREF kSurfaceHi = RGB(33, 40, 54);
constexpr COLORREF kBorder    = RGB(48, 57, 74);
constexpr COLORREF kAccent    = RGB(0, 198, 255);    // Vice Cyan
constexpr COLORREF kMagenta   = RGB(236, 72, 153);   // Vice Neon Pink
constexpr COLORREF kGreen     = RGB(34, 197, 94);
constexpr COLORREF kAmber     = RGB(245, 158, 11);
constexpr COLORREF kRed       = RGB(239, 68, 68);
constexpr COLORREF kText      = RGB(241, 245, 249);
constexpr COLORREF kMuted     = RGB(148, 163, 184);

enum class Tab { Library = 0, Timeline, Autosave, Health, RestoreBin, Settings, About };

struct HitButton {
    RECT rc{};
    std::string id;
    std::string tooltip;
};

class NativeOverlayUI {
public:
    NativeOverlayUI(savemgr::SaveManager& mgr, HINSTANCE hInst)
        : mgr_(mgr), hInst_(hInst) {}

    ~NativeOverlayUI() { Stop(); }

    void RunMessageLoop(std::atomic<bool>& keep_running) {
        HMODULE hXinput = LoadLibraryW(L"xinput1_4.dll");
        if (!hXinput) hXinput = LoadLibraryW(L"xinput9_1_0.dll");
        using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
        auto pXInputGetState = hXinput ? (XInputGetStateFn)GetProcAddress(hXinput, "XInputGetState") : nullptr;

        RegisterClasses();
        CreateMainWindow();
        CreateToastWindow();

        SetTimer(hwnd_, 1, 250, nullptr);   // Hotkey + UI refresh timer
        SetTimer(hwnd_, 2, 1000, nullptr);  // Toast + countdown refresh

        bool prev_f2 = false;
        bool prev_f8 = false;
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

            // Poll configurable toggle & silent autosave hotkeys (plus Xbox LB + D-Pad Down)
            int toggle_vk = mgr_.GetToggleHotkeyVk();
            int auto_vk = mgr_.GetAutosaveHotkeyVk();
            bool f2 = (GetAsyncKeyState(toggle_vk) & 0x8000) != 0;
            bool f8 = (GetAsyncKeyState(auto_vk) & 0x8000) != 0;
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

            if ((f2 && !prev_f2) || (combo && !prev_combo)) {
                ToggleVisible();
            }
            if (f8 && !prev_f8) {
                auto s = mgr_.GetSettings();
                mgr_.SetAutosaveEnabled(!s.autosave_enabled);
                ShowToast(s.autosave_enabled ? "Silent Autosave: OFF" : "Silent Autosave: ON");
                if (visible_) InvalidateRect(hwnd_, nullptr, FALSE);
            }
            prev_f2 = f2;
            prev_f8 = f8;
            prev_combo = combo;

            // Check pending toasts from background watcher/autosaver
            std::string toast = mgr_.GetLastToast();
            if (!toast.empty()) ShowToast(toast);

            Sleep(25);
        }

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
            // Center on primary monitor
            int sw = GetSystemMetrics(SM_CXSCREEN);
            int sh = GetSystemMetrics(SM_CYSCREEN);
            int w = std::min(1180, sw - 80);
            int h = std::min(720, sh - 80);
            SetWindowPos(hwnd_, HWND_TOPMOST, (sw - w) / 2, (sh - h) / 2, w, h, SWP_SHOWWINDOW);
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
        SetWindowPos(toast_hwnd_, HWND_TOPMOST, sw - 420, 28, 392, 46,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(toast_hwnd_, nullptr, FALSE);
    }

private:
    savemgr::SaveManager& mgr_;
    HINSTANCE hInst_;
    HWND hwnd_ = nullptr;
    HWND toast_hwnd_ = nullptr;
    bool visible_ = false;
    Tab tab_ = Tab::Library;
    std::string filter_ = "All";  // All | Favorites | Manual | Autosave
    std::vector<savemgr::SaveRecord> records_;
    std::vector<savemgr::SaveRecord> bin_records_;
    std::vector<savemgr::LiveSlotSummary> live_slots_;
    std::string selected_id_;
    std::string compare_id_;
    int scroll_offset_ = 0;
    std::string status_banner_;
    std::string hovered_btn_;
    std::string active_tooltip_;
    POINT mouse_pt_{};
    std::vector<HitButton> buttons_;

    std::string toast_text_;
    int toast_ticks_left_ = 0;

    HFONT f_title_ = nullptr;
    HFONT f_head_ = nullptr;
    HFONT f_body_ = nullptr;
    HFONT f_bold_ = nullptr;
    HFONT f_small_ = nullptr;

    void EnsureFonts() {
        if (f_body_) return;
        f_title_ = CreateFontW(-20, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_head_  = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_body_  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_bold_  = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        f_small_ = CreateFontW(-11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }

    void RegisterClasses() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MainWndProc;
        wc.hInstance = hInst_;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hIcon = LoadIconW(hInst_, MAKEINTRESOURCEW(101));
        wc.lpszClassName = L"GTA6SaveMgrNativeOverlayV3";
        RegisterClassExW(&wc);

        WNDCLASSEXW tc{};
        tc.cbSize = sizeof(tc);
        tc.lpfnWndProc = ToastWndProc;
        tc.hInstance = hInst_;
        tc.lpszClassName = L"GTA6SaveMgrNativeToastV3";
        RegisterClassExW(&tc);
    }

    void CreateMainWindow() {
        EnsureFonts();
        hwnd_ = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_APPWINDOW,
            L"GTA6SaveMgrNativeOverlayV3",
            L"GTA 6 Enhanced Save Manager v3.2.0",
            WS_POPUP,
            100, 100, 1160, 700,
            nullptr, nullptr, hInst_, this);
        SetLayeredWindowAttributes(hwnd_, 0, 245, LWA_ALPHA);
    }

    void CreateToastWindow() {
        toast_hwnd_ = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            L"GTA6SaveMgrNativeToastV3",
            L"",
            WS_POPUP,
            0, 0, 392, 46,
            nullptr, nullptr, hInst_, this);
        SetLayeredWindowAttributes(toast_hwnd_, 0, 232, LWA_ALPHA);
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
            if (filter_ == "Favorites" && !r.is_favorite) continue;
            if (filter_ == "Manual" && r.category != "Manual" && r.category != "Mission Backup") continue;
            if (filter_ == "Autosave" && r.category != "Autosave") continue;
            out.push_back(r);
        }
        return out;
    }

    static void FillSolid(HDC hdc, RECT rc, COLORREF col) {
        HBRUSH b = CreateSolidBrush(col);
        FillRect(hdc, &rc, b);
        DeleteObject(b);
    }

    static void DrawRoundBox(HDC hdc, RECT rc, COLORREF fill, COLORREF border, int radius = 8) {
        HBRUSH br = CreateSolidBrush(fill);
        HPEN pen = CreatePen(PS_SOLID, 1, border);
        HGDIOBJ ob = SelectObject(hdc, br);
        HGDIOBJ op = SelectObject(hdc, pen);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(br);
        DeleteObject(pen);
    }

    void DrawTextUtf8(HDC hdc, const std::string& text, RECT rc, COLORREF col, HFONT font, UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) {
        SetTextColor(hdc, col);
        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, font);
        std::wstring ws = savemgr::WideFromUtf8(text);
        DrawTextW(hdc, ws.c_str(), (int)ws.size(), &rc, fmt);
    }

    void AddBtn(HDC hdc, RECT rc, const std::string& id, const std::string& label,
                const std::string& tooltip, COLORREF bg, COLORREF fg, COLORREF border = kBorder) {
        bool hov = (hovered_btn_ == id);
        COLORREF fill = hov ? RGB(std::min(255, (int)GetRValue(bg) + 18),
                                  std::min(255, (int)GetGValue(bg) + 18),
                                  std::min(255, (int)GetBValue(bg) + 18)) : bg;
        DrawRoundBox(hdc, rc, fill, hov ? kAccent : border, 7);
        DrawTextUtf8(hdc, label, rc, fg, f_bold_, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        buttons_.push_back({rc, id, tooltip});
    }

    void PaintMain(HDC screenDc) {
        RECT cr{};
        GetClientRect(hwnd_, &cr);
        int W = cr.right, H = cr.bottom;
        HDC hdc = CreateCompatibleDC(screenDc);
        HBITMAP bmp = CreateCompatibleBitmap(screenDc, W, H);
        HGDIOBJ oldBmp = SelectObject(hdc, bmp);

        buttons_.clear();
        FillSolid(hdc, cr, kBg);

        // Outer border
        DrawRoundBox(hdc, {0, 0, W, H}, kBg, kBorder, 10);

        // ---- Top Action Strip (height 56) ----
        RECT topBar{1, 1, W - 1, 56};
        FillSolid(hdc, topBar, kSidebar);
        DrawTextUtf8(hdc, "GTA 6 ENHANCED SAVE MANAGER", {20, 8, 320, 32}, kText, f_title_);
        std::string toggle_hk = mgr_.GetToggleHotkey();
        std::string auto_hk = mgr_.GetAutosaveHotkey();
        std::string subtitle = std::string("v") + savemgr::kAppVersion + " Native ASI  |  " +
                               mgr_.RunnerName() + "  |  Press " + toggle_hk + " or LB+Down anytime";
        DrawTextUtf8(hdc, subtitle, {20, 32, 470, 50}, kMuted, f_small_);

        auto st = mgr_.GetSettings();
        int bx = W - 18;
        auto place_top_btn = [&](int bw, const std::string& id, const std::string& lbl,
                                 const std::string& tip, COLORREF bg, COLORREF fg) {
            bx -= bw;
            AddBtn(hdc, {bx, 12, bx + bw, 44}, id, lbl, tip, bg, fg);
            bx -= 8;
        };

        place_top_btn(88, "hide", "Hide (" + toggle_hk + ")", "Close this in-game overlay and return to GTA 6.", kSurfaceHi, kText);
        place_top_btn(108, "open_arch", "Archives Dir", "Open your verified save archives folder in Windows Explorer.", kSurface, kText);
        place_top_btn(98, "open_saves", "Saves Dir", "Open your live GTA 6 save folder in Windows Explorer.", kSurface, kText);
        place_top_btn(130, "toggle_auto", st.autosave_enabled ? "Autosave: ON" : "Autosave: OFF",
                      "Toggle 100% silent background timed autosaving (zero pause menu, works in combat).",
                      st.autosave_enabled ? RGB(20, 83, 45) : kSurface,
                      st.autosave_enabled ? kGreen : kMuted);
        if (mgr_.HasUndoAvailable()) {
            place_top_btn(126, "undo_load", "Undo Last Load",
                          "Instantly roll back to the automatic Pre-Swap Backup from your last Load.",
                          RGB(120, 53, 15), kAmber);
        }
        place_top_btn(122, "snapshot", "+ Snapshot Now",
                      "Immediately archive & SHA-256 verify your current live GTA 6 save.",
                      RGB(14, 116, 144), kText);

        // ---- Left Sidebar (width 200) ----
        RECT sb{1, 57, 200, H - 30};
        FillSolid(hdc, sb, kSidebar);
        struct NavItem { Tab t; const char* id; const char* lbl; const char* tip; };
        NavItem navs[] = {
            {Tab::Library,    "tab_lib",  "Save Library",    "Browse unlimited archived saves, inspect decoded stats, and Load into GTA 6."},
            {Tab::Timeline,   "tab_time", "Story Timeline",  "Chronological mission milestones with completion % and money deltas."},
            {Tab::Autosave,   "tab_auto", "Silent Autosave", "Configure background & VISE native _REQUEST_AUTO_SAVE intervals."},
            {Tab::Health,     "tab_hlth", "Library Health",  "Verify all SHA-256 checksums, clean duplicates, and refresh metadata."},
            {Tab::RestoreBin, "tab_bin",  "Restore Bin",     "Recover soft-deleted saves (last 20 / 30-day retention)."},
            {Tab::Settings,   "tab_cfg",  "Settings",        "Configure save root, runner/VISE directory, and hotkeys."},
            {Tab::About,      "tab_abt",  "About v3.2.0",    "Version details, hotkeys, and multi-runner ASI info."},
        };
        int ny = 74;
        for (const auto& n : navs) {
            bool active = (tab_ == n.t);
            AddBtn(hdc, {14, ny, 186, ny + 38}, n.id, n.lbl, n.tip,
                   active ? RGB(15, 76, 108) : kSidebar,
                   active ? kAccent : kText,
                   active ? kAccent : kSidebar);
            ny += 46;
        }

        // Live status summary box at bottom of sidebar
        RECT liveBox{14, H - 154, 186, H - 42};
        DrawRoundBox(hdc, liveBox, kSurface, kBorder, 8);
        DrawTextUtf8(hdc, "LIVE IN GTA 6 NOW", {24, liveBox.top + 8, 178, liveBox.top + 24}, kAccent, f_small_);
        if (!live_slots_.empty()) {
            const auto& ls = live_slots_[0];
            std::string m = ls.info.chapter_or_mission.empty() ? ls.sarc_name : ls.info.chapter_or_mission;
            DrawTextUtf8(hdc, m, {24, liveBox.top + 28, 178, liveBox.top + 46}, kText, f_bold_);
            char pbuf[64];
            std::snprintf(pbuf, sizeof(pbuf), "%.2f%%  |  %s", ls.info.completion_pct,
                          ls.info.has_money ? asav::FormatMoney(ls.info.money).c_str() : "N/A");
            DrawTextUtf8(hdc, pbuf, {24, liveBox.top + 48, 178, liveBox.top + 66}, kGreen, f_small_);
            DrawTextUtf8(hdc, ls.is_archived ? "Status: Archived & Verified" : "Status: New save detected",
                         {24, liveBox.top + 70, 178, liveBox.top + 88},
                         ls.is_archived ? kMuted : kAmber, f_small_);
        } else {
            DrawTextUtf8(hdc, "Waiting for live saves...", {24, liveBox.top + 36, 178, liveBox.top + 56}, kMuted, f_small_);
        }
        DrawTextUtf8(hdc, mgr_.IsViseInstalled() ? "VISE Native: ACTIVE" : "Mode: Silent Archiver",
                     {24, liveBox.top + 90, 178, liveBox.top + 106},
                     mgr_.IsViseInstalled() ? kGreen : kMuted, f_small_);

        // ---- Main Content Area ----
        RECT content{212, 66, W - 14, H - 34};
        if (tab_ == Tab::Library) PaintLibrary(hdc, content);
        else if (tab_ == Tab::Timeline) PaintTimeline(hdc, content);
        else if (tab_ == Tab::Autosave) PaintAutosave(hdc, content);
        else if (tab_ == Tab::Health) PaintHealth(hdc, content);
        else if (tab_ == Tab::RestoreBin) PaintRestoreBin(hdc, content);
        else if (tab_ == Tab::Settings) PaintSettings(hdc, content);
        else PaintAbout(hdc, content);

        // ---- Bottom Status & Tooltip Bar ----
        RECT bot{1, H - 29, W - 1, H - 1};
        FillSolid(hdc, bot, kSidebar);
        std::string footer = !active_tooltip_.empty() ? ("Tip: " + active_tooltip_)
                             : (!status_banner_.empty() ? status_banner_
                                : ("Hover any button for help  |  " + toggle_hk + " / LB+Down: Toggle Menu  |  " + auto_hk + ": Toggle Silent Autosave"));
        DrawTextUtf8(hdc, footer, {14, bot.top + 4, W - 14, bot.bottom - 2},
                     !active_tooltip_.empty() ? kAccent : kMuted, f_small_);

        BitBlt(screenDc, 0, 0, W, H, hdc, 0, 0, SRCCOPY);
        SelectObject(hdc, oldBmp);
        DeleteObject(bmp);
        DeleteDC(hdc);
    }

    void PaintLibrary(HDC hdc, RECT area) {
        int listW = (area.right - area.left) * 52 / 100;
        RECT left{area.left, area.top, area.left + listW - 8, area.bottom};
        RECT right{area.left + listW + 4, area.top, area.right, area.bottom};

        // Filter pills
        const char* flts[] = {"All", "Favorites", "Manual", "Autosave"};
        int fx = left.left;
        for (const char* fl : flts) {
            bool act = (filter_ == fl);
            AddBtn(hdc, {fx, left.top, fx + 92, left.top + 30}, std::string("flt_") + fl, fl,
                   std::string("Filter save library by ") + fl + " slots.",
                   act ? RGB(15, 76, 108) : kSurface, act ? kAccent : kText, act ? kAccent : kBorder);
            fx += 98;
        }
        AddBtn(hdc, {left.right - 92, left.top, left.right, left.top + 30}, "sync_now", "Sync Live",
               "Scan live GTA 6 save directory now and archive any new save versions.", kSurface, kText);

        auto items = FilteredRecords();
        int y = left.top + 40;
        int rowH = 62;
        int visibleRows = std::max(1, (int)(left.bottom - y) / (rowH + 6));
        scroll_offset_ = std::clamp(scroll_offset_, 0, std::max(0, (int)items.size() - visibleRows));

        if (items.empty()) {
            DrawRoundBox(hdc, {left.left, y, left.right, y + 84}, kSurface, kBorder, 8);
            DrawTextUtf8(hdc, "No archived saves in this filter yet. Click '+ Snapshot Now' or 'Sync Live'.",
                         {left.left + 16, y + 18, left.right - 16, y + 66}, kMuted, f_body_);
        } else {
            for (int i = scroll_offset_; i < (int)items.size() && y + rowH <= left.bottom; ++i) {
                const auto& r = items[(size_t)i];
                bool sel = (r.id == selected_id_);
                RECT card{left.left, y, left.right, y + rowH};
                DrawRoundBox(hdc, card, sel ? kSurfaceHi : kSurface, sel ? kAccent : kBorder, 8);

                std::string title = r.slot_label() + "  " + (r.is_favorite ? "[*] " : "") + r.display_name;
                DrawTextUtf8(hdc, title, {card.left + 12, card.top + 8, card.right - 110, card.top + 28}, kText, f_bold_);
                DrawTextUtf8(hdc, r.category + (r.is_locked ? " [LOCKED]" : ""),
                             {card.right - 110, card.top + 8, card.right - 10, card.top + 28},
                             r.is_favorite ? kAmber : kMuted, f_small_, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

                char sub[192];
                std::snprintf(sub, sizeof(sub), "%.2f%%  |  %s  |  %s  |  %s",
                              r.info.completion_pct,
                              r.info.has_money ? asav::FormatMoney(r.info.money).c_str() : "N/A",
                              r.info.has_playtime ? asav::FormatPlaytime(r.info.playtime_seconds).c_str() : "N/A",
                              r.archived_at.c_str());
                DrawTextUtf8(hdc, sub, {card.left + 12, card.top + 32, card.right - 12, card.top + 52}, kMuted, f_small_);

                buttons_.push_back({card, "sel_" + r.id, "Select save " + r.slot_label() + " to inspect full stats or load into GTA 6."});
                y += rowH + 6;
            }
        }

        // ---- Right Contextual Save Inspector ----
        DrawRoundBox(hdc, right, kSurface, kBorder, 10);
        savemgr::SaveRecord rec;
        if (!mgr_.GetRecordById(selected_id_, rec)) {
            DrawTextUtf8(hdc, "Select a save on the left to inspect its decoded gameplay snapshot.",
                         {right.left + 20, right.top + 40, right.right - 20, right.top + 80}, kMuted, f_body_);
            return;
        }

        int rx = right.left + 16, rw = right.right - right.left - 32;
        int ry = right.top + 14;
        DrawTextUtf8(hdc, rec.slot_label() + "  |  " + rec.category + (rec.is_locked ? "  [LOCKED]" : ""),
                     {rx, ry, rx + rw, ry + 18}, kAccent, f_small_);
        ry += 20;
        DrawTextUtf8(hdc, rec.display_name, {rx, ry, rx + rw, ry + 28}, kText, f_title_);
        ry += 32;

        // Completion Progress Bar
        DrawRoundBox(hdc, {rx, ry, rx + rw, ry + 16}, kBg, kBorder, 6);
        int fillW = (int)(rw * std::clamp(rec.info.completion_pct, 0.0, 100.0) / 100.0);
        if (fillW > 4) DrawRoundBox(hdc, {rx, ry, rx + fillW, ry + 16}, kAccent, kAccent, 6);
        char pctLbl[48];
        std::snprintf(pctLbl, sizeof(pctLbl), "Story Completion: %.2f%%", rec.info.completion_pct);
        DrawTextUtf8(hdc, pctLbl, {rx, ry + 20, rx + rw, ry + 36}, kText, f_small_);
        ry += 44;

        // Primary CTA: Load into GTA 6
        AddBtn(hdc, {rx, ry, rx + rw, ry + 38}, "load_sel", "LOAD THIS SAVE INTO GTA 6 (Auto-Backs Up Live Save First)",
               "Atomically swaps this verified archive into your live GTA 6 slot after backing up your active save.",
               RGB(21, 128, 61), kText, kGreen);
        ry += 46;

        // Secondary action row
        int b3 = (rw - 12) / 3;
        AddBtn(hdc, {rx, ry, rx + b3, ry + 30}, "fav_sel", rec.is_favorite ? "Unfavorite" : "Favorite & Lock",
               "Pin to top and protect from rotating autosave eviction or accidental deletion.", kSurfaceHi, kAmber);
        AddBtn(hdc, {rx + b3 + 6, ry, rx + 2 * b3 + 6, ry + 30}, "cmp_sel",
               compare_id_ == rec.id ? "Comparing..." : "Pin for Diff",
               "Pin this save to compare money, completion %, and playtime deltas against another save.", kSurfaceHi, kAccent);
        AddBtn(hdc, {rx + 2 * b3 + 12, ry, rx + rw, ry + 30}, "del_sel", "Soft Delete",
               "Move unlocked save to the Restore Bin (recoverable for 30 days / last 20 deletes).",
               RGB(127, 29, 29), kText, kRed);
        ry += 40;

        // 2x2 KPI Tiles
        int kw = (rw - 8) / 2;
        auto draw_kpi = [&](int x, int y0, const char* k, const std::string& v, COLORREF vc) {
            DrawRoundBox(hdc, {x, y0, x + kw, y0 + 50}, kBg, kBorder, 7);
            DrawTextUtf8(hdc, k, {x + 10, y0 + 6, x + kw - 8, y0 + 22}, kMuted, f_small_);
            DrawTextUtf8(hdc, v, {x + 10, y0 + 22, x + kw - 8, y0 + 44}, vc, f_bold_);
        };
        draw_kpi(rx, ry, "MONEY / CASH", rec.info.has_money ? asav::FormatMoney(rec.info.money) : "Unavailable", kGreen);
        draw_kpi(rx + kw + 8, ry, "TOTAL PLAYTIME", rec.info.has_playtime ? asav::FormatPlaytime(rec.info.playtime_seconds) : "Unavailable", kText);
        ry += 58;
        draw_kpi(rx, ry, "LOCATION", rec.info.in_game_location.empty() ? "Unavailable" : rec.info.in_game_location, kAccent);
        draw_kpi(rx + kw + 8, ry, "STATUS / CLOCK", rec.info.wanted_status.empty() ? "Unavailable" : rec.info.wanted_status, kText);
        ry += 62;

        // Detailed read-only fields
        auto kv_line = [&](const char* k, const std::string& v) {
            if (ry + 20 > right.bottom - 10) return;
            DrawTextUtf8(hdc, k, {rx, ry, rx + 118, ry + 18}, kMuted, f_small_);
            DrawTextUtf8(hdc, v, {rx + 122, ry, rx + rw, ry + 18}, kText, f_small_);
            ry += 20;
        };
        std::string vehs;
        for (size_t i = 0; i < rec.info.garage_vehicles.size(); ++i) {
            if (i) vehs += ", ";
            vehs += rec.info.garage_vehicles[i];
        }
        kv_line("Format:", rec.info.format_label);
        kv_line("Saved At:", rec.info.save_timestamp.empty() ? rec.archived_at : rec.info.save_timestamp);
        kv_line("SHA-256:", rec.checksum_status + " (" + rec.sha256.substr(0, 16) + "...)");
        kv_line("Garage Vehicles:", vehs.empty() ? "None / Unavailable" : vehs);
        kv_line("Outfits / Loadout:", rec.info.outfit_loadout.empty() ? "Unavailable" : rec.info.outfit_loadout);
        if (!rec.notes.empty()) kv_line("Notes:", rec.notes);

        // Inline Diff Box if another save is pinned for compare
        savemgr::SaveRecord cmp;
        if (!compare_id_.empty() && compare_id_ != rec.id && mgr_.GetRecordById(compare_id_, cmp) && ry + 58 <= right.bottom - 8) {
            ry += 6;
            DrawRoundBox(hdc, {rx, ry, rx + rw, ry + 54}, RGB(20, 32, 48), kAccent, 7);
            DrawTextUtf8(hdc, "DIFF vs " + cmp.slot_label() + " (" + cmp.display_name + ")",
                         {rx + 10, ry + 6, rx + rw - 10, ry + 24}, kAccent, f_small_);
            char dbuf[160];
            std::snprintf(dbuf, sizeof(dbuf), "Completion: %+.2f%%   |   Money: %s   |   Playtime: %+lldm",
                          rec.info.completion_pct - cmp.info.completion_pct,
                          asav::FormatMoney(rec.info.money - cmp.info.money).c_str(),
                          (long long)((rec.info.playtime_seconds - cmp.info.playtime_seconds) / 60));
            DrawTextUtf8(hdc, dbuf, {rx + 10, ry + 26, rx + rw - 10, ry + 46}, kText, f_bold_);
        }
    }

    void PaintTimeline(HDC hdc, RECT area) {
        DrawTextUtf8(hdc, "STORY PROGRESSION TIMELINE", {area.left, area.top, area.right, area.top + 26}, kText, f_title_);
        DrawTextUtf8(hdc, "Chronological mission milestones automatically tracked as you progress through Leonida.",
                     {area.left, area.top + 26, area.right, area.top + 44}, kMuted, f_small_);
        auto items = mgr_.ListRecords(false);
        std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.slot_number < b.slot_number; });
        int y = area.top + 56;
        double prev_pct = 0.0;
        int64_t prev_money = 0;
        bool first = true;
        for (const auto& r : items) {
            if (y + 52 > area.bottom) break;
            DrawRoundBox(hdc, {area.left, y, area.right, y + 48}, kSurface, kBorder, 7);
            DrawTextUtf8(hdc, r.slot_label() + "  " + r.display_name, {area.left + 14, y + 6, area.left + 400, y + 24}, kText, f_bold_);
            char dline[200];
            if (first) {
                std::snprintf(dline, sizeof(dline), "%.2f%%  |  %s  |  %s",
                              r.info.completion_pct, asav::FormatMoney(r.info.money).c_str(), r.archived_at.c_str());
            } else {
                std::snprintf(dline, sizeof(dline), "%.2f%% (%+.2f%%)  |  %s (%s)  |  %s",
                              r.info.completion_pct, r.info.completion_pct - prev_pct,
                              asav::FormatMoney(r.info.money).c_str(),
                              asav::FormatMoney(r.info.money - prev_money).c_str(), r.archived_at.c_str());
            }
            DrawTextUtf8(hdc, dline, {area.left + 14, y + 25, area.right - 14, y + 43}, kAccent, f_small_);
            prev_pct = r.info.completion_pct;
            prev_money = r.info.money;
            first = false;
            y += 54;
        }
    }

    void PaintAutosave(HDC hdc, RECT area) {
        auto st = mgr_.GetSettings();
        DrawTextUtf8(hdc, "100% SILENT BACKGROUND AUTOSAVE ENGINE", {area.left, area.top, area.right, area.top + 26}, kText, f_title_);
        DrawTextUtf8(hdc, "Never pauses GTA 6, never sends keyboard macros, and works while moving, driving, or in combat.",
                     {area.left, area.top + 26, area.right, area.top + 44}, kMuted, f_small_);

        RECT card{area.left, area.top + 56, area.right, area.top + 290};
        DrawRoundBox(hdc, card, kSurface, kBorder, 10);
        int x = card.left + 20, y = card.top + 18;

        AddBtn(hdc, {x, y, x + 220, y + 38}, "toggle_auto",
               st.autosave_enabled ? "AUTOSAVE IS ON (Click to Pause)" : "AUTOSAVE IS OFF (Click to Enable)",
               "Enable or disable timed silent autosaving.",
               st.autosave_enabled ? RGB(20, 83, 45) : kSurfaceHi,
               st.autosave_enabled ? kGreen : kText, st.autosave_enabled ? kGreen : kBorder);

        AddBtn(hdc, {x + 236, y, x + 430, y + 38}, "auto_now", "Trigger Silent Autosave Now",
               "Run a silent autosave right now without interrupting gameplay.", RGB(14, 116, 144), kText);

        y += 54;
        DrawTextUtf8(hdc, "Timer Interval Preset (minutes):", {x, y, x + 260, y + 20}, kMuted, f_small_);
        y += 24;
        int presets[] = {2, 5, 10, 15, 30};
        int px = x;
        for (int m : presets) {
            bool act = (st.autosave_interval_min == m);
            AddBtn(hdc, {px, y, px + 76, y + 32}, "int_" + std::to_string(m), std::to_string(m) + " min",
                   "Set silent autosave timer interval to " + std::to_string(m) + " minutes.",
                   act ? RGB(15, 76, 108) : kBg, act ? kAccent : kText, act ? kAccent : kBorder);
            px += 84;
        }
        y += 48;

        int rem = mgr_.GetAutosaveRemainingSec();
        char cbuf[160];
        std::snprintf(cbuf, sizeof(cbuf), "Next Autosave: %s   |   Status: %s   |   Rotating Pool Cap: %d saves",
                      st.autosave_enabled ? (std::to_string(rem / 60) + "m " + std::to_string(rem % 60) + "s").c_str() : "Disabled",
                      mgr_.GetAutosaveStatus().c_str(), st.rotating_pool_cap);
        DrawTextUtf8(hdc, cbuf, {x, y, card.right - 20, y + 22}, kAccent, f_bold_);
        y += 28;
        DrawTextUtf8(hdc, mgr_.IsViseInstalled()
                              ? "Backend: VISE Native Luau (_REQUEST_AUTO_SAVE 0x84760FFBBA83E5AF) — true engine silent saves!"
                              : "Backend: Zero-Dependency Silent Background Archiver (install VISE in your runner for direct engine saves).",
                     {x, y, card.right - 20, y + 22}, kMuted, f_small_);
    }

    void PaintHealth(HDC hdc, RECT area) {
        DrawTextUtf8(hdc, "LIBRARY HEALTH & MAINTENANCE", {area.left, area.top, area.right, area.top + 26}, kText, f_title_);
        DrawTextUtf8(hdc, "Verify SHA-256 integrity, safely deduplicate unlocked archives, and inspect storage usage.",
                     {area.left, area.top + 26, area.right, area.top + 44}, kMuted, f_small_);

        int y = area.top + 60;
        uint64_t usage = savemgr::DirSizeBytes(mgr_.ArchivesDir());
        DrawRoundBox(hdc, {area.left, y, area.right, y + 54}, kSurface, kBorder, 8);
        DrawTextUtf8(hdc, "Total Archive Disk Usage: " + savemgr::FormatBytes(usage) +
                              "  |  Active Slots: " + std::to_string(records_.size()) +
                              "  |  Restore Bin: " + std::to_string(bin_records_.size()),
                     {area.left + 16, y + 14, area.right - 16, y + 40}, kText, f_bold_);
        y += 68;

        AddBtn(hdc, {area.left, y, area.left + 250, y + 38}, "hlth_verify", "Verify All SHA-256 Checksums",
               "Re-hash every archived save folder on disk to guarantee zero bit-rot or corruption.", RGB(14, 116, 144), kText);
        AddBtn(hdc, {area.left + 264, y, area.left + 514, y + 38}, "hlth_dedup", "Deduplicate Unlocked Archives",
               "Safely moves identical unlocked duplicates to Restore Bin (never touches Favorites or Locked saves).", kSurfaceHi, kAmber);
        AddBtn(hdc, {area.left + 528, y, area.left + 760, y + 38}, "hlth_reparse", "Re-Parse All Save Metadata",
               "Re-decode mission, money, vehicles, and outfits across all archived saves.", kSurfaceHi, kText);
    }

    void PaintRestoreBin(HDC hdc, RECT area) {
        DrawTextUtf8(hdc, "RESTORE BIN (SOFT-DELETED SAVES)", {area.left, area.top, area.right, area.top + 26}, kText, f_title_);
        DrawTextUtf8(hdc, "Deleted saves are kept safely here (last 20 / 30 days) so nothing is ever lost by mistake.",
                     {area.left, area.top + 26, area.right, area.top + 44}, kMuted, f_small_);

        int y = area.top + 58;
        if (bin_records_.empty()) {
            DrawRoundBox(hdc, {area.left, y, area.right, y + 64}, kSurface, kBorder, 8);
            DrawTextUtf8(hdc, "Restore Bin is empty.", {area.left + 16, y + 20, area.right - 16, y + 44}, kMuted, f_body_);
            return;
        }
        for (const auto& r : bin_records_) {
            if (y + 52 > area.bottom) break;
            DrawRoundBox(hdc, {area.left, y, area.right, y + 48}, kSurface, kBorder, 7);
            DrawTextUtf8(hdc, r.slot_label() + "  " + r.display_name + "  (Deleted: " + r.deleted_at + ")",
                         {area.left + 14, y + 12, area.right - 140, y + 36}, kText, f_body_);
            AddBtn(hdc, {area.right - 122, y + 9, area.right - 12, y + 39}, "rest_" + r.id, "Restore",
                   "Move this save back into your active Save Library.", RGB(21, 128, 61), kText, kGreen);
            y += 54;
        }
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
            if (SHGetPathFromIDListW(pidl, path)) {
                result = savemgr::Utf8FromWide(path);
            }
            CoTaskMemFree(pidl);
        }
        if (did_init) CoUninitialize();
        return result;
    }

    void PaintSettings(HDC hdc, RECT area) {
        DrawTextUtf8(hdc, "PATHS, RUNNER & HOTKEY CONFIGURATION", {area.left, area.top, area.right, area.top + 26}, kText, f_title_);
        DrawTextUtf8(hdc, "Works automatically with VODKA, LarpMoreBetter (LARP), or any custom runner. Overrides persist in library.json & GTA6SaveManager.ini.",
                     {area.left, area.top + 26, area.right, area.top + 44}, kMuted, f_small_);

        auto st = mgr_.GetSettings();
        int y = area.top + 56;
        int w = area.right - area.left;

        // Card 1: Paths
        RECT card1{area.left, y, area.right, y + 196};
        DrawRoundBox(hdc, card1, kSurface, kBorder, 10);
        int x = card1.left + 18, cw = w - 36, cy = card1.top + 14;

        DrawTextUtf8(hdc, "LIVE SAVE ROOT  [" + mgr_.SaveRootSource() + "]", {x, cy, x + cw, cy + 18}, kAccent, f_small_);
        cy += 20;
        DrawTextUtf8(hdc, mgr_.SaveRoot().empty() ? "(Not detected — click Browse to pick your saves folder)" : mgr_.SaveRoot().string(),
                     {x, cy, x + cw, cy + 20}, kText, f_bold_);
        cy += 26;
        AddBtn(hdc, {x, cy, x + 190, cy + 30}, "cfg_pick_saves", "Browse Save Root...",
               "Manually choose the folder containing your GTA 6 SARC* / 0009000000000001 saves.", kSurfaceHi, kText);
        AddBtn(hdc, {x + 200, cy, x + 360, cy + 30}, "cfg_reset_saves", "Auto-Detect Saves",
               "Clear custom save root override and auto-detect from env vars, runner dir, VODKA, or LARP.", kBg, kMuted);
        cy += 42;

        DrawTextUtf8(hdc, "RUNNER / VISE DIRECTORY  [" + mgr_.RunnerName() + (mgr_.IsViseInstalled() ? " | VISE Ready" : " | Archiver Mode") + "]",
                     {x, cy, x + cw, cy + 18}, kAccent, f_small_);
        cy += 20;
        DrawTextUtf8(hdc, mgr_.RunnerDir().empty() ? "(Not detected — click Browse to pick your runner or bin\\ folder)" : mgr_.RunnerDir().string(),
                     {x, cy, x + cw, cy + 20}, kText, f_bold_);
        cy += 26;
        AddBtn(hdc, {x, cy, x + 190, cy + 30}, "cfg_pick_runner", "Browse Runner Dir...",
               "Choose your runner folder (e.g. LarpMoreBetter\\bin or VODKA) for VISE scripts deployment.", kSurfaceHi, kText);
        AddBtn(hdc, {x + 200, cy, x + 360, cy + 30}, "cfg_reset_runner", "Auto-Detect Runner",
               "Clear custom runner override and auto-detect from the running host executable.", kBg, kMuted);
        AddBtn(hdc, {x + 370, cy, x + 530, cy + 30}, "cfg_open_ini", "Open Config Dir",
               "Open the folder containing GTA6SaveManager.ini for manual text editing.", kBg, kText);

        y = card1.bottom + 14;

        // Card 2: Hotkeys
        RECT card2{area.left, y, area.right, y + 132};
        DrawRoundBox(hdc, card2, kSurface, kBorder, 10);
        int hy = card2.top + 14;
        DrawTextUtf8(hdc, "IN-GAME HOTKEYS (Tip: change Toggle from F2 if your runner uses F2 for cursor lock)",
                     {x, hy, x + cw, hy + 18}, kAccent, f_small_);
        hy += 24;
        DrawTextUtf8(hdc, "Toggle Menu Key:", {x, hy, x + 130, hy + 28}, kText, f_bold_);
        const char* toggle_opts[] = {"F2", "F4", "F5", "F6", "F7", "F11", "Insert", "Home", "End"};
        int tx = x + 136;
        for (const char* k : toggle_opts) {
            bool act = (savemgr::ToUpperAscii(st.toggle_hotkey) == savemgr::ToUpperAscii(k));
            AddBtn(hdc, {tx, hy, tx + 62, hy + 28}, std::string("hk_t_") + k, k,
                   std::string("Set menu toggle hotkey to ") + k + ".",
                   act ? RGB(15, 76, 108) : kBg, act ? kAccent : kText, act ? kAccent : kBorder);
            tx += 68;
        }
        hy += 38;
        DrawTextUtf8(hdc, "Autosave Key:", {x, hy, x + 130, hy + 28}, kText, f_bold_);
        const char* auto_opts[] = {"F8", "F6", "F7", "F11", "Pause", "ScrollLock"};
        int ax = x + 136;
        for (const char* k : auto_opts) {
            bool act = (savemgr::ToUpperAscii(st.autosave_hotkey) == savemgr::ToUpperAscii(k));
            int bw = (std::string(k).size() > 6) ? 84 : 62;
            AddBtn(hdc, {ax, hy, ax + bw, hy + 28}, std::string("hk_a_") + k, k,
                   std::string("Set silent autosave toggle hotkey to ") + k + ".",
                   act ? RGB(15, 76, 108) : kBg, act ? kAccent : kText, act ? kAccent : kBorder);
            ax += bw + 6;
        }

        y = card2.bottom + 12;
        DrawTextUtf8(hdc, "INI Config File: " + mgr_.IniConfigPath().string() + "   |   VISE Scripts: " +
                              (mgr_.ScriptsDir().empty() ? "(none)" : mgr_.ScriptsDir().string()),
                     {area.left + 4, y, area.right - 4, y + 22}, kMuted, f_small_);
    }

    void PaintAbout(HDC hdc, RECT area) {
        DrawTextUtf8(hdc, "GTA 6 ENHANCED SAVE MANAGER v3.2.0 (NATIVE ASI)", {area.left, area.top, area.right, area.top + 28}, kText, f_title_);
        DrawRoundBox(hdc, {area.left, area.top + 40, area.right, area.top + 310}, kSurface, kBorder, 10);
        int x = area.left + 20, y = area.top + 56, w = area.right - area.left - 40;
        std::string hotkeys_line = "Hotkeys: " + mgr_.GetToggleHotkey() + " or Xbox (LB + D-Pad Down) toggles menu  |  " +
                                   mgr_.GetAutosaveHotkey() + " toggles Silent Autosave";
        std::string lines[] = {
            "Single-File Native C++20 Multi-Runner Mod (.ASI) — VODKA / LarpMoreBetter / LARP / Custom",
            "Author / License: Observe-1 — 100% Open Source (MIT License)",
            "Repository: https://github.com/Observe-1/gta6-auto-n-save-manager",
            "Detected Runner: " + mgr_.RunnerName() + (mgr_.IsViseInstalled() ? " (VISE Native Ready)" : " (Silent Archiver)"),
            "Live Save Root: " + mgr_.SaveRoot().string() + " [" + mgr_.SaveRootSource() + "]",
            "Archive Storage: " + mgr_.ArchivesDir().string(),
            hotkeys_line,
            "Safety: Read-only ASAV/JSAV decoding, SHA-256 verification, atomic swaps, INI + JSON config."
        };
        for (int i = 0; i < 8; ++i) {
            DrawTextUtf8(hdc, lines[i], {x, y, x + w, y + 22}, i == 0 ? kAccent : kText, i == 0 ? f_bold_ : f_body_);
            y += 28;
        }
    }

    void HandleClick(const std::string& id) {
        if (id == "hide") { ToggleVisible(); return; }
        if (id == "open_saves") { savemgr::SaveManager::OpenInExplorer(mgr_.SaveRoot()); return; }
        if (id == "open_arch") { savemgr::SaveManager::OpenInExplorer(mgr_.ArchivesDir()); return; }
        if (id == "tab_lib") { tab_ = Tab::Library; RefreshData(); }
        else if (id == "tab_time") { tab_ = Tab::Timeline; RefreshData(); }
        else if (id == "tab_auto") { tab_ = Tab::Autosave; }
        else if (id == "tab_hlth") { tab_ = Tab::Health; RefreshData(); }
        else if (id == "tab_bin") { tab_ = Tab::RestoreBin; RefreshData(); }
        else if (id == "tab_cfg") { tab_ = Tab::Settings; }
        else if (id == "tab_abt") { tab_ = Tab::About; }
        else if (id == "cfg_pick_saves") {
            std::string picked = BrowseForFolder(hwnd_, L"Select your GTA 6 saves folder (containing SARC* or 0009000000000001)");
            if (!picked.empty()) {
                mgr_.SetCustomSaveRoot(picked);
                status_banner_ = "Save root set to: " + picked;
                RefreshData();
            }
        } else if (id == "cfg_reset_saves") {
            mgr_.SetCustomSaveRoot("");
            status_banner_ = "Save root reset to auto-detect (" + mgr_.SaveRootSource() + ").";
            RefreshData();
        } else if (id == "cfg_pick_runner") {
            std::string picked = BrowseForFolder(hwnd_, L"Select your runner / VISE folder (e.g. LarpMoreBetter\\bin or VODKA)");
            if (!picked.empty()) {
                mgr_.SetCustomRunnerDir(picked);
                status_banner_ = "Runner dir set to: " + picked;
            }
        } else if (id == "cfg_reset_runner") {
            mgr_.SetCustomRunnerDir("");
            status_banner_ = "Runner dir reset to auto-detect (" + mgr_.RunnerName() + ").";
        } else if (id == "cfg_open_ini") {
            mgr_.WriteIniConfig();
            savemgr::SaveManager::OpenInExplorer(mgr_.IniConfigPath().parent_path());
        } else if (id.rfind("hk_t_", 0) == 0) {
            std::string k = id.substr(5);
            mgr_.SetHotkeys(k, "");
            status_banner_ = "Menu toggle hotkey changed to " + k + " (saved to GTA6SaveManager.ini).";
        } else if (id.rfind("hk_a_", 0) == 0) {
            std::string k = id.substr(5);
            mgr_.SetHotkeys("", k);
            status_banner_ = "Silent autosave hotkey changed to " + k + " (saved to GTA6SaveManager.ini).";
        }
        else if (id.rfind("flt_", 0) == 0) { filter_ = id.substr(4); scroll_offset_ = 0; }
        else if (id.rfind("sel_", 0) == 0) { selected_id_ = id.substr(4); }
        else if (id == "sync_now") {
            int n = mgr_.SyncLiveSaves(false);
            status_banner_ = "Sync complete: archived " + std::to_string(n) + " new save(s).";
            RefreshData();
        } else if (id == "snapshot") {
            int n = mgr_.SyncLiveSaves(true, "Manual Snapshot");
            status_banner_ = n > 0 ? "Snapshot archived & SHA-256 verified!" : "No live GTA 6 save found to snapshot.";
            RefreshData();
        } else if (id == "toggle_auto") {
            auto s = mgr_.GetSettings();
            mgr_.SetAutosaveEnabled(!s.autosave_enabled);
            status_banner_ = s.autosave_enabled ? "Silent Autosave disabled." : "Silent Autosave enabled!";
        } else if (id == "auto_now") {
            mgr_.TriggerSilentAutosaveNow();
            status_banner_ = "Silent Autosave triggered!";
            RefreshData();
        } else if (id.rfind("int_", 0) == 0) {
            int mins = std::atoi(id.c_str() + 4);
            mgr_.SetAutosaveInterval(mins);
            status_banner_ = "Autosave interval set to " + std::to_string(mins) + " minute(s).";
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
                status_banner_ = "Moved save to Restore Bin.";
                selected_id_.clear();
                RefreshData();
            } else {
                status_banner_ = err;
            }
        } else if (id.rfind("rest_", 0) == 0) {
            mgr_.RestoreFromBin(id.substr(5));
            status_banner_ = "Save restored to your Save Library!";
            RefreshData();
        } else if (id == "hlth_verify") {
            status_banner_ = mgr_.VerifyAllArchives();
            RefreshData();
        } else if (id == "hlth_dedup") {
            status_banner_ = mgr_.DeduplicateUnlocked();
            RefreshData();
        } else if (id == "hlth_reparse") {
            status_banner_ = mgr_.RefreshAllMetadata();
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
                self->mouse_pt_ = pt;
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
                // Drag window from top bar
                if (pt.y < 56) {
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
            DrawRoundBox(dc, rc, kSidebar, kAccent, 8);
            self->DrawTextUtf8(dc, "GTA 6 Save Manager  |  " + self->toast_text_,
                               {14, 4, rc.right - 14, rc.bottom - 4}, kText, self->f_bold_);
            EndPaint(h, &ps);
            return 0;
        }
        return DefWindowProcW(h, m, wp, lp);
    }
};

}  // namespace ui_overlay
