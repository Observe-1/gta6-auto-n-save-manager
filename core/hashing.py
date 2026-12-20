"""Streaming SHA-256 hashing and verification helpers."""
from __future__ import annotations

import hashlib
from pathlib import Path
from typing import List, Tuple

from core.models import SaveFileEntry

CHUNK_SIZE = 1024 * 1024  # 1 MiB


def sha256_file(path: Path) -> str:
    """Compute lowercase hex SHA-256 digest of a file without loading it all into RAM."""
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(CHUNK_SIZE)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def hash_directory_bundle(root: Path) -> Tuple[List[SaveFileEntry], str, int]:
    """
    Hash all files inside `root` in deterministic sorted relative-path order.
    Returns (entries, bundle_sha256, total_size_bytes).
    """
    entries: List[SaveFileEntry] = []
    total_size = 0
    bundle = hashlib.sha256()

    all_files = sorted(
        (p for p in root.rglob("*") if p.is_file()),
        key=lambda p: p.relative_to(root).as_posix().lower(),
    )
    for fp in all_files:
        rel = fp.relative_to(root).as_posix()
        digest = sha256_file(fp)
        sz = fp.stat().st_size
        entries.append(SaveFileEntry(relative_path=rel, size_bytes=sz, sha256=digest))
        total_size += sz
        bundle.update(f"{rel}:{sz}:{digest}\n".encode("utf-8"))

    return entries, bundle.hexdigest(), total_size


def verify_directory_bundle(
    root: Path,
    expected_entries: List[SaveFileEntry],
    expected_bundle_sha256: str,
) -> Tuple[bool, str]:
    """
    Verify every file in `root` matches its expected SHA-256 and the combined bundle hash.
    Returns (ok, reason).
    """
    if not root.exists():
        return False, f"Archive folder missing: {root}"

    bundle = hashlib.sha256()
    for entry in sorted(expected_entries, key=lambda e: e.relative_path.lower()):
        fp = root / Path(entry.relative_path)
        if not fp.is_file():
            return False, f"Missing file: {entry.relative_path}"
        actual_sz = fp.stat().st_size
        if actual_sz != entry.size_bytes:
            return False, (
                f"Size mismatch on {entry.relative_path}: "
                f"expected {entry.size_bytes}, got {actual_sz}"
            )
        actual_hash = sha256_file(fp)
        if actual_hash != entry.sha256:
            return False, f"SHA-256 mismatch on {entry.relative_path}"
        bundle.update(f"{entry.relative_path}:{actual_sz}:{actual_hash}\n".encode("utf-8"))

    actual_bundle = bundle.hexdigest()
    if expected_bundle_sha256 and actual_bundle != expected_bundle_sha256:
        return False, "Bundle SHA-256 mismatch"
    return True, "Verified"
