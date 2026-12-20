"""Self-contained single-file `GTA6SaveManager.asi` builder (VODKA v0.8.1+).

Produces ONE drop-in `.asi` file that requires ZERO Python installation and ZERO
external folders on the player's PC:
  1. Valid Windows x64 PE32+ DLL (`.text` + `.rdata` + `.data`, pure KERNEL32.dll
     imports, zero PyInstaller unsigned bootloader, zero DLL loader-lock stalls).
  2. Appended standard ZIP payload (PE+ZIP polyglot) containing:
     - Official PSF-signed Python 3.14 embedded runtime (`pythonw.exe`,
       `python314.dll`, minimal `DLLs/`, `tcl/tcl8.6`, `tcl/tk8.6`, `python314.zip`)
     - Minimal third-party deps (`psutil`, `Cryptodome` for AES-256-CTR)
     - Complete GTA 6 Enhanced Save Manager v3.0.0 source, pre-sized icons, and
       VISE silent autosave Luau script.

Runtime behavior when VODKA loads `GTA6SaveManager.asi`:
  - `DllMain(DLL_PROCESS_ATTACH)` calls `DisableThreadLibraryCalls` and spawns a
    background `WorkerThread` via `CreateThread`, returning `TRUE` immediately.
  - `WorkerThread` checks `%LOCALAPPDATA%\\GTA6SaveManager\\runtime\\v<ver>\\pythonw.exe`.
    On first launch only, it unpacks the embedded ZIP via Windows' built-in
    `tar.exe -xf "<path-to-asi>" -C "<runtime-dir>"` (takes ~1-2s).
  - Launches `"<runtime-dir>\\pythonw.exe" "<runtime-dir>\\main.py" --in-game --watch-game`
    with `CREATE_NO_WINDOW`. All user archives, SQLite DB, and logs are stored
    persistently in `%LOCALAPPDATA%\\GTA6SaveManager\\` (outside VODKA's root).
"""
from __future__ import annotations

import io
import os
import struct
import sys
import zipfile
from pathlib import Path
from typing import Dict, Iterable, List

BASE_DIR = Path(__file__).resolve().parent.parent
if str(BASE_DIR) not in sys.path:
    sys.path.insert(0, str(BASE_DIR))

from version import __version__

FILE_ALIGN = 0x200
SECT_ALIGN = 0x1000

RVA_TEXT = 0x1000
RVA_RDATA = 0x2000
RVA_DATA = 0x3000

# Stack offsets inside WorkerThread (total frame 0xE80 < 0x1000 -> no __chkstk needed)
FRAME_SIZE = 0xE80
OFF_SI = 0x050       # 104 bytes
OFF_PI = 0x0B8       # 24 bytes
OFF_ASI = 0x0E0      # 768 bytes (384 UTF-16 chars)
OFF_RTDIR = 0x3E0    # 768 bytes (384 UTF-16 chars)
OFF_TMP = 0x6E0      # 768 bytes (384 UTF-16 chars)
OFF_CMD = 0x9E0      # 1184 bytes (592 UTF-16 chars)


def _align(val: int, boundary: int) -> int:
    return (val + boundary - 1) & ~(boundary - 1)


def _pad(buf: bytes, size: int) -> bytes:
    if len(buf) > size:
        raise ValueError(f"Section overflow: {len(buf)} > {size}")
    return buf + b"\x00" * (size - len(buf))


