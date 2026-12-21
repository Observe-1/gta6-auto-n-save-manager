# Distribution & Listing Copy Kit — GTA 6 Enhanced Save Manager `v4.0.0`

Use this copy-paste kit to publish **v4.0.0** cleanly across **LibertyCity**, **GTAVIKI** (`gtaviki.com/mods`), **GTA6-Mods.io**, **VODKA / VISE / LarpMoreBetter Discord**, and **Reddit** with consistent branding and zero drift.

---

## Core Listing Metadata
- **Title (Full):** `GTA 6 Enhanced Save Manager & Silent Autosaver v4.0.0 (VODKA / LarpMoreBetter / VISE)`
- **Title (When site auto-adds "for GTA 6"):** `Enhanced Save Manager & Silent Autosaver v4.0.0 (VODKA / LarpMoreBetter / VISE)`
- **Author:** `Observe`
- **Version:** `4.0.0`
- **Category:** `Scripts` / `Tools & Utilities`
- **Tags:** `save manager`, `autosave`, `silent autosave`, `unlimited saves`, `VODKA`, `LarpMoreBetter`, `VISE`, `ASI`
- **Source / Mirror URL:** `https://github.com/Observe-1/gta6-auto-n-save-manager/releases/tag/v4.0.0`
- **LibertyCity Listing:** `https://libertycity.net/files/file250717.html`
- **License:** MIT (100% Open Source)

---

## Files to Upload
- **Archive ZIP:** `dist\GTA6-Enhanced-Save-Manager-v4.0.0.zip` *(contains ONLY `GTA6SaveManager.asi` + `README.txt`)*
- **Or Single `.asi`:** `dist\GTA6SaveManager.asi` (`~1.1 MB`, pure native C++20 x64 DLL)
- **Cover & Gallery Images (16:9):**
  1. `docs\promo\promo-hero-banner.jpg` *(Cover)*
  2. `docs\promo\promo-features-showcase.jpg`
  3. `docs\promo\promo-install-safety.jpg`

---

## Short Summary (1–2 Sentences, <=200 chars)
> Single-file native C++20 .asi mod (~1.1 MB) for VODKA & LarpMoreBetter — modern matte dark UI, official GTA 6 mission art, unlimited SHA-256 saves, origin filters & 100% silent autosaving.

---

## Full Description (Markdown)

```markdown
**GTA 6 Enhanced Save Manager v4.0.0** is a lightweight, single-file native C++20 `.asi` mod (`~1.1 MB`) for **VODKA v0.8.1+**, **LarpMoreBetter**, **LARP**, and custom runners on Windows 11. Zero Python installation, zero installer scripts, and zero extra folders required.

### What's New in v4.0.0
- **Modern Matte Dark GDI+ UI:** Complete visual & UX overhaul with smooth rounded save cards, 4 clean tabs (`Saves`, `Autosave`, `History`, `Settings`), and a one-click **`Save Metadata ▾`** drawer that keeps technical SHA-256 hashes, progress IDs, and coordinates out of your way until you want them.
- **Official GTA 6 Mission Artwork + Live In-Game Captures:** Built-in read-only C++20 `RDS5/ETPF` + `Zlib` + Xbox `BCPack`/`Gfx10` extractor loads GTA 6's official **`1024×512` mission stills** directly from your own local `data/ttdb/ui/ttdb_ui.ttpf` across **79 story missions** (zero bundled game assets). Also captures 16:9 live in-game save thumbnails (skipping purple pause screens) with a one-click **`Official Art` / `In-Game Cap`** toggle on the hero banner.
- **Color-Coded Save Origin Tags & Filter Bar:** Clearly separates **`● MOD AUTO`** (green), **`● GTA AUTO`** (amber), **`● MANUAL`** (blue), and **`● PRE-SWAP`** (indigo), with dedicated filter pills (`All`, `★ Fav`, `Manual`, `GTA Auto`, `Mod Auto`).
- **Configurable Save Retention Caps & Auto Screenshot Cleanup:** Pick how many autosaves to keep (`5 / 10 / 15 / 25 / 50 / Keep All`) and an optional global unlocked save cap (`25 / 50 / 100 / Unlimited`). Evicted and deleted saves automatically clean up their thumbnails while **★ Favorites** stay protected forever.

### Core Features
- **Unlimited Verified Save Slots:** Breaks GTA 6's 15-slot cap with Windows CNG **SHA-256** verification, custom notes, and tags.
- **Full Read-Only Save Info & Diff (ASAV v2 / JSAV v3):** Displays Mission / Chapter, Completion %, Money (Cash, Bank, Stash, Savings), Total Playtime, Leonida Region & Coordinates, Health / Armor / In-Game Clock, Garage Vehicles (334-model catalog), Jason & Lucia Outfits, and Side-by-Side Save Diff — without modifying raw save binaries.
- **100% Silent Background Timed Autosave:** Never pauses GTA 6 and never sends fake keyboard macros — works seamlessly while moving, driving, or in combat. Uses a rotating autosave pool and automatically deploys a VISE Luau script (`MISC::_REQUEST_AUTO_SAVE`) when VISE is detected.
- **Safety-First Swaps & Protection:** Atomic Load + **1-Click Undo Last Load**, Favorites & Lock protection, Soft-Delete Restore Bin with Empty Trash, Story Progression Timeline, and multi-runner Settings + `GTA6SaveManager.ini`.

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
- All user archives, thumbnails, cached mission art & settings live cleanly in `%LOCALAPPDATA%\GTA6SaveManager\`.
- 100% Open Source (MIT): https://github.com/Observe-1/gta6-auto-n-save-manager
```
