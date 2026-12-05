#!/usr/bin/env python3
"""Write original SMF-0 scores and their sample-timed counterparts, optionally render/verify.

Python standard library only. Audio is always produced by the separately compiled real core.
"""
import argparse
import array
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[1]
DEMO = ROOT / "demos"
PPQN, USEC, RATE = 96, 400000, 44100
END = 8 * PPQN + 48  # two bars at 150 BPM + a written half-beat tail


def frame(tick):
    div = PPQN * 1000000
    return (tick * RATE * USEC + div // 2) // div


def notes(rows):
    out = []
    for tick, pitch, length, velocity in rows:
        assert 0 <= tick < tick + length < END and 0 <= pitch <= 127 and 1 <= velocity <= 127
        out.extend(((tick, "on", pitch, velocity), (tick + length, "off", pitch)))
    return out


def pieces():
    # These are composed as tracker rows (absolute MIDI ticks), not transcribed songs.
    # A gap between releases and re-strikes leaves the pulse / noise transients intact.
    pulse = notes([
        (0, 62, 42, 114), (54, 69, 14, 86), (72, 72, 14, 92), (96, 76, 80, 110),
        (192, 74, 30, 94), (228, 69, 18, 82), (264, 65, 60, 106), (348, 60, 20, 72),
        (384, 62, 42, 112), (438, 67, 14, 85), (456, 71, 16, 94), (480, 74, 70, 112),
        (564, 77, 20, 90), (594, 76, 34, 96), (648, 67, 22, 86), (684, 69, 68, 109),
    ]) + [(132, "bend", 10922), (159, "bend", 8192)]
    bass = notes([
        (0, 38, 68, 115), (84, 50, 10, 78), (108, 45, 28, 94), (156, 41, 22, 83),
        (192, 36, 90, 112), (312, 43, 30, 89), (360, 48, 16, 76),
        (384, 35, 66, 116), (468, 47, 16, 81), (504, 42, 46, 99),
        (576, 33, 72, 114), (660, 40, 18, 86), (696, 37, 44, 99),
    ])
    wave_line = notes([
        (0, 67, 117, 106), (144, 70, 65, 93), (240, 65, 43, 98),
        (312, 62, 53, 89), (384, 60, 120, 110), (516, 64, 34, 88),
        (570, 69, 92, 102), (684, 67, 66, 101),
    ])
    drum_grid = [0, 48, 84, 96, 144, 168, 192, 252, 276, 288, 336, 360,
                 384, 432, 468, 480, 552, 576, 612, 648, 672, 714, 738]
    drums = notes([(t, 54 + (i % 3) * 5, (10, 23, 8, 15)[i % 4],
                    (120, 67, 84, 98, 70)[i % 5]) for i, t in enumerate(drum_grid)])
    changes = [(0, (48, 55, 62, 65, 71, 76)), (192, (46, 53, 60, 65, 69, 74)),
               (384, (43, 50, 57, 62, 67, 72)), (576, (45, 52, 59, 64, 68, 74))]
    chords = notes([(start + 8*i, note, 162 - 8*i, 110 - 3*i)
                    for start, pitches in changes for i, note in enumerate(pitches)])
    wire = notes([
        (0, 50, 108, 108), (144, 57, 41, 90), (216, 55, 84, 99), (324, 58, 42, 87),
        (384, 53, 105, 113), (516, 60, 39, 93), (588, 55, 58, 101), (672, 50, 78, 105),
    ])
    common = {"chip": 4, "lane": 0, "level": 12, "decay": 0}
    return [
        ("01_rivet_skip_2a03", {"chip": 0, "shape": 0}, pulse),
        ("02_counterwalk_2a07", {"chip": 1, "lane": 1}, bass),
        ("03_paper_ferry_dmg", {"chip": 2, "lane": 1, "shape": 2}, wave_line),
        ("04_staple_rattle_cgb", {"chip": 3, "lane": 2, "noise": 5, "shape": 1, "decay": 2}, drums),
        ("05_six_resistors_ay_authentic", {**common, "stack": 0}, chords),
        ("06_six_resistors_ay_expanded", {**common, "stack": 1}, chords),
        ("07_three_terminals_sn", {"chip": 5, "run": 1, "clock": 2, "ticks": 2,
                                   "s1": 0, "s2": 5, "s3": 9, "s4": -2}, wire),
        ("08_loose_contact_2a03_bent", {"chip": 0, "shape": 0, "run": 1, "s2": 7,
                                        "s3": 12, "s4": -5, "ticks": 3, "b_row": 73,
                                        "b_tick": 35, "b_pins": 1, "b_on": 1}, pulse),
    ]


def vlq(n):
    assert 0 <= n < 1 << 28
    out = [n & 127]
    while n > 127:
        n >>= 7
        out.append(128 | (n & 127))
    return bytes(reversed(out))


def sources(name, patch, events):
    text = [f"# {name}; original GreasyCratez composition.", f"chipcore 1 {RATE} {frame(END)}",
            "0 tempo 150"] + [f"0 param {p} {v}" for p, v in patch.items()]
    track = bytearray()

    def meta(kind, data):
        track.extend(b"\x00\xff" + bytes([kind]) + vlq(len(data)) + data)

    meta(3, name.encode("ascii"))
    meta(0x51, USEC.to_bytes(3, "big"))
    meta(0x58, bytes((4, 2, 24, 8)))
    # Non-proprietary text; an ordinary MIDI sequencer need not interpret patch settings.
    for p, v in patch.items():
        meta(1, f"ChipCore param {p} {v}".encode("ascii"))
    last = 0
    for tick, op, *args in sorted(events, key=lambda e: e[0]):  # stable for simultaneous MIDI
        a = args[0]
        if op == "on":
            msg = bytes((0x90, a, args[1]))
        elif op == "off":
            msg = bytes((0x80, a, 0))
        elif op == "bend":
            msg = bytes((0xE0, a & 127, a >> 7))
        else:
            raise ValueError(f"unknown MIDI event: {op}")
        track.extend(vlq(tick - last) + msg)
        text.append(" ".join(map(str, (frame(tick), op, *args))))
        last = tick
    track.extend(vlq(END - last) + b"\xff\x2f\x00")
    midi = b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQN) + b"MTrk" + struct.pack(">I", len(track)) + track
    return midi, ("\n".join(text) + "\n").encode("ascii")


