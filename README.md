<p align="center">
  <img src="docs/promo/promo-hero-banner.jpg" alt="GTA 6 Enhanced Save Manager v4.0.0" width="100%" />
</p>

# GTA 6 Enhanced Save Manager **v4.1.0**

A lightweight, **single-file native C++20 `.asi` mod** (`~1.1 MB`) for **Grand Theft Auto VI on PC (VODKA v0.8.1+ / LarpMoreBetter / LARP / Custom Runners)** on Windows 11.

Breaks GTA 6's default 15-slot save limit with unlimited SHA-256-verified save slots, a **modern matte dark visual UI** with **official GTA 6 mission artwork** + live in-game captures, color-coded save origin filters (`Manual`, `GTA Auto`, `Mod Auto`), configurable retention caps with automatic screenshot cleanup, full read-only Save Info decoding, and a **100% silent background timed autosaver** (zero pause-menu interruption — works while driving, moving, or in combat).

- **Latest Release:** [Releases (v4.1.0)](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest)
- **LibertyCity:** [Download on LibertyCity](https://libertycity.net/files/file250717.html)
- **License:** MIT ([LICENSE](LICENSE) · [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md))
- **Changelog:** [CHANGELOG.md](CHANGELOG.md)

---

## Feature Highlights & Quick Install

| Feature Overview (`v4.0.0`) | Drop-In Single-File Install & Safety |
| :---: | :---: |
| ![Feature Showcase](docs/promo/promo-features-showcase.jpg) | ![Quick Install & Safety](docs/promo/promo-install-safety.jpg) |

---

## Screenshots (`v4.1.0`)

<p align="center">
  <img src="docs/screenshots/v4.1-saves-overview.jpg" alt="Save Manager v4.1.0 Saves Tab — Dual Mission Art & In-Game Capture" width="100%" />
</p>

| Silent Background Autosave (`v4.1.0`) | Multi-Runner Settings & Artwork (`v4.1.0`) |
| :---: | :---: |
| ![Silent Background Autosave](docs/screenshots/v4.1-silent-autosave.jpg) | ![Settings & Maintenance](docs/screenshots/v4.1-settings.jpg) |

---

## What's New in `v4.1.0`

- **Spacious Expanded Window (`1340×840`, monitor-clamped) & Dual Visual Showcase:**
  - **In-Game Capture Primary in Save List:** Every save card on the left shows its own live gameplay frame first so you can tell saves apart instantly (and `+ Save Now` captures GTA 6 behind the overlay too).
  - **Side-by-Side Mission Art + In-Game Capture:** Selecting a save displays **both** GTA 6's official `1024×512` Mission Still (left) and your saved In-Game Capture (right) simultaneously.
  - **Click-to-Expand Full-View Lightbox:** Click Mission Art, In-Game Capture, or the Leonida Location Backdrop to open a full-size preview with a descriptive caption of what is shown, quick view switchers, and a **`− Minimize`** button (`Esc` minimizes the lightbox without closing the Save Manager).
- **Expanded Bottom Location, In-Game Time & Weather Banner:** Full-width bottom visual card rendering the curated **Leonida Region Backdrop** tailored to region, 12-hour in-game time & date, and weather (with live GTA 6 weather tracking via VISE across 168 weather types + dynamic sky/clouds/rain/storm rendering).

## Key Highlights from `v4.0.0`

- **Modern Matte Dark GDI+ UI:** Smooth anti-aliased visual save cards, clean 4-tab layout (`Saves`, `Autosave`, `History`, `Settings`), and progressive disclosure — everyday player stats (Mission Artwork Hero Banner, Completion %, Money, Playtime, Location, Garage & Outfits, Compare Diff) stay clean at a glance while SHA-256 hashes, slot IDs, coordinates, and container headers live inside the one-click **`Save Metadata ▾`** drawer.
- **Official GTA 6 Mission Artwork Extractor (Zero Bundled Assets):** Pure native C++20 `RDS5/ETPF` + `Zlib` + Xbox Series X|S `BCPack` (`MDU rANS` BC1/BC7) + `Gfx10` detiler reads GTA 6's official **`1024×512` Rockstar mission stills** directly from your own local `data/ttdb/ui/ttdb_ui.ttpf` across **79 Chapters 1–5 story missions**, caching decoded JPEGs cleanly in `%LOCALAPPDATA%\GTA6SaveManager\mission_art\`.
- **Live In-Game Capture + Hero Toggle:** Captures crisp 16:9 gameplay thumbnails on save (automatically skipping purple pause-menu screens) and adds an **`Official Art` / `In-Game Cap`** toggle pill directly on the Hero Banner whenever both exist, plus custom per-mission art (`Set Mission Art...`) and Leonida region backdrops.
- **Color-Coded Save Origin Tags & Filters:** Instantly distinguish **`● MOD AUTO`** (emerald), **`● GTA AUTO`** (amber), **`● MANUAL`** (blue), and **`● PRE-SWAP`** (indigo), with matching filter pills (`All`, `★ Fav`, `Manual`, `GTA Auto`, `Mod Auto`).
- **Configurable Save Retention Caps & Auto Screenshot Cleanup:** Pick how many autosaves to keep (`5 / 10 / 15 / 25 / 50 / Keep All`) and an optional global unlocked save cap (`25 / 50 / 100 / Unlimited`). Evicted or permanently deleted saves automatically delete their captured screenshots while **★ Favorites** stay protected forever.

---

## Installation

> **Zero dependencies:** Everything is compiled natively into **one `GTA6SaveManager.asi` file** — no Python installation, no installer scripts, and no extra folders required.

### Option 1: Install via VODKA Launcher (Recommended)

1. Go to the [**Latest Release**](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) and download either:
   - **`GTA6SaveManager.asi`** directly, **or**
   - **`GTA6-Enhanced-Save-Manager-v4.1.0.zip`** and extract `GTA6SaveManager.asi`.
2. Open **VODKA Launcher** and navigate to the **Mods** tab.
3. Click **Open Mods Folder** (or add the file via the Mods panel) and drop **`GTA6SaveManager.asi`** inside the `mods` folder.
4. Click **Refresh** in the VODKA Launcher **Mods** tab and toggle **`GTA6SaveManager.asi`** **ON**.
5. Click **Play** to launch GTA 6!
6. Once in-game, press **`F2`** (or Xbox controller **`LB + D-Pad Down`**) anytime to open the Save Manager overlay.

> **Important (VODKA v0.8.1+ & VISE):**
> - **Without VISE:** Place `GTA6SaveManager.asi` inside `%LOCALAPPDATA%\VODKA\mods\`.
> - **With VISE installed:** VISE loads `.asi` mods from `%LOCALAPPDATA%\VODKA\plugins\` instead of `mods\`.
> - **Never** drop mod files into the VODKA root directory alongside `vodka-launcher.exe`.

---

### Option 2: Manual Installation (VODKA / LarpMoreBetter / LARP / Any ASI Loader)

1. Download **`GTA6SaveManager.asi`** from the [**Latest Release**](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest).
2. Open your `.asi` folder:
   - Press **`Win + R`**, paste the path below, and press **Enter**:
     - Standard VODKA: `%LOCALAPPDATA%\VODKA\mods`
     - VODKA with VISE installed: `%LOCALAPPDATA%\VODKA\plugins`
     - LarpMoreBetter with VISE: `<LarpMoreBetter>\bin\plugins`
   - *(If you use a custom VODKA or LARP directory, open `<Your-Folder>\mods\` or `<Your-Folder>\plugins\` instead.)*
3. Copy **`GTA6SaveManager.asi`** into that folder.
4. Launch GTA 6 through your runner (if not using VISE, toggle the mod ON in the Launcher's **Mods** tab).
5. Press **`F2`** (keyboard) or **`LB + D-Pad Down`** (Xbox controller) in-game to open the Save Manager.
   > **LarpMoreBetter tip:** LMB uses `F2` to free the mouse cursor. Switch the Save Manager hotkey (e.g. to **`F4`**, **`F6`**, or **`Insert`**) in the **Settings** tab or via `GTA6SaveManager.ini`.

---

### Configuration (Auto-Detect + In-Game `Settings` Tab + `GTA6SaveManager.ini`)

`GTA6SaveManager.asi` **automatically detects** VODKA v0.8.1+, portable **LarpMoreBetter** (`bin\..\data\7952987A\saves`), runner environment variables (`LARP_DATA_DIR`, `VICTORY_DATA_DIR`, `VODKA_DATA_DIR`), your active runner's VISE `scripts\` directory, and your GTA 6 installation's `data\ttdb\ui\ttdb_ui.ttpf` for official mission artwork.

You can override any path, retention cap, or hotkey in the in-game **Settings** tab, or by placing a `GTA6SaveManager.ini` file beside `GTA6SaveManager.asi` (portable) or in `%LOCALAPPDATA%\GTA6SaveManager\`:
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

[retention]
autosave_pool_cap = 15
max_unlocked_saves = 0
```

---

### Optional: True In-Engine Silent Autosaves with VISE (No Mod Menu Needed)

`GTA6SaveManager.asi` works **out-of-the-box** with zero extra mods in **Silent Background Archiver** mode.

If you also want GTA 6's internal game engine to write fresh autosaves silently on a timer (even while driving, running, or in combat — with **zero pause-menu flicker**):
1. Install [**VISE**](https://github.com/letilav0/VISE/releases/latest) into your runner folder.
   - **Want zero trainer / mod menus?** In the VISE installer choose **`[4] None — Core + Luau/VFS/MnK/Console only`**, and press **`Y`** when asked to move `.asi` mods into `plugins\`.
2. Launch GTA 6 once — **`GTA6SaveManager.asi` automatically deploys** its silent Luau script (`gta6_save_manager_autosave.luau`, calling GTA VI native `MISC::_REQUEST_AUTO_SAVE`) into your runner's `scripts\` folder.
3. Enable **Autosave** inside the `F2` menu (or press **`F8`**) and choose your interval (`2`, `5`, `10`, `15`, or `30` min).

---

## Controls & Hotkeys

| Input | Action |
| :--- | :--- |
| **`F2`** (Keyboard) | Show / Hide the In-Game Save Manager Menu |
| **`LB + D-Pad Down`** (Controller) | Show / Hide the In-Game Save Manager Menu |
| **`F8`** (Keyboard) | Quick-Toggle Silent Timed Autosave ON / OFF |
| **`Esc`** (while menu open) | Close the Save Manager Menu |

---

## Where Your Data Is Stored

Nothing is ever written into VODKA's root folder. All user data is stored persistently at:
```text
%LOCALAPPDATA%\GTA6SaveManager\
├── archives\      # SHA-256 verified archived save slots
├── thumbnails\    # Auto-captured 16:9 in-game save thumbnails (auto-cleaned on delete)
├── mission_art\   # Cached official mission stills & custom per-mission artwork
├── restore_bin\   # Soft-deleted saves (recoverable)
├── data\          # library.json (settings, favorites, notes, tags, metadata)
└── logs\          # native_asi.log
```

## Updating & Uninstalling

- **To Update:** Close GTA 6, replace `GTA6SaveManager.asi` in your `mods\` or `plugins\` folder with the newer `.asi` file, and relaunch. All your archived saves, favorites, and settings in `%LOCALAPPDATA%\GTA6SaveManager\` are preserved automatically.
- **To Uninstall:** Close GTA 6 and delete `GTA6SaveManager.asi`. Your archived saves remain safely backed up in `%LOCALAPPDATA%\GTA6SaveManager\archives\` until you choose to delete that folder.

---

## Troubleshooting

- **Pressing `F2` doesn't show the overlay over the game:** Switch GTA 6's display mode to **Borderless Windowed** (recommended for all external/Win32 overlays).
- **Official mission art shows Leonida backdrop instead of mission stills:** Open **Settings → GTA 6 Game Art (`ttdb_ui.ttpf`)** and click **Change** to point to your GTA 6 install folder (the folder containing `game\data\ttdb\ui\ttdb_ui.ttpf`).
- **Verify Download Integrity:** Compare your file's SHA-256 hash against `SHA256SUMS.txt` on the [Releases](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) page:
  ```powershell
  Get-FileHash -Algorithm SHA256 "$env:LOCALAPPDATA\VODKA\plugins\GTA6SaveManager.asi"
  ```

---

## Building from Source

Requires Windows 11 + [LLVM-MinGW (UCRT x64)](https://github.com/mstorsjo/llvm-mingw) + Python 3.10+:
```powershell
powershell -ExecutionPolicy Bypass -File .\Package-Release.ps1
```
This compiles `native_asi/dllmain.cpp` + `native_asi/resource.rc`, runs the native C++ test suite (`native_asi/test_native.cpp`), and outputs `dist/GTA6SaveManager.asi`, `dist/README.txt`, `dist/GTA6-Enhanced-Save-Manager-v4.1.0.zip`, and `dist/SHA256SUMS.txt`.

*(See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for MIT attributions. The legacy Python Desktop Companion App source also remains available in `main.py` via `pip install -r requirements.txt` and `Start-Companion-App.cmd`.)*
