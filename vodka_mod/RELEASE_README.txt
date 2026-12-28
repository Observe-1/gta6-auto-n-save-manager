====================================================================
  GTA 6 ENHANCED SAVE MANAGER v4.3.0 — NATIVE SINGLE-FILE .ASI MOD
====================================================================

ONE ~1.2 MB NATIVE C++20 .ASI FILE. ZERO PYTHON. ZERO SETUP.

NEW IN v4.3.0
-------------
- Extended Autosave Intervals (Beyond 30 Minutes): new presets
  `2m / 5m / 10m / 15m / 30m / 45m / 1h / 2h / 4h` plus custom stepper
  buttons (`-15m / -1m / +1m / +15m / +1h`) supporting 1 minute up to
  525,600 minutes (1 year) with `H:MM:SS` / `Dd HH:MM:SS` countdowns.
- `[autosave]` INI Support: configure `enabled = true|false` and
  `interval_min = <1..525600>` directly in `GTA6SaveManager.ini`.

INCLUDED FROM v4.2.0
--------------------
- Toast Notification Levels: choose `Off`, `Errors`, `Warnings`, or
  `Info` in Settings (or `[notifications] toast_level =` in
  `GTA6SaveManager.ini`). Toasts are color-coded by severity (red for
  Errors, amber for Warnings, green for Info).
- Granular Storage Limits: set independent count caps for GTA 6
  Autosaves (5/10/15/25/50/Unlimited), Mod Autosaves
  (5/10/15/25/50/Unlimited), Manual Saves (5/10/25/50/100/Unlimited),
  and Combined Total (10/25/50/100/200/Unlimited) with live unlocked
  counts. ★ Favorites are always protected and Pre-Swap backups are
  excluded from the Manual limit.
- Unbound Autosave Hotkey: pick `Unbound` in Settings -> Hotkeys ->
  Autosave (or set `autosave = Unbound` in `GTA6SaveManager.ini`) to
  disable the quick-toggle key completely.

PREVIOUS: v4.1.1
-------------
- 100% Accurate Mod Auto vs GTA Auto Tagging: fixed a race where the
  2-second background watcher could consume a pending Mod Autosave
  receipt on the previous slot while GTA 6 was still flushing the new
  save to disk. Mod Autosaves now stay tagged `MOD AUTO` reliably.
- Instant Live Menu Refresh Even at Pool Cap: switched overlay updates
  to a monotonic library revision counter so newly archived saves always
  appear immediately in the open menu even when rotating old slots.
- Reliable `Save Now` & `+ Save Now` Verification: polls every 1s after
  triggering VISE `_REQUEST_AUTO_SAVE`, confirms disk writes before
  showing a saved toast, automatically falls back to a verified live
  snapshot on `+ Save Now` if GTA 6 is paused/on cooldown, and gives
  honest status feedback on the Autosave tab.

HIGHLIGHTS FROM v4.1.0
-------------
- Expanded spacious window (1340x840, auto-fitted to monitor) with a
  dual visual showcase for every selected save:
  * In-Game Capture is primary in the save list so every slot is
    instantly recognizable at a glance.
  * Selected save shows BOTH Official GTA 6 Mission Art (left) and
    In-Game Capture (right) side by side.
  * Click Mission Art, In-Game Capture, or the Leonida Location Banner
    to expand full-size with a descriptive caption, quick view switcher,
    and a Minimize button (Esc minimizes preview first).
- Expanded Bottom Location, In-Game Time & Weather Banner: displays
  Leonida region, 12-hour in-game time + date, and weather (with live
  VISE weather capture across 168 GTA 6 weather types) over the curated
  Leonida Region Backdrop artwork.

ALSO INCLUDED FROM v4.0.0
-------------
- Modern matte dark GDI+ interface with 4 clean tabs (Saves, Autosave,
  History, Settings) and an uncluttered visual save browser.
- Official GTA 6 Mission Artwork & Live In-Game Capture:
  * Extracts GTA 6's official 1024x512 mission stills on demand directly
    from your own local `data\ttdb\ui\ttdb_ui.ttpf` (79 story missions,
    zero bundled game assets) and caches them cleanly in `%LOCALAPPDATA%`.
  * Captures crisp 16:9 live in-game thumbnails on save (skipping purple
    pause screens) with a one-click `Official Art / In-Game Cap` toggle.
  * Supports custom per-mission artwork (`Set Mission Art...`) + curated
    Leonida region & time-of-day art backdrops.
- Color-Coded Save Origin Tags & Filters:
  * Instantly tell apart `MOD AUTO` (green), `GTA AUTO` (amber), `MANUAL`
    (blue), and `PRE-SWAP` (indigo) with dedicated filter pills (`All`,
    `★ Fav`, `Manual`, `GTA Auto`, `Mod Auto`).
- Progressive Disclosure: clean player overview by default; SHA-256
  hashes, slot IDs, progress IDs, and exact coordinates live inside the
  one-click `Save Metadata` drawer.
- Configurable Save Retention Caps + Screenshot Cleanup: set separate
  limits for GTA 6 Autosaves, Mod Autosaves, Manual Saves, and Combined
  Total; evicted/deleted saves automatically clean up their captured
  thumbnails while always protecting ★ Favorites.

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
`LARP_DATA_DIR` / `VICTORY_DATA_DIR` / `VODKA_DATA_DIR` env vars, and
your GTA 6 `data\ttdb\ui\ttdb_ui.ttpf` game art archive.
To override paths, retention caps, or hotkeys, use the Settings tab or
place a `GTA6SaveManager.ini` beside `GTA6SaveManager.asi` (or in
`%LOCALAPPDATA%\GTA6SaveManager\`):
  [paths]
  save_root =
  runner_dir =
  scripts_dir =
  data_dir =
  game_dir =
  [hotkeys]
  toggle = F2
  autosave = F8
  [autosave]
  enabled = false
  interval_min = 5
  [notifications]
  toast_level = info
  [retention]
  gta_autosave_cap = 15
  mod_autosave_cap = 15
  manual_save_cap = 0
  max_total_saves = 0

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
  F8 (or Unbound)          ->  Quick-Toggle Silent Autosave ON / OFF
  Esc (when menu open)     ->  Close Menu
  Tip: Use Borderless Windowed display mode for best overlay visibility.

DATA STORAGE & UNINSTALL
------------------------
- Archives, thumbnails, mission art cache, settings & logs live safely at:
     %LOCALAPPDATA%\GTA6SaveManager\
- Updating: Close GTA 6 and overwrite `GTA6SaveManager.asi`.
  Your archived saves and settings are kept automatically.
- Uninstalling: Delete `GTA6SaveManager.asi` from `mods\` or `plugins\`.
  Your archived saves remain preserved in `%LOCALAPPDATA%\GTA6SaveManager\`.

SAFETY & SOURCE CODE
--------------------
- Pure native C++20 Win32 DLL (~1.1 MB, 0-byte overlay, zero child processes).
- Single-player only. Contains ZERO Rockstar Games files or assets.
- Never modifies raw binary save files (100% read-only ASAV/JSAV decoding).
- Open-Source MIT License & Releases:
  https://github.com/Observe-1/gta6-auto-n-save-manager
====================================================================
