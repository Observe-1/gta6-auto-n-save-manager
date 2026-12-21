====================================================================
  GTA 6 ENHANCED SAVE MANAGER v4.0.0 — NATIVE SINGLE-FILE .ASI MOD
====================================================================

ONE ~960 KB NATIVE C++ .ASI FILE. ZERO PYTHON. ZERO SETUP.

NEW IN v4.0.0
-------------
- Modern matte dark GDI+ interface with 4 clean tabs (Saves, Autosave,
  History, Settings) and an uncluttered visual save browser.
- Mission Artwork & Automatic Live In-Game Capture: captures 16:9 game
  thumbnails on save, matches custom `%LOCALAPPDATA%\GTA6SaveManager\mission_art\`
  images by mission ID or name, and renders curated Leonida region art.
- Progressive Disclosure: clean player overview by default; SHA-256
  hashes, slot IDs, progress IDs, and exact coordinates live inside the
  one-click "Save Metadata" drawer.

--------------------------------------------------------------------
OPTION 1: INSTALL VIA VODKA LAUNCHER (RECOMMENDED)
--------------------------------------------------------------------
1. Open VODKA Launcher and click the "Mods" tab.
2. Click "Open Mods Folder" and drop `GTA6SaveManager.asi` into it.
   (IMPORTANT: Only put it inside `mods\`, NEVER in VODKA's root
   folder alongside `vodka-launcher.exe`!)
3. Click "Refresh" in VODKA Launcher -> Mods and toggle
   `GTA6SaveManager.asi` ON.
4. Launch GTA 6 and press `F2` (or Xbox: `LB + D-Pad Down`) anytime!

--------------------------------------------------------------------
OPTION 2: MANUAL INSTALL (VODKA / LARP / LARPMOREBETTER / VISE)
--------------------------------------------------------------------
1. Press Win+R, paste the path below, and press Enter:
      Standard VODKA        : %LOCALAPPDATA%\VODKA\mods
      VODKA with VISE       : %LOCALAPPDATA%\VODKA\plugins
      LarpMoreBetter + VISE : <LarpMoreBetter>\bin\plugins
   (VISE loads .asi mods from `plugins\`; never put files in runner root!)
2. Copy `GTA6SaveManager.asi` into that folder.
3. Launch GTA 6 (if not using VISE, toggle it ON in VODKA Launcher -> Mods).
4. Press `F2` (or `LB + D-Pad Down`) in-game to open the Save Manager!
   (Tip: on LarpMoreBetter, F2 frees the mouse cursor — open the Settings
   tab or edit `GTA6SaveManager.ini` to switch Toggle to F4 / F6 / Insert.)

OPTIONAL: CONFIGURATION (GTA6SaveManager.ini & IN-GAME SETTINGS TAB)
--------------------------------------------------------------------
Auto-detects VODKA, portable LarpMoreBetter (`data\7952987A\saves`),
and `LARP_DATA_DIR` / `VICTORY_DATA_DIR` / `VODKA_DATA_DIR` env vars.
To override paths or hotkeys, use the in-game Settings tab or place a
`GTA6SaveManager.ini` beside `GTA6SaveManager.asi` (or in
`%LOCALAPPDATA%\GTA6SaveManager\`):
  [paths]
  save_root =
  runner_dir =
  scripts_dir =
  data_dir =
  [hotkeys]
  toggle = F2
  autosave = F8

OPTIONAL: TRUE IN-ENGINE SILENT AUTOSAVE WITH VISE (NO MOD MENU)
----------------------------------------------------------------
Works out-of-the-box in Silent Background Archiver mode (zero pause
menu, works while driving/moving/in combat). For true timed engine
autosaves without any trainer menu, install VISE choosing option:
  [4] None - Core + Luau/VFS/MnK/Console only
`GTA6SaveManager.asi` automatically deploys its silent Luau
`_REQUEST_AUTO_SAVE` script to your active runner's `scripts\`.

CONTROLS
--------
  F2  or  LB + D-Pad Down  ->  Open / Close In-Game Save Manager
  F8                       ->  Quick-Toggle Silent Autosave ON / OFF
  Esc (when menu open)     ->  Close Menu
  Tip: Use Borderless Windowed display mode for best overlay visibility.

DATA STORAGE & UNINSTALL
------------------------
- Archives, settings & logs live safely outside VODKA's root at:
     %LOCALAPPDATA%\GTA6SaveManager\
- Updating: Close GTA 6 and overwrite `GTA6SaveManager.asi`.
  Your archived saves and settings are kept automatically.
- Uninstalling: Delete `%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi`.
  Your archived saves remain preserved in `%LOCALAPPDATA%\GTA6SaveManager\`.

SAFETY & SOURCE CODE
--------------------
- Pure native C++20 Win32 DLL (~840 KB, 0-byte overlay, zero child processes).
- Single-player only. Contains ZERO Rockstar Games files or assets.
- Never modifies raw binary save files (100% read-only ASAV/JSAV decoding).
- Open-Source MIT License & Releases:
  https://github.com/Observe-1/gta6-auto-n-save-manager
====================================================================
