#!/usr/bin/env python3
"""Prepare the built MPC folder with its notices, then run Akai's SDK packager."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

PROJECT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("MPC_SDK") or PROJECT.parents[1]).resolve()
FOLDER = "GreasyCratez - VST - ChipCore"
BUILT = PROJECT / "build" / FOLDER
BINARIES = {"file32": "VST/chipcore-arm32.so", "file64": "VST/chipcore-arm64.so"}
LEGAL_NAME = re.compile(r"(?:.*[-_. ])?(?:licen[cs]es?|copying|copyrights?|ofl|notices?|authors|unlicense|patents)(?:[-_. ].*)?", re.I)


def fail(message):
    raise SystemExit(message)


def required(path):
    if not path.is_file() or not path.stat().st_size:
        fail(f"Missing or empty file: {path}")
    return path


def checked_build():
    pj = json.loads(required(PROJECT / "plugin.json").read_text(encoding="utf-8"))
    identity = dict(name="ChipCore", manufacturer="GreasyCratez", kind="instrument", uid="Gxbf",
                    format="vst2", license="MIT", **BINARIES)
    if any(pj.get(k) != v for k, v in identity.items()) or not re.fullmatch(r"\d+\.\d+\.\d+", pj.get("version", "")):
        fail("Unexpected ChipCore identity, version or binary paths in plugin.json.")
    if not BUILT.is_dir():
        fail("No assembled ChipCore folder; run python tools/build_all.py first.")
    if json.loads(required(BUILT / "plugin.json").read_text(encoding="utf-8")) != pj:
        fail("Built plugin.json differs from the project manifest; rebuild before packaging.")
    for key, (bits, machine) in {"file32": (1, 40), "file64": (2, 183)}.items():
        lib = required(BUILT / pj[key])
        with lib.open("rb") as f:
            header = f.read(20)
        if (header[:6] != b"\x7fELF" + bytes([bits, 1]) or
                header[16:20] != b"\x03\0" + machine.to_bytes(2, "little")):
            fail(f"{lib} is not a little-endian ARM ELF shared library of the expected architecture.")
    for rel in ("version.xml", "Plugin Skins/TUI.json", "Plugin Skins/Q-Links.json"):
        required(BUILT / rel)
    return pj


def notice_sources():
    """Map installed paths to originals. Keep vendor subpaths: two LICENSEs must never collide."""
    overview = PROJECT / "THIRD_PARTY_NOTICES.md"
    if not overview.exists():
        overview = PROJECT / "docs" / overview.name
    result = {"LICENSE": required(PROJECT / "LICENSE"), "THIRD_PARTY_NOTICES.md": required(overview),
              "Licenses/mpc-sdk/LICENSE": required(SDK / "LICENSE")}
    for root, dest in ((PROJECT / "tools/fonts", "fonts"), (PROJECT / "third_party", "third_party")):
        files = sorted(p for p in root.rglob("*") if p.is_file() and not any(
            part.startswith(".") for part in p.relative_to(root).parts))
        found = [p for p in files if LEGAL_NAME.fullmatch(p.name)
                 or any(part.lower() == "licenses" for part in p.relative_to(root).parts[:-1])]
        if dest == "fonts" and not any(b"SIL OPEN FONT LICENSE" in p.read_bytes().upper() for p in found):
            fail(f"No SIL Open Font License text found under {root}.")
        if dest == "third_party" and files and not found:
            fail(f"No redistribution notice found for vendored files under {root}.")
        for path in found:
            result[f"Licenses/{dest}/{path.relative_to(root).as_posix()}"] = required(path)
    return result


def stage_notices(sources, folder=BUILT):
    for rel, src in sources.items():
        dst = folder / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
    # This subtree is generated. Don't ship the license of a removed dependency after an incremental build.
    for path in (folder / "Licenses").rglob("*"):
        if path.is_file() and path.relative_to(folder).as_posix() not in sources:
            path.unlink()


def verify_zip(path, prefix, sources, binaries, sdk_instructions=False):
    """Verify final bytes (and architecture layout), not just the input directory."""
    with zipfile.ZipFile(path) as z:
        names = set(z.namelist())
        if len(names) != len(z.infolist()) or z.testzip() is not None:
            fail(f"Duplicate names or bad CRC in {path.name}.")
        for rel, src in sources.items():
            member = prefix + rel
            if member not in names or z.read(member) != src.read_bytes():
                fail(f"{path.name}: missing or changed notice {member}.")
        manifest = json.loads(z.read(prefix + "plugin.json"))
        for key, rel in BINARIES.items():
            if (key in binaries and manifest.get(key) != rel) or (key in manifest) != (key in binaries):
                fail(f"{path.name}: unexpected {key} in packaged manifest.")
            if (prefix + rel in names) != (key in binaries):
                fail(f"{path.name}: wrong library layout for {rel}.")
        if sdk_instructions and not {"README.md", "INSTALL.txt"} <= names:
            fail(f"{path.name}: missing SDK install instructions or project README.")


def main():
    manifest = checked_build()
    required(PROJECT / "README.md")
    tool = required(SDK / "tools/package.py")
    sources = notice_sources()
    stage_notices(sources)
    dist = PROJECT / "dist"
    dist.mkdir(exist_ok=True)
    name = f"chipcore-{manifest['version']}-mpc.zip"
    with tempfile.TemporaryDirectory(dir=dist) as work:
        subprocess.run([sys.executable, str(tool), str(PROJECT), "--out", work], check=True)
        archive = Path(work) / name
        verify_zip(archive, FOLDER + "/", sources, BINARIES, sdk_instructions=True)
        os.replace(archive, dist / name)
    print(f"Verified both ARM libraries and {len(sources)} notices: {dist / name}")


if __name__ == "__main__":
    main()