def build_self_extracting_asi_stub(
    *,
    runtime_rel: str,
    launch_args: str = "--in-game --watch-game",
) -> bytes:
    """Assemble the clean native x64 PE32+ DLL stub (KERNEL32.dll imports only)."""
    # ---- .data strings (UTF-16-LE, 16-byte aligned) ----
    # runtime_rel e.g. "%LOCALAPPDATA%\\GTA6SaveManager\\runtime\\v3.0.0"
    parts = runtime_rel.split("\\")
    dir1 = "\\".join(parts[:2])   # %LOCALAPPDATA%\GTA6SaveManager
    dir2 = "\\".join(parts[:3])   # %LOCALAPPDATA%\GTA6SaveManager\runtime

    strings = {
        "dir1": dir1,
        "dir2": dir2,
        "rtdir": runtime_rel,
        "pyw_check": runtime_rel + "\\pythonw.exe",
        "tar_pre": 'tar.exe -xf "',
        "tar_mid": '" -C "',
        "quote": '"',
        "launch_mid": '\\pythonw.exe" "',
        "launch_tail": f'\\main.py" {launch_args}'.strip(),
    }

    data_buf = bytearray()
    str_rvas: Dict[str, int] = {}
    for key, text in strings.items():
        cur_off = _align(len(data_buf), 16)
        data_buf.extend(b"\x00" * (cur_off - len(data_buf)))
        str_rvas[key] = RVA_DATA + len(data_buf)
        data_buf.extend((text + "\x00").encode("utf-16-le"))

    data_virt_size = len(data_buf)
    data_raw_size = _align(data_virt_size, FILE_ALIGN)
    data_section = _pad(bytes(data_buf), data_raw_size)

    # ---- .rdata (Import Directory + ILT + IAT + Hint/Names for KERNEL32.dll) ----
    fn_names = [
        b"DisableThreadLibraryCalls",
        b"CreateThread",
        b"GetModuleFileNameW",
        b"ExpandEnvironmentStringsW",
        b"GetFileAttributesW",
        b"CreateDirectoryW",
        b"lstrcpyW",
        b"lstrcatW",
        b"CreateProcessW",
        b"WaitForSingleObject",
        b"CloseHandle",
    ]
    n_fn = len(fn_names)
    off_idt = 0x00
    off_ilt = 0x40
    off_iat = off_ilt + (n_fn + 1) * 8
    off_str = _align(off_iat + (n_fn + 1) * 8, 16)

    dll_name_bytes = b"KERNEL32.dll\x00"
    rva_dll_name = RVA_RDATA + off_str

    cur = off_str + _align(len(dll_name_bytes), 2)
    prefix = _pad(dll_name_bytes, cur - off_str)
    hn_blobs = bytearray()
    hn_rvas: List[int] = []
    for fn in fn_names:
        hn_rvas.append(RVA_RDATA + cur + len(hn_blobs))
        entry = struct.pack("<H", 0) + fn + b"\x00"
        if len(entry) % 2:
            entry += b"\x00"
        hn_blobs += entry

    idt = struct.pack(
        "<IIIII",
        RVA_RDATA + off_ilt,
        0,
        0,
        rva_dll_name,
        RVA_RDATA + off_iat,
    ) + (b"\x00" * 20)

    thunk_table = struct.pack(f"<{n_fn + 1}Q", *hn_rvas, 0)
    str_blob = prefix + bytes(hn_blobs)
    rdata_virt_size = off_str + len(str_blob)
    rdata_raw_size = _align(rdata_virt_size, FILE_ALIGN)
    rdata_buf = bytearray(rdata_raw_size)
    rdata_buf[off_idt : off_idt + len(idt)] = idt
    rdata_buf[off_ilt : off_ilt + len(thunk_table)] = thunk_table
    rdata_buf[off_iat : off_iat + len(thunk_table)] = thunk_table
    rdata_buf[off_str : off_str + len(str_blob)] = str_blob
    rdata_section = bytes(rdata_buf)

    iat = {fn.decode("ascii"): RVA_RDATA + off_iat + idx * 8 for idx, fn in enumerate(fn_names)}

    # ---- .text (RIP-relative x64 machine code) ----
    code = bytearray()
    labels: Dict[str, int] = {}
    fixups_rel32: List[tuple[int, str]] = []

    def cur_rva() -> int:
        return RVA_TEXT + len(code)

    def emit_call(fn: str) -> None:
        disp = iat[fn] - (cur_rva() + 6)
        code.extend(b"\xFF\x15" + struct.pack("<i", disp))

    def emit_lea_rip(rex_op: bytes, target_rva: int) -> None:
        disp = target_rva - (cur_rva() + 7)
        code.extend(rex_op + struct.pack("<i", disp))

    def emit_lea_rip_label(rex_op: bytes, label: str) -> None:
        code.extend(rex_op)
        fixups_rel32.append((len(code), label))
        code.extend(b"\x00\x00\x00\x00")

    def emit_jcc_rel32(op: bytes, label: str) -> None:
        code.extend(op)
        fixups_rel32.append((len(code), label))
        code.extend(b"\x00\x00\x00\x00")

    def emit_lea_rsp(reg_code: int, offset: int) -> None:
        # reg_code: 0=rax, 1=rcx, 2=rdx, 3=rbx, 6=rsi, 7=rdi
        if offset < 0x80:
            modrm = 0x44 | (reg_code << 3)
            code.extend(bytes([0x48, 0x8D, modrm, 0x24, offset]))
        else:
            modrm = 0x84 | (reg_code << 3)
            code.extend(bytes([0x48, 0x8D, modrm, 0x24]) + struct.pack("<I", offset))

    def emit_expand(str_key: str, dst_off: int, max_chars: int = 380) -> None:
        emit_lea_rip(b"\x48\x8D\x0D", str_rvas[str_key])  # lea rcx, [rip + str]
        emit_lea_rsp(2, dst_off)                          # lea rdx, [rsp + dst_off]
        code.extend(b"\x41\xB8" + struct.pack("<I", max_chars))  # mov r8d, max_chars
        emit_call("ExpandEnvironmentStringsW")

    def emit_lstrcpy_lit(dst_off: int, str_key: str) -> None:
        emit_lea_rsp(1, dst_off)                          # lea rcx, [rsp + dst_off]
        emit_lea_rip(b"\x48\x8D\x15", str_rvas[str_key])  # lea rdx, [rip + str]
        emit_call("lstrcpyW")

    def emit_lstrcat_lit(dst_off: int, str_key: str) -> None:
        emit_lea_rsp(1, dst_off)                          # lea rcx, [rsp + dst_off]
        emit_lea_rip(b"\x48\x8D\x15", str_rvas[str_key])  # lea rdx, [rip + str]
        emit_call("lstrcatW")

    def emit_lstrcat_buf(dst_off: int, src_off: int) -> None:
        emit_lea_rsp(1, dst_off)                          # lea rcx, [rsp + dst_off]
        emit_lea_rsp(2, src_off)                          # lea rdx, [rsp + src_off]
        emit_call("lstrcatW")

    def emit_create_process(cmd_off: int, workdir_off: int) -> None:
        # Zero 128 bytes at [rsp + OFF_SI] (STARTUPINFOW 104B + PROCESS_INFORMATION 24B)
        code.extend(b"\x31\xC0")                          # xor eax, eax
        emit_lea_rsp(7, OFF_SI)                           # lea rdi, [rsp + OFF_SI]
        code.extend(b"\xB9\x10\x00\x00\x00")              # mov ecx, 16
        code.extend(b"\xF3\x48\xAB")                      # rep stosq
        # si.cb = 104
        code.extend(b"\xC7\x44\x24" + bytes([OFF_SI]) + struct.pack("<I", 104))
        # CreateProcessW(NULL, cmd, NULL, NULL, 0, CREATE_NO_WINDOW, NULL, workdir, &si, &pi)
        code.extend(b"\x31\xC9")                          # xor ecx, ecx
        emit_lea_rsp(2, cmd_off)                          # lea rdx, [rsp + cmd_off]
        code.extend(b"\x45\x31\xC0")                      # xor r8d, r8d
        code.extend(b"\x45\x31\xC9")                      # xor r9d, r9d
        code.extend(b"\x48\xC7\x44\x24\x20\x00\x00\x00\x00")  # [rsp+0x20] = 0
        code.extend(b"\x48\xC7\x44\x24\x28\x00\x00\x00\x08")  # [rsp+0x28] = CREATE_NO_WINDOW
        code.extend(b"\x48\xC7\x44\x24\x30\x00\x00\x00\x00")  # [rsp+0x30] = NULL
        emit_lea_rsp(0, workdir_off)                      # lea rax, [rsp + workdir_off]
        code.extend(b"\x48\x89\x44\x24\x38")              # [rsp+0x38] = workdir
        emit_lea_rsp(0, OFF_SI)                           # lea rax, [rsp + OFF_SI]
        code.extend(b"\x48\x89\x44\x24\x40")              # [rsp+0x40] = &si
        emit_lea_rsp(0, OFF_PI)                           # lea rax, [rsp + OFF_PI]
        code.extend(b"\x48\x89\x44\x24\x48")              # [rsp+0x48] = &pi
        emit_call("CreateProcessW")

    # ================= DllMain(rcx=hModule, edx=reason, r8=reserved) =================
    code.extend(b"\x83\xFA\x01")                          # cmp edx, 1
    emit_jcc_rel32(b"\x0F\x85", "dll_ret_true")           # jne dll_ret_true

    code.extend(b"\x53")                                  # push rbx (aligns RSP to 16)
    code.extend(b"\x48\x83\xEC\x30")                      # sub rsp, 0x30
    code.extend(b"\x48\x89\xCB")                          # mov rbx, rcx (save hModule)

    emit_call("DisableThreadLibraryCalls")

    # CreateThread(NULL, 0, WorkerThread, hModule, 0, NULL)
    code.extend(b"\x31\xC9")                              # xor ecx, ecx
    code.extend(b"\x31\xD2")                              # xor edx, edx
    emit_lea_rip_label(b"\x4C\x8D\x05", "worker_thread")  # lea r8, [rip + worker_thread]
    code.extend(b"\x49\x89\xD9")                          # mov r9, rbx
    code.extend(b"\x48\xC7\x44\x24\x20\x00\x00\x00\x00")  # [rsp+0x20] = 0
    code.extend(b"\x48\xC7\x44\x24\x28\x00\x00\x00\x00")  # [rsp+0x28] = NULL
    emit_call("CreateThread")

    code.extend(b"\x48\x85\xC0")                          # test rax, rax
    emit_jcc_rel32(b"\x0F\x84", "dll_epilogue")           # jz dll_epilogue
    code.extend(b"\x48\x89\xC1")                          # mov rcx, rax
    emit_call("CloseHandle")

    labels["dll_epilogue"] = len(code)
    code.extend(b"\x48\x83\xC4\x30")                      # add rsp, 0x30
    code.extend(b"\x5B")                                  # pop rbx

    labels["dll_ret_true"] = len(code)
    code.extend(b"\xB8\x01\x00\x00\x00")                  # mov eax, 1 (TRUE)
    code.extend(b"\xC3")                                  # ret

    # Align WorkerThread on 16-byte boundary with INT3 padding
    while len(code) % 16:
        code.append(0xCC)

    # ================= WorkerThread(rcx=hModule) =================
    labels["worker_thread"] = len(code)
    code.extend(b"\x53\x56\x57")                          # push rbx; push rsi; push rdi (RSP%16==0)
    code.extend(b"\x48\x81\xEC" + struct.pack("<I", FRAME_SIZE))  # sub rsp, FRAME_SIZE
    code.extend(b"\x48\x89\xCB")                          # mov rbx, rcx (hModule)

    # 1. GetModuleFileNameW(hModule, asiPath, 380)
    code.extend(b"\x48\x89\xD9")                          # mov rcx, rbx
    emit_lea_rsp(2, OFF_ASI)                              # lea rdx, [rsp + OFF_ASI]
    code.extend(b"\x41\xB8" + struct.pack("<I", 380))     # mov r8d, 380
    emit_call("GetModuleFileNameW")
    code.extend(b"\x85\xC0")                              # test eax, eax
    emit_jcc_rel32(b"\x0F\x84", "worker_done")            # jz worker_done

    # 2. Expand runtime directory & pythonw.exe check path
    emit_expand("rtdir", OFF_RTDIR)
    emit_expand("pyw_check", OFF_TMP)

    # 3. Check if runtime is already unpacked (GetFileAttributesW != INVALID_FILE_ATTRIBUTES)
    emit_lea_rsp(1, OFF_TMP)                              # lea rcx, [rsp + OFF_TMP]
    emit_call("GetFileAttributesW")
    code.extend(b"\x83\xF8\xFF")                          # cmp eax, -1
    emit_jcc_rel32(b"\x0F\x85", "worker_launch")          # jne worker_launch

    # 4. First run: create %LOCALAPPDATA%\GTA6SaveManager\runtime\v<ver>
    emit_expand("dir1", OFF_TMP)
    emit_lea_rsp(1, OFF_TMP)
    code.extend(b"\x31\xD2")                              # xor edx, edx
    emit_call("CreateDirectoryW")

    emit_expand("dir2", OFF_TMP)
    emit_lea_rsp(1, OFF_TMP)
    code.extend(b"\x31\xD2")
    emit_call("CreateDirectoryW")

    emit_lea_rsp(1, OFF_RTDIR)
    code.extend(b"\x31\xD2")
    emit_call("CreateDirectoryW")

    # 5. Build: tar.exe -xf "<asiPath>" -C "<rtDir>"
    emit_lstrcpy_lit(OFF_CMD, "tar_pre")
    emit_lstrcat_buf(OFF_CMD, OFF_ASI)
    emit_lstrcat_lit(OFF_CMD, "tar_mid")
    emit_lstrcat_buf(OFF_CMD, OFF_RTDIR)
    emit_lstrcat_lit(OFF_CMD, "quote")

    emit_create_process(OFF_CMD, OFF_RTDIR)
    code.extend(b"\x85\xC0")                              # test eax, eax
    emit_jcc_rel32(b"\x0F\x84", "worker_done")            # jz worker_done

    # WaitForSingleObject(pi.hProcess, 120000)
    code.extend(b"\x48\x8B\x8C\x24" + struct.pack("<I", OFF_PI))  # mov rcx, [rsp + OFF_PI]
    code.extend(b"\xBA" + struct.pack("<I", 120000))              # mov edx, 120000
    emit_call("WaitForSingleObject")

    code.extend(b"\x48\x8B\x8C\x24" + struct.pack("<I", OFF_PI))
    emit_call("CloseHandle")
    code.extend(b"\x48\x8B\x8C\x24" + struct.pack("<I", OFF_PI + 8))
    emit_call("CloseHandle")

    # 6. Build: "<rtDir>\pythonw.exe" "<rtDir>\main.py" --in-game --watch-game
    labels["worker_launch"] = len(code)
    emit_lstrcpy_lit(OFF_CMD, "quote")
    emit_lstrcat_buf(OFF_CMD, OFF_RTDIR)
    emit_lstrcat_lit(OFF_CMD, "launch_mid")
    emit_lstrcat_buf(OFF_CMD, OFF_RTDIR)
    emit_lstrcat_lit(OFF_CMD, "launch_tail")

    emit_create_process(OFF_CMD, OFF_RTDIR)
    code.extend(b"\x85\xC0")
    emit_jcc_rel32(b"\x0F\x84", "worker_done")

    code.extend(b"\x48\x8B\x8C\x24" + struct.pack("<I", OFF_PI))
    emit_call("CloseHandle")
    code.extend(b"\x48\x8B\x8C\x24" + struct.pack("<I", OFF_PI + 8))
    emit_call("CloseHandle")

    labels["worker_done"] = len(code)
    code.extend(b"\x48\x81\xC4" + struct.pack("<I", FRAME_SIZE))  # add rsp, FRAME_SIZE
    code.extend(b"\x5F\x5E\x5B")                          # pop rdi; pop rsi; pop rbx
    code.extend(b"\x31\xC0")                              # xor eax, eax
    code.extend(b"\xC3")                                  # ret

    # Resolve all rel32 fixups
    for patch_pos, target_label in fixups_rel32:
        disp = labels[target_label] - (patch_pos + 4)
        struct.pack_into("<i", code, patch_pos, disp)

    text_virt_size = len(code)
    text_raw_size = _align(text_virt_size, FILE_ALIGN)
    text_section = _pad(bytes(code), text_raw_size)

    # ---- Assemble PE32+ Headers ----
    rva_rdata = RVA_TEXT + _align(text_virt_size, SECT_ALIGN)
    assert rva_rdata == RVA_RDATA, f".text exceeded 0x1000 bytes ({text_virt_size})"
    rva_data = RVA_RDATA + _align(rdata_virt_size, SECT_ALIGN)
    assert rva_data == RVA_DATA, f".rdata exceeded 0x1000 bytes ({rdata_virt_size})"

    size_of_image = RVA_DATA + _align(data_virt_size, SECT_ALIGN)

    dos = bytearray(0x80)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x80)

    pe_sig = b"PE\x00\x00"
    coff = struct.pack(
        "<HHIIIHH",
        0x8664,
        3,
        0x6B270000,
        0,
        0,
        0xF0,
        0x2022,
    )

    dirs = bytearray(16 * 8)
    struct.pack_into("<II", dirs, 1 * 8, RVA_RDATA + off_idt, len(idt))
    struct.pack_into("<II", dirs, 12 * 8, RVA_RDATA + off_iat, len(thunk_table))

    opt = struct.pack(
        "<HBBIIIIIQIIHHHHHHIIIIHHQQQQII",
        0x020B,
        14, 0,
        text_raw_size,
        rdata_raw_size + data_raw_size,
        0,
        RVA_TEXT,
        RVA_TEXT,
        0x180000000,
        SECT_ALIGN,
        FILE_ALIGN,
        6, 0,
        3, 0,  # ImageVersion 3.0
        6, 0,
        0,
        size_of_image,
        FILE_ALIGN,
        0,
        2,
        0x0140,
        0x100000, 0x1000,
        0x100000, 0x1000,
        0,
        16,
    ) + bytes(dirs)

    def sect_hdr(name: bytes, vsize: int, rva: int, rsize: int, rptr: int, chars: int) -> bytes:
        return struct.pack(
            "<8sIIIIIIHHI",
            name.ljust(8, b"\x00")[:8],
            vsize, rva, rsize, rptr, 0, 0, 0, 0, chars,
        )

    raw_text = FILE_ALIGN
    raw_rdata = raw_text + text_raw_size
    raw_data = raw_rdata + rdata_raw_size

    headers = (
        bytes(dos)
        + pe_sig
        + coff
        + opt
        + sect_hdr(b".text", text_virt_size, RVA_TEXT, text_raw_size, raw_text, 0x60000020)
        + sect_hdr(b".rdata", rdata_virt_size, RVA_RDATA, rdata_raw_size, raw_rdata, 0x40000040)
        + sect_hdr(b".data", data_virt_size, RVA_DATA, data_raw_size, raw_data, 0xC0000040)
    )
    return _pad(headers, FILE_ALIGN) + text_section + rdata_section + data_section


