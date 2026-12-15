#!/usr/bin/env python3
"""
NEXUS PlayStation 3 Release Artifact Validator & Report Generator.

Validates:
- NEXUS.pkg  : \x7FPKG magic, exact total_size, content_id, item_count > 0, data bounds
- PARAM.SFO  : \x00PSF magic, TITLE=NEXUS, TITLE_ID=NEXUS0001, CATEGORY=HG
- ICON0.PNG  : PNG signature + non-zero IHDR dimensions
- NEXUS.elf  : \x7FELF 64-bit Big-Endian PowerPC64 header
- NEXUS.self : SCE\x00 SELF header
- SHA256SUMS.txt : digest match for all listed artifacts

Includes --self-test to verify rejection of corrupted or malformed binaries.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import os
import platform
import struct
import sys
import tempfile
from pathlib import Path
from typing import Dict, List, Optional, Tuple


EXPECTED_TITLE = "NEXUS"
EXPECTED_TITLE_ID = "NEXUS0001"
EXPECTED_CATEGORY = "HG"
EXPECTED_CONTENT_ID = "UP0001-NEXUS0001_00-0000000000000001"


class ValidationError(Exception):
    pass


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def parse_param_sfo(path: Path) -> Dict[str, object]:
    if not path.is_file():
        raise ValidationError(f"Missing PARAM.SFO: {path}")
    data = path.read_bytes()
    if len(data) < 20:
        raise ValidationError(f"PARAM.SFO too small ({len(data)} bytes)")
    if data[:4] != b"\x00PSF":
        raise ValidationError("PARAM.SFO invalid magic (expected \\x00PSF)")

    _version, key_start, data_start, count = struct.unpack_from("<IIII", data, 4)
    if key_start < 20 or data_start < key_start or data_start > len(data):
        raise ValidationError("PARAM.SFO header offsets out of bounds")
    if 20 + count * 16 > key_start:
        raise ValidationError("PARAM.SFO entry table overlaps key table")

    values: Dict[str, object] = {}
    for i in range(count):
        key_off, fmt, data_len, data_max_len, data_off = struct.unpack_from(
            "<HHIII", data, 20 + i * 16
        )
        k_pos = key_start + key_off
        if k_pos >= data_start:
            raise ValidationError(f"PARAM.SFO key offset out of bounds at entry {i}")
        k_end = data.find(b"\x00", k_pos, data_start)
        if k_end == -1:
            raise ValidationError(f"PARAM.SFO unterminated key at entry {i}")
        key = data[k_pos:k_end].decode("utf-8", errors="replace")

        v_pos = data_start + data_off
        if data_len > data_max_len or v_pos + data_len > len(data):
            raise ValidationError(f"PARAM.SFO value out of bounds for key '{key}'")
        raw = data[v_pos : v_pos + data_len]
        if fmt == 0x0404 and data_len >= 4:
            values[key] = struct.unpack_from("<I", raw, 0)[0]
        else:
            values[key] = raw.split(b"\x00", 1)[0].decode("utf-8", errors="replace")
    return values


def validate_param_sfo(path: Path) -> Dict[str, object]:
    sfo = parse_param_sfo(path)
    if sfo.get("TITLE") != EXPECTED_TITLE:
        raise ValidationError(
            f"PARAM.SFO TITLE mismatch: got {sfo.get('TITLE')!r}, expected {EXPECTED_TITLE!r}"
        )
    if sfo.get("TITLE_ID") != EXPECTED_TITLE_ID:
        raise ValidationError(
            f"PARAM.SFO TITLE_ID mismatch: got {sfo.get('TITLE_ID')!r}, expected {EXPECTED_TITLE_ID!r}"
        )
    if sfo.get("CATEGORY") != EXPECTED_CATEGORY:
        raise ValidationError(
            f"PARAM.SFO CATEGORY mismatch: got {sfo.get('CATEGORY')!r}, expected {EXPECTED_CATEGORY!r}"
        )
    return sfo


def validate_png(path: Path) -> Tuple[int, int]:
    if not path.is_file():
        raise ValidationError(f"Missing ICON0.PNG: {path}")
    data = path.read_bytes()
    if len(data) < 24:
        raise ValidationError(f"ICON0.PNG too small ({len(data)} bytes)")
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValidationError("ICON0.PNG invalid PNG signature")
    if data[12:16] != b"IHDR":
        raise ValidationError("ICON0.PNG missing IHDR chunk")
    width, height = struct.unpack_from(">II", data, 16)
    if width == 0 or height == 0:
        raise ValidationError(f"ICON0.PNG invalid dimensions {width}x{height}")
    return width, height


def validate_elf(path: Path, min_size: int = 4096) -> Dict[str, object]:
    if not path.is_file():
        raise ValidationError(f"Missing ELF: {path}")
    size = path.stat().st_size
    if size < min_size:
        raise ValidationError(f"ELF suspiciously small ({size} bytes < {min_size})")
    with path.open("rb") as f:
        hdr = f.read(64)
    if len(hdr) < 20 or hdr[:4] != b"\x7fELF":
        raise ValidationError(f"{path.name} invalid ELF magic (expected \\x7fELF)")
    ei_class = hdr[4]
    ei_data = hdr[5]
    e_machine = struct.unpack_from(">H", hdr, 18)[0] if ei_data == 2 else struct.unpack_from("<H", hdr, 18)[0]
    if ei_class != 2 or ei_data != 2 or e_machine != 0x15:
        raise ValidationError(
            f"{path.name} is not a 64-bit big-endian PPC64 PS3 ELF "
            f"(class={ei_class}, data={ei_data}, machine=0x{e_machine:x})"
        )
    return {"size": size, "class": "ELF64-BE", "machine": f"0x{e_machine:x}"}


def validate_self(path: Path, min_size: int = 4096) -> Dict[str, object]:
    if not path.is_file():
        raise ValidationError(f"Missing SELF: {path}")
    size = path.stat().st_size
    if size < min_size:
        raise ValidationError(f"SELF suspiciously small ({size} bytes < {min_size})")
    with path.open("rb") as f:
        hdr = f.read(32)
    if len(hdr) < 16 or hdr[:4] != b"SCE\x00":
        raise ValidationError(f"{path.name} invalid SELF magic (expected SCE\\x00)")
    return {"size": size}


def validate_pkg(path: Path, min_size: int = 4096) -> Dict[str, object]:
    if not path.is_file():
        raise ValidationError(f"Missing PKG: {path}")
    actual_size = path.stat().st_size
    if actual_size < min_size:
        raise ValidationError(f"PKG suspiciously small ({actual_size} bytes < {min_size})")
    with path.open("rb") as f:
        hdr = f.read(0xC0)
    if len(hdr) < 0x80:
        raise ValidationError(f"PKG header truncated ({len(hdr)} bytes)")
    if hdr[:4] != b"\x7fPKG":
        raise ValidationError("PKG invalid magic (expected \\x7fPKG)")

    pkg_rev, pkg_type = struct.unpack_from(">HH", hdr, 0x04)
    meta_offset, meta_count, meta_size = struct.unpack_from(">III", hdr, 0x08)
    item_count = struct.unpack_from(">I", hdr, 0x14)[0]
    total_size, data_offset, data_size = struct.unpack_from(">QQQ", hdr, 0x18)
    content_id = hdr[0x30:0x54].split(b"\x00", 1)[0].decode("ascii", errors="replace")

    if total_size != actual_size:
        raise ValidationError(
            f"PKG total_size header ({total_size}) != actual file size ({actual_size})"
        )
    if data_offset < 0x80 or data_offset > total_size or data_offset + data_size > total_size:
        raise ValidationError(
            f"PKG data region out of bounds (offset={data_offset}, size={data_size}, total={total_size})"
        )
    if item_count == 0:
        raise ValidationError("PKG item_count is 0 (empty package)")
    if content_id != EXPECTED_CONTENT_ID:
        raise ValidationError(
            f"PKG content_id mismatch: got {content_id!r}, expected {EXPECTED_CONTENT_ID!r}"
        )

    return {
        "size": actual_size,
        "pkg_revision": pkg_rev,
        "pkg_type": pkg_type,
        "meta_offset": meta_offset,
        "meta_count": meta_count,
        "meta_size": meta_size,
        "item_count": item_count,
        "data_offset": data_offset,
        "data_size": data_size,
        "content_id": content_id,
    }


def validate_sha256sums(release_dir: Path, required_files: List[str]) -> Dict[str, str]:
    sums_path = release_dir / "SHA256SUMS.txt"
    if not sums_path.is_file():
        raise ValidationError(f"Missing SHA256SUMS.txt: {sums_path}")
    recorded: Dict[str, str] = {}
    for line_no, raw in enumerate(sums_path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 1)
        if len(parts) != 2:
            raise ValidationError(f"Malformed SHA256SUMS.txt line {line_no}: {line}")
        digest, fname = parts[0].lower(), parts[1].lstrip("*").strip()
        if len(digest) != 64 or any(c not in "0123456789abcdef" for c in digest):
            raise ValidationError(f"Invalid SHA-256 hex at line {line_no}: {digest}")
        target = (release_dir / fname).resolve()
        if not target.is_file():
            raise ValidationError(f"SHA256SUMS references missing file: {fname}")
        actual = sha256_file(target)
        if actual != digest:
            raise ValidationError(
                f"SHA-256 mismatch for {fname}: expected {digest}, actual {actual}"
            )
        recorded[fname] = actual

    for req in required_files:
        if req not in recorded:
            raise ValidationError(f"SHA256SUMS.txt missing required entry: {req}")
    return recorded


def write_build_report(
    report_path: Path,
    release_dir: Path,
    pkg_info: Dict[str, object],
    sfo_info: Dict[str, object],
    png_dims: Tuple[int, int],
    elf_info: Dict[str, object],
    self_info: Dict[str, object],
    checksums: Dict[str, str],
) -> None:
    now_utc = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M:%S UTC")
    container_img = os.environ.get("NEXUS_CONTAINER_IMAGE", "unspecified")
    ppu_ver = os.environ.get("NEXUS_PPU_VERSION", "unspecified")
    portlibs = os.environ.get("NEXUS_PORTLIBS", "auto-detected / none")
    runner_os = f"{platform.system()} {platform.release()} ({platform.machine()})"

    lines = [
        "# NEXUS Automated PS3 Build & Validation Report",
        "",
        f"- **Generated (UTC)**: `{now_utc}`",
        f"- **Runner Host**: `{runner_os}`",
        f"- **Toolchain Container**: `{container_img}`",
        f"- **PPU Compiler**: `{ppu_ver}`",
        f"- **Detected Portlibs**: `{portlibs}`",
        f"- **Validation Status**: **PASS** (`validate_pkg.py --strict`)",
        "",
        "## 1. Package Identity (`PARAM.SFO` + `NEXUS.pkg`)",
        "",
        f"- **Title**: `{sfo_info.get('TITLE')}`",
        f"- **Title ID**: `{sfo_info.get('TITLE_ID')}`",
        f"- **Category**: `{sfo_info.get('CATEGORY')}`",
        f"- **Content ID**: `{pkg_info.get('content_id')}`",
        f"- **PKG Items**: `{pkg_info.get('item_count')}`",
        f"- **ICON0.PNG**: `{png_dims[0]}x{png_dims[1]}` PNG",
        "",
        "## 2. Generated Artifacts & SHA-256 Checksums",
        "",
        "| Artifact | Size (bytes) | SHA-256 |",
        "| :--- | ---: | :--- |",
    ]
    for name in ("NEXUS.pkg", "NEXUS.elf", "NEXUS.self", "PARAM.SFO", "ICON0.PNG"):
        p = release_dir / name
        size = p.stat().st_size if p.is_file() else 0
        digest = checksums.get(name, sha256_file(p) if p.is_file() else "N/A")
        lines.append(f"| `{name}` | `{size}` | `{digest}` |")

    lines.extend(
        [
            "",
            "## 3. Binary Verification Summary",
            "",
            f"- `NEXUS.elf`: verified `{elf_info['class']}` machine `{elf_info['machine']}` (`{elf_info['size']}` bytes)",
            f"- `NEXUS.self`: verified `SCE\\x00` header (`{self_info['size']}` bytes)",
            f"- `NEXUS.pkg`: verified `\\x7fPKG` header, exact file size (`{pkg_info['size']}` bytes), non-zero item count (`{pkg_info['item_count']}`), and valid data bounds",
            "",
            "## 4. Known Test Scope Limitations",
            "",
            "- Automated CI compiles the real PowerPC64 PS3 binary (`ppu-g++`) and validates ELF/SELF/SFO/PNG/PKG container structure and SHA-256 integrity.",
            "- Automated CI does **not** boot `NEXUS.pkg` on physical PlayStation 3 CFW/PS3HEN hardware or RPCS3; test on your target console before wide distribution.",
            "",
        ]
    )
    report_path.write_text("\n".join(lines), encoding="utf-8")


def run_self_test() -> None:
    def make_valid_sfo() -> bytes:
        entries = [
            ("CATEGORY", EXPECTED_CATEGORY),
            ("TITLE", EXPECTED_TITLE),
            ("TITLE_ID", EXPECTED_TITLE_ID),
        ]
        entries.sort(key=lambda kv: kv[0])
        key_tbl = bytearray()
        data_tbl = bytearray()
        recs = []
        for k, v in entries:
            k_off = len(key_tbl)
            key_tbl.extend(k.encode("utf-8") + b"\x00")
            d_off = len(data_tbl)
            raw = v.encode("utf-8") + b"\x00"
            max_len = len(raw)
            data_tbl.extend(raw)
            while len(data_tbl) % 4 != 0:
                data_tbl.append(0)
            recs.append((k_off, 0x0204, len(raw), max_len, d_off))
        key_start = 20 + len(recs) * 16
        while (key_start + len(key_tbl)) % 4 != 0:
            key_tbl.append(0)
        data_start = key_start + len(key_tbl)
        buf = bytearray(struct.pack("<4sIIII", b"\x00PSF", 0x0101, key_start, data_start, len(recs)))
        for rec in recs:
            buf.extend(struct.pack("<HHIII", *rec))
        buf.extend(key_tbl)
        buf.extend(data_tbl)
        return bytes(buf)

    def make_valid_png() -> bytes:
        return b"\x89PNG\r\n\x1a\n" + struct.pack(">I4sII5s", 13, b"IHDR", 320, 176, b"\x08\x06\x00\x00\x00")

    def make_valid_elf() -> bytes:
        buf = bytearray(4096)
        buf[0:4] = b"\x7fELF"
        buf[4] = 2  # ELFCLASS64
        buf[5] = 2  # ELFDATA2MSB
        struct.pack_into(">H", buf, 18, 0x15)  # EM_PPC64
        return bytes(buf)

    def make_valid_self() -> bytes:
        buf = bytearray(4096)
        buf[0:4] = b"SCE\x00"
        return bytes(buf)

    def make_valid_pkg(total_size: int = 8192) -> bytes:
        buf = bytearray(total_size)
        buf[0:4] = b"\x7fPKG"
        struct.pack_into(">HH", buf, 0x04, 0x8000, 0x0001)
        struct.pack_into(">III", buf, 0x08, 0xC0, 4, 0x40)
        struct.pack_into(">I", buf, 0x14, 7)
        struct.pack_into(">QQQ", buf, 0x18, total_size, 0x100, total_size - 0x100)
        cid = EXPECTED_CONTENT_ID.encode("ascii")
        buf[0x30 : 0x30 + len(cid)] = cid
        return bytes(buf)

    with tempfile.TemporaryDirectory() as td:
        d = Path(td)
        (d / "PARAM.SFO").write_bytes(make_valid_sfo())
        (d / "ICON0.PNG").write_bytes(make_valid_png())
        (d / "NEXUS.elf").write_bytes(make_valid_elf())
        (d / "NEXUS.self").write_bytes(make_valid_self())
        (d / "NEXUS.pkg").write_bytes(make_valid_pkg())
        sums = [
            f"{sha256_file(d / name)}  {name}"
            for name in ("NEXUS.pkg", "NEXUS.elf", "NEXUS.self", "ICON0.PNG", "PARAM.SFO")
        ]
        (d / "SHA256SUMS.txt").write_text("\n".join(sums) + "\n", encoding="utf-8")

        # Valid full bundle must pass
        pkg_info = validate_pkg(d / "NEXUS.pkg")
        sfo_info = validate_param_sfo(d / "PARAM.SFO")
        png_dims = validate_png(d / "ICON0.PNG")
        elf_info = validate_elf(d / "NEXUS.elf")
        self_info = validate_self(d / "NEXUS.self")
        recorded = validate_sha256sums(
            d, ["NEXUS.pkg", "NEXUS.elf", "NEXUS.self", "ICON0.PNG", "PARAM.SFO"]
        )
        write_build_report(
            d / "BUILD_REPORT.md", d, pkg_info, sfo_info, png_dims, elf_info, self_info, recorded
        )
        assert (d / "BUILD_REPORT.md").is_file()

        # Negative cases that MUST fail
        bad_magic_pkg = bytearray(make_valid_pkg())
        bad_magic_pkg[0:4] = b"PK\x03\x04"  # Fake ZIP masquerading as PKG
        (d / "bad_magic.pkg").write_bytes(bytes(bad_magic_pkg))
        try:
            validate_pkg(d / "bad_magic.pkg")
            raise AssertionError("Expected bad_magic.pkg to fail")
        except ValidationError:
            pass

        bad_size_pkg = make_valid_pkg(total_size=8192)[:-16]
        (d / "bad_size.pkg").write_bytes(bad_size_pkg)
        try:
            validate_pkg(d / "bad_size.pkg")
            raise AssertionError("Expected bad_size.pkg to fail")
        except ValidationError:
            pass

        bad_sfo = make_valid_sfo().replace(b"NEXUS0001", b"WRONG0001")
        (d / "bad.sfo").write_bytes(bad_sfo)
        try:
            validate_param_sfo(d / "bad.sfo")
            raise AssertionError("Expected bad.sfo to fail")
        except ValidationError:
            pass

        (d / "empty.pkg").write_bytes(b"")
        try:
            validate_pkg(d / "empty.pkg")
            raise AssertionError("Expected empty.pkg to fail")
        except ValidationError:
            pass

    print("validate_pkg.py --self-test: ALL CHECKS PASSED")


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate NEXUS PS3 release artifacts.")
    parser.add_argument("--dir", default="release", help="Directory containing release artifacts")
    parser.add_argument(
        "--strict",
        action="store_true",
        help="Require and validate full binary bundle (PKG, ELF, SELF, SFO, PNG, SHA256SUMS.txt)",
    )
    parser.add_argument(
        "--metadata-only",
        action="store_true",
        help="Validate only PARAM.SFO and ICON0.PNG (useful when PS3 toolchain is absent)",
    )
    parser.add_argument(
        "--write-report",
        action="store_true",
        help="Write BUILD_REPORT.md after successful strict validation",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run built-in unit tests on synthetic valid and corrupted fixtures",
    )
    args = parser.parse_args()

    if args.self_test:
        run_self_test()
        return 0

    release_dir = Path(args.dir).resolve()
    try:
        sfo_info = validate_param_sfo(release_dir / "PARAM.SFO")
        png_dims = validate_png(release_dir / "ICON0.PNG")
        print(
            f"[OK] PARAM.SFO ({sfo_info.get('TITLE')} / {sfo_info.get('TITLE_ID')} / "
            f"{sfo_info.get('CATEGORY')}) and ICON0.PNG ({png_dims[0]}x{png_dims[1]})"
        )

        if args.metadata_only and not args.strict:
            return 0

        pkg_info = validate_pkg(release_dir / "NEXUS.pkg")
        elf_info = validate_elf(release_dir / "NEXUS.elf")
        self_info = validate_self(release_dir / "NEXUS.self")
        recorded = validate_sha256sums(
            release_dir,
            ["NEXUS.pkg", "NEXUS.elf", "NEXUS.self", "ICON0.PNG", "PARAM.SFO"],
        )
        print(
            f"[OK] NEXUS.pkg ({pkg_info['size']} bytes, items={pkg_info['item_count']}, "
            f"content_id={pkg_info['content_id']})"
        )
        print(f"[OK] NEXUS.elf ({elf_info['size']} bytes, {elf_info['class']})")
        print(f"[OK] NEXUS.self ({self_info['size']} bytes)")
        print("[OK] SHA256SUMS.txt verified cleanly")

        if args.write_report:
            write_build_report(
                release_dir / "BUILD_REPORT.md",
                release_dir,
                pkg_info,
                sfo_info,
                png_dims,
                elf_info,
                self_info,
                recorded,
            )
            print(f"[OK] Updated {release_dir / 'BUILD_REPORT.md'}")

        return 0
    except ValidationError as exc:
        print(f"[FAIL] Validation error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
