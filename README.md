<p align="center">
  <img src="docs/promo/promo-hero-banner.jpg" alt="GTA 6 Enhanced Save Manager v4.3.0" width="100%" />
</p>

# GTA 6 Enhanced Save Manager **v4.3.0**

A lightweight, **single-file native C++20 `.asi` mod** (`~1.1 MB`) for **Grand Theft Auto VI on PC** — compatible with **VODKA v0.8.1+**, **LarpMoreBetter**, **LARP**, and custom runners on Windows 11.

- **Unlimited SHA-256 Verified Saves:** Breaks GTA 6's default 15-slot cap with safe atomic swaps, automatic Pre-Swap backups, and one-click undo.
- **Modern Matte Dark Visual UI (`1340×840`):** Smooth anti-aliased GDI+ cards across 4 clean tabs (`Saves`, `Autosave`, `History`, `Settings`).
- **Dual Artwork Showcase & Lightbox:** View official `1024×512` GTA 6 mission stills **side-by-side** with live 16:9 in-game captures, plus click-to-expand full-view previews.
- **100% Silent Background Autosaver:** Saves on a timer with **zero pause-menu interruption** — works while driving, moving, or in combat (via VISE native `_REQUEST_AUTO_SAVE` or silent archiver fallback).
- **Color-Coded Origin Tags & Smart Retention:** Filter by **`Manual`**, **`GTA Auto`**, **`Mod Auto`**, or **`★ Fav`**, set autosave/global caps with automatic screenshot cleanup, and protect Favorites forever.
- **Full Read-Only Save Decoding:** Shows mission, completion %, money, playtime, garage vehicles, outfits, location, 12-hour in-game time, and live weather (168 GTA 6 weather types via VISE) without modifying raw save bytes.
- **Zero Dependencies & Safe Storage:** Single `.asi` DLL — no Python, no installers, no extra folders, and nothing written into your runner's root directory.

---

## Downloads (`v4.3.0`)

