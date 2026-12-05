#!/usr/bin/env python3
"""Independent handheld pulse and discrete PSG tone checks. All test music data
is assembled below from scratch. Uses an external FFmpeg+libgme for development
only. This does not test CGB analog revision differences or SN noise taps."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from reference_nsf import RATE, analyze, samples


def pocket(shape, note):
    div=round(131072 / (440 * 2**((note-69)/12)))
    reg=2048-div
    code=bytearray()
    def store(addr,v):
        code.extend([0x3e,v,0xe0,addr])  # LD A,n; LDH [FF00+n],A
    for addr,v in [(0x26,0x80),(0x24,0x77),(0x25,0x11),(0x10,0),(0x11,shape<<6),
                   (0x12,0xf0),(0x13,reg&255),(0x14,0x80|(reg>>8))]:
        store(addr,v)
    code.append(0xc9)
    h=bytearray(0x70); h[:6]=b"GBS\x01\x01\x01"
    struct.pack_into("<HHHH",h,6,0x4000,0x4000,0x4000+len(code),0xdfff)
    return h+code+b"\xc9",131072/div


def discrete(note):
    clk=3579545; div=round(clk/(32*440*2**((note-69)/12)))
    code=bytearray()
    for byte in [0x9f,0xbf,0xdf,0xff,0x80|(div&15),div>>4,0x90]:
        code.extend([0x50,byte])
    code.extend([0x61,0x44,0xac,0x66])  # wait 44100 source samples, end
    h=bytearray(0x40); h[:4]=b"Vgm "
    struct.pack_into("<III",h,4,len(h)+len(code)-4,0x150,clk)
    struct.pack_into("<I",h,0x18,RATE)
    struct.pack_into("<HBB",h,0x28,3,15,0)
    struct.pack_into("<I",h,0x34,12)
    return h+code,clk/(32*div)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("renderer",type=Path);p.add_argument("--ffmpeg",default="ffmpeg")
    p.add_argument("--report",type=Path)
    args=p.parse_args()
    result={"decoder":subprocess.check_output([args.ffmpeg,"-version"],text=True).splitlines()[0],
            "metrics":["Hz","H2/H1","H3/H1"],"comparisons":[]}
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        for chip,shape,note in [(2,s,69) for s in range(4)]+[(5,0,n) for n in (48,60,69,76)]:
            data,hz=pocket(shape,note) if chip==2 else discrete(note)
            path=root/("test.gbs" if chip==2 else "test.vgm");path.write_bytes(data)
            score=root/"src.events";score.write_text(
                f"chipcore 1 {RATE} {RATE}\n0 param chip {chip}\n0 param shape {shape}\n"
                f"0 param level 15\n0 on {note} 127\n",encoding="ascii")
            wav=root/"chip.wav";wav.unlink(missing_ok=True)
            subprocess.run([str(args.renderer.resolve()),str(score),str(wav)],check=True)
            subprocess.run([args.ffmpeg,"-nostdin","-v","error","-y","-f","libgme","-i",str(path),
                            "-t","1","-ar",str(RATE),"-c:a","pcm_s16le",str(root/"ref.wav")],check=True)
            ours=analyze(samples(wav),hz);ref=analyze(samples(root/"ref.wav"),hz)
            ok=all(abs(x/hz-1)<.002 for x in (ours[0],ref[0])) and all(
                abs(ours[k]-ref[k])<.08 for k in (1,2))
            result["comparisons"].append(dict(chip=chip,shape=shape,note=note,
                                              expected_hz=hz,chipcore=ours,libgme=ref,passed=ok))
    text=json.dumps(result,indent=2); print(text)
    if args.report: args.report.write_text(text+"\n",encoding="utf-8")
    return not all(x["passed"] for x in result["comparisons"])


if __name__=="__main__":
    raise SystemExit(main())
