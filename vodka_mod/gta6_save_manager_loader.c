// Reference C source equivalent of GTA6SaveManager.asi (VODKA v0.8.1 Mods plugin).
// Built deterministically by vodka_mod/build_asi.py with zero external compiler dependencies.
//
// When placed inside VODKA's official `mods/` folder (e.g. %LOCALAPPDATA%\VODKA\mods\),
// vodka-launcher.exe displays GTA6SaveManager.asi in the Mods section with an On/Off toggle,
// and vodka.exe loads it automatically on launch via LoadLibraryW.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Note: vodka_mod/build_asi.py embeds the local user's pythonw.exe and install path dynamically.
static wchar_t g_cmdLine[] =
    L"\"C:\\Path\\To\\Python\\pythonw.exe\" "
    L"\"C:\\Path\\To\\GTA6SaveManager\\main.py\" --in-game --watch-game";
static const wchar_t g_workDir[] = L"C:\\Path\\To\\GTA6SaveManager";

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID /*reserved*/) {
    if (reason != DLL_PROCESS_ATTACH) {
        return TRUE;
    }
    DisableThreadLibraryCalls(hModule);

    STARTUPINFOW si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof(si);

    if (CreateProcessW(
            nullptr, g_cmdLine, nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, g_workDir, &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    return TRUE;
}
