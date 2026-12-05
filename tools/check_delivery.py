#!/usr/bin/env python3
"""Verify the assembled local handoff and write portable SHA256SUMS in dist/."""
import hashlib
import json
from pathlib import Path
import re
import zipfile

ROOT=Path(__file__).resolve().parents[1]
DIST=ROOT/"dist"
VER=json.loads((ROOT/"plugin.json").read_text())["version"]
PREFIX=f"ChipCore-{VER}"


def check(ok,reason):
    if not ok: raise ValueError(reason)


def main():
    files=[]
    def inspect(path,required):
        with zipfile.ZipFile(path) as z:
            names=z.namelist()
            check(z.testzip() is None and len(set(names))==len(names),f"ZIP integrity: {path.name}")
            check(all(n in names for n in required),f"missing delivery member: {path.name}")
        return names
    test_record=(ROOT/"desktop/VALIDATION.md").read_text(encoding="utf-8")
    for oskey,tag,inside in (("windows","windows-x64","x86_64-win/ChipCore.vst3"),
                             ("linux","linux-x64","x86_64-linux/ChipCore.so"),
                             ("macos","macos-universal","MacOS/ChipCore")):
        path=DIST/f"{PREFIX}-vst3-{tag}.zip"
        binary="ChipCore.vst3/Contents/"+inside
        inspect(path,[binary,"DESKTOP.md","VALIDATION.md"])
        with zipfile.ZipFile(path) as z:
            sha=hashlib.sha256(z.read(binary)).hexdigest()
            check(re.search(rf"^{oskey}\s+{sha}\s*$",test_record,re.M),f"unrecorded {tag} binary: {sha}")
            check(z.getinfo(binary).external_attr>>16 & 0o111,f"non-executable {tag} binary")
            check(z.read("VALIDATION.md")==(ROOT/"desktop/VALIDATION.md").read_bytes(),"stale validation notice")
        files.append(path)
    mpc=DIST/f"chipcore-{VER}-mpc.zip"
    base="GreasyCratez - VST - ChipCore/"
    names=inspect(mpc,[base+n for n in ("plugin.json","version.xml","Plugin Skins/TUI.json",
                  "Plugin Skins/Q-Links.json","VST/chipcore-arm32.so","VST/chipcore-arm64.so")])
    check(any(n.endswith("INSTALL.txt") for n in names),"no install instructions")
    for arch in ("32","64"):
        member=base+f"VST/chipcore-arm{arch}.so"
        with zipfile.ZipFile(mpc) as z:
            check(z.read(member)==(ROOT/"build"/member).read_bytes(),"stale MPC binary")
    files.append(mpc)
    src=DIST/f"{PREFIX}-source.zip"
    inspect(src,["ChipCore/"+n for n in ("LICENSE","core/patch.h","desktop/processor.hpp","src/ChipCore.cpp",
            "docs/validation.md","docs/MANUAL.md","docs/skin-preview/ChipCore - BENT.png",
            "demos/08_loose_contact_2a03_bent.wav","tests/check_audition.py")]); files.append(src)
    catalog=ROOT/"release/chipcore"
    check((catalog/"catalog_check.txt").read_text().count("OK: chipcore "+VER+" (0 warnings)")==2,"catalog validation")
    for f in (catalog/"SHA256SUMS.txt").read_text().splitlines():
        if not f.strip(): continue
        digest,name=f.split(maxsplit=1)
        name=name.lstrip("*")
        check(Path(name).name==name and hashlib.sha256((catalog/name).read_bytes()).hexdigest()==digest,
              "catalog checksum: "+name)
    text="".join(hashlib.sha256(p.read_bytes()).hexdigest()+"  "+p.name+"\n" for p in sorted(files))
    (DIST/"SHA256SUMS.txt").write_text(text,encoding="ascii")
    print(text+"Verified source, dual-ARM MPC, three desktop packages and OpenMPC checksums.")


if __name__=="__main__":
    main()
