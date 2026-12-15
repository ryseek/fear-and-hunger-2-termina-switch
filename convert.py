#!/usr/bin/env python3
"""Build a standalone Switch SD folder from the owner's Windows copy of Termina."""
import argparse
from contextlib import contextmanager
from hashlib import sha256
import os
from pathlib import Path
import shutil
import stat
import struct
import sys
import tempfile
import zipfile

APP = "F2H2-nx"
NRO = APP + ".nro"
COUNT = 4572
# Fingerprints of the 1.9.1 Windows release, excluding saves and OS metadata.
# No asset names or contents need to be distributed in a game manifest.
LAYOUT = "4aa30ebd1d8fc551f9e404484c2449859ac2c2413c62a490ae8d6c8084a6709c"
CONTENT = "5ba9a13ddc0dc978c6da0a293bf8d482623e8941f01d6704e63927d90f0cadb2"
BLOCK = 1024 * 1024


def fingerprint(rows):
    h = sha256()
    for name, value in sorted(rows):
        h.update(name.encode("utf-8") + b"\0" + value + b"\n")
    return h.hexdigest()


def include(name):
    parts = name.split("/")
    if any(p in ("", ".", "..") or any(c in p for c in '\\:*?"<>|\0')
           or p.endswith((" ", ".")) for p in parts):
        raise ValueError(f"Unsafe input path {name!r}")
    if any(p.startswith(".") or p.casefold() in {"save", "saves", "__macosx"} for p in parts):
        return False
    return parts[-1].casefold() not in {"thumbs.db", "desktop.ini"}


def zip_entries(archive):
    for item in archive.infolist():
        if item.is_dir():
            continue
        name = item.filename
        if name.startswith("TERMINA/"):
            name = name[len("TERMINA/"):]
        if not name.startswith("www/"):
            continue
        rel = name[4:]
        if not include(rel):
            continue
        if stat.S_ISLNK(item.external_attr >> 16) or item.flag_bits & 1:
            raise ValueError(f"Unsupported link or encrypted ZIP entry {rel!r}")
        yield rel, item.file_size, item


def dir_entries(base):
    if base.is_symlink() or not base.is_dir():
        raise ValueError("Choose the original Windows ZIP or the extracted www folder.")
    def walk(folder):
        for path in folder.iterdir():
            rel = path.relative_to(base).as_posix()
            if not include(rel):
                continue
            if path.is_symlink():
                raise ValueError(f"Unexpected symlink {rel!r}")
            if path.is_dir():
                yield from walk(path)
            elif path.is_file():
                yield rel, path.stat().st_size, path
            else:
                raise ValueError(f"Unexpected input {rel!r}")
    yield from walk(base)


def validate_layout(entries):
    seen = set()
    rows = []
    for name, size, item in entries:
        if name.casefold() in seen:
            raise ValueError(f"Duplicate path on a Switch SD card: {name}")
        seen.add(name.casefold())
        rows.append((name, size, item))
    if len(rows) != COUNT or fingerprint((n, str(s).encode()) for n, s, _ in rows) != LAYOUT:
        raise ValueError(f"Expected an unmodified Windows 1.9.1 www folder ({COUNT:,} files). "
                         f"Found {len(rows):,} files or different sizes. Try the original itch.io ZIP.")
    return rows


@contextmanager
def source(path):
    if path.is_dir():
        options = [path / "TERMINA/www", path / "www", path]
        base = next((p for p in options if (p / "js/main.js").is_file()), path)
        yield validate_layout(dir_entries(base)), lambda p: p.open("rb")
    else:
        with zipfile.ZipFile(path) as archive:
            yield validate_layout(zip_entries(archive)), archive.open


def check_game(rows, opener, destination=None):
    signatures = []
    for name, size, item in rows:
        digest = sha256()
        if destination is None:
            with opener(item) as f:
                while data := f.read(BLOCK):
                    digest.update(data)
        else:
            target = destination / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with opener(item) as f, target.open("xb") as out:
                while data := f.read(BLOCK):
                    digest.update(data)
                    out.write(data)
            if target.stat().st_size != size:
                raise ValueError(f"Truncated file {name}")
        signatures.append((name, digest.digest()))
    if fingerprint(signatures) != CONTENT:
        raise ValueError("Game file contents differ from the tested Windows 1.9.1 release.")


