#!/usr/bin/env python3
"""Transfer ChipCore controls between an MPC .xpl and a desktop .vstpreset, offline."""
# SPDX-License-Identifier: MIT
import argparse
import base64
import binascii
from dataclasses import dataclass
import math
from pathlib import Path
import re
import struct
import sys
from xml.parsers import expat


ROOT = Path(__file__).resolve().parents[1]
UID = int.from_bytes(b"Gxbf", "big")
COMPONENT = b"5E65021B68B24C1DA79723BC9DE146E7"  # desktop/abi.hpp, canonical FUID text
LIMIT = 1024 * 1024


class Invalid(ValueError):
    pass


def require(condition, reason):
    if not condition:
        raise Invalid(reason)


def f32(n):
    return struct.unpack("<f", struct.pack("<f", n))[0]


@dataclass(frozen=True)
class Parameter:
    id: str
    low: int
    high: int
    steps: int

    def check(self, plain):
        require(math.isfinite(plain) and self.low <= plain <= self.high,
                f"{self.id}: nonfinite or out of range ({plain!r})")
        require(not self.steps or plain == int(plain), f"{self.id}: fractional switch/step")

    def mpc_plain(self, norm, fused=False):
        # ChipCore's MPC wrapper uses linear float, integer, choice and bool parameters.
        # C++ may fuse min + norm * range. At an integer half-step the choice
        # matters; accept either actual SDK result, never a generic tolerance.
        product = (self.high - self.low) * norm
        n = f32(self.low + (product if fused else f32(product)))
        if self.steps:
            return float(math.floor(n + 0.5) if n >= 0 else math.ceil(n - 0.5))
        return n

    def mpc_norm(self, plain):
        return f32(f32(plain - self.low) / (self.high - self.low))


def schema():
    """Read the actual ordered declaration. Reject unsupported C++ instead of skipping rows."""
    header = (ROOT / "core/patch.h").read_text(encoding="utf-8")
    table = re.search(r"\bParameter\s+params\[kParamCount\]\s*=\s*\{(.*?)\};", header, re.S)
    require(table, "cannot locate parameter schema in core/patch.h")
    row = re.compile(
        r'\s*\{\s*"([a-z][a-z0-9_]*)"\s*,\s*"[^"\\]*"\s*,\s*(-?\d+)\s*,\s*(-?\d+)'
        r'\s*,\s*(-?\d+)\s*,\s*(\d+)(?:\s*,\s*(\w+)(?:\s*,\s*"[^"\\]*")?)?\s*\}\s*')
    # Line comments document the table in C++; they carry no schema.
    params, pos, body = {}, 0, re.sub(r"//[^\n]*", "", table[1]).strip()
    while pos < len(body):
        match = row.match(body, pos)
        require(match, "unsupported parameter declaration in core/patch.h")
        key, low, high, default, steps, labels = match.groups()
        p = Parameter(key, int(low), int(high), int(steps))
        require(key not in params and p.low <= int(default) <= p.high and p.low < p.high
                and p.steps in (0, p.high - p.low + 1), f"unsupported schema for {key}")
        require(labels in (None, "nullptr") or (p.steps and p.low == 0),
                f"{key}: unsupported choice mapping")
        params[key] = p
        pos = match.end()
        if pos < len(body):
            require(body[pos] == ",", "unsupported parameter declaration separator")
            pos += 1
    bank = re.search(r'\bProgram\s+programs\[\]\s*=\s*\{(.*?)\};', header, re.S)
    require(bank, "cannot locate factory program list")
    programs = re.findall(r'\bpatch\s*\(\s*"[^"\\]*"', bank[1])
    require(params and programs, "empty ChipCore schema or program list")
    return params, len(programs)


@dataclass
class Xpl:
    xml: bytes
    start: int
    end: int
    chunk: bytes
    version: int
    slots: dict
    values: dict


SCREEN = ("ui_arp", "ui_vol", "ui_pitch", "ui_shape", "ui_help")      # src/ChipCore.cpp, after the 84 controls


