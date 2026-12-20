"""Application version, release history, and distribution metadata."""

APP_NAME = "GTA 6 Enhanced Save Manager"
APP_ID = "Observe1.GTA6EnhancedSaveManager.V3"
__version__ = "3.1.0"
BUILD_DATE = "2026-12-20"
TARGET_RUNTIME = "VODKA v0.8.1 / LARP"
REPO_URL = "https://github.com/Observe-1/gta6-auto-n-save-manager"
VISE_RELEASES_URL = "https://github.com/letilav0/VISE/releases/latest"

CHANGELOG = [
    (
        "v3.1.0",
        "2026-12-20",
        [
            "Pure native C++20 single-file GTA6SaveManager.asi (~840 KB, zero Python install, 0-byte PE overlay, zero child processes)",
            "Native Windows CNG (bcrypt.dll) SHA-256 & AES-256-CTR + pure C++ LZ4 ASAV v2 / JSAV v3 decoder + 334-vehicle catalog",
            "Native dark-mode F2 / LB+Down In-Game Menu, Story Timeline, Save Diff, Undo Last Load, Library Health & VISE Silent Autosave",
            "Minimal distribution release: just GTA6SaveManager.asi + 2-step README.txt (VODKA Launcher & Manual install)",
        ],
    ),
    (
        "v3.0.0",
        "2026-12-20",
        [
            "Complete UX redesign: modern Fluent dark sidebar layout, focused workspace width, KPI stat tiles, visual completion bar, and right-click context menus",
            "Comprehensive hover tooltips and plain-language supporting text across every screen, button, and setting",
            "Quick Undo Last Swap: one-click instant rollback to your automatic Pre-Swap backup",
            "Story Timeline view: automatic mission progression milestones with money, playtime, and completion deltas",
            "Library Health Suite: Verify All SHA-256 audit, Safe Duplicate Cleanup, Re-Parse Metadata refresh, and Full Library Disaster-Recovery .zip Export",
            "Batch multi-select operations (Batch Tag, Batch Lock/Favorite, Batch Delete) + Quick-Note Snapshot Templates + Keyboard Shortcuts (Ctrl+S, Ctrl+F, Ctrl+R)",
            "Production-ready distribution: 100% portable path-independent launchers, MIT License, CHANGELOG.md, requirements.txt, and verified release ZIP packager with SHA256SUMS.txt",
        ],
    ),
    (
        "v2.1.0",
        "2026-12-20",
        [
            "Removed pause-menu keyboard macros completely (zero Esc/Up/Down/Enter keystrokes; works while moving or in combat)",
            "Added VISE Silent Native Engine trigger calling binary-verified MISC::_REQUEST_AUTO_SAVE (0x84760FFBBA83E5AF) + zero-dependency Silent Background Archiver",
        ],
    ),
    (
        "v2.0.0",
        "2026-12-20",
        [
            "In-Game-First Menu (F2 / LB + D-Pad Down) + native VODKA Mods section plugin (GTA6SaveManager.asi)",
            "Full read-only AES-256-CTR + LZ4 + JSAV v3 save decoding (Money, Playtime, Location, Vehicles, Outfits, Status)",
            "Custom Vice/Leonida app icon, File Explorer shortcuts, and versioned About page",
        ],
    ),
    (
        "v1.0.0",
        "2026-12-20",
        [
            "Core unlimited save archiving with SHA-256 verification, atomic swaps, Favorites/Lock protection, Restore Bin, and Save Compare / Diff",
        ],
    ),
]
