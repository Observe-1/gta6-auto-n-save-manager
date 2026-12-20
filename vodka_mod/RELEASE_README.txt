====================================================================
  GTA 6 ENHANCED SAVE MANAGER v3.1.0 — NATIVE SINGLE-FILE .ASI MOD
====================================================================

ONE ~840 KB NATIVE C++ .ASI FILE. ZERO PYTHON. ZERO SETUP.

WHAT IT DOES
------------
- Unlimited archived save slots (breaks the 15-slot cap) with Windows CNG
  SHA-256 verification, Favorites/Lock protection, Restore Bin & Save Diff.
- Full read-only ASAV v2 / JSAV v3 Save Info decoding (Mission, Completion %,
  Money, Playtime, Leonida Region & Coords, Health/Armor/Clock, Garage
  Vehicles & Outfits) — never modifies your raw binary save files.
- 100% Silent Background Timed Autosave (never pauses the game, never
  sends keyboard macros, works while driving/moving/in combat; auto-deploys
  the VISE Luau `_REQUEST_AUTO_SAVE` script for true engine saves).
- Native dark-mode In-Game Menu toggled with F2 (or Controller: LB + D-Pad Down),
  plus F8 to toggle Silent Autosave, Story Timeline, One-Click Undo Last Load,
  and Library Health tools (Verify All SHA-256 & Deduplicate Unlocked).

INSTALL (2 STEPS)
-----------------
1. Copy `GTA6SaveManager.asi` into your VODKA `mods` folder:
      %LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi
   (Tip: Press Win+R, paste `%LOCALAPPDATA%\VODKA\mods`, hit Enter.)

2. Open VODKA Launcher -> Mods -> Refresh -> Toggle `GTA6SaveManager.asi` ON.

3. Launch GTA 6!
   - Press `F2` (or `LB + D-Pad Down`) in-game to open the Save Manager menu.
   - All your archived saves & metadata are stored cleanly outside VODKA's
     root folder in `%LOCALAPPDATA%\GTA6SaveManager\` (VODKA v0.8.1 safe!).

UNINSTALL
---------
Delete `%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi`.
(Your archived saves stay safely preserved in `%LOCALAPPDATA%\GTA6SaveManager\archives\`.)

SAFETY & SOURCE CODE
--------------------
- Pure native C++20 Win32 DLL (zero bundled runtimes, zero child processes).
- Single-player only. Contains ZERO Rockstar Games files or assets.
- 100% open-source (MIT License):
  https://github.com/Observe-1/gta6-auto-n-save-manager
====================================================================
