# Distribution & Listing Copy Kit — GTA 6 Enhanced Save Manager `v3.2.0`

Use this copy-paste kit to publish **v3.2.0** cleanly across **GTAVIKI** (`gtaviki.com/mods`), **GTA6-Mods.io**, **GTA6Modding**, **VODKA / VISE / LarpMoreBetter Discord**, and **Reddit** with consistent branding and zero drift.

---

## Core Listing Metadata
- **Title (Full):** `GTA 6 Enhanced Save Manager & Silent Autosaver v3.2.0 (VODKA / LarpMoreBetter / VISE)`
- **Title (When site auto-adds "for GTA 6"):** `Enhanced Save Manager & Silent Autosaver v3.2.0 (VODKA / LarpMoreBetter / VISE)`
- **Author:** `Observe`
- **Version:** `3.2.0`
- **Category:** `Scripts` / `Tools & Utilities`
- **Tags:** `save manager`, `autosave`, `silent autosave`, `unlimited saves`, `VODKA`, `LarpMoreBetter`, `LARP`, `VISE`, `ASI`, `QoL`, `overlay`
- **Source / Mirror URL:** `https://github.com/Observe-1/gta6-auto-n-save-manager/releases/tag/v3.2.0`
- **LibertyCity Listing:** `https://libertycity.net/files/file250717.html`
- **License:** MIT (100% Open Source)

---

## Files to Upload
- **Archive ZIP:** `dist\GTA6-Enhanced-Save-Manager-v3.2.0.zip` *(contains ONLY `GTA6SaveManager.asi` + `README.txt`)*
- **Or Single `.asi`:** `dist\GTA6SaveManager.asi` (`922 KB`, pure native C++20 x64 DLL)
- **Cover & Gallery Images (1344×756, 16:9):**
  1. `docs\promo\promo-hero-banner.jpg` *(Cover)*
  2. `docs\promo\promo-features-showcase.jpg`
  3. `docs\screenshots\saves-and-info.png`
  4. `docs\screenshots\silent-autosave.png`
  5. `docs\screenshots\save-compare-diff.png`
  6. `docs\promo\promo-install-safety.jpg`
  7. `docs\screenshots\about-v3.1.0.png`

---

## Short Summary (1–2 Sentences)
> Single-file native C++20 `.asi` mod (~922 KB) for VODKA, LarpMoreBetter, LARP, and custom runners that breaks GTA 6's 15-slot save limit, decodes full read-only Save Info & Diff, and adds 100% silent background timed autosaving (zero pause menu — works while driving or in combat) with an in-game `F2` / `LB + D-Pad Down` menu.

---

## Full Description (Markdown)

```markdown
**GTA 6 Enhanced Save Manager v3.2.0** is a lightweight, single-file native C++20 `.asi` mod (`~922 KB`) for **VODKA v0.8.1+**, **LarpMoreBetter**, **LARP**, and custom runners on Windows 11. Zero Python installation, zero installer scripts, and zero extra folders required.

### Key Features
- **Unlimited Verified Save Slots:** Breaks GTA 6's 15-slot cap with Windows CNG **SHA-256** verification, categories (`Manual`, `Mission Backup`, `Autosave`, `Favorites`), notes, and tags.
- **Full Read-Only Save Info & Diff (ASAV v2 / JSAV v3):** Displays Mission / Chapter, Completion %, Money (Cash, Bank, Stash, Savings), Total Playtime, Leonida Region & Coordinates, Health / Armor / In-Game Clock, Garage Vehicles (334-model catalog), Jason & Lucia Outfits, and Side-by-Side Save Diff — without ever modifying raw save binaries.
- **100% Silent Background Timed Autosave:** Never pauses GTA 6 and never sends fake keyboard macros — works seamlessly while moving, driving, or in combat. Uses a rotating autosave pool (never touches Manual or Favorite saves) and automatically deploys a VISE Luau script (`MISC::_REQUEST_AUTO_SAVE`) when VISE is detected.
- **Safety-First Swaps & Protection:**
  - **Atomic Load + 1-Click Undo Last Load:** Always creates a verified Pre-Swap Backup before loading an archived slot, with instant rollback.
  - **Favorites & Lock Protection:** Locked/favorited saves cannot be overwritten or deleted until unlocked.
  - **Soft-Delete Restore Bin:** Keeps deleted saves recoverable (last 20 / 30 days).
  - **Library Health & Story Timeline:** One-click Verify All SHA-256, Deduplicate Unlocked Archives, Re-Parse Metadata, Story Progression Timeline, and Explorer shortcuts.
- **Multi-Runner Settings & Custom Hotkeys (New in v3.2.0):** Auto-detects VODKA, portable LarpMoreBetter, and `LARP_DATA_DIR` / `VICTORY_DATA_DIR` / `VODKA_DATA_DIR`, plus an in-game **Settings** tab and optional `GTA6SaveManager.ini` for custom paths & hotkeys.

### Installation (2 Steps)
1. Extract **`GTA6SaveManager.asi`** from the ZIP.
2. Drop it into your runner's `.asi` folder *(never into the runner root beside `vodka-launcher.exe`)*:
   - **Standard VODKA (without VISE):** `%LOCALAPPDATA%\VODKA\mods\GTA6SaveManager.asi` → VODKA Launcher → Mods → Refresh → Toggle **ON**.
   - **VODKA with VISE:** `%LOCALAPPDATA%\VODKA\plugins\GTA6SaveManager.asi`.
   - **LarpMoreBetter / LARP + VISE:** `<LarpMoreBetter>\bin\plugins\GTA6SaveManager.asi` *(tip: on LarpMoreBetter, switch Toggle hotkey from `F2` to `F4`/`F6`/`Insert` in Settings or `GTA6SaveManager.ini`)*.
3. Launch GTA 6 and press **`F2`** (or Xbox **`LB + D-Pad Down`**) anytime! Press **`F8`** to quick-toggle Silent Autosave.

*(Want true in-engine silent timed autosaves without installing a mod menu? Install VISE with option `[4] None — Core + Luau/VFS/MnK/Console only`.)*

### Safety & Open Source
- Single-player only. Contains zero Rockstar Games files or assets.
- All user archives & metadata live cleanly in `%LOCALAPPDATA%\GTA6SaveManager\`.
- 100% Open Source (MIT): https://github.com/Observe-1/gta6-auto-n-save-manager
```

---

## Short Discord / Community Showcase Post (VODKA / VISE / LarpMoreBetter)

```markdown
**GTA 6 Enhanced Save Manager v3.2.0 — Single-File Native `.ASI` (VODKA / LarpMoreBetter / VISE)**

Tired of the 15-slot cap or losing progress mid-session? Drop **one ~922 KB native C++ `.asi` file** into `mods/` (or `plugins/` with VISE) — zero Python, zero setup:
- **Unlimited SHA-256 verified save slots** + Favorites/Lock + Restore Bin + **1-Click Undo Last Load**
- **Full read-only Save Info & Diff** (Mission, Completion %, Money, Playtime, Leonida Coords, Vehicles & Outfits)
- **100% Silent Timed Autosave** — zero pause-menu macros, works while driving/moving/in combat (auto-deploys VISE `_REQUEST_AUTO_SAVE` Luau script when VISE is present)
- **Multi-runner support** (VODKA, LarpMoreBetter, LARP, custom paths + in-game Settings & custom hotkeys via `F2` / `LB + D-Pad Down`)

Download (MIT Open Source):
- GitHub Release: https://github.com/Observe-1/gta6-auto-n-save-manager/releases/tag/v3.2.0
- LibertyCity: https://libertycity.net/files/file250717.html
```
