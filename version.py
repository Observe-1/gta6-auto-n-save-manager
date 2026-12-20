"""Application version, release history, and metadata."""

APP_NAME = "GTA 6 Enhanced Save Manager"
APP_ID = "Observe1.GTA6EnhancedSaveManager.V2"
__version__ = "2.1.0"
BUILD_DATE = "2026-12-20"
TARGET_RUNTIME = "VODKA v0.8.1 / LARP"
REPO_URL = "https://github.com/Observe-1/gta6-auto-n-save-manager"

CHANGELOG = [
    (
        "v2.1.0",
        "2026-12-20",
        [
            "Completely removed pause-menu keyboard macros (zero Esc/Up/Down/Enter keystrokes, never pauses/unpauses GTA 6)",
            "100% silent background autosaving that works seamlessly while moving, driving, or in combat",
            "Added VISE Silent Native Engine trigger (gta6_save_manager_autosave.luau) calling binary-verified MISC::_REQUEST_AUTO_SAVE (0x84760FFBBA83E5AF) directly inside GTA 6 when VISE is installed",
            "Added zero-dependency Silent Background Archiver fallback for out-of-the-box background rolling snapshots",
        ],
    ),
    (
        "v2.0.0",
        "2026-12-20",
        [
            "In-Game-First Menu (F2 / LB + D-Pad Down) with full tabs, optional Desktop Companion app",
            "Native VODKA Mods section plugin (GTA6SaveManager.asi) that auto-starts with vodka.exe",
            "Full read-only AES-256-CTR + LZ4 + JSAV v3 decoding: real Money, Playtime, Location, Vehicles, Outfits & Status",
            "Configurable pre-autosave HUD countdown, File Explorer buttons, custom app icon, and About page",
        ],
    ),
    (
        "v1.0.0",
        "2026-12-20",
        [
            "Core unlimited save archiving with SHA-256 verification, atomic swaps, Favorites/Lock & Restore Bin",
            "ASAV v2 header parser + Side-by-Side Save Compare / Diff viewer",
            "Configurable Timed Autosave Engine + rotating pool + toast/sound notifications",
        ],
    ),
]
