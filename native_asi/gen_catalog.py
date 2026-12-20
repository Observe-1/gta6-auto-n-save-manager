"""Generate native_asi/vehicle_catalog.h from parser/vehicle_catalog.py."""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from parser.vehicle_catalog import VEHICLE_NAMES

out = ROOT / "native_asi" / "vehicle_catalog.h"
lines = [
    "#pragma once",
    "#include <cstdint>",
    "#include <unordered_map>",
    "",
    "inline const std::unordered_map<uint32_t, const char*>& GetVehicleCatalog() {",
    "    static const std::unordered_map<uint32_t, const char*> kCatalog = {",
]
for h, name in sorted(VEHICLE_NAMES.items()):
    escaped = name.replace("\\", "\\\\").replace('"', '\\"')
    lines.append(f'        {{0x{h:08X}u, "{escaped}"}},')
lines += [
    "    };",
    "    return kCatalog;",
    "}",
]
out.write_text("\n".join(lines) + "\n", encoding="utf-8")
print(f"Generated {out} ({len(VEHICLE_NAMES)} vehicles)")
