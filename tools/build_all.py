#!/usr/bin/env python3
"""Reproduce the MPC release candidate from source. No upload or device access."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get("MPC_SDK", ROOT.parent.parent)).resolve()
OUT = ROOT / "build"
EXE = ".exe" if os.name == "nt" else ""
EXT = ".dll" if os.name == "nt" else ".dylib" if sys.platform == "darwin" else ".so"
ENV = {**os.environ, "PYTHONIOENCODING": "utf-8", "MPC_SDK": str(SDK)}


def run(args, log=None):
    """Keep the original output/exit status. Validation logs are evidence, not fixtures."""
    args = list(map(str, args))
    print("+", subprocess.list2cmdline(args), flush=True)
    if not log:
        subprocess.run(args, cwd=ROOT, env=ENV, check=True)
        return ""
    r = subprocess.run(args, cwd=ROOT, env=ENV, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, encoding="utf-8", errors="replace")
    (OUT / log).write_text(r.stdout, encoding="utf-8")
    print(r.stdout, flush=True)
    r.check_returncode()
    return r.stdout


def compiler():
    sys.path.insert(0, str(SDK / "tools"))
    import build as sdkbuild
    return sdkbuild.find_zig() + ["c++"] + sdkbuild.native_target_flags_for_zig()


def tests():
    cxx = compiler()
    for name in ("console_test", "psg_test", "instrument_test", "macro_test", "realtime_test"):
        binary = OUT / (name + EXE)
        run(cxx + ["-std=c++17", "-O2", "-Wall", "-Wextra", "-I.", "-Icore",
                   ROOT / "tests" / (name + ".cpp"), "-o", binary])
        run([binary], name + ".log")
    run([sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py", "-v"])


def chip_controls():
    """CHIP page register text from core/chip_controls.h, for the skin generator."""
    binary = OUT / ("dump_controls" + EXE)
    run(compiler() + ["-std=c++17", "-O1", "-I.", "-Icore", ROOT / "tools/dump_controls.cpp", "-o", binary])
    run([binary, OUT / "chip_controls.json"])


def catalog_screenshot(preview, dest, size=(1280, 640)):
    """Centre the 1280 x 628 tab render on a 1280 x 640 canvas.
    The top and bottom bands repeat the page's own edge rows, so no new colour is added."""
    from PIL import Image
    page = Image.open(preview).convert("RGB")
    canvas = Image.new("RGB", size)
    top = (size[1] - page.height) // 2
    bottom = size[1] - page.height - top
    canvas.paste(page, ((size[0] - page.width) // 2, top))
    if top:
        canvas.paste(page.crop((0, 0, page.width, 1)).resize((page.width, top)), (0, 0))
    if bottom:
        canvas.paste(page.crop((0, page.height - 1, page.width, page.height)).resize((page.width, bottom)),
                     (0, top + page.height))
    canvas.save(dest, optimize=True)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("action", choices=["all", "test"], nargs="?", default="all")
    args = cli.parse_args()
    OUT.mkdir(exist_ok=True)
    build = [sys.executable, SDK / "tools/build.py", ROOT]
    run(build + ["--target", "native"], "native.log")   # the Python tests load this binary
    tests()
    if args.action == "test":
        return
    chip_controls()
    run([sys.executable, ROOT / "tools/make_skin.py"])
    screenshot = ROOT / "docs/screenshots/chipcore.png"
    screenshot.parent.mkdir(parents=True, exist_ok=True)
    catalog_screenshot(ROOT / "docs/skin-preview/ChipCore - MAIN.png", screenshot)
    report = run(build, "validate.log")
    # The SDK 1.2 validator's "controls smaller than 48 x 48 px" warning is accepted: the console skin's small touch
    # buttons (BENT pins, tracker cells) are by design and were device-tested; any other warning still stops the build.
    other = [l for l in re.findall(r"^WARN.*$", report, re.M) if "controls smaller than 48 x 48" not in l]
    if "0 errors" not in report or other:
        sys.exit("Missing clean SDK validation; not packaging.")
    sim = SDK / ".sdk-tools" / ("host_sim" + EXE)
    lib = OUT / "native" / ("chipcore" + EXT)
    parity = OUT / ("mpc_parity" + EXE)
    run(compiler() + ["-std=c++17", "-O2", "-I" + str(SDK / "framework"),
                      "tests/mpc_parity.cpp", "-o", parity] + (["-ldl"] if sys.platform.startswith("linux") else []))
    run([parity, lib], "mpc_parity.log")
    report = run([sim, lib, "test", "--playing", "--notes", "52,59,64", "--wav", OUT / "test.wav"],
                 "host_sim.log")
    if not re.search(r"Result: PASS\s+\(\d+ passed, 0 warnings, 0 failures\)", report):
        sys.exit("Inspect host_sim.log; not packaging.")
    run([sys.executable, ROOT / "tools/pack.py"])


if __name__ == "__main__":
    main()
