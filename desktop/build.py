"""Build a native ChipCore VST3 bundle and run its binary host smoke test."""
import argparse
import json
import os
import platform
import plistlib
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import zipfile
from dependency import ROOT, acquire

PROJECT = ROOT.parent
SDK_ZIG = PROJECT.parents[1] / ".sdk-tools/zigenv/Lib/site-packages/ziglang/zig.exe"
VERSION = json.loads((PROJECT/"plugin.json").read_text())["version"]


def run(cmd):
    print("+", subprocess.list2cmdline([str(x) for x in cmd]), flush=True)
    subprocess.run(cmd, check=True)


def zig():
    z = os.environ.get("ZIG") or shutil.which("zig") or (SDK_ZIG if SDK_ZIG.exists() else None)
    if not z:
        raise SystemExit("Set ZIG to the Zig compiler executable, or put zig on PATH.")
    return [z, "c++"]


def universal(slices, out):
    # Standard big-endian universal Mach-O; preserve thin binaries (including
    # any per-slice ad-hoc signatures) verbatim, aligned to 16 KiB.
    code = [p.read_bytes() for p in slices]
    sizes = [len(c) for c in code]
    offsets = [16384, ((16384 + sizes[0] + 16383) // 16384) * 16384]
    with out.open("wb") as f:
        f.write(struct.pack(">II", 0xcafebabe, 2))
        for data, sz, off in zip(code, sizes, offsets):
            magic, cpu, subtype = struct.unpack_from("<III", data)
            assert magic == 0xfeedfacf
            f.write(struct.pack(">IIIII", cpu, subtype, off, sz, 14))
        for data, off in zip(code, offsets):
            f.seek(off)
            f.write(data)


def verify_macos(binary):
    data = binary.read_bytes()
    if struct.unpack_from(">II", data) != (0xcafebabe, 2):
        raise ValueError("Expected two universal Mach-O slices")
    for i, cpu_expected in enumerate((0x1000007, 0x100000c)):
        cpu, _, off, size, align = struct.unpack_from(">IIIII", data, 8+i*20)
        thin = data[off:off+size]
        magic, arch, _, kind, ncmds = struct.unpack_from("<5I", thin)
        if (cpu != cpu_expected or arch != cpu or magic != 0xfeedfacf or
                kind not in (6, 8) or len(thin)!=size or off%(1<<align)):
            raise ValueError("Invalid Mach-O bundle architecture or layout")
        pos = 32
        exports = set()
        for _ in range(ncmds):
            cmd, n = struct.unpack_from("<II", thin, pos)
            if cmd == 2:  # LC_SYMTAB, real externally defined section symbols only
                sym, count, strings, _ = struct.unpack_from("<4I", thin, pos+8)
                for j in range(count):
                    idx, flags, sect = struct.unpack_from("<IBB", thin, sym+16*j)
                    if flags & 1 and (flags & 14)==14 and sect:
                        k = strings+idx
                        exports.add(thin[k:thin.index(b"\0",k)])
            elif cmd in (0xc, 0x80000018, 0x8000001f):
                name = struct.unpack_from("<I", thin, pos+8)[0]
                lib = thin[pos+name:pos+n].split(b"\0",1)[0]
                if not lib.startswith((b"/usr/lib/", b"/System/Library/")):
                    raise ValueError(f"Unexpected runtime library: {lib!r}")
            pos += n
        if not {b"_GetPluginFactory", b"_bundleEntry", b"_bundleExit"}.issubset(exports):
            raise ValueError("Missing Mac VST3 module entry point")
    print("Verified Mach-O x86_64 + arm64 slices, VST3 exports and system-only dependencies.", flush=True)


def include_notices(contents):
    resources = contents / "Resources"
    resources.mkdir(exist_ok=True)
    shutil.copyfile(PROJECT/"LICENSE", resources/"ChipCore-LICENSE.txt")
    shutil.copyfile(ROOT/"THIRD-PARTY.txt", resources/"Travesty-LICENSE.txt")
    shutil.copyfile(PROJECT/"third_party/console/fogleman-nes-LICENSE.txt", resources/"Console-LICENSE.txt")
    shutil.copyfile(PROJECT/"third_party/psg/NOTICES.txt", resources/"PSG-NOTICES.txt")


def archive_bundle(binary, target):
    bundle = binary.parents[2]
    archive = bundle.parent / f"ChipCore-{VERSION}-{target}-vst3.zip"
    # Explicit Unix mode is important for bundles packaged/cross-built on NTFS.
    with zipfile.ZipFile(archive.with_suffix(".tmp"),"w") as z:
        for p in sorted(bundle.rglob("*")):
            if p.is_file():
                entry = zipfile.ZipInfo(p.relative_to(bundle.parent).as_posix())
                entry.create_system = 3
                entry.external_attr = (0o100755 if p==binary else 0o100644) << 16
                z.writestr(entry,p.read_bytes(),compress_type=zipfile.ZIP_DEFLATED)
    archive.with_suffix(".tmp").replace(archive)
    print("Transfer ZIP:",archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    cross = parser.add_mutually_exclusive_group()
    cross.add_argument("--mac-cross", action="store_true", help="Build a universal macOS bundle with Zig.")
    cross.add_argument("--linux-cross", action="store_true", help="Build a Linux x86_64 bundle/host targeting glibc 2.31 with Zig.")
    parser.add_argument("--build-only", action="store_true", help="Do not compile/run the native smoke host.")
    args = parser.parse_args()
    native = {"Windows": "windows", "Darwin": "macos", "Linux": "linux"}[platform.system()]
    target = "macos" if args.mac_cross else "linux" if args.linux_cross else native
    arch = platform.machine().lower()
    if target != "macos" and arch not in ("amd64", "x86_64"):
        raise SystemExit("These Windows/Linux desktop targets are x86_64.")
    dep = acquire() / "distrho/src"
    build = ROOT / "build" / ("linux-cross" if args.linux_cross else target)
    contents = build / "ChipCore.vst3/Contents"
    folder, filename = {"macos": ("MacOS", "ChipCore"), "windows": ("x86_64-win", "ChipCore.vst3"),
                        "linux": ("x86_64-linux", "ChipCore.so")}[target]
    binary = contents / folder / filename
    binary.parent.mkdir(parents=True, exist_ok=True)
    cc = zig() if args.mac_cross or args.linux_cross else (
        shlex.split(os.environ["CXX"]) if os.environ.get("CXX") else
        zig() if target=="windows" else ["c++"])
    flags = ["-std=c++17", "-O2", "-fvisibility=hidden", "-fvisibility-inlines-hidden",
             "-I", dep, f'-DCHIPCORE_VERSION="{VERSION}"']
    if args.linux_cross:
        flags += ["-target", "x86_64-linux-gnu.2.31"]
    if target == "windows":
        flags += ["-DNOMINMAX", "-static"]
    else:
        flags += ["-fPIC"]
    if target == "macos":
        slices = []
        for cpu, triple in (("x86_64","x86_64"), ("arm64","aarch64")):
            thin = build / f"ChipCore-{cpu}"
            os_flags = ["-target", triple+"-macos.11.0", "-shared"] if args.mac_cross else [
                "-arch", cpu, "-mmacosx-version-min=11.0", "-dynamiclib"]
            run([*cc, *flags, *os_flags, ROOT/"plugin.cpp", "-o", thin])
            slices.append(thin)
        universal(slices,binary)
        verify_macos(binary)
        with (contents/"Info.plist").open("wb") as fp:
            plistlib.dump({"CFBundleExecutable": "ChipCore", "CFBundleIdentifier": "com.greasycratez.chipcore",
                           "CFBundlePackageType": "BNDL", "CFBundleName": "ChipCore",
                           "CFBundleVersion": VERSION, "CFBundleShortVersionString": VERSION,
                           "CFBundleInfoDictionaryVersion": "6.0", "LSMinimumSystemVersion": "11.0"}, fp)
        (contents/"PkgInfo").write_bytes(b"BNDL????")
        binary.chmod(0o755)
    else:
        # Keep import libraries and PDBs beside the build, away from the bundle.
        linked = build / ("ChipCore.dll" if target=="windows" else "ChipCore.so")
        run([*cc, *flags, "-shared", ROOT/"plugin.cpp", "-o", linked])
        shutil.copy2(linked, binary)
    include_notices(contents)
    if target=="macos" and native=="macos":
        run(["codesign", "--force", "--sign", "-", contents.parent])
        run(["codesign", "--verify", "--strict", contents.parent])
    print("Bundle:", contents.parent, flush=True)
    if (native==target or args.linux_cross) and not args.build_only:
        host = build/("host-smoke.exe" if target=="windows" else "host-smoke")
        run([*cc, *flags, ROOT/"host-smoke.cpp", "-o", host, *(["-ldl"] if target=="linux" else [])])
        if native==target:
            run([host,binary])
    if native!=target:
        print(f"Cross-built only: run the smoke test on {target}.")
    archive_bundle(binary,target)


if __name__ == "__main__":
    main()
