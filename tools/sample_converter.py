"""Offline original-audio converter. See docs/sample-conversion.md for the byte contract."""

import argparse
from array import array
from contextlib import ExitStack
from dataclasses import dataclass
from fractions import Fraction
import io
import os
from pathlib import Path
import stat
import struct
import wave


MAX_FILE_BYTES = 16 * 1024 * 1024
MAX_CHUNKS = 256
MAX_SECONDS = 10
MAX_DMC_BYTES = 16 * 255 + 1
MAX_PAULA_BYTES = 2 * 65535

_PERIODS = {
    "ntsc": (428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54),
    "pal": (398, 354, 316, 298, 276, 236, 210, 198, 176, 148, 132, 118, 98, 78, 66, 50),
}
_CPU_HZ = {"ntsc": Fraction(236250000, 11 * 12), "pal": Fraction(53203425, 2 * 16)}


@dataclass(frozen=True)
class Encoded:
    payload: bytes                 # Raw hardware codes, without a header
    active_samples: int            # Before legal length / word padding
    sample_rate: Fraction | None   # DMC bit rate or requested PCM rate; GB is pitch-free


def _integer(value, low, high, name):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(f"{name} must be an integer from {low} to {high}")
    return value


def dmc_rate(region="ntsc", rate_index=15):
    """Return exact nominal bits per second (Fraction), not bytes per second."""
    if region not in ("ntsc", "pal"):
        raise ValueError("region must be ntsc or pal")
    _integer(rate_index, 0, 15, "rate index")
    return _CPU_HZ[region] / _PERIODS[region][rate_index]


def _read(f, n):
    b = f.read(n)
    if len(b) != n:
        raise ValueError("truncated WAV")
    return b


def _read_pcm(path, plan):
    """Scan all chunk boundaries first, then validate the output budget, then decode."""
    with open(path, "rb") as f:
        info = os.fstat(f.fileno())
        end = info.st_size
        if not stat.S_ISREG(info.st_mode) or not 12 <= end <= MAX_FILE_BYTES:
            raise ValueError("expected a regular RIFF/WAVE file of 12 bytes to 16 MiB")
        kind, size, form = struct.unpack("<4sI4s", _read(f, 12))
        if (kind, form) != (b"RIFF", b"WAVE") or size != end - 8:
            raise ValueError("invalid RIFF/WAVE header or RIFF size")
        fmt = data = None
        chunks = 0
        while f.tell() < end:
            chunks += 1
            if chunks > MAX_CHUNKS or end - f.tell() < 8:
                raise ValueError("too many chunks or incomplete chunk header")
            tag, n = struct.unpack("<4sI", _read(f, 8))
            start = f.tell()
            next_chunk = start + n + (n & 1)
            if next_chunk > end:
                raise ValueError("chunk or required RIFF pad byte exceeds file")
            if tag == b"fmt ":
                if fmt is not None or n not in (16, 18):
                    raise ValueError("duplicate or unsupported fmt chunk")
                fmt = struct.unpack("<HHIIHH", _read(f, 16))
                if n == 18 and _read(f, 2) != b"\0\0":
                    raise ValueError("PCM extension must be empty")
            elif tag == b"data":
                if data is not None:
                    raise ValueError("multiple data chunks are unsupported")
                data = start, n
            # Unknown chunks are skipped, not copied. RIFF pads must be present.
            f.seek(next_chunk)
        if fmt is None or data is None:
            raise ValueError("exactly one fmt and one data chunk required")
        codec, channels, hz, byte_rate, align, bits = fmt
        if codec != 1 or channels not in (1, 2) or bits not in (8, 16, 24, 32):
            raise ValueError("expected mono/stereo 8/16/24/32-bit integer PCM (format 1)")
        if not 1000 <= hz <= 192000:
            raise ValueError("source sample rate must be 1000 to 192000 Hz")
        width = bits // 8
        if align != channels * width or byte_rate != hz * align:
            raise ValueError("inconsistent PCM block alignment or byte rate")
        offset, n = data
        if n == 0 or n % align:
            raise ValueError("empty data or partial PCM frame")
        frames = n // align
        if frames > hz * MAX_SECONDS:
            raise ValueError("source exceeds 10 seconds; trim it first")
        step, count = plan(frames, hz)
        # Q31 mono: no Python object per stored sample; read at most 32 KiB at once.
        pcm = array("i", [0]) * frames
        f.seek(offset)
        unpack = "<" + {1: "B", 2: "h", 3: "3s", 4: "i"}[width] * channels
        for first in range(0, frames, 4096):
            block = _read(f, min(frames - first, 4096) * align)
            for i, vals in enumerate(struct.iter_unpack(unpack, block), first):
                if width == 3:
                    value = sum(int.from_bytes(v, "little", signed=True) for v in vals)
                else:
                    value = sum(vals) - (128 * channels if width == 1 else 0)
                pcm[i] = (value << (32 - bits)) // channels
        return pcm, step, count