def check_loader(data):
    if len(data) < 128 or data[16:20] != b"NRO0":
        raise ValueError("Expected the standalone F2H2-nx.nro launcher.")
    size = struct.unpack_from("<I", data, 24)[0]
    if not 128 <= size <= len(data) - 56 or data[size:size+4] != b"ASET":
        raise ValueError("Missing or damaged NRO metadata.")
    icon, ilen, nacp, nlen, romfs, rlen = struct.unpack_from("<6Q", data, size+8)
    if (romfs or rlen or nlen != 0x4000 or size+nacp+nlen != len(data)
            or not 56 <= icon < icon+ilen <= nacp):
        raise ValueError("This converter requires a standalone SD launcher without an embedded game.")
    title = data[size+nacp:size+nacp+512].split(b"\0")[0]
    if title != b"Fear & Hunger 2: Termina" or not all(
        marker in data[:size] for marker in (b"sdmc:/switch/F2H2-nx/www", b"sdmc:/switch/F2H2-nx/save\0", b" | V8 | ")
    ):
        raise ValueError("Wrong launcher. Use the V8 SD build of F2H2-nx.")


def read_loader(path):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 128*BLOCK:
        raise ValueError(f"Expected a standalone launcher at {path}")
    data = path.read_bytes()
    check_loader(data)
    return data


def verify(output):
    app = output / "switch" / APP
    nro = read_loader(app / NRO)
    rows = validate_layout(dir_entries(app / "www"))
    check_game(rows, lambda p: p.open("rb"))
    print(f"Verified the launcher and {len(rows):,} game files. NRO SHA-256 {sha256(nro).hexdigest()}")


def convert(game, output, loader=None):
    if output.exists() or output.is_symlink():
        raise ValueError(f"{output} already exists. Choose a new --output folder to keep existing files safe.")
    if not output.parent.is_dir():
        raise ValueError("The parent of --output must already exist.")
    with source(game) as (rows, opener):
        if shutil.disk_usage(output.parent).free < sum(size for _, size, _ in rows) + 512 * BLOCK:
            raise ValueError("Allow at least 2 GB free for the output and extra room for Docker.")
        with tempfile.TemporaryDirectory(prefix=".termina-", dir=output.parent) as tmp:
            tree = Path(tmp) / "SD"
            app = tree / "switch" / APP
            print(f"Preparing {len(rows):,} game files locally…", flush=True)
            check_game(rows, opener, app / "www")
            if loader is None:
                from build_loader import build
                data = build()
                check_loader(data)
            else:
                data = read_loader(loader)
            (app / NRO).write_bytes(data)
            verify(tree)
            if output.exists() or output.is_symlink():
                raise ValueError("Output appeared while converting. Choose another folder.")
            tree.rename(output)
    print(f"Ready. Merge {output.resolve() / 'switch'} into the root of your microSD card.")
    print("Keep the generated files private. They contain your copy of the game.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, nargs="?", help="Windows 1.9.1 ZIP or extracted www directory")
    parser.add_argument("--output", type=Path, default=Path("Termina-SD"), help="new directory to create")
    parser.add_argument("--loader", type=Path, help="reuse a trusted F2H2-nx.nro instead of building")
    parser.add_argument("--verify", type=Path, metavar="SD_ROOT", help="check an output folder or mounted SD card")
    args = parser.parse_args()
    if args.verify and (args.game or args.loader):
        parser.error("Use --verify by itself.")
    if not args.verify and not args.game:
        parser.error("Supply the Termina Windows ZIP or the extracted www folder.")
    try:
        if args.verify:
            verify(args.verify)
        else:
            convert(args.game, args.output, args.loader)
    except (OSError, ValueError, zipfile.BadZipFile, RuntimeError) as exc:
        sys.exit(f"Stopped. {exc}")


if __name__ == "__main__":
    main()
