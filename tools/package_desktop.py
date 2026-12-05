#!/usr/bin/env python3
"""Package a built desktop bundle, including notices and executable permissions.
Never install into a DAW or publish. A cross-build is not a host validation."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
import zipfile

ROOT=Path(__file__).resolve().parents[1]
PLAT={"windows":("windows-x64","x86_64-win/ChipCore.vst3",b"MZ"),
      "linux":("linux-x64","x86_64-linux/ChipCore.so",b"\x7fELF\x02\x01"),
      "linux-cross":("linux-x64","x86_64-linux/ChipCore.so",b"\x7fELF\x02\x01"),
      "macos":("macos-universal","MacOS/ChipCore",b"\xca\xfe\xba\xbe")}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform",choices=PLAT)
    key=parser.parse_args().platform
    tag,binary,header=PLAT[key]
    contents=ROOT/"desktop/build"/key/"ChipCore.vst3/Contents"
    files=[binary]+["Resources/"+f for f in ("ChipCore-LICENSE.txt","Console-LICENSE.txt",
                                               "PSG-NOTICES.txt","Travesty-LICENSE.txt")]
    if key=="macos":
        files+=["Info.plist","PkgInfo"]
    # On a signed native Mac a bundle can also contain a detached CodeResources
    # manifest. Preserve it; never claim that a cross-build is signed/notarized.
    files += [p.relative_to(contents).as_posix() for p in (contents/"_CodeSignature").rglob("*") if p.is_file()]
    with (contents/binary).open("rb") as f:
        if f.read(len(header))!=header:
            parser.error("built binary does not match the selected platform")
    ver=json.loads((ROOT/"plugin.json").read_text())["version"]
    out=ROOT/"dist";out.mkdir(exist_ok=True)
    name=f"ChipCore-{ver}-vst3-{tag}.zip"
    with tempfile.TemporaryDirectory(dir=out) as d:
        temp=Path(d)/name
        with zipfile.ZipFile(temp,"w") as archive:
            for f in sorted(files):
                data=(contents/f).read_bytes()
                if not data:raise ValueError(f"{f}: empty file")
                member=zipfile.ZipInfo("ChipCore.vst3/Contents/"+f)
                member.create_system=3
                member.external_attr=(0o100755 if f==binary else 0o100644)<<16
                archive.writestr(member,data,compress_type=zipfile.ZIP_DEFLATED)
            archive.write(ROOT/"desktop/README.md","DESKTOP.md")
            archive.write(ROOT/"desktop/VALIDATION.md","VALIDATION.md")
        with zipfile.ZipFile(temp) as archive:
            if archive.testzip():raise ValueError("ZIP CRC mismatch")
        print(hashlib.sha256(temp.read_bytes()).hexdigest(),name)
        temp.replace(out/name)


if __name__=="__main__":
    main()