def check_midi_matches_score(midi, score):
    """Round-trip the shipped SMF subset independently of the event-list serializer."""
    header_len, fmt, tracks, ppqn = struct.unpack_from(">IHHH", midi, 4)
    if (midi[:4], header_len, fmt, tracks, midi[14:18], ppqn) != (b"MThd", 6, 0, 1, b"MTrk", 96):
        raise ValueError("unexpected SMF header")
    if struct.unpack_from(">I", midi, 18)[0] != len(midi)-22:
        raise ValueError("bad SMF track length")
    pos, tick, us = 22, 0, 500000
    expected = []

    def varlen():
        nonlocal pos
        n = 0
        for _ in range(4):
            b = midi[pos]
            pos += 1
            n = n * 128 + (b & 127)
            if b < 128:
                return n
        raise ValueError("bad SMF variable-length quantity")

    def timestamp():
        d = ppqn * 1000000
        return (2*tick*RATE*us + d) // (2*d)

    ended = False
    while pos < len(midi):
        tick += varlen()
        status = midi[pos]
        pos += 1
        if status == 0xff:
            kind = midi[pos]
            pos += 1
            count = varlen()
            payload = midi[pos:pos+count]
            pos += count
            if len(payload) != count:
                raise ValueError("truncated SMF event")
            if kind == 0x51:
                if tick != 0 or count != 3:
                    raise ValueError("demo must have one initial fixed tempo")
                us = int.from_bytes(payload, "big")
                expected.append(f"0 tempo {60000000 / us:g}")
            elif kind == 1:
                if not payload.startswith(b"ChipCore param ") or tick:
                    raise ValueError("unexpected patch text")
                expected.append("0 " + payload[9:].decode("ascii"))
            elif kind == 0x2f:
                if pos != len(midi) or count:
                    raise ValueError("bad end of track")
                ended = True
        else:
            a, b = midi[pos:pos+2]
            pos += 2
            if max(a, b) > 127:
                raise ValueError("invalid MIDI data byte")
            if status == 0x90:
                message = f"on {a} {b}"
            elif status == 0x80:
                message = f"off {a}"
            elif status == 0xe0:
                message = f"bend {a | (b << 7)}"
            else:
                raise ValueError(f"unexpected status {status}")
            expected.append(f"{timestamp()} {message}")
    actual = [line for line in score.decode("ascii").splitlines() if not line.startswith("#")]
    if not ended or actual != [f"chipcore 1 {RATE} {timestamp()}", *expected]:
        raise ValueError("SMF timeline and renderer score differ")


