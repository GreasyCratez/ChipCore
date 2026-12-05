#!/usr/bin/env python3
"""Optional developer check, not a build step: verify pins, notices, and AY parity."""
# SPDX-License-Identifier: MIT
import base64
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
AY = ("true-grue/ayumi", "07c08b4874c359169e4a028edf73f046d8b763e2")
SN = ("mamedev/mame", "caca3844d9a9a1a7c24b5df2d6eb5933e91c2c44")


def fetch(pin, path, oid):
    repo, rev = pin
    data = json.loads(subprocess.check_output(
        ["gh", "api", f"repos/{repo}/contents/{path}?ref={rev}"]))
    source = base64.b64decode(data["content"])
    # Git object IDs include the blob header, not just the raw file content.
    actual = hashlib.sha1(f"blob {len(source)}\0".encode() + source).hexdigest()
    if actual != oid:
        raise ValueError(f"{repo}/{path}: wanted {oid}, got {actual}")
    return source


def require_text(upstream, local):
    text = upstream.decode().replace("\r\n", "\n").strip()
    if text not in local:
        raise ValueError("Missing or altered upstream notice: " + text[:80])


def main():
    notices = (HERE / "NOTICES.txt").read_text(encoding="utf-8")
    require_text(fetch(AY, "LICENSE", "25371edc627da0ffebecf3c720ebbe5b21a93076"), notices)
    mame = fetch(SN, "src/devices/sound/sn76496.cpp", "85bae2ff3d26af11460232af3b2472ebe30ec4cd")
    require_text(b"\n".join(mame.splitlines()[:2]), notices)
    bsd = fetch(SN, "docs/legal/BSD-3-Clause", "cc9ab753198e41128dc651e0adb4f5e8c1be932a")
    require_text(bsd.replace(b"<YEAR> <COPYRIGHT HOLDER>", b"Nicola Salmoria"), notices)
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        for name, oid in (("ayumi.c", "861b0fd455b9eab1a968190d5e4fcb11690a690c"),
                          ("ayumi.h", "f1593951485a40140a0babaaaf9b6257adf93d5e")):
            source = fetch(AY, name, oid)
            require_text(source.splitlines()[0], notices)
            (folder / name).write_bytes(source)
        sdk_zig = ROOT.parents[1] / ".sdk-tools/zigenv/Lib/site-packages/ziglang/zig.exe"
        native_zig = os.name == "nt" and sdk_zig.is_file()
        host = ["wsl", "-e"] if os.name == "nt" and not native_zig else []
        inc = (subprocess.check_output(host + ["wslpath", "-u", str(folder)], text=True).strip()
               if host else str(folder))
        executable = inc + ("/psg-test.exe" if native_zig else "/psg-test")
        compiler = [str(sdk_zig), "c++"] if native_zig else host + ["g++"]
        subprocess.run(compiler + ["-std=c++17", "-O2", "-DCHIPCORE_AYUMI_ORACLE",
                                   "-I", inc, "tests/psg_test.cpp", "-o", executable],
                       cwd=ROOT, check=True)
        subprocess.run(host + [executable], cwd=ROOT, check=True)
    print("PASS: verified reference blob IDs, author notices and license texts")


if __name__ == "__main__":
    main()
