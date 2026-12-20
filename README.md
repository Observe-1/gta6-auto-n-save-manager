# GTA 6 Enhanced Save Manager **v3.0.0** (VODKA v0.8.1 / LARP)

Production-ready, safety-first Save Manager & 100% Silent Background Autosaver for **Grand Theft Auto VI on PC (VODKA v0.8.1 & LARP)** on Windows 11.

- **Repository:** https://github.com/Observe-1/gta6-auto-n-save-manager
- **License:** MIT ([LICENSE](LICENSE))
- **Changelog:** [CHANGELOG.md](CHANGELOG.md)

---

## Key Features (`v3.0.0`)
- **In-Game-First Experience (`F2` / Xbox `LB + D-Pad Down`) + Redesigned Companion App:**
  - Modern Fluent dark-mode sidebar layout (`Save Library`, `Story Timeline`, `Silent Autosave`, `Library Health`, `Restore Bin`, `Settings`, `About & Help`).
  - Hover tooltips and plain-language supporting text across every button, filter, stat tile, and setting.
  - Right-click context menu & keyboard shortcuts (`Ctrl+S` Snapshot, `Ctrl+R` Sync Live, `Ctrl+F` Search, `F8` Toggle Autosave).
- **100% Silent Background Autosave (Zero Pause Menu / Zero Keystrokes):**
  - Never pauses/unpauses GTA 6, never sends fake keyboard strokes, and works seamlessly while moving, driving, or in combat.
  - **VISE Native Engine Mode:** Ships `gta6_save_manager_autosave.luau` calling binary-verified `MISC::_REQUEST_AUTO_SAVE` (`0x84760FFBBA83E5AF`) directly on the game script thread when [VISE](https://github.com/letilav0/VISE/releases/latest) (`vise-luau.asi`) is installed.
  - **Zero-Dependency Silent Background Archiver:** Works out-of-the-box with zero extra mods, archiving every game save + timed rolling snapshots into a dedicated Rotating Autosave Pool (never touches Manual or ★ Favorites).
- **Native VODKA Mods Section Plugin (`GTA6SaveManager.asi`):**
  - Installs cleanly into VODKA's official `mods/` subfolder (`%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi` — never the launcher root), appears with an On/Off toggle in VODKA Launcher's **Mods** tab, auto-starts with `vodka.exe`, and exits cleanly when the game closes.
- **Full Read-Only ASAV v2 / JSAV v3 Decoding:**
  - Decodes real **Chapter / Mission**, **Completion %**, **Money** (Cash / Bank / Stash / Family Savings), **Total Playtime**, **Leonida Region & Coordinates**, **Health / Armor / Clock**, **Garage Vehicles** (334-model catalog), and **Outfits** without ever modifying raw binary save files.
- **V3 Save QoL Suite:**
  - **Quick Undo Last Load (`↩ Undo Last Load`):** Instant one-click rollback to your automatic Pre-Swap Backup.
  - **Live in GTA 6 Now Banner:** See your active `SARC0000` / `SARC0015` status and whether it is archived.
  - **Story Progression Timeline:** Automatic mission milestones with completion % and money deltas.
  - **Library Health Suite:** One-click Verify All SHA-256, Safe Duplicate Cleanup, Re-Parse Metadata, Full Library `.zip` Disaster Backup, and Session Recovery Check.
  - **Batch Multi-Select Tools:** Batch Tag, Batch Favorite/Lock, Batch Delete + Quick-Note Snapshot Templates + File Explorer buttons.

---

## Quick Start (Windows 11)
1. **Requirements:** Python 3.10+ (`pip install -r requirements.txt`).
2. **Install into VODKA Mods Section (Recommended):**
   - Double-click **`Install-VODKA-Mod.cmd`** (builds `GTA6SaveManager.asi` for your install folder, installs it into `%LOCALAPPDATA%\VODKA\mods\`, and deploys the VISE silent Luau script into `%LOCALAPPDATA%\VODKA\scripts\`).
   - Open **VODKA Launcher → Mods** and enable `GTA6SaveManager.asi`.
   - Launch GTA 6 normally and press **`F2`** (or **`LB + D-Pad Down`**) anytime!
3. **Optional Branded Shortcuts:**
   - Run `powershell -ExecutionPolicy Bypass -File .\Create-Shortcuts.ps1` (add `-Desktop` to also add shortcuts to your Desktop).
   - Or launch manually via **`Start-Save-Manager.cmd`** (In-Game Mode) or **`Start-Companion-App.cmd`** (Desktop Companion App).

## Building a Distribution Package
Run `powershell -ExecutionPolicy Bypass -File .\Package-Release.ps1` to produce a clean, portable ZIP + `SHA256SUMS.txt` in `dist/`.
