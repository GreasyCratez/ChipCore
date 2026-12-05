"""Original synthetic vectors only. Run from ChipCore: python -m unittest discover -s tests -p test_converter.py"""

from contextlib import redirect_stderr, redirect_stdout
from fractions import Fraction
import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import sample_converter as conv


def chunk(name, payload):
    return struct.pack("<4sI", name, len(payload)) + payload + b"\0" * (len(payload) & 1)


def riff(*chunks):
    body = b"WAVE" + b"".join(chunks)
    return b"RIFF" + struct.pack("<I", len(body)) + body


def fmt(channels=1, bits=8, hz=8000, tag=1, align=None, byte_rate=None, extra=b""):
    stride = bits // 8 * channels
    fields = tag, channels, hz, hz * stride if byte_rate is None else byte_rate, stride if align is None else align, bits
    return chunk(b"fmt ", struct.pack("<HHIIHH", *fields) + extra)


class ConverterTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.path = Path(self.tmp.name) / "original.wav"

    def put(self, b):
        self.path.write_bytes(b)
        return self.path

    def pcm(self, data, **kwargs):
        return self.put(riff(fmt(**kwargs), chunk(b"data", data)))

    def test_exact_regional_rates(self):
        for region, cpu, periods in [
            ("ntsc", Fraction(19687500, 11), (428,380,340,320,286,254,226,214,190,160,142,128,106,84,72,54)),
            ("pal", Fraction(53203425, 32), (398,354,316,298,276,236,210,198,176,148,132,118,98,78,66,50)),
        ]:
            for idx, period in enumerate(periods):
                self.assertEqual(conv.dmc_rate(region, idx), cpu / period)
        # A rate change acts on time, not merely on the reported metadata.
        path = self.pcm(bytes(1600), hz=16000)
        self.assertEqual(conv.encode_nes(path, region="ntsc", rate_index=4).active_samples, 626)
        self.assertEqual(conv.encode_nes(path, region="pal", rate_index=4).active_samples, 603)

    def test_dmc_original_bit_vector_and_rails(self):
        self.assertEqual(list(conv.decode_dpcm(b"\x93", 63)), [65, 67, 65, 63, 65, 63, 61, 63])
        for level in (0, 1, 126, 127):
            high = level >= 126
            self.assertEqual(conv.decode_dpcm(b"\xff" if high else b"\0", level), bytes([level]) * 8)
            # At either rail the blocked direction never wraps or changes parity.
            raw = bytes([255 if high else 0]) * 8
            self.assertEqual(conv.encode_nes(self.pcm(raw, hz=33144), initial_level=level).payload,
                             b"\xff" if high else b"\0")
        raw = bytes(255 if bit else 0 for bit in (1, 1, 0, 0, 1, 0, 0, 1))
        p = self.pcm(raw, hz=33144)
        self.assertEqual(conv.encode_nes(p).payload, b"\x93")
        self.assertEqual(conv.encode_nes(p), conv.encode_nes(p))

    def test_dmc_legal_lengths_and_neutral_padding(self):
        for n, length in [(1, 1), (8, 1), (9, 17), (136, 17), (137, 33),
                          (32648, 4081), (32649, None)]:
            p = self.pcm(b"\xff" * n, hz=33144)
            if length is None:
                # Output budget is checked before decoding / allocating source samples.
                with mock.patch.object(conv, "array", side_effect=AssertionError), self.assertRaisesRegex(ValueError, "32648"):
                    conv.encode_nes(p)
                continue
            encoded = conv.encode_nes(p)
            self.assertEqual((len(encoded.payload), encoded.active_samples), (length, n))
            levels = conv.decode_dpcm(encoded.payload)
            anchor = levels[n - 1]
            padding = levels[n:]
            self.assertTrue(all(abs(v - anchor) <= 2 for v in padding))
            self.assertTrue(all(v == anchor for v in padding[1::2]))
        for rail, raw in [(0, 0), (1, 0), (126, 255), (127, 255)]:
            result = conv.encode_nes(self.pcm(bytes([raw]) * 9, hz=33144), initial_level=rail)
            tail = conv.decode_dpcm(result.payload, rail)[9:]
            self.assertEqual(set(tail), {rail, rail + (2 if rail < 64 else -2)})
            self.assertTrue(all(v == rail for v in tail[1::2]))
        silence = conv.encode_nes(self.pcm(b"\x80" * 8, hz=33144))
        self.assertEqual(silence.payload, b"\x55")  # repeated up/down from 64

    def test_preview_reads_encoded_bits_not_source(self):
        preview = conv.dpcm_audition_wav(b"\x93", region="pal", rate_index=4, initial_level=63)
        with wave.open(io.BytesIO(preview), "rb") as w:
            self.assertEqual((w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()),
                             (1, 2, 6024, 8))
            self.assertEqual(struct.unpack("<8h", w.readframes(8)), (512, 1536, 512, -512, 512, -512, -1536, -512))

    def test_gb_nibble_order_and_one_cycle(self):
        raw = bytes(x << 4 for x in (*range(16), *reversed(range(16))))
        expected = bytes.fromhex("01 23 45 67 89 ab cd ef fe dc ba 98 76 54 32 10")
        result = conv.encode_gb(self.pcm(raw))
        self.assertEqual((result.payload, result.active_samples, result.sample_rate), (expected, 32, None))
        # Doubled frames average to the same cycle; no prefix-only cropping.
        self.assertEqual(conv.encode_gb(self.pcm(bytes(x for x in raw for _ in range(2)))), result)
        # Four frames expand periodically; final interpolants approach the first
        # value, not a held final value.
        result = conv.encode_gb(self.pcm(bytes([0, 128, 0, 128])))
        self.assertEqual(result.payload, bytes.fromhex("01 23 45 67 87 65 43 21") * 2)
        self.assertEqual(len(conv.encode_gb(self.pcm(bytes(800))).payload), 16)
        with self.assertRaisesRegex(ValueError, "100 ms"):
            conv.encode_gb(self.pcm(bytes(801)))

    def test_amiga_signed_quantization_word_padding_and_stereo(self):
        for bits in (8, 16, 24, 32):
            width = bits // 8
            vals = [-128, -1, 0, 1, 127]
            def sample(v):
                return (bytes([v + 128]) if bits == 8 else
                        (v << (bits - 8)).to_bytes(width, "little", signed=True))
            mono = self.pcm(b"".join(sample(v) for v in vals), bits=bits)
            result = conv.encode_amiga(mono, sample_rate=8000)
            self.assertEqual(result.payload, bytes.fromhex("80 ff 00 01 7f 00"))
            self.assertEqual((result.active_samples, result.sample_rate), (5, 8000))
            stereo = self.pcm(b"".join(sample(v) + sample(-v) for v in [-127, -1, 0, 127]),
                              bits=bits, channels=2)
            self.assertEqual(conv.encode_amiga(stereo, sample_rate=8000).payload, bytes(4))

    def test_resample_filters_and_partial_last_interval(self):
        # 12k -> 8k; bins have 1.5 frames. Last bin covers only sample 4.
        p = self.pcm(bytes([128, 224, 128, 176]), hz=12000)
        self.assertEqual(conv.encode_amiga(p, sample_rate=8000).payload, bytes([32, 32, 48, 0]))
        # 2x interpolation with last sample held at noncyclic right edge.
        p = self.pcm(bytes([128, 192]), hz=4000)
        self.assertEqual(conv.encode_amiga(p, sample_rate=8000).payload, bytes([0, 32, 64, 64]))
        p = self.pcm(bytes([64, 192]) * 6, hz=16000)
        self.assertEqual(conv.encode_amiga(p, sample_rate=8000).payload, bytes(6))

    def test_amiga_limit_no_crop(self):
        p = self.pcm(bytes(131070), hz=16000)
        self.assertEqual(len(conv.encode_amiga(p).payload), 131070)
        with self.assertRaisesRegex(ValueError, "131070"), mock.patch.object(conv, "array", side_effect=AssertionError):
            conv.encode_amiga(self.pcm(bytes(131071), hz=16000))

    def test_source_duration_and_rate_edges(self):
        for hz in (1000, 192000):
            p = self.pcm(b"\x80" * (hz // 10), hz=hz)
            self.assertEqual(conv.encode_gb(p).payload, b"\x88" * 16)
        p = self.pcm(bytes(10000), hz=1000)
        self.assertEqual(conv.encode_amiga(p, sample_rate=4000).active_samples, 40000)
        with self.assertRaisesRegex(ValueError, "10 seconds"):
            conv.encode_amiga(self.pcm(bytes(10001), hz=1000), sample_rate=4000)

    def test_chunk_order_unknown_metadata_and_zero_extension(self):
        data = chunk(b"data", bytes([0, 128, 255]))
        p = self.put(riff(chunk(b"JUNK", b"xyz"), data, fmt(extra=b"\0\0"), chunk(b"LIST", b"abc\0")))
        self.assertEqual(conv.encode_amiga(p, sample_rate=8000).payload, bytes.fromhex("80 00 7f 00"))
        p = self.put(riff(fmt(), data, *([chunk(b"JUNK", b"")] * 254)))
        self.assertEqual(len(conv.encode_gb(p).payload), 16)

    def test_invalid_riff_rejected_before_sample_allocation(self):
        data = chunk(b"data", bytes(6))
        valid = riff(fmt(), data)
        examples = [
            valid[:11], valid[:-1], valid + b"\0", b"RF64" + valid[4:], b"RIFX" + valid[4:],
            valid[:8] + b"AVI " + valid[12:], riff(fmt()), riff(data), riff(fmt(), data, fmt()),
            riff(fmt(), data, data), riff(fmt(), b"JUNK\xff\xff\xff\xff"), riff(fmt(), data, b"junk"),
            riff(fmt(), b"data\x01\0\0\0\x80"), riff(fmt(), chunk(b"data", b"")),
            riff(fmt(bits=16, channels=2), data), riff(fmt(tag=3), data), riff(fmt(tag=65534), data),
            riff(fmt(channels=0), data), riff(fmt(channels=3), data), riff(fmt(bits=12), data),
            riff(fmt(hz=0), data), riff(fmt(hz=999), data), riff(fmt(hz=192001), data),
            riff(fmt(align=4), data), riff(fmt(byte_rate=42), data), riff(fmt(extra=b"\1\0"), data),
            riff(fmt(extra=b"\0"*4), data), riff(fmt(hz=1000), chunk(b"data", bytes(10001))),
            riff(fmt(), data, *([chunk(b"JUNK", b"")] * 255)),
        ]
        with mock.patch.object(conv, "array", side_effect=AssertionError):
            for idx, b in enumerate(examples):
                with self.subTest(case=idx), self.assertRaises(ValueError):
                    conv.encode_gb(self.put(b))
            with self.path.open("wb") as file:
                file.truncate(16 * 1024 * 1024 + 1)
            with self.assertRaisesRegex(ValueError, "16 MiB"):
                conv.encode_gb(self.path)

    def test_reject_invalid_settings_and_dmc_payload(self):
        for data in (b"", b"ab", bytes(4082), bytes(4097), 4081):
            with self.assertRaises(ValueError):
                conv.decode_dpcm(data)
        for region, index in [("dendy", 1), ("pal", -1), ("ntsc", 16), ("ntsc", True), ("pal", 0.1)]:
            with self.assertRaises(ValueError):
                conv.dmc_rate(region, index)
        for level in (-1, 128, 64.0):
            with self.assertRaises(ValueError):
                conv.decode_dpcm(b"\0", level)
        for rate in (3999, 28001):
            with self.assertRaises(ValueError):
                conv.encode_amiga(self.path, sample_rate=rate)

    def test_cli_writes_bytes_and_keeps_source_and_existing_files(self):
        p = self.pcm(bytes([128]) * 8, hz=33144)
        original = p.read_bytes()
        raw = p.with_suffix(".dmc")
        aud = p.with_name("preview.wav")
        cmd = ["nes", str(p), str(raw), "--audition", str(aud)]
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            self.assertEqual(conv.main(cmd), 0)
            self.assertEqual(raw.read_bytes(), b"\x55")
            self.assertEqual(aud.read_bytes(), conv.dpcm_audition_wav(b"\x55"))
            with self.assertRaises(SystemExit) as failure:
                conv.main(cmd)
            self.assertEqual(failure.exception.code, 2)
            fresh = p.with_name("fresh.dmc")
            with self.assertRaises(SystemExit):
                conv.main(["nes", str(p), str(fresh), "--audition", str(p)])
            self.assertFalse(fresh.exists())
            self.assertEqual(p.read_bytes(), original)
            for target, func in [("gb", conv.encode_gb), ("amiga", conv.encode_amiga)]:
                out = p.with_suffix("." + target)
                self.assertEqual(conv.main([target, str(p), str(out)]), 0)
                self.assertEqual(out.read_bytes(), func(p).payload)

    def test_standalone_entrypoint_and_documented_cycle(self):
        with wave.open(str(self.path), "wb") as w:
            w.setparams((1, 1, 8000, 0, "NONE", "not compressed"))
            w.writeframes(bytes(8 + 16*x for x in (*range(16), *reversed(range(16)))))
        cli = [sys.executable, "-I", "-B", conv.__file__]
        for target in ("gb", "nes", "amiga"):
            raw = self.path.with_suffix("." + target)
            proc = subprocess.run(cli + [target, str(self.path), str(raw)], cwd=self.tmp.name,
                                  capture_output=True, text=True, timeout=10)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn(f"{target}: ", proc.stdout)
        self.assertEqual(self.path.with_suffix(".gb").read_bytes(),
                         bytes.fromhex("01 23 45 67 89 ab cd ef fe dc ba 98 76 54 32 10"))
        raw = self.path.with_suffix(".too-long")
        self.pcm(bytes(8000), hz=8000)  # 1 second exceeds NTSC index 15 capacity.
        proc = subprocess.run(cli + ["nes", str(self.path), str(raw)], cwd=self.tmp.name,
                              capture_output=True, text=True, timeout=10)
        self.assertEqual(proc.returncode, 2)
        self.assertIn("32648", proc.stderr)
        self.assertFalse(raw.exists())


if __name__ == "__main__":
    unittest.main()