def audition_check(path, expected_frames):
    with wave.open(str(path), "rb") as wav:
        actual = (wav.getframerate(), wav.getnchannels(), wav.getsampwidth(), wav.getnframes())
        if actual != (RATE, 2, 2, expected_frames):
            raise ValueError(f"bad format/length: {path} {actual}")
        samples = array.array("h", wav.readframes(expected_frames))
        if sys.byteorder != "little":
            samples.byteswap()
        peak = max(abs(x) for x in samples)
        if not 0 < peak < 32767 or any(not any(samples[ch::2]) for ch in range(2)):
            raise ValueError(f"silent or full-scale channel in {path} (peak {peak})")
        rms = math.sqrt(sum(x * x for x in samples) / len(samples)) / 32768
        print(f"{path.stem}: peak {peak}/32768, RMS {rms:.4f}")


def call(renderer, score, output):
    subprocess.run([renderer, score, output], check=True)


def verify_cli(renderer, tmp):
    """Never use a surrogate engine: all acceptance/rejection checks call the production renderer."""
    header = "chipcore 1 44100 515\n"
    score, wav = tmp / "probe.events", tmp / "probe.wav"
    for bad in ["chipcore 1 22049 1\n", "chipcore 1 44100 1073741815\n",
                "chipcore 1 44100 26460001\n", header + "515 on 60 100\n",
                header + "1 on 60 127\n0 off 60\n", header + "0 on 128 90\n",
                header + "0 param vol nan\n", header + "0 param vol 101\n",
                header + "0 param missing 0\n", header + "0 param chip 1.5\n", header + "0 bend 16384\n",
                header + "0 cc 255 1\n", header + "0 off 60 extra\n",
                header + "0 off 60\0\n", header + "#" * 513,
                header + "0 off 60\n"*65537, "#" * (4*1024*1024+1)]:
        score.write_bytes(bad.encode("ascii"))
        p = subprocess.run([renderer, score, wav], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if p.returncode == 0 or wav.exists() or not p.stderr:
            raise AssertionError("invalid input accepted or output published")
    score.write_text(header + "0 on 62 100\n0 off 62\n127 program 0\n127 on 60 106\n128 bend 8192\n"
                     "129 cc 64 110\n257 on 60 0\n350 cc 123 0\n514 off 60", encoding="ascii")
    call(renderer, score, wav)
    with wave.open(str(wav), "rb") as rd:
        if (any(rd.readframes(127)) or not any(rd.readframes(130)) or
                not any(rd.readframes(93)) or any(rd.readframes(165))):
            raise AssertionError("same-frame order, sample offset, sustain, or panic failed")
    old = wav.read_bytes()
    if subprocess.run([renderer, score, wav], stderr=subprocess.PIPE).returncode == 0 or old != wav.read_bytes():
        raise AssertionError("existing output was overwritten")
    print("Renderer boundary and overwrite checks passed.")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--sources", action="store_true", help="write only the MIDI and event files")
    mode.add_argument("--render", metavar="RENDERER", help="regenerate sources and real WAVs")
    mode.add_argument("--check", metavar="RENDERER", help="rerender to temp; verify shipped bytes and malformed scores")
    opt = ap.parse_args()
    renderer = Path(opt.render or opt.check).resolve() if opt.render or opt.check else None
    DEMO.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=DEMO if not opt.check else None) as temp:
        tmp = Path(temp)
        artifacts = []
        ab = []
        for name, patch, events in pieces():
            mid, txt = sources(name, patch, events)
            check_midi_matches_score(mid, txt)
            for ext, data in [(".mid", mid), (".events", txt)]:
                path = tmp / (name + ext)
                path.write_bytes(data)
                artifacts.append(path)
            if renderer:
                wav = tmp / (name + ".wav")
                call(renderer, tmp / (name + ".events"), wav)
                audition_check(wav, frame(END))
                artifacts.append(wav)
                if "six_resistors" in name:
                    ab.append(wav.read_bytes())
        if renderer and (len(ab) != 2 or ab[0] == ab[1]):
            raise AssertionError("Authentic / expanded comparison did not change audio")
        if opt.check:
            for path in artifacts:
                if (DEMO / path.name).read_bytes() != path.read_bytes():
                    raise ValueError(f"not reproducible on this build: {path.name}")
            verify_cli(renderer, tmp)
            print(f"{len(artifacts)} shipped files reproduced byte-for-byte.")
        else:
            for path in artifacts:
                os.replace(path, DEMO / path.name)
            print(f"Wrote {len(artifacts)} files to {DEMO}.")


if __name__ == "__main__":
    main()
