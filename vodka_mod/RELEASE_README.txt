====================================================================
  GTA 6 ENHANCED SAVE MANAGER v3.0.0 — SINGLE-FILE VODKA MOD (.ASI)
====================================================================

ONE FILE. ZERO SETUP. ZERO PYTHON INSTALL NEEDED.

WHAT IT DOES
------------
- Unlimited archived save slots (breaks the 15-slot cap) with SHA-256
  integrity checks, Favorites/Lock protection, Restore Bin, tags & notes.
- Full read-only Save Info decoding (Mission, Completion %, Cash,
  Playtime, Location, Garage Vehicles, Outfits, Health/Clock & Diff).
- 100% Silent Background Timed Autosave (never pauses the game, never
  sends keyboard macros, works while driving/moving/in combat; auto-deploys
  the VISE Luau `_REQUEST_AUTO_SAVE` script for true engine saves).
- In-Game Menu toggled with F2 (or Controller: LB + D-Pad Down), plus
  optional Desktop Companion App (Story Timeline, One-Click Undo Last Load,
  Library Health / Dedup / Full Backup ZIP).

INSTALL (2 STEPS)
-----------------
1. Copy `GTA6SaveManager.asi` into your VODKA `mods` folder:
      %LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi
   (Tip: Press Win+R, paste `%LOCALAPPDATA%\VODKA\mods`, hit Enter.)

2. Open VODKA Launcher -> Mods -> Refresh -> Toggle `GTA6SaveManager.asi` ON.

3. Launch GTA 6!
   - First launch unpacks the built-in runtime cleanly into:
        %LOCALAPPDATA%\GTA6SaveManager\
     (Nothing is ever written to VODKA's root folder — VODKA v0.8.1 safe!)
   - Press `F2` (or `LB + D-Pad Down`) in-game to open the Save Manager menu.
   - Click "Desktop App" inside the F2 menu anytime for the full dashboard.

UNINSTALL
---------
Delete `%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi`.
(Your archived saves stay safely preserved in `%LOCALAPPDATA%\GTA6SaveManager\archives\`.)

SAFETY & SOURCE CODE
--------------------
- Single-player only. Contains ZERO Rockstar Games files or assets.
- Never modifies your raw save binaries (all metadata lives in a local DB).
- 100% open-source (MIT License):
  https://github.com/Observe-1/gta6-auto-n-save-manager
====================================================================
