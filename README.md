<p align="center">
  <img src="docs/promo/promo-hero-banner.jpg" alt="GTA 6 Enhanced Save Manager v3.2.0" width="100%" />
</p>

# GTA 6 Enhanced Save Manager **v3.2.0**

A lightweight, **single-file native C++20 `.asi` mod** (`~922 KB`) for **Grand Theft Auto VI on PC (VODKA v0.8.1+ / LarpMoreBetter / LARP / Custom Runners)** on Windows 11.

Breaks GTA 6's default 15-slot save limit with unlimited SHA-256-verified save slots, full read-only Save Info decoding, a **100% silent background timed autosaver** (zero pause-menu interruption — works while driving, moving, or in combat), and a built-in dark-mode in-game menu.

- **Latest Release:** [Releases (v3.2.0)](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest)
- **LibertyCity:** [Download on LibertyCity](https://libertycity.net/files/file250717.html)
- **License:** MIT ([LICENSE](LICENSE))
- **Changelog:** [CHANGELOG.md](CHANGELOG.md)

---

## Feature Highlights & Quick Install

| Feature Overview | Drop-In Single-File Install & Safety |
| :---: | :---: |
| ![Feature Showcase](docs/promo/promo-features-showcase.jpg) | ![Quick Install & Safety](docs/promo/promo-install-safety.jpg) |

## In-Game Screenshots

| In-Game Save Library & Decoded Save Info | 100% Silent Background Autosave (VISE) |
| :---: | :---: |
| ![In-Game Save Library & Decoded Save Info](docs/screenshots/saves-and-info.png) | ![Silent Background Autosave](docs/screenshots/silent-autosave.png) |

| Side-by-Side Save Compare / Diff | About & Version History |
| :---: | :---: |
| ![Side-by-Side Save Compare / Diff](docs/screenshots/save-compare-diff.png) | ![About](docs/screenshots/about-v3.1.0.png) |

---

## Installation

> **Zero dependencies:** Everything is compiled natively into **one `GTA6SaveManager.asi` file** — no Python installation, no installer scripts, and no extra folders required.

### Option 1: Install via VODKA Launcher (Recommended)

1. Go to the [**Latest Release**](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) and download either:
   - **`GTA6SaveManager.asi`** directly, **or**
   - **`GTA6-Enhanced-Save-Manager-v3.2.0.zip`** and extract `GTA6SaveManager.asi`.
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

`GTA6SaveManager.asi` **automatically detects** VODKA v0.8.1+, portable **LarpMoreBetter** (`bin\..\data\7952987A\saves`), runner environment variables (`LARP_DATA_DIR`, `VICTORY_DATA_DIR`, `VODKA_DATA_DIR`), and your active runner's VISE `scripts\` directory.

You can override any path or hotkey in the in-game **Settings** tab, or by placing a `GTA6SaveManager.ini` file beside `GTA6SaveManager.asi` (portable) or in `%LOCALAPPDATA%\GTA6SaveManager\`:
```ini
[paths]
save_root =
runner_dir =
scripts_dir =
data_dir =

[hotkeys]
toggle = F2
autosave = F8
```

---

### Optional: True In-Engine Silent Autosaves with VISE (No Mod Menu Needed)

`GTA6SaveManager.asi` works **out-of-the-box** with zero extra mods in **Silent Background Archiver** mode.

If you also want GTA 6's internal game engine to write fresh autosaves silently on a timer (even while driving, running, or in combat — with **zero pause-menu flicker**):
1. Install [**VISE**](https://github.com/letilav0/VISE/releases/latest) into your VODKA folder.
   - **Want zero trainer / mod menus?** In the VISE installer choose **`[4] None — Core + Luau/VFS/MnK/Console only`**, and press **`Y`** when asked to move `.asi` mods into `plugins\`.
2. Launch GTA 6 once — **`GTA6SaveManager.asi` automatically deploys** its silent Luau script (`gta6_save_manager_autosave.luau`, calling GTA VI native `MISC::_REQUEST_AUTO_SAVE`) into `%LOCALAPPDATA%\VODKA\scripts\`.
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

## Key Features (`v3.1.0`)

- **Unlimited Verified Save Slots:** Archives every live GTA 6 save outside the 15-slot cap with Windows CNG **SHA-256** verification, custom categories (`Manual`, `Mission Backup`, `Autosave`, `Favorites`), notes, and tags.
- **Full Read-Only Save Info Decoding (ASAV v2 / JSAV v3):** Displays real **Mission / Chapter**, **Completion %**, **Money** (Cash / Bank / Stash / Savings), **Total Playtime**, **Leonida Region & Coordinates**, **Health / Armor / In-Game Clock**, **Garage Vehicles** (334-model catalog), **Jason & Lucia Outfits**, and inline **Save Diff** — without ever modifying your raw binary save files.
- **100% Silent Background Autosave:** Never pauses GTA 6, never sends keyboard macros, and rotates old autosaves automatically without ever touching Manual or **★ Favorite** saves.
- **Safety-First Swapping & Protection:**
  - **Atomic Load + 1-Click Undo Last Load:** Always creates a verified Pre-Swap Backup before swapping a save into GTA 6, with one-click rollback if you change your mind.
  - **Favorites & Lock Protection:** Favorited/locked saves cannot be overwritten or deleted until unlocked.
  - **Restore Bin:** Soft-deleted saves stay recoverable (last 20 / 30 days).
  - **Library Health:** One-click Verify All SHA-256, Deduplicate Unlocked Archives, Re-Parse Metadata, and Explorer buttons for both Live Saves & Archives.
- **Clean Native Architecture:** Pure native C++20 Win32 DLL (`~840 KB`), 0-byte PE overlay, zero child processes spawned, zero files written to VODKA's root folder.

---

## Where Your Data Is Stored

Nothing is ever written into VODKA's root folder. All user data is stored persistently at:
```text
%LOCALAPPDATA%\GTA6SaveManager\
├── archives\      # SHA-256 verified archived save slots
├── restore_bin\   # Soft-deleted saves (recoverable)
├── data\          # library.json (settings, favorites, notes, tags, metadata)
└── logs\          # native_asi.log
```

## Updating & Uninstalling

- **To Update:** Close GTA 6, replace `%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi` with the newer `.asi` file, and relaunch. All your archived saves, favorites, and settings in `%LOCALAPPDATA%\GTA6SaveManager\` are preserved automatically.
- **To Uninstall:** Close GTA 6 and delete `%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi`. Your archived saves remain safely backed up in `%LOCALAPPDATA%\GTA6SaveManager\archives\` until you choose to delete that folder.

---

## Troubleshooting

- **Pressing `F2` doesn't show the overlay over the game:** Switch GTA 6's display mode to **Borderless Windowed** (recommended for all external/Win32 overlays).
- **Mod doesn't appear in VODKA Launcher:** Confirm `GTA6SaveManager.asi` is inside `%LOCALAPPDATA%\VODKA\mods\` (not the parent `VODKA\` folder), then click **Refresh** in the Mods tab.
- **Verify Download Integrity:** Compare your file's SHA-256 hash against `SHA256SUMS.txt` on the [Releases](https://github.com/Observe-1/gta6-auto-n-save-manager/releases/latest) page:
  ```powershell
  Get-FileHash -Algorithm SHA256 "$env:LOCALAPPDATA\VODKA\mods\GTA6SaveManager.asi"
  ```

---

## Building from Source

Requires Windows 11 + [LLVM-MinGW (UCRT x64)](https://github.com/mstorsjo/llvm-mingw) + Python 3.10+:
```powershell
powershell -ExecutionPolicy Bypass -File .\Package-Release.ps1
```
This compiles `native_asi/dllmain.cpp` + `native_asi/resource.rc`, runs the native C++ test suite (`native_asi/test_native.cpp`), and outputs `dist/GTA6SaveManager.asi`, `dist/README.txt`, `dist/GTA6-Enhanced-Save-Manager-v3.1.0.zip`, and `dist/SHA256SUMS.txt`.

*(The optional Python Desktop Companion App source also remains available in `main.py` via `pip install -r requirements.txt` and `Start-Companion-App.cmd`.)*
