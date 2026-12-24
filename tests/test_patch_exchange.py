"""Fixture-free preset tests. Binary integration tests run when the built plugins exist."""
# SPDX-License-Identifier: MIT
import base64
import contextlib
import ctypes as C
import io
import math
import os
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import patch_exchange as x

PARAMS, PROGRAMS = x.schema()


def mpc_chunk(version=2):
    # Reverse the order deliberately: MPC state matches stable IDs, not indexes.
    b = bytearray(struct.pack("<4sII", b"MPCP", version, len(PARAMS)))
    for k, p in reversed(PARAMS.items()):
        key = k.encode()
        b.extend(bytes([len(key)])+key+struct.pack("<f", p.high))
        if version == 2:
            b.extend(struct.pack("<f", 1.))
    return bytes(b)+b"\0"*4


def envelope(chunk):
    # SDK-documented envelope, not a purported hardware capture.
    return (b'<?xml version="1.0" encoding="UTF-8"?>\r\n<pluginstate>\n'
            b'<!-- <state64>ignore me</state64> --><version date="today" file="1"/>\n'
            b'<PLUGIN format="VST" uid="1199071846" name="ChipCore" manufacturer="GreasyCratez" '
            b'file="/media/My Drive/VST2 Plugins/GreasyCratez - VST - ChipCore/VST/chipcore-arm64.so" '
            b'numInputs="0" numOutputs="2" isInstrument="1"/>\n'
            b'<preset>Owner &amp; Friend</preset><state64>\n' + base64.b64encode(chunk) +
            b'\n</state64>\n</pluginstate>')


def vst_file(values=None):
    values = values or [p.low for p in PARAMS.values()]
    # Standard structure, with nonzero program and inert metadata; not a host capture.
    comp = struct.pack("<4sII", b"CCP1", len(values), 1)+struct.pack("<"+"f"*len(values), *values)
    info = b'<MetaInfo><Owner>Keep me</Owner></MetaInfo>'
    end = 48+len(info)+len(comp)
    return (struct.pack("<4sI32sq", b"VST3", 1, x.COMPONENT, end)+info+comp+b"List"+
            struct.pack("<i4sqq4sqq4sqq", 3, b"Comp", 48+len(info), len(comp),
                        b"Info", 48, len(info), b"Cont", end, 0))


def mpc(data):
    return x.read_xpl(data, PARAMS)


def desktop(data):
    return x.read_vst(data, PARAMS, PROGRAMS)


def convert(src, template, rounding=False):
    return x.transfer(src, template, PARAMS, PROGRAMS, rounding)


def changed(data, offset, fmt, *values):
    b = bytearray(data)
    struct.pack_into(fmt, b, offset, *values)
    return bytes(b)


