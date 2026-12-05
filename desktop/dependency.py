"""Acquire just the ISC-licensed Travesty headers from a pinned DPF source archive."""
from pathlib import Path
import hashlib
import io
import os
import subprocess
import tarfile
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parent
REV = "4238e1c7f0351bbe488d79f0899c540543ac7583"
SHA256 = "00124d998e7ee034768c830ecfe16423ceb618d98410d13fef1be137b7076002"
API = f"repos/DISTRHO/DPF/tarball/{REV}"


def atomic_write(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as fresh:
        fresh.write(data)
    try:
        os.replace(fresh.name, path)
    finally:
        Path(fresh.name).unlink(missing_ok=True)


def acquire():
    cache = ROOT / ".deps"
    cache.mkdir(exist_ok=True)
    archive = cache / f"dpf-{REV}.tar.gz"
    if archive.is_file():
        data = archive.read_bytes()
    else:
        try:
            data = urllib.request.urlopen("https://api.github.com/" + API, timeout=60).read()
        except OSError:
            data = subprocess.check_output(["gh", "api", API])
    if hashlib.sha256(data).hexdigest() != SHA256:
        raise RuntimeError(f"Incorrect archive digest for DPF {REV}; refusing to build")
    if not archive.exists():
        atomic_write(archive, data)
    root = cache / f"DPF-{REV}"
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as tar:
        for member in tar:
            path = Path(*Path(member.name).parts[1:])
            if not member.isfile() or path.is_absolute() or ".." in path.parts:
                continue
            if not (path == Path("LICENSE") or path.parts[:-1] == ("distrho", "src", "travesty")):
                continue
            out = root / path
            content = tar.extractfile(member).read()
            if not out.exists() or out.read_bytes() != content:
                out.parent.mkdir(parents=True, exist_ok=True)
                atomic_write(out, content)
    return root


if __name__ == "__main__":
    print(acquire())
