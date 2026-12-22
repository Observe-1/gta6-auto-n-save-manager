# Third-Party Notices

`GTA6SaveManager.asi` reads official mission thumbnail textures directly from the player's own local GTA 6 installation (`data/ttdb/ui/ttdb_ui.ttpf`) at runtime and bundles zero game assets. The native C++20 `RDS5/ETPF` + `BCPack` decoder and mission catalog incorporate MIT-licensed tables and reference algorithms from the following open-source projects:

---

## 1. `bcpack-rs` (MIT License)
- **Source:** https://github.com/Ahmet-Dedeler/bcpack-rs
- **Used in:** `native_asi/bcpack_tables.h`, `native_asi/ttdb_extractor.h` (Xbox Series X|S BCPack BC1/BC7 decompression tables and decoder structure)
- **License:** MIT License

## 2. Microsoft `silicon-rans` (MIT License)
- **Source:** https://github.com/microsoft/silicon-rans (referenced via `bcpack-rs`)
- **Used in:** `native_asi/bcpack_tables.h`, `native_asi/ttdb_extractor.h` (MDU rANS 16-bit symbol frequency & CDF lookup tables and multi-lane rANS decoding)
- **License:** MIT License

## 3. `ViceHook` (MIT License)
- **Source:** https://github.com/0x000NULL/vicehook
- **Used in:** `native_asi/mission_catalog.h` (story mission ID list and `GRID_SML_L_*` MurmurHash3 key naming convention), `native_asi/asav_parser.h` (`kWeatherTypes` GTA 6 weather type names)
- **License:** MIT License
