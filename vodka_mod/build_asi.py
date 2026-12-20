"""Deterministic x64 Windows PE32+ .asi/.dll builder for VODKA v0.8.1 Mods section.

Generates a clean, tiny (~3 KB), position-independent native x64 Windows DLL
(`GTA6SaveManager.asi`) whose DllMain(DLL_PROCESS_ATTACH):
  1. Calls KERNEL32!DisableThreadLibraryCalls(hModule)
  2. Launches GTA 6 Enhanced Save Manager in --in-game --watch-game mode via
     KERNEL32!CreateProcessW with CREATE_NO_WINDOW
  3. Closes process/thread handles via KERNEL32!CloseHandle and returns TRUE.

Because all references use RIP-relative addressing, no base relocations are needed
and ASLR / NX_COMPAT work cleanly on Windows 11.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

FILE_ALIGN = 0x200
SECT_ALIGN = 0x1000

RVA_TEXT = 0x1000
RVA_RDATA = 0x2000
RVA_DATA = 0x3000


def _align(val: int, boundary: int) -> int:
    return (val + boundary - 1) & ~(boundary - 1)


def _pad(buf: bytes, size: int) -> bytes:
    if len(buf) > size:
        raise ValueError(f"Section overflow: {len(buf)} > {size}")
    return buf + b"\x00" * (size - len(buf))


def build_asi_dll(
    output_path: Path,
    *,
    pythonw_exe: str,
    main_py: str,
    work_dir: str,
    extra_args: str = "--in-game --watch-game",
) -> Path:
    """Build a valid Windows x64 PE32+ DLL (.asi) that launches the Save Manager on attach."""
    cmd_str = f'"{pythonw_exe}" "{main_py}" {extra_args}'.strip()
    cmd_w = (cmd_str + "\x00").encode("utf-16-le")
    dir_w = (work_dir + "\x00").encode("utf-16-le")

    # ---- Section 3: .data (RVA 0x3000, writable so CreateProcessW can safely mutate lpCommandLine) ----
    cmd_rva = RVA_DATA
    dir_off = _align(len(cmd_w), 16)
    dir_rva = RVA_DATA + dir_off
    data_raw_content = _pad(cmd_w, dir_off) + dir_w
    data_raw_size = _align(len(data_raw_content), FILE_ALIGN)
    data_virt_size = len(data_raw_content)
    data_section = _pad(data_raw_content, data_raw_size)

    # ---- Section 2: .rdata (RVA 0x2000, Import Directory + ILT + IAT + Hint/Names) ----
    # Layout inside .rdata:
    #   +0x00: Import Descriptor[0] (20 bytes) + Null Descriptor[1] (20 bytes) = 40 bytes
    #   +0x40: ILT (4 * 8 bytes = 32 bytes: 3 imports + NULL)
    #   +0x80: IAT (4 * 8 bytes = 32 bytes: 3 imports + NULL)
    #   +0xC0: "KERNEL32.dll\0" + Hint/Name structs
    off_idt = 0x00
    off_ilt = 0x40
    off_iat = 0x80
    off_str = 0xC0

    dll_name_bytes = b"KERNEL32.dll\x00"
    rva_dll_name = RVA_RDATA + off_str

    cur = off_str + _align(len(dll_name_bytes), 2)
    fn_names = [
        b"DisableThreadLibraryCalls",
        b"CreateProcessW",
        b"CloseHandle",
    ]
    hn_blobs = bytearray()
    hn_rvas = []
    # Pad gap between dll_name and first hint/name
    prefix = _pad(dll_name_bytes, cur - off_str)
    for fn in fn_names:
        hn_rvas.append(RVA_RDATA + cur + len(hn_blobs))
        entry = struct.pack("<H", 0) + fn + b"\x00"
        if len(entry) % 2:
            entry += b"\x00"
        hn_blobs += entry

    idt = struct.pack(
        "<IIIII",
        RVA_RDATA + off_ilt,  # OriginalFirstThunk (ILT)
        0,                    # TimeDateStamp
        0,                    # ForwarderChain
        rva_dll_name,         # Name
        RVA_RDATA + off_iat,  # FirstThunk (IAT)
    ) + (b"\x00" * 20)

    thunk_table = struct.pack("<QQQQ", hn_rvas[0], hn_rvas[1], hn_rvas[2], 0)

    rdata_buf = bytearray(FILE_ALIGN)
    rdata_buf[off_idt : off_idt + len(idt)] = idt
    rdata_buf[off_ilt : off_ilt + len(thunk_table)] = thunk_table
    rdata_buf[off_iat : off_iat + len(thunk_table)] = thunk_table
    str_blob = prefix + bytes(hn_blobs)
    rdata_buf[off_str : off_str + len(str_blob)] = str_blob

    rva_iat_disable = RVA_RDATA + off_iat + 0
    rva_iat_create = RVA_RDATA + off_iat + 8
    rva_iat_close = RVA_RDATA + off_iat + 16
    rdata_virt_size = off_str + len(str_blob)
    rdata_section = bytes(rdata_buf)

    # ---- Section 1: .text (RVA 0x1000, pure RIP-relative x64 machine code) ----
    code = bytearray()

    def cur_rva() -> int:
        return RVA_TEXT + len(code)

    def emit_call_iat(target_rva: int) -> None:
        # FF 15 <disp32> : call qword ptr [rip + disp32]
        disp = target_rva - (cur_rva() + 6)
        code.extend(b"\xFF\x15" + struct.pack("<i", disp))

    def emit_lea_rip(rex_op: bytes, target_rva: int) -> None:
        # <rex_op> <disp32> (total 7 bytes: 3-byte opcode + disp32)
        disp = target_rva - (cur_rva() + 7)
        code.extend(rex_op + struct.pack("<i", disp))

    # if (edx != 1) return TRUE;
    code.extend(b"\x83\xFA\x01")          # cmp edx, 1
    jne_pos = len(code)
    code.extend(b"\x75\x00")              # jne .ret_true (patched below)

    # Prologue (keep 16-byte stack alignment: ret(8) + 3*push(24) = 32; sub rsp, 0xD0 -> 208)
    code.extend(b"\x53\x56\x57")          # push rbx; push rsi; push rdi
    code.extend(b"\x48\x81\xEC\xD0\x00\x00\x00")  # sub rsp, 0xD0

    # DisableThreadLibraryCalls(rcx = hModule)
    emit_call_iat(rva_iat_disable)

    # Zero 128 bytes at [rsp + 0x50] (STARTUPINFOW 104B + PROCESS_INFORMATION 24B)
    code.extend(b"\x31\xC0")              # xor eax, eax
    code.extend(b"\x48\x8D\x7C\x24\x50")  # lea rdi, [rsp + 0x50]
    code.extend(b"\xB9\x10\x00\x00\x00")  # mov ecx, 16 (16 * 8 = 128 bytes)
    code.extend(b"\xF3\x48\xAB")          # rep stosq

    # si.cb = 104 (0x68)
    code.extend(b"\xC7\x44\x24\x50\x68\x00\x00\x00")  # mov dword ptr [rsp+0x50], 104

    # Prepare CreateProcessW args:
    #   rcx = NULL
    #   rdx = &cmdLineW (in .data)
    #   r8  = NULL
    #   r9  = NULL
    #   [rsp+0x20] = 0 (bInheritHandles = FALSE)
    #   [rsp+0x28] = 0x08000000 (CREATE_NO_WINDOW)
    #   [rsp+0x30] = 0 (lpEnvironment = NULL)
    #   [rsp+0x38] = &workDirW (in .data)
    #   [rsp+0x40] = &si (rsp + 0x50)
    #   [rsp+0x48] = &pi (rsp + 0xB8)
    code.extend(b"\x31\xC9")                          # xor ecx, ecx
    emit_lea_rip(b"\x48\x8D\x15", cmd_rva)            # lea rdx, [rip + cmd_rva]
    code.extend(b"\x45\x31\xC0")                      # xor r8d, r8d
    code.extend(b"\x45\x31\xC9")                      # xor r9d, r9d

    code.extend(b"\x48\xC7\x44\x24\x20\x00\x00\x00\x00")  # mov qword ptr [rsp+0x20], 0
    code.extend(b"\x48\xC7\x44\x24\x28\x00\x00\x00\x08")  # mov qword ptr [rsp+0x28], 0x08000000
    code.extend(b"\x48\xC7\x44\x24\x30\x00\x00\x00\x00")  # mov qword ptr [rsp+0x30], 0

    emit_lea_rip(b"\x48\x8D\x05", dir_rva)            # lea rax, [rip + dir_rva]
    code.extend(b"\x48\x89\x44\x24\x38")              # mov [rsp+0x38], rax

    code.extend(b"\x48\x8D\x44\x24\x50")              # lea rax, [rsp+0x50] (&si)
    code.extend(b"\x48\x89\x44\x24\x40")              # mov [rsp+0x40], rax

    code.extend(b"\x48\x8D\x84\x24\xB8\x00\x00\x00")  # lea rax, [rsp+0xB8] (&pi)
    code.extend(b"\x48\x89\x44\x24\x48")              # mov [rsp+0x48], rax

    emit_call_iat(rva_iat_create)

    # if (eax == 0) goto .epilogue
    code.extend(b"\x85\xC0")                          # test eax, eax
    jz_pos = len(code)
    code.extend(b"\x74\x00")                          # jz .epilogue (patched below)

    # CloseHandle(pi.hProcess) & CloseHandle(pi.hThread)
    code.extend(b"\x48\x8B\x8C\x24\xB8\x00\x00\x00")  # mov rcx, [rsp+0xB8]
    emit_call_iat(rva_iat_close)
    code.extend(b"\x48\x8B\x8C\x24\xC0\x00\x00\x00")  # mov rcx, [rsp+0xC0]
    emit_call_iat(rva_iat_close)

    # .epilogue:
    epilogue_pos = len(code)
    code[jz_pos + 1] = epilogue_pos - (jz_pos + 2)
    code.extend(b"\x48\x81\xC4\xD0\x00\x00\x00")      # add rsp, 0xD0
    code.extend(b"\x5F\x5E\x5B")                      # pop rdi; pop rsi; pop rbx

    # .ret_true:
    ret_true_pos = len(code)
    code[jne_pos + 1] = ret_true_pos - (jne_pos + 2)
    code.extend(b"\xB8\x01\x00\x00\x00")              # mov eax, 1 (TRUE)
    code.extend(b"\xC3")                              # ret

    text_virt_size = len(code)
    text_section = _pad(bytes(code), FILE_ALIGN)

    # ---- Assemble DOS + PE32+ Headers (0x200 bytes) ----
    size_of_image = RVA_DATA + _align(data_virt_size, SECT_ALIGN)

    dos = bytearray(0x80)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, 0x80)  # e_lfanew = 0x80

    pe_sig = b"PE\x00\x00"
    coff = struct.pack(
        "<HHIIIHH",
        0x8664,       # Machine = AMD64
        3,            # NumberOfSections (.text, .rdata, .data)
        0x6B270000,   # TimeDateStamp (Dec 2026)
        0,            # PointerToSymbolTable
        0,            # NumberOfSymbols
        0xF0,         # SizeOfOptionalHeader (240 bytes for PE32+)
        0x2022,       # EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE | DLL
    )

    # Data Directories (16 entries * 8 bytes = 128 bytes)
    dirs = bytearray(16 * 8)
    struct.pack_into("<II", dirs, 1 * 8, RVA_RDATA + off_idt, len(idt))         # Import Table
    struct.pack_into("<II", dirs, 12 * 8, RVA_RDATA + off_iat, len(thunk_table))  # IAT

    opt = struct.pack(
        "<HBBIIIIIQIIHHHHHHIIIIHHQQQQII",
        0x020B,         # Magic = PE32+
        14, 0,          # Linker version
        FILE_ALIGN,     # SizeOfCode
        FILE_ALIGN + data_raw_size,  # SizeOfInitializedData
        0,              # SizeOfUninitializedData
        RVA_TEXT,       # AddressOfEntryPoint (DllMain)
        RVA_TEXT,       # BaseOfCode
        0x180000000,    # ImageBase
        SECT_ALIGN,     # SectionAlignment
        FILE_ALIGN,     # FileAlignment
        6, 0,           # Major/MinorOperatingSystemVersion
        2, 0,           # Major/MinorImageVersion (2.0)
        6, 0,           # Major/MinorSubsystemVersion
        0,              # Win32VersionValue
        size_of_image,  # SizeOfImage
        FILE_ALIGN,     # SizeOfHeaders
        0,              # CheckSum
        2,              # Subsystem = IMAGE_SUBSYSTEM_WINDOWS_GUI
        0x0140,         # DllCharacteristics = DYNAMIC_BASE | NX_COMPAT
        0x100000, 0x1000,
        0x100000, 0x1000,
        0,
        16,             # NumberOfRvaAndSizes
    ) + bytes(dirs)
    assert len(opt) == 0xF0

    def sect_hdr(name: bytes, vsize: int, rva: int, rsize: int, rptr: int, chars: int) -> bytes:
        return struct.pack(
            "<8sIIIIIIHHI",
            name.ljust(8, b"\x00")[:8],
            vsize, rva, rsize, rptr, 0, 0, 0, 0, chars,
        )

    raw_text = FILE_ALIGN
    raw_rdata = raw_text + FILE_ALIGN
    raw_data = raw_rdata + FILE_ALIGN

    headers = (
        bytes(dos)
        + pe_sig
        + coff
        + opt
        + sect_hdr(b".text", text_virt_size, RVA_TEXT, FILE_ALIGN, raw_text, 0x60000020)
        + sect_hdr(b".rdata", rdata_virt_size, RVA_RDATA, FILE_ALIGN, raw_rdata, 0x40000040)
        + sect_hdr(b".data", data_virt_size, RVA_DATA, data_raw_size, raw_data, 0xC0000040)
    )
    pe_bytes = _pad(headers, FILE_ALIGN) + text_section + rdata_section + data_section

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(pe_bytes)
    return output_path


def build_default_asi(base_dir: Path) -> Path:
    py_exe = Path(sys.executable)
    pyw = py_exe.parent / "pythonw.exe"
    launcher_py = str(pyw if pyw.is_file() else py_exe)
    out = base_dir / "vodka_mod" / "GTA6SaveManager.asi"
    return build_asi_dll(
        out,
        pythonw_exe=launcher_py,
        main_py=str(base_dir / "main.py"),
        work_dir=str(base_dir),
    )


if __name__ == "__main__":
    base = Path(__file__).resolve().parent.parent
    out_file = build_default_asi(base)
    print(f"Built {out_file} ({out_file.stat().st_size} bytes)")