class ExchangeTests(unittest.TestCase):
    def test_roundtrip_preserves_controls_template_paths_and_metadata(self):
        source = desktop(vst_file())
        for version in (1, 2):
            with self.subTest(version=version):
                template = mpc(envelope(mpc_chunk(version)))
                data, notes = convert(source, template)
                self.assertFalse(notes)
                self.assertTrue(data.startswith(template.xml[:template.start]))
                self.assertTrue(data.endswith(template.xml[template.end:]))
                imported = mpc(data)
                self.assertEqual(imported.version, version)
                self.assertEqual(imported.values, source.values)
                # Import the other direction into a *different* preset.
                other = desktop(vst_file([p.high for p in PARAMS.values()]))
                data, notes = convert(imported, other)
                self.assertFalse(notes)
                self.assertEqual(data, source.file)

    def test_xpl_identity_structure_and_encoding(self):
        xml = envelope(mpc_chunk())
        for old, new in [
                (b'1199071846', b'1199071847'), (b'name="ChipCore"', b'name="Another"'),
                (b'GreasyCratez"', b'Other"'), (b'format="VST"', b'format="VST3"'),
                (b'/media/', b'../'), (b'chipcore-arm64.so', b'x.so'),
                (b'<pluginstate>', b'<!DOCTYPE pluginstate><pluginstate>'),
                (b'</pluginstate>', b'<state64>AAAA</state64></pluginstate>'),
                (b'file="1"', b'file="2"'), (b'UTF-8', b'UTF-16'),
                (b'<state64>\n', b'<state64>\n!!!'),
                (b'numInputs="0"', b'numInputs="2"')]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                mpc(xml.replace(old, new))
        with self.assertRaises(ValueError):
            mpc(xml+b' ' * x.LIMIT)

    def test_mpcp_rejects_bad_versions_records_suffixes_and_values(self):
        b = mpc_chunk()
        slots = mpc(envelope(b)).slots
        bad = [b"", b[:-1], b+b"\0", b[:-4]+struct.pack("<I", 1)+b"x",
               changed(b, 4, "<I", 0), changed(b, 4, "<I", 3), changed(b, 8, "<I", 0),
               changed(b, 12, "<B", 255), b.replace(b"\x04chip", b"\x04lane", 1),
               b.replace(b"\x04chip", b"\x04nope", 1), changed(b, slots["b_on"], "<f", .5),
               changed(b, slots["vol"], "<f", math.nan), changed(b, slots["s1"], "<f", 55),
               changed(b, slots["vol"]+4, "<f", math.inf), changed(b, slots["vol"]+4, "<f", .2)]
        for i, data in enumerate(bad):
            with self.subTest(i=i), self.assertRaises(ValueError):
                mpc(envelope(data))

    def test_vst_rejects_identity_offset_alias_size_and_payload_errors(self):
        b = vst_file()
        toc, = struct.unpack_from("<q", b, 40)
        base = desktop(b).values_offset
        bad = [b[:30], b+b"x", b[:-1], b.replace(x.COMPONENT, x.COMPONENT[:-1]+b"8"),
               changed(b, 4, "<I", 2), changed(b, 40, "<q", -10), changed(b, 40, "<q", len(b)),
               changed(b, toc+4, "<i", 60000), changed(b, toc+12, "<q", 47),
               changed(b, toc+20, "<q", -1), changed(b, toc+20, "<q", len(b)),
               changed(b, toc+20, "<q", 20), changed(b, toc+32, "<q", 60),
               changed(b, toc+52, "<qq", 48, 1),
               b.replace(b"Info", b"Comp"), b.replace(b"Cont", b"Prog"),
               changed(b, base-12, "<4s", b"CCP2"), changed(b, base-8, "<I", 4),
               changed(b, base-4, "<I", PROGRAMS), changed(b, base, "<f", math.nan),
               changed(b, base+4, "<f", 1.25), changed(b, base, "<f", 101.)]
        for i, data in enumerate(bad):
            with self.subTest(i=i), self.assertRaises(ValueError):
                desktop(data)

    def test_mpc_rounding_is_never_silent(self):
        b = vst_file()
        pos = desktop(b).values_offset
        # Choose a genuine float32 that the MPC's normalized-percent grid cannot express.
        p = PARAMS["vol"]
        value = next(x.f32(i / 10000) for i in range(1,1000)
                     if x.f32(i / 10000) != p.mpc_plain(p.mpc_norm(x.f32(i / 10000))))
        source = desktop(changed(b, pos, "<f", value))
        for version in (1, 2):
            target = mpc(envelope(mpc_chunk(version)))
            with self.assertRaisesRegex(ValueError, "allow-rounding"):
                convert(source, target)
            data, notes = convert(source, target, True)
            self.assertEqual(len(notes), 1)
            self.assertIn("vol:", notes[0])
            self.assertEqual(mpc(data).values["vol"], p.mpc_plain(p.mpc_norm(value)))

    def test_integer_half_step_depends_on_sdk_fused_arithmetic(self):
        state = mpc(envelope(mpc_chunk()))
        # Observed in a real native SDK chunk. ARM may instead round the multiply first.
        n = 0.4895833432674408
        for plain in (-0., -1.):
            b = changed(state.chunk, state.slots["s4"], "<ff", plain, n)
            self.assertEqual(mpc(envelope(b)).values["s4"], plain)
        with self.assertRaises(ValueError):
            mpc(envelope(changed(state.chunk, state.slots["s4"], "<ff", -2., n)))

    def test_cli_writes_new_files_only(self):
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()), \
                contextlib.redirect_stderr(io.StringIO()):
            src, target, out = [Path(d)/n for n in ("My.xpl", "Here.vstpreset", "New.vstpreset")]
            src.write_bytes(envelope(mpc_chunk()))
            target.write_bytes(vst_file())
            args = [str(src), "--template", str(target), "--out"]
            x.main(args+[str(out)])
            for name in [out, src, target, Path(d)/"wrong.json"]:
                with self.assertRaises(SystemExit):
                    x.main(args+[str(name)])
            self.assertEqual(target.read_bytes(), vst_file())
            self.assertEqual(desktop(out.read_bytes()).values, mpc(src.read_bytes()).values)
            src.write_bytes(b"corrupt")
            other = Path(d)/"failed.vstpreset"
            with self.assertRaises(SystemExit):
                x.main(args+[str(other)])
            self.assertFalse(other.exists())


# Minimal read/write access to the MPC SDK's C ABI. Shipping the converter does
# not require ctypes, the host, a compiler or either binary; only these tests do.
class Effect(C.Structure):
    pass


EP = C.POINTER(Effect)
Dispatch = C.CFUNCTYPE(C.c_ssize_t, EP, C.c_int32, C.c_int32, C.c_ssize_t,
                       C.c_void_p, C.c_float)