def _build_stdlib_zip(py_lib_dir: Path) -> bytes:
    """Create a compact python314.zip excluding test suites, idle, and ensurepip."""
    skip_top = {
        "site-packages", "test", "idlelib", "ensurepip", "turtledemo",
        "pydoc_data", "venv", "lib2to3", "distutils", "__pycache__",
    }
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for path in py_lib_dir.rglob("*"):
            if not path.is_file():
                continue
            rel = path.relative_to(py_lib_dir)
            parts = rel.parts
            if not parts or parts[0] in skip_top:
                continue
            if "__pycache__" in parts or "test" in parts or "tests" in parts:
                continue
            if path.suffix.lower() not in {".py", ".txt", ".cfg"}:
                continue
            zf.write(path, rel.as_posix())
    return buf.getvalue()


def _add_tree(
    zf: zipfile.ZipFile,
    src_dir: Path,
    arc_prefix: str,
    *,
    skip_dirs: Iterable[str] = ("__pycache__", "tests", "test", "SelfTest", "demos", "msgs"),
    skip_exts: Iterable[str] = (".pyc", ".pyo", ".pyi", ".pdb", ".lib", ".a", ".h"),
) -> None:
    skip_d = set(skip_dirs)
    skip_e = set(skip_exts)
    for path in src_dir.rglob("*"):
        if not path.is_file():
            continue
        rel = path.relative_to(src_dir)
        if any(part in skip_d for part in rel.parts):
            continue
        if path.suffix.lower() in skip_e:
            continue
        zf.write(path, f"{arc_prefix}/{rel.as_posix()}")


