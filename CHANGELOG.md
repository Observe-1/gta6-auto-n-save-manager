# Changelog

All notable changes to **GTA 6 Enhanced Save Manager (VODKA v0.8.1+ / LarpMoreBetter / LARP)** are documented here.

## [v4.3.0] - 2026-12-28
### Extended Autosave Intervals (Beyond 30 min, Custom Up to 1 Year) & `[autosave]` INI
- **Extended Autosave Interval Presets (Beyond 30 Minutes):** Expanded the **Autosave** tab interval bar from `2 / 5 / 10 / 15 / 30 min` to **`2m / 5m / 10m / 15m / 30m / 45m / 1h / 2h / 4h`**.
- **Custom Interval Steppers (`-15m` / `-1m` / `+1m` / `+15m` / `+1h`):** Fine-tune any custom interval from `1 min` up to **`525,600 min` (1 year)** directly in the overlay, with clean `H:MM:SS` / `Dd HH:MM:SS` countdown display and 64-bit millisecond calculation (no 32-bit overflow above 24.8 days).
- **`[autosave]` Section in `GTA6SaveManager.ini`:** Persists and reads `enabled = true|false` and `interval_min = <1..525600>` directly in `GTA6SaveManager.ini` alongside `library.json`.
- **Includes Everything from `v4.2.0`:** Toast notification levels (`Off` / `Errors` / `Warnings` / `Info`), granular storage count limits (**GTA 6 Autosaves**, **Mod Autosaves**, **Manual Saves**, **Combined Total**), **`Unbound`** autosave hotkey option, explicit `Manual` origin preservation, and isolated test handling.

## [v4.2.0] - 2026-12-22
### Toast Notification Levels, Granular Storage Limits & Unbound Autosave Hotkey
- **Toast Notification Settings (`Off` / `Errors` / `Warnings` / `Info`):**
  - Choose exactly which popup toasts appear via **Settings → Hotkeys & Notifications → Toast Alerts** or `GTA6SaveManager.ini` (`[notifications] toast_level = info|warnings|errors|off`).
  - Toasts are now severity-classified and color-coded (emerald for `Info`, amber for `Warnings` such as skipped/fallback saves, and red for `Errors` such as failed loads or missing live saves), and unread higher-severity alerts are protected from being overwritten by lower-severity info messages.
  - Backwards-compatible migration from legacy `show_toast_notifications` boolean settings.
- **Granular Storage Count Limits (Per-Origin + Combined):**
  - Replaced the single shared autosave cap with **4 independent retention limits** (each `0 = Unlimited`, always protecting `★ Favorites` and locked saves, and automatically cleaning up evicted screenshots):
    - **GTA 6 Autosaves:** `5 / 10 / 15 / 25 / 50 / Unlimited`
    - **Mod Autosaves:** `5 / 10 / 15 / 25 / 50 / Unlimited`
    - **Manual Saves:** `5 / 10 / 25 / 50 / 100 / Unlimited` (excludes Pre-Swap backups kept for Undo)
    - **Combined Total:** `10 / 25 / 50 / 100 / 200 / Unlimited`
  - **Autosave** tab now manages **Mod Autosaves** and **GTA 6 Autosaves** separately in sync with **Settings**, showing live `unlocked / cap` counts on every row.
  - Added full `[retention]` parsing & writing in `GTA6SaveManager.ini` (`gta_autosave_cap`, `mod_autosave_cap`, `manual_save_cap`, `max_total_saves`) plus legacy `rotating_pool_cap` / `autosave_cap` / `autosave_pool_cap` migration.
- **`Unbound` Autosave Hotkey Option:**
  - Added **`Unbound`** to **Settings → Hotkeys → Autosave** (also accepts `Unbound` / `None` / `Off` / `Disabled` in `GTA6SaveManager.ini`).
  - Completely skips key polling when unbound and updates tooltips/footer hints cleanly.

