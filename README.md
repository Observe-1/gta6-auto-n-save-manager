# GTA 6 Enhanced Save Manager (VODKA v0.8.1 / LARP)

Standalone, safety-first Save Manager mod for **GTA 6 PC (VODKA v0.8.1 & LARP)** on Windows 11.
Installed cleanly in `D:\GTA6\GTA6_mods\GTA6SaveManager` — completely isolated from `C:\Users\Louis\AppData\Local\VODKA` so nothing interferes with `vodka-launcher.exe`.

## Launch
Double-click **`Start-Save-Manager.cmd`** (or run `python main.py`).

## Features
- **Phase 1 — Core Save Manager (`core/`)**
  - Unlimited archived save slots (`#001`, `#002`, …) grouped into `Manual`, `Mission Backup`, `Autosave (Rotating)`, `Pre-Swap Backup`, `Imported`, and `★ Favorites`.
  - Auto-detection of VODKA v0.8.1 save paths via `launcher-config.json` + manual folder picker (`+` button).
  - Real-time debounced file watcher archiving every new save/autosave with **SHA-256 verification**.
  - Atomic copy/swap when activating an archived save (always backs up the currently active live slot first; never mutates raw binary save files).
  - Sidecar SQLite + JSON metadata store (`data/save_manager.db`): custom names, free-text notes, color-coded tags (`Story`, `Free Roam`, `100% Grind`, `Experimental`, `Heist Choice`, `Milestone`), Favorites & Lock overwrite/delete protection.
  - Explicit Confirm-Before-Delete dialog + Soft-Delete **Restore Bin** (30-day / last-20 retention).
  - One-click **Snapshot Now**, verifiable **Export / Import `.zip`**, Disk Usage Monitor + safe Prune Unlocked Autosaves, and startup **Session Recovery Check**.
- **Phase 2 — Read-Only Extended Save Info (`parser/`)**
  - Modular `ISaveParser` plugin layer with verified **VODKA v0.8.1 `ASAV` v2** + Xbox Connected Storage parsing.
  - Extracts mission/chapter title, completion %, save timestamp, slot index, autosave flag, compressed/uncompressed payload size, progression flags, and internal checksums.
  - Graceful `Unavailable for this build` fallback for encrypted inner payload fields or future binary format changes.
  - Side-by-side **Compare / Diff** view between any two saves.
- **Phase 3 — Configurable Timed Autosave (`autosave/`)**
  - Prominent global **Autosave On/Off** switch in UI, Overlay, and optional `F8` hotkey.
  - Presets (`2`, `5`, `10`, `15`, `30` min + custom integer minutes; default `5 min`), live countdown, and state indicator (`Idle`, `Waiting for Safe State`, `Saving`, `Skipped - Busy`, `Disabled`).
  - Dedicated **Rotating Autosave Pool** (default cap: `15`) that never touches Manual or Favorited/Locked saves.
  - **Safe Mode** external pause-menu backend (`vodka.exe` focus check + active-input guard) + toast/sound notifications.
- **Phase 4 — In-Game Overlay & Silent Hook Bridge (`overlay/`)**
  - Lightweight translucent borderless overlay toggled by **`F2`** or Xbox controller **`LB + D-Pad Down`**.
  - `VodkaHookTrigger` bridge + C++20 DLL source (`overlay/native_hook/`) with strict `vodka.exe` PE/SHA-256 verification and automatic fallback to Safe Mode whenever internal offsets are unverified.

## Running Unit Tests
Run **`Run-Tests.cmd`** (all tests run exclusively against isolated temporary mock save directories and read-only backups — never touching live saves).
