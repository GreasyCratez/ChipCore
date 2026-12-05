"""Optional independent host validation. pluginval is NEVER linked or packaged."""
import argparse
import hashlib
import os
import platform
import subprocess
from pathlib import Path
import zipfile
from dependency import ROOT, atomic_write

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--exe", type=Path, help="Use this preinstalled pluginval executable.")
parser.add_argument("--level", type=int, choices=range(1,11), default=5)
args = parser.parse_args()
system = platform.system()
build = ROOT / "build" / {"Darwin": "macos", "Windows": "windows", "Linux": "linux"}[system]
exe = args.exe
if not exe:
    if system not in ("Windows","Linux"):
        parser.error("Use --exe /path/to/pluginval.app/Contents/MacOS/pluginval on macOS.")
    sha = {"Linux": "c01c49d8063965c4c2dea8324468336768f5c9139e0b1caebde14c2400b55352",
           "Windows": "c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab"}[system]
    cache = ROOT / ".deps"
    cache.mkdir(exist_ok=True)
    archive = cache/f"pluginval_{system}.zip"
    if not archive.exists():
        subprocess.run(["gh","release","download","v1.0.4","--repo","Tracktion/pluginval",
                        "--pattern",archive.name,"--dir",cache],check=True)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != sha:
        raise SystemExit("Incorrect hash for pluginval release binary")
    exe = cache/("pluginval-"+system.lower())/("pluginval.exe" if system=="Windows" else "pluginval")
    exe.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(archive) as z:
        content = z.read(exe.name)
    if not exe.exists() or exe.read_bytes()!=content:
        atomic_write(exe,content)
    if os.name!="nt":
        exe.chmod(0o755)
bundle = build/"ChipCore.vst3"
if not bundle.is_dir():
    raise SystemExit("Run build.py first.")
logs = build/"validation"
logs.mkdir(exist_ok=True)
before = set(logs.glob("*.txt"))
subprocess.run([exe.resolve(),"--strictness-level",str(args.level),"--output-dir",logs,bundle],check=True)
reports = set(logs.glob("*.txt"))-before
if not reports or not any("SUCCESS" in p.read_text(encoding="utf-8",errors="replace").splitlines()[-2:] for p in reports):
    raise SystemExit("No completed SUCCESS report from pluginval in "+str(logs))
for p in sorted(reports):
    print(p)
