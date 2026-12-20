// GTA 6 Enhanced Save Manager v3.1.0 — 100% Native C++20 VODKA v0.8.1+ ASI Plugin
// Zero Python runtime, zero PE overlay, zero child processes, zero dropped executables.
// Open Source (MIT): https://github.com/Observe-1/gta6-auto-n-save-manager

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <memory>

#include "save_manager.h"
#include "ui_overlay.h"

namespace {

HINSTANCE g_hInst = nullptr;
HANDLE g_hMutex = nullptr;
HANDLE g_hThread = nullptr;
std::atomic<bool> g_running{false};
std::unique_ptr<savemgr::SaveManager> g_mgr;
std::unique_ptr<ui_overlay::NativeOverlayUI> g_ui;

DWORD WINAPI MainPluginThread(LPVOID) {
    // Prevent duplicate instances if loaded twice
    g_hMutex = CreateMutexW(nullptr, FALSE, L"Local\\GTA6EnhancedSaveManagerNativeV3");
    if (g_hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(g_hMutex);
        g_hMutex = nullptr;
        return 0;
    }

    g_mgr = std::make_unique<savemgr::SaveManager>();
    g_mgr->StartBackgroundLoop();

    g_ui = std::make_unique<ui_overlay::NativeOverlayUI>(*g_mgr, g_hInst);
    g_ui->RunMessageLoop(g_running);

    g_ui.reset();
    g_mgr->StopBackgroundLoop();
    g_mgr.reset();

    if (g_hMutex) {
        CloseHandle(g_hMutex);
        g_hMutex = nullptr;
    }
    return 0;
}

}  // namespace

// Exported clean diagnostic entrypoint for automated unit testing
extern "C" __declspec(dllexport) int WINAPI GTA6SaveManager_GetVersion() {
    return 30100;  // v3.1.0
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInst = hModule;
        DisableThreadLibraryCalls(hModule);
        g_running.store(true);
        g_hThread = CreateThread(nullptr, 0, MainPluginThread, nullptr, 0, nullptr);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_running.store(false);
        if (g_ui) g_ui->Stop();
        if (g_hThread) {
            WaitForSingleObject(g_hThread, 2000);
            CloseHandle(g_hThread);
            g_hThread = nullptr;
        }
    }
    return TRUE;
}
