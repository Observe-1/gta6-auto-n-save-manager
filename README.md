# GTA 6 Enhanced Save Manager **v2.1.0** (VODKA v0.8.1 / LARP)

Standalone, safety-first Save Manager mod for **GTA 6 PC (VODKA v0.8.1 & LARP)** on Windows 11.
Repository: [Observe-1/gta6-auto-n-save-manager](https://github.com/Observe-1/gta6-auto-n-save-manager)

## What's New in v2.1.0
- **100% Silent Background Autosave (Zero Pause Menu / Zero Keystrokes):** Completely removed pause-menu keyboard macros (`Esc`/`Up`/`Down`/`Enter`). Never pauses or unpauses GTA 6 and works seamlessly while moving, driving, or in combat.
- **Native VISE Engine Autosave (`MISC::_REQUEST_AUTO_SAVE`):** Bundles `gta6_save_manager_autosave.luau` for [VISE](https://github.com/letilav0/VISE/releases/latest) (`vise-luau.asi`), calling binary-verified GTA VI `1.0.2.1` native `MISC::_REQUEST_AUTO_SAVE` (`0x84760FFBBA83E5AF`, `"->b"`) directly on the game's script tick thread in the background whenever VISE is installed.
- **Zero-Dependency Silent Background Fallback:** When VISE is not installed, silently archives every game save/autosave + timed rolling snapshots on disk with SHA-256 verification and zero game interruption.

## Highlights from v2.0.0
- **In-Game-First Experience (`F2` / `LB + D-Pad Down`):** Full tabbed In-Game Menu (`Saves & Info`, `★ Favorites`, `⏱ Autosave`, `🗑 Restore Bin`, `⚙ Settings`, `ℹ About`) — the Desktop Companion App is now completely optional.
- **Native VODKA Mods Section Plugin (`GTA6SaveManager.asi`):** Installs cleanly into VODKA's official `mods/` subfolder (`%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi`) so it appears directly in VODKA Launcher's **Mods** tab with an On/Off switch and auto-starts with `vodka.exe` (and auto-exits when the game closes!).
- **Full Read-Only Save Decoding (No More "Unavailable for this build"):** Decodes VODKA v0.8.1 `ASAV` v2 / `JSAV` v3 saves read-only (AES-256-CTR + LZ4) to show real **Money** (Cash / Bank / Stash / Family Savings), **Total Playtime**, **Location / Leonida Region + Coordinates**, **Health / Armor / In-Game Clock**, **Owned Garage Vehicles** (334-model catalog), and **Outfits**.
- **3-Second Pre-Autosave HUD Warning:** Configurable non-focus-stealing countdown banner (`3... 2... 1... — Release movement/combat keys`) before Safe Mode pauses to save.
- **Open in File Explorer Buttons:** One-click `📂 Open Save Folder`, `📂 Open Archive Folder`, and `📂 Open VODKA Mods Folder` buttons in both the In-Game Menu and Companion App.
- **Custom App Icon & Versioned About Page:** Custom Vice/Leonida `.ico`/`.png` icon applied to Windows taskbar, shortcuts, and windows, plus a versioned `ℹ About` tab (`v2.0.0`).

## How to Use
1. **Automatic via VODKA Mods Section (Recommended):**
   - Run `Install-VODKA-Mod.cmd` (or click **Install** in Settings).
   - Open **VODKA Launcher → Mods** and ensure `GTA6SaveManager.asi` is enabled.
   - Launch GTA 6 normally — press **`F2`** or **`LB + D-Pad Down`** anytime in-game!
2. **Manual / Optional Companion App:**
   - **In-Game Mode:** Double-click `GTA 6 Save Manager (In-Game).lnk` or `Start-Save-Manager.cmd`.
   - **Optional Desktop Companion App:** Double-click `GTA 6 Save Manager (Companion).lnk` or `Start-Companion-App.cmd` (or click **Companion App** inside the `F2` In-Game Menu).

## Running Unit Tests
Run **`Run-Tests.cmd`** — all tests execute against isolated mock saves and read-only backups without ever touching live game saves.