def _fixed_rate_plan(rate, limit, label):
    def plan(frames, hz):
        step = hz / rate  # Exact source frames per output tick
        count = -(-frames * step.denominator // step.numerator)
        if count > limit:
            raise ValueError(f"{label} would need {count} samples; limit {limit}. Trim the source first.")
        return step, count
    return plan


def _resample(pcm, step, count, cyclic=False):
    # All times in units of 1/den of an input frame; no cumulative phase error.
    num, den = step.numerator, step.denominator
    end = len(pcm) * den
    for j in range(count):
        t = j * num
        ix, phase = divmod(t, den)
        if num <= den:
            nxt = (ix + 1) % len(pcm) if cyclic else min(ix + 1, len(pcm) - 1)
            yield (pcm[ix] * (den - phase) + pcm[nxt] * phase) // den
        else:
            stop = min(t + num, end)
            pos, total = t, 0
            while pos < stop:
                edge = min((ix + 1) * den, stop)
                total += pcm[ix] * (edge - pos)
                ix += 1
                pos = edge
            yield total // (stop - t)


def _dmc_step(level, bit):
    if bit:
        return level + 2 if level <= 125 else level
    return level - 2 if level >= 2 else level


def encode_nes(path, *, region="ntsc", rate_index=15, initial_level=64):
    """Convert one WAV into a legal DMC transfer; prime $4011 with initial_level."""
    rate = dmc_rate(region, rate_index)
    level = _integer(initial_level, 0, 127, "initial level")
    pcm, step, count = _read_pcm(path, _fixed_rate_plan(rate, MAX_DMC_BYTES * 8, "DMC"))
    needed = (count + 7) // 8
    out = bytearray(1 + 16 * ((needed - 1 + 15) // 16))
    for j, value in enumerate(_resample(pcm, step, count)):
        target = (value + (1 << 31)) >> 25
        up, down = _dmc_step(level, 1), _dmc_step(level, 0)
        bit = abs(target - up) <= abs(target - down)
        level = up if bit else down
        out[j // 8] |= bit << (j % 8)
    # Alternate from the last encoded level, initially toward center. Each pair
    # cancels, including at the rails. Zero-filled padding would ramp down.
    bit = level <= 64
    for j in range(count, len(out) * 8):
        out[j // 8] |= bit << (j % 8)
        bit = not bit
    return Encoded(bytes(out), count, rate)


def decode_dpcm(payload, initial_level=64):
    """Return one unsigned 7-bit DAC code after each consumed DMC bit."""
    if not isinstance(payload, bytes) or not 1 <= len(payload) <= MAX_DMC_BYTES or len(payload) % 16 != 1:
        raise ValueError("expected 16*n+1 DMC bytes, n=0..255")
    level = _integer(initial_level, 0, 127, "initial level")
    out = bytearray()
    for b in payload:
        for i in range(8):
            level = _dmc_step(level, (b >> i) & 1)
            out.append(level)
    return bytes(out)


def dpcm_audition_wav(payload, *, region="ntsc", rate_index=15, initial_level=64):
    """Make mono PCM16 RIFF bytes from the encoded DAC steps, including padding."""
    rate = dmc_rate(region, rate_index)
    levels = decode_dpcm(payload, initial_level)
    samples = array("h", ((v - 64) * 512 for v in levels))
    if struct.pack("=H", 1) != b"\x01\x00":
        samples.byteswap()
    stream = io.BytesIO()
    with wave.open(stream, "wb") as w:
        w.setparams((1, 2, round(rate), len(levels), "NONE", "not compressed"))
        w.writeframes(samples.tobytes())
    return stream.getvalue()


def encode_gb(path):
    """Map the entire supplied single cycle to 32 unsigned nibbles (upper first)."""
    def plan(frames, hz):
        if frames * 10 > hz:
            raise ValueError("GB expects one cycle, no longer than 100 ms; trim it first")
        return Fraction(frames, 32), 32

    pcm, step, count = _read_pcm(path, plan)
    codes = iter((x + (1 << 31)) >> 28 for x in _resample(pcm, step, count, cyclic=True))
    return Encoded(bytes((hi << 4) | lo for hi, lo in zip(codes, codes)), count, None)


def encode_amiga(path, *, sample_rate=16000):
    """Emit signed 8-bit PCM in byte-address order, padded to a whole DMA word."""
    rate = Fraction(_integer(sample_rate, 4000, 28000, "Amiga sample rate"), 1)
    pcm, step, count = _read_pcm(path, _fixed_rate_plan(rate, MAX_PAULA_BYTES, "Amiga"))
    out = bytes((x >> 24) & 255 for x in _resample(pcm, step, count))
    return Encoded(out + (b"\0" if count % 2 else b""), count, rate)


def _write_new(outputs):
    # Reserve every name exclusively before writing. Aliases (including the input)
    # fail like any existing file. Undo files this invocation created on failure.
    created = []
    try:
        with ExitStack() as stack:
            pending = []
            for path, data in outputs:
                f = stack.enter_context(path.open("xb"))
                created.append(path)
                pending.append((f, data))
            for f, data in pending:
                f.write(data)
    except BaseException:
        for path in created:
            path.unlink(missing_ok=True)
        raise


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__)
    subs = p.add_subparsers(dest="target", required=True)
    for name in ("nes", "gb", "amiga"):
        cmd = subs.add_parser(name)
        cmd.add_argument("input", type=Path)
        cmd.add_argument("output", type=Path)
        if name == "nes":
            cmd.add_argument("--region", choices=("ntsc", "pal"), default="ntsc")
            cmd.add_argument("--rate-index", type=int, default=15)
            cmd.add_argument("--initial-level", type=int, default=64)
            cmd.add_argument("--audition", type=Path, help="also save a decoded mono PCM16 WAV")
        if name == "amiga":
            cmd.add_argument("--sample-rate", type=int, default=16000)
    args = p.parse_args(argv)
    try:
        extra = []
        if args.target == "nes":
            opts = dict(region=args.region, rate_index=args.rate_index, initial_level=args.initial_level)
            result = encode_nes(args.input, **opts)
            if args.audition is not None:
                extra.append((args.audition, dpcm_audition_wav(result.payload, **opts)))
            details = (f"{args.region} index={args.rate_index} initial={args.initial_level} "
                       f"$4013={(len(result.payload)-1)//16} {float(result.sample_rate):.3f} bits/s")
        elif args.target == "amiga":
            result = encode_amiga(args.input, sample_rate=args.sample_rate)
            details = f"{args.sample_rate} Hz, {len(result.payload)//2} words"
        else:
            result = encode_gb(args.input)
            details = "32 x 4-bit (upper nibble first)"
        _write_new([(args.output, result.payload)] + extra)
    except (ValueError, OSError) as exc:
        p.exit(2, f"sample_converter: {exc}\n")
    print(f"{args.target}: {len(result.payload)} bytes, {result.active_samples} active samples; {details}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
