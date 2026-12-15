"""Rebuild the V8 SD launcher in a disposable directory. No game input here."""
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from urllib.request import Request, urlopen

V8_LAYER = "36845680e1ec0713eff7a700c8399a6781f03d86f57405feb58228c42d80d4fa"
IMAGE = "devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282"
REGISTRY = "tootallnate/pacman-packages"
ROOT = Path(__file__).resolve().parent


def download(url, target, expected, token=None):
    req = Request(url, headers={"User-Agent": "F2H2-nx-converter/0.2.3"})
    if token:
        # Keep the anonymous registry token out of redirected requests.
        req.add_unredirected_header("Authorization", "Bearer " + token)
    check = sha256()
    with urlopen(req, timeout=90) as response, target.open("xb") as out:
        if not response.url.startswith("https://"):
            raise ValueError("Unexpected download destination")
        while chunk := response.read(1024 * 1024):
            check.update(chunk)
            out.write(chunk)
    if check.hexdigest() != expected:
        raise ValueError(f"{target.name} failed SHA-256 verification. Stopped before building.")


def prepare(work):
    """Copy the build inputs into a private, disposable Docker mount."""
    files = [ROOT / "host/Makefile.v8", ROOT / "host/js/env.js", ROOT / "host/js/boot.js"]
    for folder in ("host/src", "host/v8", "src", "third_party"):
        base = ROOT / folder
        if not base.is_dir() or base.is_symlink():
            raise ValueError(f"Missing source directory {folder}. Extract the whole project first.")
        for path in base.rglob("*"):
            if path.is_symlink():
                raise ValueError(f"Unexpected symlink in {folder}")
            if path.is_file() and path.suffix in {".h", ".hpp", ".cpp", ".c", ".cc", ".inc", ".S"}:
                files.append(path)
    for path in files:
        relative = path.relative_to(ROOT)
        if path.resolve() != path or {"www", "save", "keys"} & set(relative.parts):
            raise ValueError(f"Unexpected build path {relative}")
        dest = work / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, dest)


BUILD = """
set -eu
mkdir -p build/v8spike/pkg
bsdtar -xzf v8.tar.gz packages/v8/switch-v8-15.0.243-9-any.pkg.tar.zst
bsdtar -xf packages/v8/switch-v8-15.0.243-9-any.pkg.tar.zst -C build/v8spike/pkg
make -s -C host -f Makefile.v8 -j4
"""


def build():
    if not shutil.which("docker"):
        raise ValueError("Install and start Docker, or pass --loader with your existing F2H2-nx.nro.")
    with tempfile.TemporaryDirectory(prefix="termina-build-") as tmp:
        work = Path(tmp).resolve()
        prepare(work)
        print("Fetching the pinned Switch V8 libraries from GitHub…", flush=True)
        url = f"https://ghcr.io/token?scope=repository:{REGISTRY}:pull"
        with urlopen(url, timeout=45) as r:
            token = json.load(r)["token"]
        download(f"https://ghcr.io/v2/{REGISTRY}/blobs/sha256:{V8_LAYER}",
                 work / "v8.tar.gz", V8_LAYER, token)
        print("Building the Switch launcher. Docker may download the compiler on the first run.", flush=True)
        user = ["--user", f"{os.getuid()}:{os.getgid()}"] if hasattr(os, "getuid") else []
        # Mount only this temporary build tree. Neither the game nor the SD
        # output is in this directory. The compiler runs without networking.
        cmd = ["docker", "run", "--rm", "--network", "none", *user,
               "-v", f"{work}:/project", "-w", "/project", IMAGE, "sh", "-ec", BUILD]
        result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if result.returncode:
            tail = result.stdout.decode("utf-8", "replace")[-2000:]
            raise ValueError("Docker build failed. Check that Docker is running.\n" + tail)
        return (work / "host/build_v8/F2H2-nx.nro").read_bytes()
