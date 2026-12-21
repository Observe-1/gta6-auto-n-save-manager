# Changelog

All notable changes to **GTA 6 Enhanced Save Manager (VODKA v0.8.1+ / LarpMoreBetter / LARP)** are documented here.

## [v3.2.0] - 2026-12-21
### Configurable Multi-Runner Support (VODKA, LarpMoreBetter, Custom)
- **Smart Auto-Detection:** Automatically resolves the active host executable directory, plugin directory, and VISE `scripts\` folder. Detects live save roots in priority order: custom override (`library.json` / `GTA6SaveManager.ini`) -> `LARP_DATA_DIR` / `VICTORY_DATA_DIR` / `VODKA_DATA_DIR` env vars -> runner-relative `data\7952987A\saves` (portable LarpMoreBetter `bin\..\data\...`) -> `%APPDATA%\app.skuza.vodka\data\...` -> `%LOCALAPPDATA%\larp-more-better\data\...`.
- **New In-Game `Settings` Tab:** Browse & override **Save Root** and **Runner / VISE Directory** with native Win32 folder pickers, reset to Auto-Detect anytime, open the config folder, and customize **Toggle Menu** (`F2`, `F4`, `F5`, `F6`, `F7`, `F11`, `Insert`, `Home`, `End`) and **Silent Autosave** (`F8`, `F6`, `F7`, `F11`, `Pause`, `ScrollLock`) hotkeys.
- **Portable `GTA6SaveManager.ini`:** Drop a `GTA6SaveManager.ini` file beside `GTA6SaveManager.asi` (or in `%LOCALAPPDATA%\GTA6SaveManager\`) to configure `[paths]` (`save_root`, `runner_dir`, `scripts_dir`, `data_dir`) and `[hotkeys]` (`toggle`, `autosave`).
- **Runner-Aware VISE Deployment:** Only deploys `gta6_save_manager_autosave.luau` into the active runner's `scripts\` directory when `vise-luau.asi` is actually detected.
- Expanded native C++ unit tests covering hotkey parsing, portable LarpMoreBetter runner-relative auto-detection, `GTA6SaveManager.ini` overrides, and `LARP_DATA_DIR` env var detection.

## [v3.1.0] - 2026-12-20
### Pure Native C++20 Single-File `.ASI` Architecture
- Rebuilt the entire mod as a **single `~840 KB` native C++20 x64 `.asi` DLL** (`GTA6SaveManager.asi`) compiled with LLVM-MinGW UCRT — zero Python installation, zero external folders, and zero setup scripts needed.
- **VirusTotal ML Clean Architecture:** Eliminated the 13 MB PE+ZIP overlay, removed all `CreateProcessW` / `tar.exe` dropper behavior, added standard PE sections (`.pdata`, `.rsrc` with `VS_VERSION_INFO` + embedded custom icon, `.reloc`) and valid Windows `ImageHlp` PE CheckSum, importing only built-in Windows 11 DLLs (`KERNEL32`, `USER32`, `GDI32`, `SHELL32`, `bcrypt`, UCRT).
- Native read-only **ASAV v2 / JSAV v3 decoder** using Windows CNG `bcrypt.dll` (`AES-256-CTR` + `SHA-256`) + pure C++ LZ4 + embedded 334-vehicle catalog.
- Native dark-mode Fluent **`F2` / `LB + D-Pad Down` In-Game Menu** + `F8` silent autosave toggle, Story Timeline, Save Diff, Undo Last Load, Library Health (Verify All & Dedup), Restore Bin, and automatic VISE Luau `_REQUEST_AUTO_SAVE` deployment.
- Minimal 2-file release package (`GTA6SaveManager.asi` + `README.txt`) with both VODKA Launcher and Manual install guides.

## [v3.0.0] - 2026-12-20
### UX Overhaul & Tooltips
- Complete Fluent-style dark-mode UX redesign with a persistent left navigation sidebar (`Save Library`, `Story Timeline`, `Silent Autosave`, `Library Health`, `Restore Bin`, `Settings`, `About & Help`).
- Contextual right-hand Save Inspector with hero completion progress bar, 2×2 KPI stat tiles (`Money`, `Playtime`, `Location`, `Health/Clock`), and clear primary/secondary action hierarchy.
- Added dark-glass hover tooltips (`ui/tooltips.py`) and plain-language supporting text across every button, filter, toggle, stat tile, and setting.
- Added right-click context menu on saves and keyboard shortcuts (`Ctrl+S`, `Ctrl+R`, `Ctrl+F`, `Delete`).

### New Save QoL Features
- **Quick Undo Last Load (`↩ Undo Last Load`):** One-click instant rollback to your automatic Pre-Swap Backup.
- **Live in GTA 6 Now Status Strip:** Live read-only readout of active `SARC0000` / `SARC0015` mission, completion %, money, and archive sync state.
- **Story Progression Timeline:** Automatic chronological mission milestones with completion % and money deltas + automatic `Milestone` tagging.
- **Library Health Suite:** Full library SHA-256 audit (`Verify All`), safe Duplicate Cleanup (moves older unlocked duplicates to Restore Bin), Re-Parse Metadata refresh, and Full Library Disaster-Recovery `.zip` Export.
- **Batch Multi-Select Tools:** Batch Tag, Batch Favorite/Lock, and Batch Move to Restore Bin + Snapshot Quick-Note Templates.

### Production Distribution
- 100% portable, user-path-independent Windows launchers (`Start-Save-Manager.cmd`, `Start-Companion-App.cmd`, `Install-VODKA-Mod.cmd`, `Uninstall-VODKA-Mod.cmd`, `Create-Shortcuts.ps1`).
- Added `LICENSE` (MIT), `requirements.txt`, `CHANGELOG.md`, and `Package-Release.ps1` generating a distribution ZIP with `SHA256SUMS.txt`.

## [v2.1.0] - 2026-12-20
- Removed pause-menu keyboard macros completely (`Esc`/`Up`/`Down`/`Enter` never sent; never pauses/unpauses GTA 6; works while moving or in combat).
- Added VISE Silent Native Engine trigger (`gta6_save_manager_autosave.luau`) calling binary-verified `MISC::_REQUEST_AUTO_SAVE` (`0x84760FFBBA83E5AF`, `"->b"`) plus zero-dependency Silent Background Archiver fallback.

## [v2.0.0] - 2026-12-20
- In-Game-First Menu (`F2` / `LB + D-Pad Down`) with optional Desktop Companion App.
- Native VODKA Mods section plugin (`GTA6SaveManager.asi`) auto-starting with `vodka.exe`.
- Full read-only AES-256-CTR + LZ4 + JSAV v3 decoding (Money, Playtime, Location, Vehicles, Outfits, Health/Clock).
- Custom Vice/Leonida `.ico`/`.png` icon, File Explorer buttons, and versioned About page.

## [v1.0.0] - 2026-12-20
- Initial Phase 1–4 release: unlimited SHA-256 verified save archiving, atomic copy/swap, Favorites/Lock protection, Restore Bin, ASAV v2 header parser, Save Compare / Diff, Timed Autosave, and Phase 4 Overlay.
