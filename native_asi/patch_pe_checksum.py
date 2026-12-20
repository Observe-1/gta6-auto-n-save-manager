"""Patch the PE Optional Header CheckSum using Windows ImageHlp!CheckSumMappedFile."""
from __future__ import annotations

import ctypes
import struct
import sys
from pathlib import Path


def patch_pe_checksum(path: Path) -> int:
    buf = bytearray(path.read_bytes())
    ih = ctypes.windll.imagehlp
    hdr_sum = ctypes.c_uint32(0)
    chk_sum = ctypes.c_uint32(0)
    raw = (ctypes.c_char * len(buf)).from_buffer(buf)
    ih.CheckSumMappedFile(raw, len(buf), ctypes.byref(hdr_sum), ctypes.byref(chk_sum))
    pe_off = struct.unpack_from("<I", buf, 0x3C)[0]
    struct.pack_into("<I", buf, pe_off + 24 + 64, chk_sum.value)
    path.write_bytes(buf)
    return chk_sum.value


if __name__ == "__main__":
    p = Path(sys.argv[1])
    cs = patch_pe_checksum(p)
    sz = p.stat().st_size
    print(f"Patched PE CheckSum: 0x{cs:08X} | Size: {sz:,} bytes ({sz / 1024:.1f} KB)")