| Source | Link | Files |
| :--- | :--- | :--- |
| **GitHub Releases (Official)** | [Releases (Latest — v4.3.0)](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) | `GTA6SaveManager.asi`, `GTA6-Enhanced-Save-Manager-v4.3.0.zip`, `SHA256SUMS.txt` |
| **LibertyCity** | [Enhanced Save Manager & Silent Autosaver v4.3.0](https://libertycity.net/files/gta-6/250717-enhanced-save-manager-silent-autosaver.html) | `GTA6-Enhanced-Save-Manager-v4.3.0.zip` |
| **GTA6-Mods.io** | [Enhanced Save Manager & Silent Autosaver](https://gta6-mods.io/mods/enhanced-save-manager-silent-autosaver-vodka-larpmorebetter) | `GTA6-Enhanced-Save-Manager-v4.3.0.zip` |
| **GTAVIKI** | [Enhanced Save Manager & Silent Autosaver](https://gtaviki.com/mods/120/Enhanced-Save-Manager-Silent-Autosaver-VODKA-LarpMoreBetter-VISE) | `GTA6-Enhanced-Save-Manager-v4.3.0.zip` |

- **Direct `v4.3.0` Tag:** [github.com/.../releases/tag/v4.3.0](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/tag/v4.3.0)
- **Changelog:** [CHANGELOG.md](CHANGELOG.md)
- **License:** MIT ([LICENSE](LICENSE) · [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md))

---

## Screenshots (`v4.1.0`)

<p align="center">
  <img src="docs/screenshots/v4.1-saves-overview.jpg" alt="Save Manager v4.1.0 Saves Tab — Dual Mission Art & In-Game Capture" width="100%" />
</p>

| Silent Background Autosave (`v4.1.0`) | Multi-Runner Settings & Artwork (`v4.1.0`) |
| :---: | :---: |
| ![Silent Background Autosave](docs/screenshots/v4.1-silent-autosave.jpg) | ![Settings & Maintenance](docs/screenshots/v4.1-settings.jpg) |

---

## What's New in `v4.3.0`

- **Extended Autosave Intervals (Beyond 30 min, Custom Up to 1 Year):** Presets expanded from `2–30m` to **`2m / 5m / 10m / 15m / 30m / 45m / 1h / 2h / 4h`**, plus **`-15m / -1m / +1m / +15m / +1h`** stepper buttons, `H:MM:SS` / `Dd HH:MM:SS` countdowns, 64-bit millisecond math, and `[autosave] enabled` / `interval_min` support in `GTA6SaveManager.ini` (up to `525,600 min`).
- **Toast Notification Settings (`Off` / `Errors` / `Warnings` / `Info`):** *(from v4.2.0)* Pick your popup alert verbosity in **Settings → Hotkeys & Notifications → Toast Alerts** (or `[notifications] toast_level =` in `GTA6SaveManager.ini`). Alerts are color-coded by severity (red = error, amber = warning, green = info).
- **Granular Storage Count Limits:** *(from v4.2.0)* Independent caps (including **`Unlimited`**) for **GTA 6 Autosaves**, **Mod Autosaves**, **Manual Saves** *(excluding Pre-Swap backups)*, and **Combined Total** saves, each with live `unlocked / cap` readouts, automatic screenshot cleanup, and full `★ Favorite` protection.
- **`Unbound` Autosave Hotkey:** *(from v4.2.0)* Disable the autosave toggle hotkey completely via **Settings → Hotkeys → Autosave → `Unbound`** (or `autosave = Unbound` in `GTA6SaveManager.ini`).

## Previous Highlights (`v4.1.1`)

- **100% Accurate `Mod Auto` vs `GTA Auto` Classification:** Fixed a timing race where the background watcher could burn the pending VISE receipt on the previously archived slot while GTA 6 was still flushing the new save to disk — mod-triggered saves now stay tagged **`● MOD AUTO`** even when GTA 6 finishes writing 15–30 seconds later.
- **Instant Live Menu Auto-Refresh (Even When Rotating Cap Is Full):** Replaced record-count polling with a monotonic library revision counter so newly saved slots appear immediately in the open menu even when the rotating autosave cap evicts an older save.
- **Verified `Save Now` & `+ Save Now` Feedback:** Fast 1-second polling while a VISE save is in flight, confirmed toasts only after disk verification, automatic live-save snapshot fallback on **`+ Save Now`** when GTA 6 is paused or on its internal cooldown, and clear live status on the **Autosave** tab.
- **Expanded `1340×840` Window & Dual Visual Showcase (v4.1):** Side-by-side **Official GTA 6 Mission Art** + **Live In-Game Capture**, click-to-expand full-view Lightbox with captions and **`− Minimize`**, and a full-width **Location • Time • Weather** Leonida atmosphere banner with live weather tracking across 168 GTA 6 weather types.
- **Cross-Runner Path Guard:** Automatically bypasses stale VODKA/LarpMoreBetter overrides when switching launchers so saves and VISE scripts always target your active runner.

## Core Highlights

- **Official GTA 6 Mission Artwork Extractor (Zero Bundled Assets):**
  - Native C++20 `RDS5/ETPF` + `Zlib` + Xbox Series X|S `BCPack` (`MDU rANS` BC1/BC7) + `Gfx10` detiler reads Rockstar's **`1024×512` mission stills** directly from your own local `data/ttdb/ui/ttdb_ui.ttpf`.
  - Covers **79 Chapters 1–5 story missions**, cached cleanly in `%LOCALAPPDATA%\GTA6SaveManager\mission_art\`.
  - Custom per-mission artwork supported via **`Set Mission Art...`**.
- **Clean 4-Tab Layout & Progressive Disclosure:**
  - **`Saves`:** Visual save cards, filter pills, side-by-side art, Completion %, Money, Playtime, Garage & Outfits, and Compare Diff.
  - **`Autosave`:** Modern pill toggle, extended interval presets (**`2m / 5m / 10m / 15m / 30m / 45m / 1h / 2h / 4h`**) + custom steppers (up to 1 year), and separate retention caps (**`5–50` or `Unlimited`**) for **Mod Autosaves** and **GTA 6 Autosaves**.
  - **`History`:** Unified Story Timeline and Deleted Saves (Restore Bin with `Empty Trash`).
  - **`Settings`:** Auto-detected paths, hotkey pickers (including **`Unbound`** for Autosave), toast alert level (`Off / Errors / Warnings / Info`), granular save limits (**GTA 6 Autosaves**, **Mod Autosaves**, **Manual Saves**, **Combined Total**), `Verify All Saves`, `Clean Duplicates`, `Refresh Save Info`, and folder shortcuts.
  - Technical details (SHA-256 hash, `SARC0000` container/version, coordinates, UTC timestamps) stay tucked inside the one-click **`Save Metadata ▾`** drawer.

---

## Feature Overview & Quick Install Visuals

| Feature Showcase | Drop-In Single-File Install & Safety |
| :---: | :---: |
| ![Feature Showcase](docs/promo/promo-features-showcase.jpg) | ![Quick Install & Safety](docs/promo/promo-install-safety.jpg) |

---

## Installation

> **Zero dependencies:** Everything is compiled into a single **`GTA6SaveManager.asi`** file — no Python, no installer scripts, and no extra folders needed.

### Option 1: Install via VODKA Launcher (Recommended)

1. Download **`GTA6SaveManager.asi`** (or extract it from **`GTA6-Enhanced-Save-Manager-v4.3.0.zip`**) from [GitHub Releases](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) or [LibertyCity](https://libertycity.net/files/gta-6/250717-enhanced-save-manager-silent-autosaver.html).
2. Open **VODKA Launcher → Mods → Open Mods Folder** and place `GTA6SaveManager.asi` inside `mods\`.
3. Click **Refresh**, toggle **`GTA6SaveManager.asi`** **ON**, and press **Play**.
4. In-game, press **`F2`** (or Xbox **`LB + D-Pad Down`**) to open Save Manager.

> **Important (VODKA v0.8.1+ & VISE):**
> - **Without VISE:** `%LOCALAPPDATA%\VODKA\mods\`
> - **With VISE installed:** `%LOCALAPPDATA%\VODKA\plugins\` *(VISE loads `.asi` mods from `plugins\`, not `mods\`)*
> - **Never** drop mod files into the VODKA root folder beside `vodka-launcher.exe`.

### Option 2: Manual Installation (VODKA / LarpMoreBetter / LARP / Any ASI Loader)

1. Download **`GTA6SaveManager.asi`** from [GitHub Releases](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) or [LibertyCity](https://libertycity.net/files/gta-6/250717-enhanced-save-manager-silent-autosaver.html).
2. Copy `GTA6SaveManager.asi` into your runner's `.asi` folder:
   - **Standard VODKA:** `%LOCALAPPDATA%\VODKA\mods\`
   - **VODKA with VISE:** `%LOCALAPPDATA%\VODKA\plugins\`
   - **LarpMoreBetter with VISE:** `<LarpMoreBetter>\bin\plugins\`
   - **Custom runner:** `<Your-Runner>\mods\` or `<Your-Runner>\plugins\`
3. Launch GTA 6 *(if not using VISE, enable the mod in your launcher's Mods tab)*.
4. Press **`F2`** (or **`LB + D-Pad Down`**) to open Save Manager.

> **LarpMoreBetter tip:** LMB uses `F2` to unlock the mouse cursor. Change Save Manager's hotkey (e.g. to **`F4`**, **`F6`**, or **`Insert`**) in the **Settings** tab or via `GTA6SaveManager.ini`.

### Optional: True In-Engine Silent Autosaves with VISE

`GTA6SaveManager.asi` works **out-of-the-box** as a Silent Background Archiver. For true timed engine autosaves (even while driving or in combat):

1. Install [**VISE**](https://github.com/letilav0/VISE/releases/latest) into your runner folder *(choose `[4] None` if you don't want trainer/mod menus, and press `Y` to move `.asi` mods into `plugins\`)*.
2. Launch GTA 6 once — `GTA6SaveManager.asi` automatically deploys `gta6_save_manager_autosave.luau` (calling native `MISC::_REQUEST_AUTO_SAVE`) into your runner's `scripts\` folder.
3. Enable **Autosave** in the menu (or press **`F8`**) and choose your interval.

---

## Configuration (`Settings` Tab & `GTA6SaveManager.ini`)

Everything is **auto-detected** out of the box (VODKA, portable LarpMoreBetter `bin\..\data\7952987A\saves`, `LARP_DATA_DIR` / `VICTORY_DATA_DIR` / `VODKA_DATA_DIR`, VISE `scripts\`, and `data\ttdb\ui\ttdb_ui.ttpf`).

To override any path, retention cap, or hotkey manually, use the in-game **Settings** tab or place a `GTA6SaveManager.ini` beside `GTA6SaveManager.asi` (portable) or in `%LOCALAPPDATA%\GTA6SaveManager\`:

```ini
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
```

---

## Controls & Hotkeys

| Input | Action |
| :--- | :--- |
| **`F2`** *(or custom, e.g. `F4` on LMB)* | Show / Hide Save Manager menu |
| **`LB + D-Pad Down`** (Xbox controller) | Show / Hide Save Manager menu |
| **`F8`** *(configurable, or `Unbound`)* | Quick-Toggle Silent Timed Autosave ON / OFF |
| **`Esc`** | Minimize expanded lightbox (or close menu) |

---

## Where Your Data Is Stored

Nothing is written into your runner's root folder. All persistent data lives under:

```text
%LOCALAPPDATA%\GTA6SaveManager\
├── archives\      # SHA-256 verified archived save slots
├── thumbnails\    # Auto-captured 16:9 in-game save screenshots (auto-cleaned on delete)
├── mission_art\   # Cached official mission stills & custom per-mission artwork
├── restore_bin\   # Soft-deleted saves (recoverable)
├── data\          # library.json (settings, favorites, notes, tags, metadata)
└── logs\          # native_asi.log
```

## Updating & Uninstalling

- **Update:** Close GTA 6, overwrite `GTA6SaveManager.asi` in your `mods\` or `plugins\` folder, and relaunch. All saves, screenshots, favorites, and settings are preserved.
- **Uninstall:** Close GTA 6 and delete `GTA6SaveManager.asi`. Your backups remain safe in `%LOCALAPPDATA%\GTA6SaveManager\archives\` unless you delete that folder.

---

## Troubleshooting

- **Overlay doesn't appear on `F2` (or custom hotkey):** Use **Borderless Windowed** display mode in GTA 6 (recommended for Win32 overlays).
- **Mission art shows the Leonida backdrop instead of mission stills:** Open **Settings → GTA 6 Game Art (`ttdb_ui.ttpf`)** and click **Change** to point to your GTA 6 install folder (containing `game\data\ttdb\ui\ttdb_ui.ttpf`).
- **Verify Download Integrity:** Compare against `SHA256SUMS.txt` on [GitHub Releases](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest):
  ```powershell
  # VODKA (with VISE)
  Get-FileHash -Algorithm SHA256 "$env:LOCALAPPDATA\VODKA\plugins\GTA6SaveManager.asi"

  # LarpMoreBetter (replace with your folder)
  Get-FileHash -Algorithm SHA256 "<LarpMoreBetter>\bin\plugins\GTA6SaveManager.asi"
  ```

---

## Building from Source

Requires Windows 11 + [LLVM-MinGW (UCRT x64)](https://github.com/mstorsjo/llvm-mingw) + Python 3.10+:

```powershell
powershell -ExecutionPolicy Bypass -File .\Package-Release.ps1
```

Compiles `native_asi/dllmain.cpp` + `native_asi/resource.rc`, runs the native C++ unit tests (`native_asi/test_native.cpp`), and outputs:
- `dist/GTA6SaveManager.asi`
- `dist/README.txt`
- `dist/GTA6-Enhanced-Save-Manager-v4.3.0.zip`
- `dist/SHA256SUMS.txt`

*(See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for MIT attributions. The legacy Python Desktop Companion App remains available via `main.py` / `Start-Companion-App.cmd`.)*