SetParam = C.CFUNCTYPE(None, EP, C.c_int32, C.c_float)
Effect._fields_ = [("magic", C.c_int32), ("dispatch", Dispatch), ("process", C.c_void_p),
                   ("set", SetParam), ("get", C.c_void_p), ("programs", C.c_int32),
                   ("params", C.c_int32), ("inputs", C.c_int32), ("outputs", C.c_int32),
                   ("flags", C.c_int32), ("reserved", C.c_ssize_t*2), ("delay", C.c_int32),
                   ("quality", C.c_int32*2), ("ratio", C.c_float), ("object", C.c_void_p),
                   ("user", C.c_void_p), ("uid", C.c_int32)]


@contextlib.contextmanager
def mpc_binary():
    ext = "dll" if os.name == "nt" else "dylib" if sys.platform == "darwin" else "so"
    lib = Path(os.environ.get("CHIPCORE_MPC_NATIVE", ROOT/f"build/native/chipcore.{ext}"))
    if not lib.is_file() and "CHIPCORE_MPC_NATIVE" not in os.environ:
        raise unittest.SkipTest("build ChipCore native MPC wrapper or set CHIPCORE_MPC_NATIVE")
    module = C.CDLL(str(lib.resolve()))
    entry = module.VSTPluginMain
    entry.restype, entry.argtypes = EP, [C.c_void_p]
    effect = entry(None)  # Framework explicitly permits a null host for offline use.
    assert effect and effect.contents.magic == 0x56737450 and effect.contents.params == len(PARAMS)+len(x.SCREEN)
    assert effect.contents.uid == x.UID and effect.contents.programs == PROGRAMS
    def dispatch(code, value=0, ptr=None):
        return effect.contents.dispatch(effect, code, 0, value, ptr, 0.)
    def get_chunk():
        addr = C.c_void_p()
        size = dispatch(23, ptr=C.byref(addr))
        assert 0 < size < x.LIMIT
        return C.string_at(addr, size)
    def set_chunk(b):
        assert dispatch(24, len(b), C.create_string_buffer(b)) == 1
    dispatch(0)
    try:
        yield lambda i,n: effect.contents.set(effect,i,n), get_chunk, set_chunk
    finally:
        dispatch(1)


class BinaryTests(unittest.TestCase):
    def test_mpc_framework_emits_and_restores_edited_values(self):
        with mpc_binary() as (set_param, save, load):
            template = mpc(envelope(save()))
            for i, p in enumerate(PARAMS.values()):
                set_param(i, ((i*11+23) % 97)/96)
            edited = mpc(envelope(save()))
            self.assertNotEqual(edited.values, template.values)
            data, _ = convert(edited, desktop(vst_file()))
            restored, notes = convert(desktop(data), template)
            self.assertFalse(notes)
            load(mpc(restored).chunk)
            self.assertEqual(mpc(envelope(save())).values, edited.values)

    def test_independent_desktop_host_and_mpc_binary(self):
        platform = {"win32":"windows", "darwin":"macos"}.get(sys.platform, "linux")
        bundle = Path(os.environ.get("CHIPCORE_VST3", ROOT/"desktop/build"/platform/"ChipCore.vst3"))
        if not bundle.exists() and "CHIPCORE_VST3" not in os.environ:
            self.skipTest("build desktop bundle or set CHIPCORE_VST3")
        try:
            from pedalboard import load_plugin
        except ImportError:
            if "CHIPCORE_VST3" in os.environ:
                raise
            self.skipTest("optional independent host: pip install pedalboard")
        # Pedalboard's Windows scanner expects the PE module; some other
        # hosts (including pluginval) take the whole standard VST3 bundle.
        # Test that very same installed payload, not a separately linked DLL.
        if os.name == "nt" and bundle.is_dir():
            bundle = bundle / "Contents/x86_64-win/ChipCore.vst3"
        host = load_plugin(str(bundle.resolve()))
        real_template = desktop(host.preset_data)
        with mpc_binary() as (set_param, save, load):
            mpc_template = mpc(envelope(save()))
            for i in range(len(PARAMS)):
                set_param(i, ((17*i+5) % 97)/96)
            edited = mpc(envelope(save()))
            preset, _ = convert(edited, real_template)
            host.preset_data = preset
            host([], duration=0.01, sample_rate=44100, reset=False)
            after = desktop(host.preset_data)
            self.assertEqual(after.values, edited.values)
            # A separate desktop edit, read via the host, travels back to the real MPC binary.
            host.parameters["volume"].raw_value = 0.3125
            host([], duration=0.01, sample_rate=44100, reset=False)
            edited_desktop = desktop(host.preset_data)
            self.assertEqual(edited_desktop.values, {**edited.values, "vol": 31.25})
            result, notes = convert(edited_desktop, mpc_template)
            self.assertFalse(notes)
            load(mpc(result).chunk)
            self.assertEqual(mpc(envelope(save())).values, edited_desktop.values)


if __name__ == "__main__":
    unittest.main()
