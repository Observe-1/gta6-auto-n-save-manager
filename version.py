"""Application version, release history, and metadata."""

APP_NAME = "GTA 6 Enhanced Save Manager"
APP_ID = "Observe1.GTA6EnhancedSaveManager.V2"
__version__ = "2.0.0"
BUILD_DATE = "2026-12-20"
TARGET_RUNTIME = "VODKA v0.8.1 / LARP"
REPO_URL = "https://github.com/Observe-1/gta6-auto-n-save-manager"

CHANGELOG = [
    (
        "v2.0.0",
        "2026-12-20",
        [
            "In-Game-First Menu (F2 / LB + D-Pad Down) with full tabs, optional Desktop Companion app",
            "Native VODKA Mods section plugin (GTA6SaveManager.asi) that auto-starts with vodka.exe",
            "Full read-only AES-256-CTR + LZ4 + JSAV v3 decoding: real Money, Playtime, Location, Vehicles, Outfits & Status",
            "Configurable 3-second non-focus-stealing pre-autosave HUD warning so you can release keys",
            "One-click 'Open in File Explorer' buttons for Save and Archive directories",
            "Custom Vice/Leonida app icon (.ico/.png), Windows taskbar AppID, and About page with version number",
        ],
    ),
    (
        "v1.0.0",
        "2026-12-20",
        [
            "Core unlimited save archiving with SHA-256 verification, atomic swaps, Favorites/Lock & Restore Bin",
            "ASAV v2 header parser + Side-by-Side Save Compare / Diff viewer",
            "Configurable Timed Autosave Engine (Safe Mode + rotating pool + toast/sound notifications)",
            "Phase 4 borderless overlay + C++ hook bridge with safe fallback",
        ],
    ),
]
