#!/usr/bin/env python3
"""Export allowed project sources without committing/publishing or copying tool caches."""
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

ROOT=Path(__file__).resolve().parents[1]
TOP={"CMakeLists.txt","README.md","LICENSE","THIRD_PARTY_NOTICES.md",".gitignore",".gitattributes",
     "ui.json","plugin.json","catalog","docs","core","desktop","src","demos","tests","tools","third_party"}
EXCLUDED={".deps",".git","__pycache__","build","release","dist","skins"}
if __name__=="__main__":
    if not (ROOT/".git").exists():raise SystemExit("Re-export from the ChipCore git checkout. Extracted source can be built without git metadata.")
    paths=subprocess.check_output(["git","ls-files","-z","--cached","--others","--exclude-standard"],cwd=ROOT)
    entries=set()
    for path in paths.decode("utf-8").split("\0"):
        if not path:continue
        p=Path(path)
        if p.parts[0] not in TOP or EXCLUDED.intersection(p.parts):continue
        if (ROOT/p).is_symlink():raise SystemExit(f"unexpected symlink {p}")
        if (ROOT/p).is_file():entries.add(p)
    for required in ("src/ChipCore.cpp","core/instrument.h","docs/MANUAL.md",
                     "desktop/build.py","demos/01_rivet_skip_2a03.mid","demos/01_rivet_skip_2a03.wav"):
        if Path(required) not in entries:raise SystemExit(f"missing source deliverable: {required}")
    version=json.loads((ROOT/"plugin.json").read_text())["version"]
    out=ROOT/"dist";out.mkdir(exist_ok=True)
    dest=out/f"ChipCore-{version}-source.zip"
    with tempfile.TemporaryDirectory(dir=out) as d:
        temp=Path(d)/dest.name
        with zipfile.ZipFile(temp,"w",zipfile.ZIP_DEFLATED) as z:
            for p in sorted(entries):z.write(ROOT/p,"ChipCore/"+p.as_posix())
        with zipfile.ZipFile(temp) as z:
            if z.testzip():raise SystemExit("source ZIP verification failed")
        temp.replace(dest)
    print(f"{len(entries)} source / documentation / demo files: {dest}")