def build_embedded_payload_zip(base_dir: Path) -> bytes:
    """Build the self-contained runtime + application ZIP payload."""
    py_root = Path(sys.executable).resolve().parent
    py_dlls = py_root / "DLLs"
    py_tcl = py_root / "tcl"
    py_lib = py_root / "Lib"
    site_pkgs = py_lib / "site-packages"

    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        # 1. Official PSF-signed Python 3.14 core binaries
        for name in (
            "pythonw.exe",
            "python.exe",
            "python3.dll",
            "python314.dll",
            "vcruntime140.dll",
            "vcruntime140_1.dll",
            "LICENSE.txt",
        ):
            src = py_root / name
            if src.is_file():
                zf.write(src, name)

        # Isolated path config so user's system Python (if any) never conflicts
        zf.writestr(
            "python314._pth",
            "python314.zip\nDLLs\nsite-packages\n.\n",
        )

        # 2. Compact stdlib zip
        zf.writestr("python314.zip", _build_stdlib_zip(py_lib))

        # 3. Minimal PSF-signed extension DLLs required by Tkinter, SQLite, ctypes, hashlib, zip, winsound
        needed_dlls = (
            "_tkinter.pyd", "tcl86t.dll", "tk86t.dll",
            "_sqlite3.pyd", "sqlite3.dll",
            "_ctypes.pyd", "libffi-8.dll",
            "_hashlib.pyd", "libcrypto-3.dll",
            "_ssl.pyd", "libssl-3.dll",
            "_bz2.pyd", "_lzma.pyd", "zlib1.dll", "_zstd.pyd",
            "unicodedata.pyd", "winsound.pyd", "select.pyd",
            "pyexpat.pyd", "_socket.pyd", "_queue.pyd",
            "_decimal.pyd", "_elementtree.pyd", "_uuid.pyd",
            "_overlapped.pyd", "_asyncio.pyd", "_zoneinfo.pyd",
        )
        for name in needed_dlls:
            src = py_dlls / name
            if src.is_file():
                zf.write(src, f"DLLs/{name}")

        # 4. Minimal Tcl/Tk runtime libraries (skip docs/demos/msgs/tzdata)
        for sub in ("tcl8.6", "tk8.6", "tcl8"):
            src = py_tcl / sub
            if src.is_dir():
                _add_tree(
                    zf,
                    src,
                    f"tcl/{sub}",
                    skip_dirs=("demos", "msgs", "tzdata", "images", "doc", "__pycache__"),
                    skip_exts=(".pyc", ".pyo", ".man"),
                )

        # 5. Minimal third-party packages: psutil + Cryptodome (AES-256-CTR only)
        psutil_dir = site_pkgs / "psutil"
        if psutil_dir.is_dir():
            _add_tree(zf, psutil_dir, "site-packages/psutil")

        crypto_dir = site_pkgs / "Cryptodome"
        if crypto_dir.is_dir():
            # Include only what AES-256-CTR needs (skip SelfTest, RSA/ECC/Hash extras)
            for rel_sub in ("__init__.py", "py.typed"):
                p = crypto_dir / rel_sub
                if p.is_file():
                    zf.write(p, f"site-packages/Cryptodome/{rel_sub}")
            for sub in ("Util", "Random"):
                if (crypto_dir / sub).is_dir():
                    _add_tree(zf, crypto_dir / sub, f"site-packages/Cryptodome/{sub}")
            cipher_dir = crypto_dir / "Cipher"
            if cipher_dir.is_dir():
                keep_prefixes = ("__init__", "AES", "_mode_", "_raw_aes", "_raw_ctr", "_raw_ecb", "_raw_cbc", "_raw_cfb", "_raw_ofb", "_raw_ocb")
                for p in cipher_dir.iterdir():
                    if p.is_file() and p.name.startswith(keep_prefixes):
                        zf.write(p, f"site-packages/Cryptodome/Cipher/{p.name}")

        # 6. GTA 6 Enhanced Save Manager application files
        for top_file in ("main.py", "version.py", "LICENSE", "CHANGELOG.md"):
            p = base_dir / top_file
            if p.is_file():
                zf.write(p, top_file)

        for app_dir in ("core", "parser", "autosave", "ui", "overlay", "vodka_mod"):
            src = base_dir / app_dir
            if src.is_dir():
                _add_tree(
                    zf,
                    src,
                    app_dir,
                    skip_dirs=("__pycache__", "native_hook"),
                    skip_exts=(".pyc", ".pyo", ".asi", ".dll", ".exe"),
                )

        # Ship only compact icon assets (.ico + pre-sized PNGs; omit oversized raw PNG)
        assets_dir = base_dir / "assets"
        if assets_dir.is_dir():
            for name in (
                "app_icon.ico",
                "app_icon_26.png",
                "app_icon_34.png",
                "app_icon_64.png",
                "app_icon_92.png",
            ):
                p = assets_dir / name
                if p.is_file():
                    zf.write(p, f"assets/{name}")

    return buf.getvalue()


def build_standalone_asi(
    output_path: Path,
    base_dir: Path = BASE_DIR,
    *,
    runtime_rel: str | None = None,
    launch_args: str = "--in-game --watch-game",
) -> Path:
    """Build the complete single-file standalone `GTA6SaveManager.asi`."""
    rt_rel = runtime_rel or f"%LOCALAPPDATA%\\GTA6SaveManager\\runtime\\v{__version__}"
    pe_stub = build_self_extracting_asi_stub(runtime_rel=rt_rel, launch_args=launch_args)
    zip_payload = build_embedded_payload_zip(base_dir)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(pe_stub + zip_payload)
    return output_path


if __name__ == "__main__":
    out = BASE_DIR / "dist" / "GTA6SaveManager.asi"
    built = build_standalone_asi(out, BASE_DIR)
    sz = built.stat().st_size
    print(f"Built standalone single-file ASI: {built} ({sz:,} bytes / {sz / (1024 * 1024):.2f} MB)")