## [v4.1.1] - 2026-12-22
### Rock-Solid Mod Autosave Tagging, Instant Menu Refresh & Save Now Verification
- **Fixed Mod Autosaves Occasionally Tagged as `GTA AUTO`:** `SyncLiveSaves()` now skips already-archived slots before checking the pending Mod Autosave receipt and uses a two-phase Peek + Commit handshake (consuming the VISE receipt only *after* the new save is verified and archived). Delayed disk flushes (5–30s after `_REQUEST_AUTO_SAVE`) are now tagged **`● MOD AUTO`** 100% of the time.
- **Fixed Open Menu Not Refreshing When Rotating Pool Is Full:** Replaced `TotalRecordCount()` polling in the overlay timer with a monotonic `LibraryRevision()` counter so newly saved slots appear immediately even when the autosave cap evicts an older slot in the same write.
- **Reliable `Save Now` & `+ Save Now` Feedback + Fallback:**
  - Switches the background watcher to fast 1-second polling while a VISE save request is in flight and only displays a "saved & verified" toast once the new file actually lands on disk.
  - Clicking **`+ Save Now`** in the header now automatically falls back to archiving a verified snapshot of your current live save if GTA 6 is paused, mid-mission, or on its internal autosave cooldown — guaranteeing a save always appears in your list.
  - Clicking **`Save Now`** on the **Autosave** tab now reports honest status if GTA 6 skips `_REQUEST_AUTO_SAVE` (paused/cooldown/mission) while keeping the 120-second `MOD AUTO` receipt armed if GTA 6 flushes after unpausing.

## [v4.1.0] - 2026-12-22
### Dual Visual Showcase, Click-to-Expand Lightbox & Leonida Atmosphere Banner
- **Expanded Window Size (`1340×840`, monitor-clamped):** Spacious layout giving generous breathing room to the save list, side-by-side artwork cards, stats, and expanded Leonida atmosphere banner.
- **In-Game Capture Primary in Save List:** Left-hand save cards always display each save's captured in-game frame first (falling back to Official Mission Art → Leonida backdrop only when no live capture exists), plus improved game-window lookup so manual **`+ Save Now`** snapshots capture live GTA 6 frames behind the overlay too.
- **Side-by-Side Dual Artwork Showcase in Selected View:** Selecting a save now shows **both** **Official Mission Art** (left) and **In-Game Capture** (right) simultaneously — no more toggling or losing sight of either image.
- **Click-to-Expand Full-View Lightbox + Minimize Button:** Click **Mission Art**, **In-Game Capture**, or the **Leonida Location Backdrop** to expand it full-size with zero cropping, a rich descriptive caption of what is shown, quick view switchers, and a prominent **`− Minimize`** button (`Esc` minimizes the lightbox without closing the Save Manager).
- **Expanded Bottom Location, In-Game Time & Weather Card:** Full-width bottom banner powered by the curated **Leonida Region Backdrop** artwork with dynamic sky, time-of-day (12h AM/PM + period + in-game date from JSAV `SimpleVariables`), and weather visuals (sun/moon/stars, clouds, mist, rain streaks, thunderstorm lightning), plus live GTA 6 weather capture via VISE (`MISC::GET_PREV_WEATHER_TYPE_HASH_NAME`) mapped across 168 GTA 6 weather types.
- **Cross-Runner Path Guard & Bulletproof VISE Silent Autosave Hot-Reload:**
  - Automatically bypasses stale cross-runner `custom_save_root` / `custom_runner_dir` overrides when switching between VODKA and LarpMoreBetter, ensuring live manual saves and VISE scripts always target the active running launcher.
  - Embeds `CFG_ENABLED`, `CFG_INTERVAL_MS`, and monotonic `CFG_REQUEST_NONCE` (with `~=` check) directly inside `gta6_save_manager_autosave.luau` via atomic rewrite so VISE's `enable_luau_watch` reloads immediately with zero `require()` caching issues.
  - Clicking **`+ Save Now`** in the top bar now syncs any new disk saves and triggers a fresh silent in-game save via VISE, and the Save List auto-refreshes live as soon as newly saved files finish archiving.

