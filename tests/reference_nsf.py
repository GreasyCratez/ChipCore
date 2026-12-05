#!/usr/bin/env python3
"""Compare original register fixtures to an *independent* NES APU in libgme.

Development-only: requires an ffmpeg build with libgme, and chipcore-render.
Uses no ripped file, firmware, copyrighted recording, ROM or proprietary SDK.
The NSF contains our own register writes and RTS. Nothing runs on the PC CPU
other than the two selected audio programs and this analysis.
"""
import argparse
from array import array
import json
import math
from pathlib import Path
import statistics
import struct
import subprocess
import sys
import tempfile
import wave

RATE = 44100
CLOCKS = [236250000 / 132, 26601712.5 / 16]


def fixture(profile, lane, shape, note):
    div = 16 if lane == 0 else 32
    timer = round(CLOCKS[profile] / (div * (440 * 2 ** ((note - 69) / 12)))) - 1
    code = bytearray()

    def store(addr, value):  # 6502 LDA #immediate; STA absolute
        code.extend([0xa9, value, 0x8d, addr & 255, addr >> 8])

    store(0x4015, 1 if lane == 0 else 4)
    if lane == 0:
        store(0x4000, 0x3f | (shape << 6))
        store(0x4001, 0x08)
        store(0x4002, timer & 255)
        store(0x4003, timer >> 8)
    else:
        store(0x4008, 0xff)
        store(0x400a, timer & 255)
        store(0x400b, timer >> 8)
    code.append(0x60)  # init RTS
    h = bytearray(128)
    h[:8] = b"NESM\x1a\x01\x01\x01"
    struct.pack_into("<HHH", h, 8, 0x8000, 0x8000, 0x8000 + len(code))
    struct.pack_into("<H", h, 0x6e, 16639)
    struct.pack_into("<H", h, 0x78, 19997)
    h[0x7a] = profile
    return h + code + b"\x60", CLOCKS[profile] / (div * (timer + 1))


def samples(path):
    with wave.open(str(path), "rb") as f:
        assert f.getframerate() == RATE and f.getsampwidth() == 2 and f.getnframes() >= RATE
        f.setpos(RATE // 4)
        a = array("h", f.readframes(RATE // 2))
        if sys.byteorder == "big":
            a.byteswap()
        return list(a[::f.getnchannels()])


def analyze(data, hz):
    lo, hi = min(data), max(data)
    if hi - lo < 100:
        raise ValueError("fixture too quiet to measure")
    threshold = statistics.mean(data)
    hysteresis = (hi - lo) * .075
    crossings, armed = [], False
    for i, x in enumerate(data):
        if x < threshold - hysteresis:
            armed = True
        elif armed and x > threshold + hysteresis:
            crossings.append(i)
            armed = False
    freq = RATE * (len(crossings)-1) / (crossings[-1]-crossings[0])

    def harmonic(n):
        re = im = 0.
        omega = math.tau*n*hz/RATE
        window = math.tau/(len(data)-1)
        for i,x in enumerate(data):
            v=(x-threshold)*(.5-.5*math.cos(window*i))
            re+=v*math.cos(omega*i)
            im+=v*math.sin(omega*i)
        return math.hypot(re,im)

    h1=harmonic(1)
    return [freq, harmonic(2)/h1, harmonic(3)/h1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("renderer", type=Path)
    p.add_argument("--ffmpeg", default="ffmpeg")
    p.add_argument("--report", type=Path)
    args = p.parse_args()
    result = {"decoder":subprocess.check_output([args.ffmpeg,"-version"],text=True).splitlines()[0],
              "rate":RATE, "metrics":["Hz","H2/H1","H3/H1"], "comparisons":[]}
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        for region in range(2):
            for lane,shape in [(0,s) for s in range(4)]+[(1,0)]:
                # MIDI A4 keeps the first three partials away from the nominal
                # DC blockers. Tolerances aren't analog circuit calibration.
                data,hz=fixture(region,lane,shape,69)
                (root/"src.nsf").write_bytes(data)
                (root/"src.events").write_text(
                    f"chipcore 1 {RATE} {RATE}\n0 param chip {region}\n0 param lane {lane}\n"
                    f"0 param shape {shape}\n0 param level 15\n0 on 69 127\n",encoding="ascii")
                out=root/"chip.wav"
                if out.exists(): out.unlink()
                subprocess.run([str(args.renderer.resolve()),str(root/"src.events"),str(out)],check=True)
                subprocess.run([args.ffmpeg,"-hide_banner","-v","error","-y","-f","libgme",
                                "-i",str(root/"src.nsf"),"-t","1","-ar",str(RATE),"-c:a","pcm_s16le",
                                str(root/"ref.wav")],check=True)
                ours=analyze(samples(out),hz); ref=analyze(samples(root/"ref.wav"),hz)
                ok=all(abs(x/hz-1)<.002 for x in (ours[0],ref[0])) and all(
                    abs(ours[k]-ref[k])<.08 for k in (1,2))
                result["comparisons"].append(dict(region=region,lane=lane,shape=shape,
                                                  expected_hz=hz,chipcore=ours,libgme=ref,passed=ok))
    text=json.dumps(result,indent=2)
    print(text)
    if args.report: args.report.write_text(text+"\n",encoding="utf-8")
    return 0 if all(case["passed"] for case in result["comparisons"]) else 1


if __name__=="__main__":
    raise SystemExit(main())
