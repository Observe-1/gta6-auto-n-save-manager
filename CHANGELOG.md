# Changelog

All notable changes to **GTA 6 Enhanced Save Manager (VODKA v0.8.1 / LARP)** are documented here.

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