## [v4.0.0] - 2026-12-21
### Major UI/UX Overhaul, Official GTA 6 Mission Artwork & Smart Retention
- **Modern Matte Dark GDI+ UI:** Replaced legacy boxy Win32 GDI drawing with smooth anti-aliased GDI+ cards, clean luminance hierarchy, embedded app icon in a sleek 60px top navigation bar, and **4 streamlined tabs** (`Saves`, `Autosave`, `History`, `Settings`).
- **Native Official GTA 6 Mission Artwork Extractor (`native_asi/ttdb_extractor.h`, `bcpack_tables.h`, `mission_catalog.h`):**
  - Reads GTA 6's official **`1024×512` Rockstar mission stills** directly on demand from your own local `data/ttdb/ui/ttdb_ui.ttpf` (`RDS5/ETPF` texture store) via a pure native C++20 **Zlib + Xbox Series X|S BCPack (`MDU rANS` BC1/BC7) + Gfx10 detiler** — zero extra mods, zero bundled game assets, zero RPF9 keys, and zero new Windows DLL imports.
  - Supports **79 official Chapters 1–5 mission stills** with auto-detection of `ttdb_ui.ttpf` (via `lmb.toml`, read-only VODKA `launcher-config.json`, `Settings` override, or `GTA6SaveManager.ini` `game_dir =`) and caches decoded JPEGs in `%LOCALAPPDATA%\GTA6SaveManager\mission_art\`.
  - **4-Tier Mission Artwork + Hero Toggle Pill:** Custom per-mission artwork (`Set Mission Art...`) → Live 16:9 in-game capture (with pause-menu purple-screen filter) or Official GTA 6 mission still (toggleable via `Official Art` / `In-Game Cap` right on the hero banner) → Curated Leonida region & time-of-day art backdrop.
- **Color-Coded Save Origin Tags & Filter Bar:** Every save is clearly labeled and filterable by origin: **`● MOD AUTO`** (emerald), **`● GTA AUTO`** (amber), **`● MANUAL`** (sky blue), and **`● PRE-SWAP`** (indigo), with matching filter pills (`All`, `★ Fav`, `Manual`, `GTA Auto`, `Mod Auto`).
- **Progressive Disclosure (`Save Metadata ▾`):** Default save inspector shows only what players actually care about at a glance (Mission Artwork Hero Banner, Completion %, clean `Load Save` CTA, Money, Playtime, Location, Garage & Outfits, and Compare Diff). Power-user technical fields (SHA-256 hash, `SARC0000` container/version, Mission Progress ID, exact coordinates, file sizes, UTC timestamps, kills) remain one click away inside **`Save Metadata ▾`**.
- **Configurable Save Retention & Automatic Screenshot Cleanup:** Pick how many autosaves to keep (`5 / 10 / 15 / 25 / 50 / Keep All`) on the `Autosave` tab and an optional global unlocked save cap (`25 / 50 / 100 / Unlimited`) in `Settings` (persisted in `GTA6SaveManager.ini`). Whenever old saves are auto-evicted or permanently deleted from Trash, their captured screenshots (`thumbnails/<id>.jpg`) are deleted automatically too — ★ Favorites are always protected.
- **Simplified Navigation & History:** Modern pill toggle switch on the `Autosave` tab, friendly short dates (`Dec 21, 22:11`), and unified `History` tab combining **Story Timeline** and **Deleted Saves (Restore Bin)** with **Empty Trash**.

## [v3.2.0] - 2026-12-21
### Configurable Multi-Runner Support (VODKA, LarpMoreBetter, Custom)
- **Smart Auto-Detection:** Automatically resolves the active host executable directory, plugin directory, and VISE `scripts\` folder. Detects live save roots in priority order: custom override (`library.json` / `GTA6SaveManager.ini`) -> `LARP_DATA_DIR` / `VICTORY_DATA_DIR` / `VODKA_DATA_DIR` env vars -> runner-relative `data\7952987A\saves` (portable LarpMoreBetter `bin\..\data\...`) -> `%APPDATA%\app.skuza.vodka\data\...` -> `%LOCALAPPDATA%\larp-more-better\data\...`.
- **New In-Game `Settings` Tab:** Browse & override **Save Root** and **Runner / VISE Directory** with native Win32 folder pickers, reset to Auto-Detect anytime, open the config folder, and customize **Toggle Menu** (`F2`, `F4`, `F5`, `F6`, `F7`, `F11`, `Insert`, `Home`, `End`) and **Silent Autosave** (`F8`, `F6`, `F7`, `F11`, `Pause`, `ScrollLock`) hotkeys.
- **Portable `GTA6SaveManager.ini`:** Drop a `GTA6SaveManager.ini` file beside `GTA6SaveManager.asi` (or in `%LOCALAPPDATA%\GTA6SaveManager\`) to configure `[paths]` (`save_root`, `runner_dir`, `scripts_dir`, `data_dir`) and `[hotkeys]` (`toggle`, `autosave`).
- **Runner-Aware VISE Deployment:** Only deploys `gta6_save_manager_autosave.luau` into the active runner's `scripts\` directory when `vise-luau.asi` is actually detected.
- Expanded native C++ unit tests covering hotkey parsing, portable LarpMoreBetter runner-relative auto-detection, `GTA6SaveManager.ini` overrides, and `LARP_DATA_DIR` env var detection.

## [v3.1.0] - 2026-12-20
### Pure Native C++20 Single-File `.ASI` Architecture
- Rebuilt the entire mod as a **single `~840 KB` native C++20 x64 `.asi` DLL** (`GTA6SaveManager.asi`) compiled with LLVM-MinGW UCRT — zero Python installation, zero external folders, and zero setup scripts needed.
- **VirusTotal ML Clean Architecture:** Eliminated the 13 MB PE+ZIP overlay, removed all `CreateProcessW` / `tar.exe` dropper behavior, added standard PE sections (`.pdata`, `.rsrc` with `VS_VERSION_INFO` + embedded custom icon, `.reloc`) and valid Windows `ImageHlp` PE CheckSum, importing only built-in Windows 11 DLLs (`KERNEL32`, `USER32`, `GDI32`, `SHELL32`, `bcrypt`, UCRT).
- Native read-only **ASAV v2 / JSAV v3 decoder** using Windows CNG `bcrypt.dll` (`AES-256-CTR` + `SHA-256`) + pure C++ LZ4 + embedded 334-vehicle catalog.
- Native dark-mode Fluent **`F2` / `LB + D-Pad Down` In-Game Menu** + `F8` silent autosave toggle, Story Timeline, Save Diff, Undo Last Load, Library Health (Verify All & Dedup), Restore Bin, and automatic VISE Luau `_REQUEST_AUTO_SAVE` deployment.
- Minimal 2-file release package (`GTA6SaveManager.asi` + `README.txt`) with both VODKA Launcher and Manual install guides.

## [v3.0.0] - 2026-12-20
### UX Overhaul & Tooltips
- Complete Fluent-style dark-mode UX redesign with a persistent left navigation sidebar (`Save Library`, `Story Timeline`, `Silent Autosave`, `Library Health`, `Restore Bin`, `Settings`, `About & Help`).
- Contextual right-hand Save Inspector with hero completion progress bar, 2×2 KPI stat tiles (`Money`, `Playtime`, `Location`, `Health/Clock`), and clear primary/secondary action hierarchy.
- Added dark-glass hover tooltips (`ui/tooltips.py`) and plain-language supporting text across every button, filter, toggle, stat tile, and setting.
- Added right-click context menu on saves and keyboard shortcuts (`Ctrl+S`, `Ctrl+R`, `Ctrl+F`, `Delete`).

### New Save QoL Features
- **Quick Undo Last Load (`↩ Undo Last Load`):** One-click instant rollback to your automatic Pre-Swap Backup.
- **Live in GTA 6 Now Status Strip:** Live read-only readout of active `SARC0000` / `SARC0015` mission, completion %, money, and archive sync state.
- **Story Progression Timeline:** Automatic chronological mission milestones with completion % and money deltas + automatic `Milestone` tagging.
- **Library Health Suite:** Full library SHA-256 audit (`Verify All`), safe Duplicate Cleanup (moves older unlocked duplicates to Restore Bin), Re-Parse Metadata refresh, and Full Library Disaster-Recovery `.zip` Export.
- **Batch Multi-Select Tools:** Batch Tag, Batch Favorite/Lock, and Batch Move to Restore Bin + Snapshot Quick-Note Templates.

### Production Distribution
- 100% portable, user-path-independent Windows launchers (`Start-Save-Manager.cmd`, `Start-Companion-App.cmd`, `Install-VODKA-Mod.cmd`, `Uninstall-VODKA-Mod.cmd`, `Create-Shortcuts.ps1`).
- Added `LICENSE` (MIT), `requirements.txt`, `CHANGELOG.md`, and `Package-Release.ps1` generating a distribution ZIP with `SHA256SUMS.txt`.

## [v2.1.0] - 2026-12-20
- Removed pause-menu keyboard macros completely (`Esc`/`Up`/`Down`/`Enter` never sent; never pauses/unpauses GTA 6; works while moving or in combat).
- Added VISE Silent Native Engine trigger (`gta6_save_manager_autosave.luau`) calling binary-verified `MISC::_REQUEST_AUTO_SAVE` (`0x84760FFBBA83E5AF`, `"->b"`) plus zero-dependency Silent Background Archiver fallback.

## [v2.0.0] - 2026-12-20
- In-Game-First Menu (`F2` / `LB + D-Pad Down`) with optional Desktop Companion App.
- Native VODKA Mods section plugin (`GTA6SaveManager.asi`) auto-starting with `vodka.exe`.
- Full read-only AES-256-CTR + LZ4 + JSAV v3 decoding (Money, Playtime, Location, Vehicles, Outfits, Health/Clock).
- Custom Vice/Leonida `.ico`/`.png` icon, File Explorer buttons, and versioned About page.

## [v1.0.0] - 2026-12-20
- Initial Phase 1–4 release: unlimited SHA-256 verified save archiving, atomic copy/swap, Favorites/Lock protection, Restore Bin, ASAV v2 header parser, Save Compare / Diff, Timed Autosave, and Phase 4 Overlay.