def read_xpl(data, params):
    require(0 < len(data) <= LIMIT and b"\0" not in data, "expected bounded UTF-8 XPL")
    parser = expat.ParserCreate("UTF-8")
    depth, seen, text = [], {}, []
    def declaration(_, encoding, __):
        require(not encoding or encoding.lower() in ("utf-8", "utf8"), "XPL must use UTF-8")
    def no_doctype(*_):
        raise Invalid("XPL must not contain a DTD")
    def start(name, attrs):
        if not depth:
            require(name == "pluginstate", "not a pluginstate XPL")
        elif len(depth) == 1:
            require(name in ("version", "PLUGIN", "preset", "state64") and name not in seen,
                    f"unexpected or duplicate XPL element {name}")
            seen[name] = attrs
            if name == "state64":
                require(not attrs, "unsupported state64 attributes")
                text.append(data.index(b">", parser.CurrentByteIndex) + 1)
        else:
            raise Invalid(f"unexpected nested XPL element {name}")
        depth.append(name)
    def end(name):
        if name == "state64":
            text.append(parser.CurrentByteIndex)
        depth.pop()
    parser.XmlDeclHandler, parser.StartDoctypeDeclHandler = declaration, no_doctype
    parser.StartElementHandler, parser.EndElementHandler = start, end
    try:
        parser.Parse(data, True)
    except expat.ExpatError as e:
        raise Invalid(f"invalid XPL XML: {e}") from e
    require(set(seen) == {"version", "PLUGIN", "preset", "state64"}
            and seen["version"].get("file") == "1", "missing XPL fields or unsupported file version")
    meta = seen["PLUGIN"]
    expected = {"name": "ChipCore", "manufacturer": "GreasyCratez", "format": "VST", "uid": str(UID)}
    require(all(meta.get(k) == v for k, v in expected.items()), "XPL plugin identity/UID mismatch")
    require(all(meta.get(k, v) == v for k, v in (("isInstrument", "1"), ("numInputs", "0"),
                                                 ("numOutputs", "2"))), "wrong XPL plugin configuration")
    path = meta.get("file", "")
    require(path.startswith("/") and path.endswith(("/VST/chipcore-arm32.so", "/VST/chipcore-arm64.so")),
            "expected the target MPC's absolute ChipCore ARM binary path")
    begin, finish = text
    encoded = b"".join(data[begin:finish].split())
    try:
        chunk = base64.b64decode(encoded, validate=True)
    except binascii.Error as e:
        raise Invalid("invalid state64 base64") from e
    require(base64.b64encode(chunk) == encoded, "noncanonical state64 base64")
    require(len(chunk) >= 16 and chunk[:4] == b"MPCP", "invalid MPCP header")
    version, count = struct.unpack_from("<II", chunk, 4)
    require(version in (1, 2) and count in (len(params), len(params)+len(SCREEN)),
            "unsupported MPCP version or parameter count")
    slots, values, pos = {}, {}, 12
    for _ in range(count):
        require(pos < len(chunk), "truncated MPCP record")
        n = chunk[pos]
        pos += 1
        require(n and pos+n+4*version <= len(chunk), "invalid MPCP ID/value length")
        key = chunk[pos:pos+n].decode("ascii")
        pos += n
        if key in SCREEN and count > len(params):       # 0.5.0's step lights and help line: pictures, not the patch
            pos += 4*version
            continue
        require(key in params and key not in slots, f"unknown or duplicate MPCP ID {key!r}")
        p, slots[key] = params[key], pos
        plain, = struct.unpack_from("<f", chunk, pos)
        p.check(plain)
        norm = struct.unpack_from("<f", chunk, pos+4)[0] if version == 2 else p.mpc_norm(plain)
        require(0 <= norm <= 1 and plain in (p.mpc_plain(norm), p.mpc_plain(norm, fused=True)),
                f"{key}: inconsistent MPCP mapping")
        values[key] = plain
        pos += 4*version
    require(chunk[pos:] == b"\0\0\0\0", "extra, missing or trailing MPCP state; cannot transfer")
    return Xpl(data, begin, finish, chunk, version, slots, values)


@dataclass
class VstPreset:
    file: bytes
    values_offset: int
    values: dict


