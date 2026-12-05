#!/usr/bin/env python3
"""End to end: authored WAV -> converter -> shared console DAC -> PCM WAV."""
from array import array
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

PROJECT=Path(__file__).resolve().parents[1]


def main(exe):
    with tempfile.TemporaryDirectory() as tmp:
        base=Path(tmp)
        src=base/"cycle.wav"
        with wave.open(str(src),"wb") as w:
            w.setparams((1,1,8000,0,"NONE","not compressed"))
            w.writeframes(bytes(8+16*x for x in (*range(16),*reversed(range(16)))))
        for kind,name in [("nes","hit.dmc"),("gb","cycle.bin")]:
            subprocess.run([sys.executable,str(PROJECT/"tools/sample_converter.py"),kind,
                            str(src),str(base/name)],check=True)
        outputs=[]
        for mode in ("dmg","cgb","ntsc","pal"):
            wav=base/(mode+".wav");is_wave=mode in ("dmg","cgb")
            args=[exe,mode,str(base/("cycle.bin" if is_wave else "hit.dmc")),
                  "69" if is_wave else "15","500" if is_wave else "64",str(wav)]
            subprocess.run(args,check=True)
            before=wav.read_bytes()
            assert subprocess.run(args,capture_output=True).returncode!=0 and wav.read_bytes()==before
            with wave.open(str(wav),"rb") as w:
                assert w.getparams()[:3]==(1,2,44100)
                frames=w.getnframes()
                if is_wave: assert frames==22050
                else:
                    clock=(236250000/132) if mode=="ntsc" else (26601712.5/16)
                    t=54 if mode=="ntsc" else 50
                    assert frames==math.ceil((base/"hit.dmc").stat().st_size*8*t*44100/clock)+4410
                pcm=array("h",w.readframes(frames))
                if sys.byteorder=="big":pcm.byteswap()
                assert max(pcm)-min(pcm)>500
            outputs.append(before)
        assert outputs[0]!=outputs[1] and outputs[2]!=outputs[3]
        for mode,n in [("ntsc",2),("pal",4082),("dmg",15),("cgb",17)]:
            bad=base/"bad.bin";bad.write_bytes(bytes(n));wav=base/"bad.wav"
            assert subprocess.run([exe,mode,str(bad),"1","2",str(wav)],capture_output=True).returncode!=0
            assert not wav.exists()
    print("PASS: original input through both converters and four physical DAC profiles; size and overwrite checks")


if __name__=="__main__":
    main(str(Path(sys.argv[1]).resolve()))