def read_vst(data, params, programs):
    require(48 <= len(data) <= LIMIT and data[:8] == b"VST3\x01\0\0\0", "invalid VST3 preset header/version")
    require(data[8:40].upper() == COMPONENT, "wrong VST3 component class ID")
    toc, = struct.unpack_from("<q", data, 40)
    require(48 <= toc <= len(data)-8 and data[toc:toc+4] == b"List", "invalid VST3 chunk list offset/tag")
    count, = struct.unpack_from("<i", data, toc+4)
    require(1 <= count <= 3 and toc+8+20*count == len(data), "invalid or unsupported VST3 chunk list")
    entries = {}
    for i in range(count):
        tag, offset, size = struct.unpack_from("<4sqq", data, toc+8+20*i)
        require(tag in (b"Comp", b"Cont", b"Info") and tag not in entries, "unknown or duplicate VST3 chunk")
        require(48 <= offset <= toc and 0 <= size <= toc-offset, "VST3 chunk outside data area")
        require(tag != b"Cont" or size == 0, "unknown nonempty VST3 controller state")
        entries[tag] = (offset, offset+size)
    end = 48
    for lo, hi in sorted((a,b) for a,b in entries.values() if a != b):
        require(lo >= end, "overlapping VST3 chunks")
        end = hi
    require(b"Comp" in entries, "missing VST3 component state")
    lo, hi = entries[b"Comp"]
    require(hi-lo == 12+4*len(params) and data[lo:lo+4] == b"CCP1", "wrong ChipCore component state size/magic")
    n, program = struct.unpack_from("<II", data, lo+4)
    require(n == len(params) and program < programs, "wrong CCP1 parameter count or factory program")
    values = {}
    for i, p in enumerate(params.values()):
        v, = struct.unpack_from("<f", data, lo+12+4*i)
        p.check(v)
        values[p.id] = v
    return VstPreset(data, lo+12, values)


def transfer(source, template, params, programs, allow_rounding=False):
    """Only plain musical controls travel. Every other byte belongs to the destination."""
    notes = []
    if isinstance(template, VstPreset) and isinstance(source, Xpl):
        result = bytearray(template.file)
        for i, key in enumerate(params):
            struct.pack_into("<f", result, template.values_offset+4*i, source.values[key])
        result = bytes(result)
        require(read_vst(result, params, programs).values == source.values, "VST3 output verification failed")
    elif isinstance(template, Xpl) and isinstance(source, VstPreset):
        chunk, expected = bytearray(template.chunk), {}
        for key, p in params.items():
            plain = source.values[key]
            norm = p.mpc_norm(plain)
            actual = p.mpc_plain(norm)
            if actual != plain:
                require(allow_rounding and not p.steps,
                        f"{key}: {plain!r} becomes {actual!r} in MPC float32 normalization; "
                        "use --allow-rounding to accept")
                notes.append(f"{key}: {plain!r} -> {actual!r}")
            pos = template.slots[key]
            struct.pack_into("<f", chunk, pos, actual)
            if template.version == 2:
                struct.pack_into("<f", chunk, pos+4, norm)
            expected[key] = actual
        result = template.xml[:template.start] + base64.b64encode(chunk) + template.xml[template.end:]
        require(read_xpl(result, params).values == expected, "XPL output verification failed")
    else:
        raise Invalid("source and destination must be different native preset formats")
    return result, notes


def read_preset(path, params, programs):
    with path.open("rb") as f:
        data = f.read(LIMIT+1)
    if path.suffix.lower() == ".xpl":
        return read_xpl(data, params)
    if path.suffix.lower() == ".vstpreset":
        return read_vst(data, params, programs)
    raise Invalid("expected a .xpl or .vstpreset file")


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("source", type=Path, help="edited preset from the source host")
    cli.add_argument("--template", required=True, type=Path, help="preset saved on the destination host")
    cli.add_argument("--out", required=True, type=Path, help="new file, same suffix as the template")
    cli.add_argument("--allow-rounding", action="store_true", help="accept and report MPC float32 rounding")
    args = cli.parse_args(argv)
    try:
        require(args.out.suffix.lower() == args.template.suffix.lower(), "output must have the template's suffix")
        params, programs = schema()
        source = read_preset(args.source, params, programs)
        target = read_preset(args.template, params, programs)
        data, notes = transfer(source, target, params, programs, args.allow_rounding)
        f = args.out.open("xb")  # no overwrite, even when a path aliases a source file
        try:
            with f:
                f.write(data)
        except OSError:
            args.out.unlink()
            raise
    except (ValueError, OSError) as e:
        cli.exit(1, f"patch exchange: {e}\n")
    for note in notes:
        print("Rounded", note, file=sys.stderr)
    print(f"Transferred {len(params)} controls to {args.out}; destination metadata retained.")


if __name__ == "__main__":
    main()
