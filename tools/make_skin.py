#!/usr/bin/env python3
"""Draw ChipCore's MPC skin (MAIN / ARP / CHIP / FX / DIPS / BENT) and its 1280x628 page proofs.

The look (0.2.0, extended in 0.3.0): an early home console running a cracktro. MAIN is the console deck with a
CRT chip menu and a cartridge slot; ARP is a bevelled pattern editor; CHIP is a keygen window over copper bars and
stars whose eight registers change with the selected chip (conditional components, text from
build/chip_controls.json, written by tools/dump_controls.cpp from core/chip_controls.h); FX is a rack panel;
DIPS is the underside of the cartridge board with two DIP blocks and an operator's settings sheet; BENT is the
family circuit-bend board (tools/bent_board.py, the MoodRing master) with keygen marker notes.

Every live readout is a film strip drawn in the 5x7 pixel font below, so the numbers look like the hardware.
See docs/skin.md.
"""
# SPDX-License-Identifier: MIT
import argparse
from functools import lru_cache
import json
import math
import os
from pathlib import Path
import random
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
SDK = Path(os.environ.get("MPC_SDK") or PROJECT.parent.parent).resolve()
if not (SDK / "tools/gen_ui.py").is_file():
    raise SystemExit("Set MPC_SDK to the MPC Plugin SDK checkout containing tools/gen_ui.py.")
sys.path.insert(0, str(SDK / "tools"))
import gen_ui as ui  # noqa: E402
import bent_board as board  # noqa: E402
from bent_spec import SPEC  # noqa: E402

W, H = 1280, 628
FONT_MED, FONT_BOLD = "BarlowSemiCondensed-Medium.ttf", "BarlowSemiCondensed-SemiBold.ttf"
FONT_MARKER = "SedgwickAve-Regular.ttf"

# ---------------------------------------------------------------------------------------------------------------
# Parameters (index order is permanent: core/patch.h)
# ---------------------------------------------------------------------------------------------------------------
IDS = ("vol chip lane shape stack level noise decay s1 s2 s3 s4 length ticks clock run "
       "b_clock b_data b_row b_tick b_gate b_bleed b_pins b_on "
       "k_serial k_pwm k_flt k_time vib vib_spd echo echo_t "
       "d_vel d_mono d_glide d_bounce d_sync d_led d_wide d_pong "
       "c_a c_b c_c c_d c_e c_f c_g c_h echo_fb echo_dmp crush dsamp cutoff reso arp_mode arp_ord "
       "m_speed m_vol m_pitch m_shape " + " ".join(f"mv{n}" for n in range(1, 9)) + " "
       + " ".join(f"mp{n}" for n in range(1, 9)) + " " + " ".join(f"md{n}" for n in range(1, 9))).split()
NAMES = ("Volume", "Chip", "Lane", "Shape", "Stack", "Level", "Noise Rate", "Decay", "Step 1", "Step 2", "Step 3",
         "Step 4", "Length", "Ticks", "Clock", "Run", "Clock Lift", "Data Line", "Row Short", "Tick Drag", "Gate Tear",
         "Bus Bleed", "Pins", "Bend", "Serial", "PWM Depth", "Filter Sweep", "Sweep Time", "Vibrato", "Vib Speed",
         "Echo", "Echo Ticks", "Velocity", "Mono", "Glide", "Bounce", "Key Sync", "LED Filter", "Wide", "Echo Pong",
         "Chip A", "Chip B", "Chip C", "Chip D", "Chip E", "Chip F", "Chip G", "Chip H", "Echo Fdbk", "Echo Damp",
         "Crush", "Downsample", "Cutoff", "Resonance", "Arp Mode", "Arp Order", "Macro Speed", "Vol Macro", "Pitch Macro",
         "Shape Macro", *(f"Vol Step {n}" for n in range(1, 9)), *(f"Pitch Step {n}" for n in range(1, 9)),
         *(f"Shape Step {n}" for n in range(1, 9)))
CHIPS = ["2A03 NTSC", "2A07 PAL", "Pocket DMG", "Pocket CGB", "3-8910", "76489", "Keygen", "2612 FM", "6581",
         "Beeper", "Block 25"]
MACROS = "c_a c_b c_c c_d c_e c_f c_g c_h".split()
REGISTER = [str(k) for k in range(16)]     # chip-neutral wheel steps; the readouts carry the meaning
ONOFF = ["Off", "On"]
MODES = ["Off", "Once"] + [f"Loop {n}" for n in range(1, 9)]
MODE_IDS = ("m_vol", "m_pitch", "m_shape")
VOL_STEPS = [f"mv{n}" for n in range(1, 9)]
PITCH_STEPS = [f"mp{n}" for n in range(1, 9)]
SHAPE_STEPS = [f"md{n}" for n in range(1, 9)]
CHOICES = {"chip": CHIPS, "lane": ["Tone", "Color", "Noise"], "stack": ["Single", "Dual"],
           "clock": ["PAL 50", "NTSC 60", "Host x24", "Fast 100", "Game 20", "Redstone 10"], "run": ONOFF,
           "arp_mode": ["Table", "Chord", "Chord 2 Oct", "Chord 3 Oct"],
           "arp_ord": ["Up", "Down", "Up/Down", "Played", "Random"], **{m: REGISTER for m in MACROS},
           "b_pins": ["Low", "Mid", "High"], "b_on": ONOFF, **{m: MODES for m in ("m_vol", "m_pitch", "m_shape")},
           **{d: ONOFF for d in "d_vel d_mono d_glide d_bounce d_sync d_led d_wide d_pong".split()}}
# plain range, display steps (frames), default plain value
RANGES = {"vol": (0, 100, 0, 75), "shape": (0, 3, 4, 1), "level": (0, 15, 16, 13), "noise": (0, 15, 16, 5),
          "decay": (0, 8, 9, 0), "s1": (-24, 24, 49, 0), "s2": (-24, 24, 49, 3), "s3": (-24, 24, 49, 7),
          "s4": (-24, 24, 49, 12), "length": (1, 4, 4, 4), "ticks": (1, 24, 24, 3),
          "k_serial": (0, 255, 256, 0), "k_pwm": (0, 100, 0, 40), "k_flt": (0, 100, 0, 30),
          "k_time": (1, 32, 32, 8), "vib": (0, 15, 16, 0), "vib_spd": (1, 15, 15, 6), "echo": (0, 100, 0, 0),
          "echo_t": (1, 16, 16, 3), **{b: (0, 100, 0, 0) for b in "b_clock b_data b_row b_tick b_gate b_bleed".split()},
          "echo_fb": (0, 100, 0, 0), "echo_dmp": (0, 100, 0, 0), "crush": (0, 15, 16, 0), "dsamp": (0, 15, 16, 0),
          "cutoff": (0, 100, 0, 100), "reso": (0, 100, 0, 0), "m_speed": (1, 12, 12, 2),
          **{f"mv{n}": (0, 15, 16, 15) for n in range(1, 9)}, **{f"mp{n}": (-24, 24, 49, 0) for n in range(1, 9)},
          **{f"md{n}": (0, 3, 4, 1) for n in range(1, 9)}}
BOOL_DEFAULT_ON = {"d_sync", "d_wide", "d_pong"}

# Q-Link rows of four, top to bottom (the plugin's single orientation is rows, as in 0.2.0).
PAGES = [
    ("MAIN", ["vol", "level", "shape", "decay", "noise", "chip", "lane", "stack"]),
    ("ARP", ["s1", "s2", "s3", "s4", "length", "ticks", "clock", "run", "arp_mode", "arp_ord", "vib", "vib_spd"]),
    # CHIP: rows 1-2 are the per-chip registers; row 3 (KEYGEN's classics) is drawn over row 1 when KEYGEN is chosen.
    ("CHIP", MACROS + ["k_serial", "k_pwm", "k_flt", "k_time"]),
    ("FX", ["echo", "echo_t", "echo_fb", "echo_dmp", "crush", "dsamp", "cutoff", "reso"]),
    ("DIPS", ["d_vel", "d_mono", "d_glide", "d_bounce", "d_sync", "d_led", "d_wide", "d_pong"]),
    ("BENT", ["b_clock", "b_data", "b_row", "b_tick", "b_gate", "b_bleed", "b_pins", "b_on"]),
    # 0.4.0 macro lanes: volume and pitch lanes (rows 1-4), then the shape lane and the lane modes.
    ("MACRO", VOL_STEPS + PITCH_STEPS),
    ("MACRO 2", SHAPE_STEPS + list(MODE_IDS) + ["m_speed"]),
]


def ids_of(name):
    return dict(PAGES)[name]


def metadata(path):
    """Parameter table from the host dump (build/params.json) when present, else from the tables above."""
    rows = json.loads(path.read_text(encoding="utf-8"))["params"] if path.is_file() else None
    if rows is not None and len(rows) != len(IDS):
        raise ValueError(f"{path}: expected {len(IDS)} ChipCore parameters, found {len(rows)}")
    out = {}
    for i, (pid, name) in enumerate(zip(IDS, NAMES)):
        choices = CHOICES.get(pid)
        if choices:
            kind = "bool" if choices is ONOFF else "choice"
            d = (1 if pid in BOOL_DEFAULT_ON else 0) / (len(choices) - 1)
            display = choices[round(d * (len(choices) - 1))]
        else:
            lo, hi, _, dv = RANGES[pid]
            kind, d, display = "float", (dv - lo) / (hi - lo), str(dv)
        if rows is not None:
            p = rows[i]
            if p.get("index", i) != i or p["name"] != name or p.get("id") not in (None, pid):
                raise ValueError(f"{path}: expected index {i} {pid}/{name}, got {p}")
            if pid in MACROS:   # the host reads chip-specific text off formatValue; the skin keeps 16 neutral steps
                out[pid] = ui.Param(i, name, "choice", choices, p["default"], "0")
                continue
            if choices and len(p.get("choices", [])) != len(choices):
                raise ValueError(f"{path}: wrong choice metadata for {name}: {p}")
            choices = p.get("choices") or choices
            kind, d, display = p["kind"], p["default"], str(p["display"])
            unit = p.get("label") or ""
            if unit and not display.endswith(unit):
                display = f"{display} {unit}"
        out[pid] = ui.Param(i, name, kind, choices, d, display)
    if out["b_pins"].choices != SPEC["bottom"][2]["options"]:
        raise ValueError("Pins must have Low/Mid/High in board order")
    return out


def check_layout():
    source = json.loads((PROJECT / "ui.json").read_text(encoding="utf-8"))
    names = {pid: n for pid, n in zip(IDS, NAMES)}
    pages = [(p["name"], [c["param"] for c in p["controls"]]) for p in source["pages"]]
    want = [(n, [names[i] for i in ids]) for n, ids in PAGES]
    if source.get("qlinkGroups") != "rows" or pages != want:
        raise ValueError("ui.json and make_skin.PAGES disagree (pages, order or qlinkGroups rows)")
    if sorted(i for _, ids in PAGES for i in ids) != sorted(IDS):
        raise ValueError("Every parameter must sit on exactly one page")
    if ids_of("BENT") != sum(board.qlink_rows(SPEC), []):
        raise ValueError("Board artwork and BENT Q-Links disagree")


# ---------------------------------------------------------------------------------------------------------------
# Drawing helpers
# ---------------------------------------------------------------------------------------------------------------
@lru_cache(maxsize=256)
def font(size, face=FONT_MED):
    return ImageFont.truetype(str(HERE / "fonts" / face), int(size))


def use_board_fonts():
    board.sys_font = lambda name, size: font(int(size * board.K), FONT_BOLD if name in
                                              ("ariblk.ttf", "consolab.ttf", "bahnschrift.ttf") else FONT_MED)


def rgb(h, a=255):
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), a)


def mix(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(len(a)))


def layer():
    return Image.new("RGBA", (W, H), (0, 0, 0, 0))


def text(d, xy, s, size, colour, anchor="lm", face=FONT_MED):
    d.text(xy, s, font=font(size, face), fill=colour, anchor=anchor)


GLYPHS = {
    'A': "01110 10001 10001 11111 10001 10001 10001", 'B': "11110 10001 10001 11110 10001 10001 11110",
    'C': "01110 10001 10000 10000 10000 10001 01110", 'D': "11110 10001 10001 10001 10001 10001 11110",
    'E': "11111 10000 10000 11110 10000 10000 11111", 'F': "11111 10000 10000 11110 10000 10000 10000",
    'G': "01110 10001 10000 10111 10001 10001 01111", 'H': "10001 10001 10001 11111 10001 10001 10001",
    'I': "01110 00100 00100 00100 00100 00100 01110", 'J': "00111 00010 00010 00010 00010 10010 01100",
    'K': "10001 10010 10100 11000 10100 10010 10001", 'L': "10000 10000 10000 10000 10000 10000 11111",
    'M': "10001 11011 10101 10101 10001 10001 10001", 'N': "10001 10001 11001 10101 10011 10001 10001",
    'O': "01110 10001 10001 10001 10001 10001 01110", 'P': "11110 10001 10001 11110 10000 10000 10000",
    'Q': "01110 10001 10001 10001 10101 10010 01101", 'R': "11110 10001 10001 11110 10100 10010 10001",
    'S': "01111 10000 10000 01110 00001 00001 11110", 'T': "11111 00100 00100 00100 00100 00100 00100",
    'U': "10001 10001 10001 10001 10001 10001 01110", 'V': "10001 10001 10001 10001 10001 01010 00100",
    'W': "10001 10001 10001 10101 10101 10101 01010", 'X': "10001 10001 01010 00100 01010 10001 10001",
    'Y': "10001 10001 01010 00100 00100 00100 00100", 'Z': "11111 00001 00010 00100 01000 10000 11111",
    '0': "01110 10001 10011 10101 11001 10001 01110", '1': "00100 01100 00100 00100 00100 00100 01110",
    '2': "01110 10001 00001 00010 00100 01000 11111", '3': "11111 00010 00100 00010 00001 10001 01110",
    '4': "00010 00110 01010 10010 11111 00010 00010", '5': "11111 10000 11110 00001 00001 10001 01110",
    '6': "00110 01000 10000 11110 10001 10001 01110", '7': "11111 00001 00010 00100 01000 01000 01000",
    '8': "01110 10001 10001 01110 10001 10001 01110", '9': "01110 10001 10001 01111 00001 00010 01100",
    ' ': "00000 00000 00000 00000 00000 00000 00000", '+': "00000 00100 00100 11111 00100 00100 00000",
    '-': "00000 00000 00000 11111 00000 00000 00000", '%': "11000 11001 00010 00100 01000 10011 00011",
    '.': "00000 00000 00000 00000 00000 01100 01100", '/': "00000 00001 00010 00100 01000 10000 00000",
    ':': "00000 01100 01100 00000 01100 01100 00000", '!': "00100 00100 00100 00100 00100 00000 00100",
    '*': "00000 10101 01110 11111 01110 10101 00000", '=': "00000 00000 11111 00000 11111 00000 00000",
    '>': "10000 11000 11100 11110 11100 11000 10000", '<': "00001 00011 00111 01111 00111 00011 00001",
    '[': "01110 01000 01000 01000 01000 01000 01110", ']': "01110 00010 00010 00010 00010 00010 01110",
    '#': "01010 01010 11111 01010 11111 01010 01010", ',': "00000 00000 00000 00000 01100 00100 01000",
    "'": "00100 00100 01000 00000 00000 00000 00000", '?': "01110 10001 00001 00010 00100 00000 00100",
    '_': "00000 00000 00000 00000 00000 00000 11111", '^': "00100 01110 11111 00100 00100 00100 00100",
    '(': "00010 00100 01000 01000 01000 00100 00010", ')': "01000 00100 00010 00010 00010 00100 01000",
    '|': "00100 00100 00100 00100 00100 00100 00100", '@': "01110 10001 10111 10101 10111 10000 01111",
    'x': "00000 00000 10001 01010 00100 01010 10001", '&': "01100 10010 10100 01000 10101 10010 01101",
    '~': "00000 00000 01000 10101 00010 00000 00000", '"': "01010 01010 00000 00000 00000 00000 00000",
}
GLYPHS = {k: v.split() for k, v in GLYPHS.items()}


def pw(s, scale, gap=1):
    """Pixel-text width."""
    return 0 if not s else len(s) * (5 + gap) * scale - gap * scale


def ptext(d, xy, s, scale, fill, anchor="lt", gap=1, shadow=None, sdx=None):
    """5x7 pixel text. fill is a colour or a function(row 0..6, char index) -> colour. anchor: l/m/r + t/m/b."""
    s = str(s)
    s = "".join(c if c in GLYPHS else c.upper() if c.upper() in GLYPHS else " " for c in s)
    w, h = pw(s, scale, gap), 7 * scale
    x, y = xy
    x -= {"l": 0, "m": w / 2, "r": w}[anchor[0]]
    y -= {"t": 0, "m": h / 2, "b": h}[anchor[1]]
    x, y = round(x), round(y)
    passes = []
    if shadow:
        o = sdx if sdx is not None else max(1, scale // 2)
        passes.append((o, o, lambda r, i: shadow))
    passes.append((0, 0, fill if callable(fill) else (lambda r, i, f=fill: f)))
    for ox, oy, f in passes:
        cx = x
        for i, c in enumerate(s):
            for r, row in enumerate(GLYPHS[c]):
                for col, bit in enumerate(row):
                    if bit == "1":
                        px, py = cx + col * scale + ox, y + r * scale + oy
                        d.rectangle((px, py, px + scale - 1, py + scale - 1), fill=f(r, i))
            cx += (5 + gap) * scale
    return w


def glow(im, radius, colour=None, strength=1.0):
    """A soft glow of the opaque pixels of im, returned as a new layer."""
    a = im.split()[3].filter(ImageFilter.GaussianBlur(radius))
    if strength != 1.0:
        a = a.point(lambda v: min(255, int(v * strength)))
    g = Image.new("RGBA", im.size, colour or (255, 255, 255, 255))
    g.putalpha(a)
    return g


def rounded_shadow(base, box, radius, offset=6, blur=8, alpha=150):
    sh = layer() if base.size == (W, H) else Image.new("RGBA", base.size, (0, 0, 0, 0))
    x0, y0, x1, y1 = box
    ImageDraw.Draw(sh).rounded_rectangle((x0 + offset // 2, y0 + offset, x1 + offset // 2, y1 + offset),
                                         radius=radius, fill=(0, 0, 0, alpha))
    base.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur)))


def vgrad(w, h, top, bottom):
    g = Image.new("RGBA", (1, h))
    for y in range(h):
        g.putpixel((0, y), mix(top, bottom, y / max(1, h - 1)))
    return g.resize((w, h))


def bevel(d, box, light, dark, face=None, width=2):
    x0, y0, x1, y1 = box
    if face:
        d.rectangle(box, fill=face)
    for i in range(width):
        d.line((x0 + i, y1 - i, x0 + i, y0 + i, x1 - i, y0 + i), fill=light)
        d.line((x0 + i, y1 - i, x1 - i, y1 - i, x1 - i, y0 + i), fill=dark)


def screw(d, cx, cy, r=6, fill=(110, 110, 114, 255)):
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=fill, outline=(40, 40, 44, 255))
    d.line((cx - r + 3, cy, cx + r - 3, cy), fill=(40, 40, 44, 255), width=2)


# ---------------------------------------------------------------------------------------------------------------
# Knobs (three families). Rendered 3x, rotated, then reduced.
# ---------------------------------------------------------------------------------------------------------------
KNOB_FRAMES = 127


def knob_strip(size, style, frames=KNOB_FRAMES):
    S = 3
    R = size * S
    c = R / 2
    body = Image.new("RGBA", (R, R))
    d = ImageDraw.Draw(body)
    if style == "console":                      # chunky black console knob, red pointer
        skirt, cap, ptr, knurl = (24, 24, 27), (52, 52, 57), (226, 38, 43), (70, 70, 76)
        rs, rc = .47, .36
    elif style == "tracker":                    # steel-blue bevel knob, yellow pointer
        skirt, cap, ptr, knurl = (38, 46, 70), (120, 136, 178), (255, 224, 92), (82, 96, 134)
        rs, rc = .46, .34
    else:                                       # keygen: black glass inside a neon ring
        skirt, cap, ptr, knurl = (14, 14, 20), (34, 34, 46), (255, 255, 255), (52, 52, 72)
        rs, rc = .36, .28
    d.ellipse((c - R * rs, c - R * rs, c + R * rs, c + R * rs), fill=skirt + (255,))
    for k in range(48):                          # knurled skirt
        a = math.radians(k * 7.5)
        x0, y0 = c + math.sin(a) * R * (rs - .035), c - math.cos(a) * R * (rs - .035)
        x1, y1 = c + math.sin(a) * R * (rs - .005), c - math.cos(a) * R * (rs - .005)
        d.line((x0, y0, x1, y1), fill=knurl + (255,), width=S * 2)
    cap_im = Image.new("RGBA", (R, R))
    cd = ImageDraw.Draw(cap_im)
    steps = 40
    for i in range(steps):                       # domed cap: dark rim to lighter centre
        t = i / steps
        r = R * rc * (1 - t * .9)
        col = mix(cap, tuple(min(255, v + 46) for v in cap), t ** 1.6)
        cd.ellipse((c - r, c - r - t * R * .03, c + r, c + r - t * R * .03), fill=col + (255,))
    body.alpha_composite(cap_im)
    d = ImageDraw.Draw(body)
    pl = R * (rc - .02)
    d.rounded_rectangle((c - S * 3.2, c - pl, c + S * 3.2, c - pl * .35), radius=S * 3, fill=ptr + (255,))
    if style == "keygen":
        d.ellipse((c - S * 4, c - pl - S * 2, c + S * 4, c - pl + S * 6), fill=(255, 255, 255, 255))
    # static highlight (does not rotate)
    hl = Image.new("RGBA", (R, R))
    ImageDraw.Draw(hl).ellipse((c - R * .22, c - R * .30, c + R * .10, c - R * .08), fill=(255, 255, 255, 40))
    hl = hl.filter(ImageFilter.GaussianBlur(S * 4))
    shadow = Image.new("RGBA", (R, R))
    ImageDraw.Draw(shadow).ellipse((c - R * rs, c - R * rs + S * 5, c + R * rs, c + R * rs + S * 5), fill=(0, 0, 0, 150))
    shadow = shadow.filter(ImageFilter.GaussianBlur(S * 5))
    strip = Image.new("RGBA", (size, size * frames))
    for f in range(frames):
        ang = -135 + 270 * f / (frames - 1)
        fr = Image.new("RGBA", (R, R))
        if style == "keygen":                    # value arc, copper-bar rainbow
            ring = ImageDraw.Draw(fr)
            box = (c - R * .47, c - R * .47, c + R * .47, c + R * .47)
            ring.arc(box, 135, 405, fill=(40, 34, 58, 255), width=int(R * .07))
            n = max(1, int(round((ang + 135) / 3)))
            for k in range(n):
                a0 = 135 + k * 3
                hue = k / 90
                col = hsv(.83 - .33 * hue, .85, 1.0)
                ring.arc(box, a0, a0 + 3.6, fill=col, width=int(R * .07))
        fr.alpha_composite(shadow)
        fr.alpha_composite(body.rotate(-ang, resample=Image.Resampling.BICUBIC))
        fr.alpha_composite(hl)
        strip.paste(fr.resize((size, size), Image.Resampling.LANCZOS), (0, f * size))
    return strip


def hsv(h, s, v):
    h = (h % 1.0) * 6
    i = int(h)
    f = h - i
    p, q, t = v * (1 - s), v * (1 - s * f), v * (1 - s * (1 - f))
    r, g, b = [(v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q)][i % 6]
    return (int(r * 255), int(g * 255), int(b * 255), 255)


# ---------------------------------------------------------------------------------------------------------------
# Readouts: film strips of pixel text over a window that is painted into the background.
# ---------------------------------------------------------------------------------------------------------------
INTERVALS = ["ROOT", "MIN 2", "MAJ 2", "MIN 3", "MAJ 3", "4TH", "TRITONE", "5TH", "MIN 6", "MAJ 6", "MIN 7",
             "MAJ 7", "OCTAVE"]


def interval(v):
    a = abs(v)
    if a == 24:
        return "2 OCT" + (" DN" if v < 0 else "")
    name = INTERVALS[a % 12] if a < 12 or a % 12 else "OCTAVE"
    if a > 12:
        name = "8VA+" + name
    return name + (" DN" if v < 0 and a else "")


def serial_key(v):
    if v == 0:
        return "INSERT SERIAL"
    a = (v * 7919 + 0x1A2B) & 0xFFFF
    b = (v * 104729 ^ 0xC0DE) & 0xFFFF
    return f"GC18-{a:04X}-{b:04X}"


def readout_texts(pid):
    """Frame texts for a readout: one entry per frame, frame k = normalised k/(n-1)."""
    if pid in MODE_IDS:
        return [m.upper() for m in MODES]
    lo, hi, steps, _ = RANGES[pid]
    n = steps or 101
    vals = [lo + (hi - lo) * k / (n - 1) for k in range(n)]
    vals = [int(round(v)) for v in vals]
    if pid in ("vol", "k_pwm", "k_flt", "b_clock", "b_data", "b_row", "b_tick", "b_gate", "b_bleed", "reso"):
        return [f"{v}%" for v in vals]
    if pid == "echo":
        return ["OFF" if v == 0 else f"{v}%" for v in vals]
    if pid == "echo_fb":
        return ["AUTO" if v == 0 else f"{v}%" for v in vals]
    if pid == "echo_dmp":
        return ["OFF" if v == 0 else f"{v}%" for v in vals]
    if pid == "crush":
        return ["OFF" if v == 0 else f"{16 - v} BIT" for v in vals]
    if pid == "dsamp":
        return ["OFF" if v == 0 else f"/{v + 1}" for v in vals]
    if pid == "cutoff":
        out = []
        for v in vals:
            hz = 40 * 450 ** (v / 100)
            out.append("OPEN" if v >= 100 else f"{hz / 1000:.1f}K" if hz >= 1000 else f"{int(hz)}HZ")
        return out
    if pid in ("decay", "vib"):
        return ["OFF" if v == 0 else str(v) for v in vals]
    if pid == "shape":
        return [f"#{v + 1}" for v in vals]
    if pid == "length":
        return [f"{v} ROW" + ("S" if v > 1 else "") for v in vals]
    if pid in VOL_STEPS:
        return [str(v) for v in vals]
    if pid in SHAPE_STEPS:
        return [f"#{v + 1}" for v in vals]
    if pid in PITCH_STEPS:
        return [("+" if v > 0 else "") + (f"{v:02d}" if v >= 0 else f"-{-v:02d}") for v in vals]
    if pid == "m_speed":
        return [f"{v} TK" for v in vals]
    if pid in ("ticks", "k_time", "echo_t"):
        return [f"{v} TK" for v in vals]
    if pid in ("s1", "s2", "s3", "s4"):
        return [("+" if v > 0 else "") + (f"{v:02d}" if v >= 0 else f"-{-v:02d}") for v in vals]
    if pid == "k_serial":
        return ["---" if v == 0 else f"{v:03d}" for v in vals]
    return [str(v) for v in vals]


def lcd_strip(lines_per_frame, w, h, glow_colour, glow_r=3):
    """lines_per_frame: list (one per frame) of [(text, scale, colour_or_fn, y_centre)]."""
    strip = Image.new("RGBA", (w, h * len(lines_per_frame)))
    for k, lines in enumerate(lines_per_frame):
        fr = Image.new("RGBA", (w, h))
        d = ImageDraw.Draw(fr)
        for s, scale, colour, yc in lines:
            while scale > 1 and pw(s, scale) > w - 8:
                scale -= 1
            ptext(d, (w / 2, yc), s, scale, colour, anchor="mm")
        g = glow(fr, glow_r, glow_colour, 1.4)
        out = Image.new("RGBA", (w, h))
        out.alpha_composite(g)
        out.alpha_composite(fr)
        strip.paste(out, (0, k * h))
    return strip


# ---------------------------------------------------------------------------------------------------------------
# Buttons
# ---------------------------------------------------------------------------------------------------------------
def pill(w, h, caption, on):
    """Rubber console pill (the SELECT / START family). On = red glow inside the recess."""
    S = 3
    im = Image.new("RGBA", (w * S, h * S))
    d = ImageDraw.Draw(im)
    r = h * S // 2
    d.rounded_rectangle((0, 0, w * S - 1, h * S - 1), radius=r, fill=(28, 28, 30, 255))
    body = (226, 38, 43) if on else (72, 72, 78)
    top = (246, 92, 86) if on else (98, 98, 106)
    d.rounded_rectangle((S * 3, S * 3, w * S - S * 4, h * S - S * 4), radius=r - S * 3, fill=body + (255,))
    d.rounded_rectangle((S * 6, S * 4, w * S - S * 7, h * S // 2), radius=r - S * 6, fill=top + (120,))
    im = im.resize((w, h), Image.Resampling.LANCZOS)
    d = ImageDraw.Draw(im)
    scale = 2
    ptext(d, (w / 2 + 1, h / 2 + 1), caption, scale, (255, 255, 255, 255) if on else (196, 196, 204, 255),
          anchor="mm", shadow=(0, 0, 0, 160) if on else None)
    return im


def tracker_button(w, h, caption, on, icon=None):
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    if on:
        bevel(d, (0, 0, w - 1, h - 1), (30, 36, 58, 255), (170, 186, 226, 255), (66, 80, 122, 255), 3)
        ink = (255, 224, 92, 255)
    else:
        bevel(d, (0, 0, w - 1, h - 1), (170, 186, 226, 255), (30, 36, 58, 255), (96, 110, 152, 255), 3)
        ink = (232, 236, 248, 255)
    o = 1 if on else 0
    if icon == "play":
        ptext(d, (w / 2 + o, h / 2 + o), ("> " if on else "") + caption, 3, ink, anchor="mm", shadow=(20, 24, 40, 255))
    else:
        sc = 3 if pw(caption, 3) < w - 12 else 2
        ptext(d, (w / 2 + o, h / 2 + o), caption, sc, ink, anchor="mm", shadow=(20, 24, 40, 255))
    return im


def crt_line(w, h, name, info, on):
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    green, dim, black = (124, 255, 154, 255), (58, 140, 84, 255), (6, 22, 10, 255)
    if on:
        d.rectangle((0, 2, w - 1, h - 3), fill=green)
        ptext(d, (8, h / 2), ">", 2, black, anchor="lm")
        ptext(d, (28, h / 2), name, 3, black, anchor="lm")
        ptext(d, (w - 8, h / 2), info, 2, black, anchor="rm")
    else:
        ptext(d, (28, h / 2), name, 3, dim, anchor="lm")
        ptext(d, (w - 8, h / 2), info, 2, (40, 96, 58, 255), anchor="rm")
    if on:                                       # phosphor bloom
        g = glow(im, 5, (124, 255, 154, 255), .6)
        out = Image.new("RGBA", (w, h))
        out.alpha_composite(g)
        out.alpha_composite(im)
        return out
    return im


def dip_switch(w, h, on):
    """One DIP slot: dark recess, white slider. ON = slider up (toward the printed ON)."""
    S = 3
    im = Image.new("RGBA", (w * S, h * S))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, w * S - 1, h * S - 1), radius=S * 5, fill=(10, 24, 60, 255))
    d.rounded_rectangle((S * 4, S * 4, w * S - S * 5, h * S - S * 5), radius=S * 4, fill=(16, 36, 84, 255))
    sh = h * S * .42
    y0 = S * 8 if on else h * S - S * 8 - sh
    d.rounded_rectangle((S * 8, y0 + S * 3, w * S - S * 9, y0 + sh + S * 3), radius=S * 4, fill=(0, 0, 0, 120))
    d.rounded_rectangle((S * 8, y0, w * S - S * 9, y0 + sh), radius=S * 4, fill=(246, 244, 236, 255))
    for k in range(4):
        yy = y0 + sh * (.3 + k * .13)
        d.line((S * 16, yy, w * S - S * 17, yy), fill=(196, 194, 186, 255), width=S * 2)
    return im.resize((w, h), Image.Resampling.LANCZOS)


def cartridge_strip(w, h):
    """The Chip cell: the cartridge in the slot, one label per chip."""
    labels = [((196, 40, 44), "2A03", "NTSC"), ((214, 110, 32), "2A07", "PAL"), ((122, 140, 46), "POCKET", "DMG"),
              ((120, 60, 160), "POCKET", "CGB"), ((40, 92, 176), "3-8910", "PSG"), ((24, 132, 128), "76489", "PSG"),
              ((12, 12, 16), "KEYGEN", "4CH"), ((26, 34, 96), "2612", "FM"), ((132, 100, 64), "6581", "SID"),
              ((84, 86, 92), "BEEPER", "1-BIT"), ((66, 132, 52), "BLOCK", "25")]
    strip = Image.new("RGBA", (w, h * len(labels)))
    for k, (colour, top, bottom) in enumerate(labels):
        S = 3
        im = Image.new("RGBA", (w * S, h * S))
        d = ImageDraw.Draw(im)
        bx0, by0, bx1, by1 = S * 10, S * 4, w * S - S * 10, h * S - S * 2
        d.rounded_rectangle((bx0 + S * 3, by0 + S * 5, bx1 + S * 3, by1 + S * 2), radius=S * 6, fill=(0, 0, 0, 110))
        d.rounded_rectangle((bx0, by0, bx1, by1), radius=S * 6, fill=(74, 74, 80, 255))
        d.rectangle((bx0, by0 + S * 6, bx1, by0 + S * 26), fill=(64, 64, 70, 255))
        for gx in range(bx0 + S * 10, bx1 - S * 8, S * 9):          # grip ridges
            d.rectangle((gx, by0 + S * 9, gx + S * 4, by0 + S * 23), fill=(52, 52, 58, 255))
        lx0, ly0, lx1, ly1 = bx0 + S * 9, by0 + S * 34, bx1 - S * 9, by1 - S * 12
        d.rounded_rectangle((lx0, ly0, lx1, ly1), radius=S * 3, fill=colour + (255,))
        im = im.resize((w, h), Image.Resampling.LANCZOS)
        d = ImageDraw.Draw(im)
        lx0, ly0, lx1, ly1 = lx0 // S, ly0 // S, lx1 // S, ly1 // S
        if top == "KEYGEN":                       # copper bars on the label
            for i in range(ly0 + 2, ly1 - 1, 2):
                c = hsv((i - ly0) / (ly1 - ly0) * .8 + .55, .8, .55)
                d.line((lx0 + 2, i, lx1 - 2, i), fill=c)
        ink = (255, 255, 255, 255)
        ptext(d, ((lx0 + lx1) / 2, ly0 + 14), "CHIP//CORE", 1, (255, 255, 255, 200), anchor="mm")
        sc = 3 if pw(top, 3) <= lx1 - lx0 - 10 else 2
        ptext(d, ((lx0 + lx1) / 2, (ly0 + ly1) / 2 + 2), top, sc, ink, anchor="mm", shadow=(0, 0, 0, 150))
        ptext(d, ((lx0 + lx1) / 2, ly1 - 12), bottom, 2, (255, 255, 255, 220), anchor="mm")
        strip.paste(im, (0, k * h))
    return strip


# ---------------------------------------------------------------------------------------------------------------
# Shared header
# ---------------------------------------------------------------------------------------------------------------
def chrome(r, i):
    return [(255, 255, 255), (236, 238, 246), (206, 210, 226), (150, 156, 184), (214, 196, 160), (246, 222, 170),
            (255, 246, 214)][r] + (255,)


def logo(d, x, y, scale, slash=(226, 38, 43, 255)):
    w = 0
    for part, fill in (("CHIP", chrome), ("//", slash), ("CORE", chrome)):
        w += ptext(d, (x + w, y), part, scale, fill, shadow=(0, 0, 0, 200), sdx=scale) + scale
    return w


_GREASY = None


def greasy_alpha(w=None, h=None):
    """The Greasy.wtf logo (dripping Greasy script and the .wtf crate) as an L mask, w pixels wide or h tall. It comes
    from greasy_wtf.png beside this file, so the panel shows through the crate's lattice."""
    global _GREASY
    if _GREASY is None:
        _GREASY = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "greasy_wtf.png")).convert("L")
    if h is None:
        h = w * _GREASY.height / _GREASY.width
    h = max(1, int(round(h)))
    w = max(1, int(round(_GREASY.width * h / _GREASY.height)))
    return _GREASY.resize((w, h), Image.LANCZOS)


def greasy_mark(im, x, y, h, col, a=255, anchor="lt"):
    """Our mark, the Greasy.wtf logo, h pixels tall in one ink col, laid on im (RGB or RGBA). anchor is two letters,
    l/m/r then t/m/b, for the point x, y. Returns the box it took (x0, y0, w, h)."""
    m = greasy_alpha(h=h)
    w, h = m.size
    if a < 255:
        m = m.point(lambda v: v * a // 255)
    x0 = int(round(x - {"l": 0, "m": w / 2, "r": w}[anchor[0]]))
    y0 = int(round(y - {"t": 0, "m": h / 2, "b": h}[anchor[1]]))
    if im.mode == "RGBA":
        lay = Image.new("RGBA", (w, h), tuple(col[:3]) + (0,))
        lay.putalpha(m)
        im.alpha_composite(lay, (x0, y0))
    else:
        im.paste(tuple(col[:3]), (x0, y0, x0 + w, y0 + h), m)
    return x0, y0, w, h


def header(im, title, subtitle, dark=(20, 20, 23)):
    d = ImageDraw.Draw(im)
    im.alpha_composite(vgrad(W, 64, dark + (255,), tuple(max(0, v - 8) for v in dark) + (255,)), (0, 0))
    d.line((0, 63, W, 63), fill=(0, 0, 0, 255), width=2)
    d.line((0, 65, W, 65), fill=(255, 255, 255, 24))
    logo(d, 24, 14, 4)
    d.line((356, 16, 356, 50), fill=(70, 70, 78, 255), width=2)
    ptext(d, (378, 18), title, 3, (238, 236, 230, 255))
    text(d, (379, 50), subtitle, 16, (150, 150, 160, 255))
    # our mark: the Greasy.wtf logo in the red of the logo's slash, right-aligned before the power LED
    greasy_mark(im, W - 40, 33, 42, (226, 38, 43), anchor="rm")
    d = ImageDraw.Draw(im)
    d.ellipse((W - 26, 26, W - 14, 38), fill=(226, 38, 43, 255))         # power LED
    led = layer()
    ImageDraw.Draw(led).ellipse((W - 30, 22, W - 10, 42), fill=(255, 60, 60, 120))
    im.alpha_composite(led.filter(ImageFilter.GaussianBlur(4)))


# ---------------------------------------------------------------------------------------------------------------
# Page backgrounds and their widget plans.
#   plan entries: dict(pid, cell=(x,y,w,h), knob=(asset, rect) | None, readout=(asset, rect) | None,
#                      buttons=[(on, off, rect, id, n)], overlay=name)
# ---------------------------------------------------------------------------------------------------------------
PLASTIC = (204, 200, 190)
INK = (40, 40, 44, 255)


def main_page(params, assets):
    im = Image.new("RGBA", (W, H), (16, 16, 18, 255))
    # console deck: warm grey plastic with a dark ribbed band at the back
    im.alpha_composite(vgrad(W, H - 64, (212, 208, 198, 255), (186, 182, 172, 255)), (0, 64))
    d = ImageDraw.Draw(im)
    header(im, "SOUND SYSTEM", "Pick a chip on the screen, then shape its voice")
    d = ImageDraw.Draw(im)
    # CRT monitor
    rounded_shadow(im, (20, 78, 404, 612), 22, 8, 10, 170)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((20, 78, 404, 612), radius=22, fill=(44, 44, 48, 255))
    d.rounded_rectangle((24, 82, 400, 608), radius=20, outline=(70, 70, 76, 255), width=2)
    sx0, sy0, sx1, sy1 = 40, 96, 384, 520
    scr = Image.new("RGBA", (sx1 - sx0, sy1 - sy0), (6, 20, 10, 255))
    sd = ImageDraw.Draw(scr)
    for y in range(0, sy1 - sy0, 3):
        sd.line((0, y, sx1 - sx0, y), fill=(0, 0, 0, 90))
    vign = Image.new("L", scr.size, 0)
    ImageDraw.Draw(vign).rounded_rectangle((14, 14, scr.width - 14, scr.height - 14), radius=40, fill=255)
    vign = vign.filter(ImageFilter.GaussianBlur(22))
    dark = Image.new("RGBA", scr.size, (0, 0, 0, 200))
    dark.putalpha(Image.eval(vign, lambda v: 200 - int(v * 200 / 255)))
    scr.alpha_composite(dark)
    sd = ImageDraw.Draw(scr)
    green = (124, 255, 154, 255)
    ptext(sd, (scr.width / 2, 22), "SELECT SOUND CHIP", 2, green, anchor="mm")
    sd.line((18, 38, scr.width - 18, 38), fill=(58, 140, 84, 255), width=2)
    ptext(sd, (scr.width / 2, scr.height - 22), "TAP A LINE  *  Q-LINK 6", 2, (58, 140, 84, 255), anchor="mm")
    mask = Image.new("L", scr.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, scr.width - 1, scr.height - 1), radius=26, fill=255)
    im.paste(scr, (sx0, sy0), mask)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((sx0 - 2, sy0 - 2, sx1 + 2, sy1 + 2), radius=28, outline=(18, 18, 20, 255), width=4)
    gl = layer()                                  # glass highlight
    ImageDraw.Draw(gl).rounded_rectangle((sx0 + 16, sy0 + 10, sx1 - 120, sy0 + 70), radius=24, fill=(255, 255, 255, 18))
    im.alpha_composite(gl.filter(ImageFilter.GaussianBlur(6)))
    d = ImageDraw.Draw(im)
    ptext(d, (44, 556), "CHIP//CORE", 2, (150, 150, 158, 255))
    text(d, (45, 586), "COLOUR MONITOR  •  MODEL GC-18", 15, (130, 130, 138, 255))
    for i in range(6):                            # speaker grille
        d.rounded_rectangle((268 + i * 18, 548, 278 + i * 18, 594), radius=4, fill=(26, 26, 28, 255))
    # CRT menu lines (radio buttons bound to Chip)
    menu = []
    info = ["1.79M", "1.66M", "4.19M", "4.19M", "2.00M", "3.58M", "50HZ", "7.67M", "0.99M", "1 BIT", "20 TPS"]
    names = ["2A03 NTSC", "2A07 PAL", "POCKET DMG", "POCKET CGB", "3-8910", "76489", "KEYGEN", "2612 FM", "6581",
             "BEEPER", "BLOCK 25"]
    n = len(names)
    lw, lh = sx1 - sx0 - 24, 31
    for k in range(n):
        on, off = f"crt_{k}_on.png", f"crt_{k}_off.png"
        assets[on], assets[off] = crt_line(lw, lh, names[k], info[k], True), crt_line(lw, lh, names[k], info[k], False)
        menu.append((on, off, (sx0 + 12, sy0 + 44 + k * 32, lw, lh), k, n))
    # Q-Link rows on the right
    xs, cw, ys, ch = (424, 636, 848, 1060), 198, (98, 374), 230
    for r, (y, title) in enumerate(zip(ys, ("VOICE", "HARDWARE"))):
        ptext(d, (426, y - 16), title, 2, (70, 68, 64, 255), anchor="lm")
        ptext(d, (1256, y - 16), f"Q-LINK BANK {r + 1}", 2, (120, 116, 108, 255), anchor="rm")
    plan = []
    knob, kr = "knob_console.png", 112
    for i, pid in enumerate(ids_of("MAIN")):
        x, y = xs[i % 4], ys[i // 4]
        cell = (x, y, cw, ch)
        # recessed plate
        d.rounded_rectangle((x, y, x + cw - 1, y + ch - 1), radius=10, fill=(178, 174, 164, 255))
        d.rounded_rectangle((x + 2, y + 2, x + cw - 3, y + ch - 3), radius=9, fill=(196, 192, 182, 255),
                            outline=(160, 156, 146, 255))
        d.line((x + 10, y + 2, x + cw - 11, y + 2), fill=(232, 228, 218, 255), width=2)
        name = params[pid].name.upper()
        ptext(d, (x + 14, y + 20), name, 2, INK, anchor="lm")
        text(d, (x + cw - 12, y + 20), f"{params[pid].index:02d}", 15, (128, 124, 116, 255), anchor="rm")
        entry = dict(pid=pid, cell=cell, overlay="knob overlay")
        if pid in ("vol", "level", "shape", "decay", "noise"):
            kx, ky = x + (cw - kr) // 2, y + 40
            # printed scale around the knob
            for t in range(11):
                a = math.radians(-135 + 27 * t)
                cx, cy = kx + kr / 2, ky + kr / 2
                r0, r1 = kr / 2 + 4, kr / 2 + (11 if t in (0, 5, 10) else 8)
                d.line((cx + math.sin(a) * r0, cy - math.cos(a) * r0, cx + math.sin(a) * r1, cy - math.cos(a) * r1),
                       fill=INK, width=2)
            lx0, ly0 = x + 22, y + ch - 58
            d.rounded_rectangle((lx0, ly0, x + cw - 23, y + ch - 14), radius=6, fill=(14, 26, 16, 255),
                                outline=(120, 116, 108, 255), width=2)
            entry["knob"] = (knob, (kx - x, ky - y, kr, kr))
            entry["readout"] = (f"lcd_{pid}.png", (lx0 - x + 4, ly0 - y + 3, cw - 52, 38))
            assets.setdefault(f"lcd_{pid}.png", lcd_strip([[(t, 4, (124, 255, 154, 255), 19)]
                                                          for t in readout_texts(pid)], cw - 52, 38,
                                                         (60, 255, 120, 255), 3))
        elif pid == "chip":
            entry["knob"] = ("cart_strip.png", ((cw - 160) // 2, 38, 160, 184))
            entry["drag"] = "Vertical"
        elif pid in ("lane", "stack"):
            opts = params[pid].choices
            n = len(opts)
            bw, bh = 158, 42
            top = y + 52 if n == 3 else y + 74
            btns = []
            for k, o in enumerate(opts):
                on, off = f"pill_{pid}_{k}_on.png", f"pill_{pid}_{k}_off.png"
                assets[on], assets[off] = pill(bw, bh, o.upper(), True), pill(bw, bh, o.upper(), False)
                btns.append((on, off, ((cw - bw) // 2, top - y + k * (bh + 16), bw, bh), k, n))
            entry["buttons"] = btns
            entry["overlay"] = None
            hint = "Which channel the keys play" if pid == "lane" else "One chip, or two stacked"
            text(d, (x + cw / 2, y + ch - 14), hint, 14, (110, 106, 98, 255), anchor="mm")
        plan.append(entry)
    rects = [f"{xs[0] - 6} {y - 6} {xs[3] + cw - xs[0] + 12} {ch + 12}" for y in ys]
    extra = [dict(pid="chip", cell=(sx0, sy0, sx1 - sx0, sy1 - sy0), buttons=[(a, b, (r[0] - sx0, r[1] - sy0, r[2], r[3]), k, n)
                                                                         for a, b, r, k, n in menu],
                  overlay=None, focus=False)]
    return im, plan, extra, rects


def arp_page(params, assets):
    """The pattern editor, three Q-Link rows: pitch table, replay clock, chord arp + vibrato."""
    face, light, darkc = (74, 86, 124, 255), (150, 166, 210, 255), (18, 22, 36, 255)
    yellow, pale = (255, 224, 92, 255), (200, 210, 236, 255)
    im = Image.new("RGBA", (W, H), (32, 38, 60, 255))
    header(im, "ARPEGGIATOR", "Old chips had 3 or 4 channels: chords were notes taking turns, one per tick", (22, 26, 42))
    d = ImageDraw.Draw(im)
    xs, cw = (30, 339, 649, 958), 292
    ys, chs = (92, 286, 456), (172, 150, 158)
    for r, (y, title) in enumerate(zip(ys, ("PITCH TABLE", "REPLAY CLOCK", "CHORD ARP AND VIBRATO"))):
        ptext(d, (32, y - 12), title, 2, yellow, anchor="lm")
        ptext(d, (1250, y - 12), f"Q-LINK BANK {r + 1}", 2, light, anchor="rm")
    fader_h = chs[0] - 50
    assets["fader_step.png"] = fader_strip(64, fader_h)
    hints = {"length": "ROWS IN THE TABLE", "ticks": "TICKS PER STEP", "vib": "DEPTH / 8 SEMI", "vib_spd": "TRACKER SPEED"}
    plan = []
    for i, pid in enumerate(ids_of("ARP")):
        x, y, ch = xs[i % 4], ys[i // 4], chs[i // 4]
        bevel(d, (x, y, x + cw - 1, y + ch - 1), light, darkc, face, 3)
        bevel(d, (x + 8, y + 7, x + cw - 9, y + 31), darkc, light, (52, 62, 94, 255), 2)
        entry = dict(pid=pid, cell=(x, y, cw, ch), overlay="knob overlay")
        if pid.startswith("s") and len(pid) == 2:
            n = int(pid[1])
            ptext(d, (x + 18, y + 19), f"ROW {n - 1:02d}", 2, (255, 255, 255, 255), anchor="lm")
            ptext(d, (x + cw - 18, y + 19), f"STEP {n}", 2, light, anchor="rm")
            px0, py0, px1, py1 = x + 98, y + 40, x + cw - 14, y + ch - 10
            d.rectangle((px0, py0, px1, py1), fill=(6, 8, 14, 255))
            bevel(d, (px0, py0, px1, py1), darkc, light, None, 2)
            fx0 = x + 16
            d.rectangle((fx0, y + 40, fx0 + 70, y + ch - 10), fill=(24, 28, 44, 255))
            bevel(d, (fx0, y + 40, fx0 + 70, y + ch - 10), darkc, light, None, 2)
            for t in range(9):
                yy = y + 48 + t * (ch - 66) / 8
                d.line((fx0 + 6, yy, fx0 + (20 if t % 4 else 26), yy), fill=light, width=2)
            entry["knob"] = ("fader_step.png", (fx0 - x + 3, 44, 64, fader_h))
            entry["drag"] = "Vertical"
            entry["overlay"] = "pitch overlay"
            rw, rh = px1 - px0 - 8, py1 - py0 - 8
            entry["readout"] = (f"step_{pid}.png", (px0 - x + 4, py0 - y + 4, rw, rh))
            frames = []
            for t, v in zip(readout_texts(pid), range(-24, 25)):
                col = yellow if v else (232, 236, 248, 255)
                frames.append([(t, 6, col, rh * .42), (interval(v), 2, (150, 220, 255, 255), rh * .84)])
            assets[f"step_{pid}.png"] = lcd_strip(frames, rw, rh, (255, 200, 60, 255), 3)
        else:
            ptext(d, (x + 18, y + 19), params[pid].name.upper(), 2, (255, 255, 255, 255), anchor="lm")
            ptext(d, (x + cw - 18, y + 19), f"{params[pid].index:02X}", 2, light, anchor="rm")
            if pid in hints:
                kr = 92
                entry["knob"] = ("knob_tracker_s.png", (16, 40, kr, kr))
                wx0, wy0, wx1 = x + 124, y + 54, x + cw - 16
                d.rectangle((wx0, wy0, wx1, wy0 + 56), fill=(6, 8, 14, 255))
                bevel(d, (wx0, wy0, wx1, wy0 + 56), darkc, light, None, 2)
                entry["readout"] = (f"lcd_{pid}.png", (wx0 - x + 4, wy0 - y + 4, wx1 - wx0 - 8, 48))
                assets[f"lcd_{pid}.png"] = lcd_strip([[(t, 4, yellow, 24)] for t in readout_texts(pid)],
                                                     wx1 - wx0 - 8, 48, (255, 200, 60, 255), 3)
                ptext(d, (x + cw / 2 + 50, y + ch - 18), hints[pid], 1, pale, anchor="mm")
            elif pid in ("clock", "arp_mode", "arp_ord"):
                opts = {"clock": ["PAL", "NTSC", "HOST", "FAST", "GAME", "10 HZ"],
                        "arp_mode": ["TABLE", "CHORD", "CHORD x2", "CHORD x3"],
                        "arp_ord": ["UP", "DOWN", "UP/DN", "PLAYED", "RANDOM"]}[pid]
                cols = 3 if len(opts) != 4 else 2
                rows = (len(opts) + cols - 1) // cols
                gap = 6
                bw = (cw - 24 - gap * (cols - 1)) // cols
                bh = (ch - 50 - gap * (rows - 1)) // rows
                btns = []
                for k, o in enumerate(opts):
                    on, off = f"trk_{pid}_{k}_on.png", f"trk_{pid}_{k}_off.png"
                    assets[on], assets[off] = tracker_button(bw, bh, o, True), tracker_button(bw, bh, o, False)
                    btns.append((on, off, (12 + (k % cols) * (bw + gap), 40 + (k // cols) * (bh + gap), bw, bh), k, len(opts)))
                entry["buttons"], entry["overlay"] = btns, None
            else:  # run
                on, off = "trk_run_on.png", "trk_run_off.png"
                assets[on], assets[off] = tracker_button(260, 64, "PLAYING", True, "play"), \
                    tracker_button(260, 64, "STOPPED", False, "play")
                entry["buttons"], entry["overlay"] = [(on, off, (16, 40, 260, 64), 1, 1)], None
                ptext(d, (x + cw / 2, y + ch - 26), "ON = TABLE OR CHORD ARP", 1, pale, anchor="mm")
                ptext(d, (x + cw / 2, y + ch - 12), "OFF = PLAIN NOTES", 1, light, anchor="mm")
        plan.append(entry)
    rects = [f"{xs[0] - 6} {y - 6} {xs[3] + cw - xs[0] + 12} {ch + 12}" for y, ch in zip(ys, chs)]
    return im, plan, [], rects


def starfield(im, seed, box, n):
    rnd = random.Random(seed)
    d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = box
    for _ in range(n):
        x, y = rnd.randint(x0, x1), rnd.randint(y0, y1)
        b = rnd.choice((60, 90, 130, 180, 255))
        if b == 255 and rnd.random() < .3:
            d.line((x - 2, y, x + 2, y), fill=(255, 255, 255, 160))
            d.line((x, y - 2, x, y + 2), fill=(255, 255, 255, 160))
        d.point((x, y), fill=(b, b, min(255, b + 30), 255))


CHIP_INFO = {   # what each chip is, in one line for the CHIP page (UI only)
    "2A03 NTSC": "2 PULSES + TRIANGLE + NOISE. TONE = PULSES, COLOR = TRIANGLE, NOISE = NOISE",
    "2A07 PAL": "THE SAME CHIP ON A PAL CLOCK: A LITTLE FLATTER, A LITTLE SLOWER",
    "Pocket DMG": "2 PULSES + 4-BIT WAVE RAM + NOISE. COLOR = WAVE CHANNEL",
    "Pocket CGB": "THE COLOUR HANDHELD: SAME CHANNELS, CLEANER OUTPUT",
    "3-8910": "3 SQUARES, ONE SHARED NOISE, ONE SHARED ENVELOPE. COLOR = BUZZER",
    "76489": "3 SQUARES + NOISE, NO ENVELOPE AT ALL. THE PLAINEST CHIP",
    "Keygen": "4-CHANNEL TRACKER SYNTH, WAVES REBUILT EVERY TICK. NOISE = DRUMS",
    "2612 FM": "4-OPERATOR FM, 9-BIT DAC. COLOR = CH3 METAL, NOISE = DAC DRUMS",
    "6581": "3 VOICES, ADSR, ONE RESONANT FILTER. COLOR = COMBINED WAVES",
    "Beeper": "ONE BIT, NO VOLUME. TONE = NOTES TAKE TURNS, COLOR = PIN PULSES",
    "Block 25": "25-KEY NOTE BLOCKS ON 20 HZ GAME TICKS. NOTES RING, KEYS DON'T STOP THEM",
}


def chip_controls():
    path = PROJECT / "build/chip_controls.json"
    if not path.is_file():
        raise SystemExit("Missing build/chip_controls.json: run tools/build_all.py (it builds tools/dump_controls.cpp).")
    data = json.loads(path.read_text(encoding="utf-8"))
    if [c["name"] for c in data["chips"]] != CHIPS:
        raise ValueError("build/chip_controls.json chip list differs from make_skin.CHIPS")
    return data


def chip_enable(chips_of_family, n, chip):
    """Handle that is valid only while Chip (its handle) is one of these (contiguous) choices."""
    lo, hi = min(chips_of_family), max(chips_of_family)
    if hi - lo + 1 != len(chips_of_family):
        raise ValueError("a register family must be contiguous chips")
    return f"IndexedEnabling/{lo}/{n}/{chip}" if lo == hi else f"RangedEnabling/{lo}/{hi}/{n}/{chip}"


def chip_page(params, assets):
    """The keygen window, now the CHIP page: the eight registers follow the selected chip."""
    data = chip_controls()
    fams = data["families"]
    chips_of = {}
    for k, c in enumerate(data["chips"]):
        chips_of.setdefault(c["family"], []).append(k)
    nchips = len(CHIPS)
    im = Image.new("RGBA", (W, H), (4, 4, 10, 255))
    starfield(im, 18, (0, 0, W, H), 520)
    d = ImageDraw.Draw(im)
    for hue, yc in [(0.00, 12), (0.08, 30), (0.58, 50), (0.75, 68)]:          # copper bars behind the logo
        for k in range(-7, 8):
            v = 1 - abs(k) / 8
            c = hsv(hue, .85, .25 + .75 * v)
            d.line((0, yc + k, W, yc + k), fill=c[:3] + (int(120 + 135 * v),))
    shade = layer()
    ImageDraw.Draw(shade).rectangle((0, 0, W, 86), fill=(0, 0, 0, 70))
    im.alpha_composite(shade)
    lg = layer()
    ld = ImageDraw.Draw(lg)
    lw = pw("CHIP//CORE", 7) + 7
    lx = 40
    logo(ld, lx, 16, 7)
    ptext(ld, (lx + lw + 26, 64), "V0.3 [GC-18]  REGISTER EDITOR", 1, (200, 200, 220, 255))
    im.alpha_composite(glow(lg, 6, (255, 255, 255, 255), .35))
    im.alpha_composite(lg)
    d = ImageDraw.Draw(im)
    ptext(d, (20, 98), "-=[ GREASYCRATEZ PRESENTS ]=-", 1, (160, 160, 190, 255), anchor="lm")
    wx0, wy0, wx1, wy1 = 18, 108, W - 18, 594
    win = layer()
    ImageDraw.Draw(win).rectangle((wx0, wy0, wx1, wy1), fill=(10, 10, 24, 215))
    im.alpha_composite(win)
    d = ImageDraw.Draw(im)
    for k, c in enumerate(((255, 60, 200), (120, 80, 255), (60, 220, 255))):
        d.rectangle((wx0 - k, wy0 - k, wx1 + k, wy1 + k), outline=c + (200 - k * 50,))
    xs, cw, ys, ch = (30, 339, 649, 958), 292, (136, 376), 204
    ptext(d, (1248, ys[1] - 14), "Q-LINK BANK 2", 2, (130, 130, 170, 255), anchor="rm")
    ptext(d, (34, ys[0] - 14), "REGISTERS", 2, lambda rr, i: hsv(.85 - i * .02, .6, 1.0), anchor="lm")
    ptext(d, (34, ys[1] - 14), "REGISTERS", 2, lambda rr, i: hsv(.85 - i * .02, .6, 1.0), anchor="lm")
    extra = []
    # Chip name in the header: one radio image per chip, only the selected one is drawn (a tap re-selects it).
    nw, nh = 560, 44
    btns = []
    for k, name in enumerate(CHIPS):
        img = Image.new("RGBA", (nw, nh))
        ptext(ImageDraw.Draw(img), (0, nh / 2), name.upper(), 5,
              lambda r, i: hsv(.5 + r * .05 + i * .04, .7, 1.0), anchor="lm", shadow=(0, 0, 0, 255), sdx=3)
        assets[f"chipname_{k}.png"] = img
        btns.append((f"chipname_{k}.png", "blank_name.png", (0, 0, nw, nh), k, nchips))
    assets["blank_name.png"] = Image.new("RGBA", (nw, nh))
    extra.append(dict(pid="chip", cell=(lx + lw + 24, 14, nw, nh), buttons=btns, overlay=None, focus=False))
    # Row 1's bank: KEYGEN shows its classic controls there, and those sit on Q-Link bank 3.
    bw_, bh_ = 220, 16
    for n in (1, 3):
        img = Image.new("RGBA", (bw_, bh_))
        ptext(ImageDraw.Draw(img), (bw_, bh_ / 2), f"Q-LINK BANK {n}", 2, (130, 130, 170, 255), anchor="rm")
        assets[f"bank{n}.png"] = img
    btns = [(f"bank{3 if name == 'Keygen' else 1}.png", "blank_bank.png", (0, 0, bw_, bh_), k, nchips)
            for k, name in enumerate(CHIPS)]
    assets["blank_bank.png"] = Image.new("RGBA", (bw_, bh_))
    extra.append(dict(pid="chip", cell=(1248 - bw_, ys[0] - 15 - bh_ // 2, bw_, bh_), buttons=btns, overlay=None, focus=False))
    # One-line explanation of the chip, under the window.
    iw, ih = W - 40, 18
    btns = []
    for k, name in enumerate(CHIPS):
        img = Image.new("RGBA", (iw, ih))
        ptext(ImageDraw.Draw(img), (iw / 2, ih / 2), CHIP_INFO[name], 2,
              lambda r, i: hsv(i * .012, .6, 1.0), anchor="mm", shadow=(0, 0, 0, 255))
        assets[f"chipinfo_{k}.png"] = img
        btns.append((f"chipinfo_{k}.png", "blank_info.png", (0, 0, iw, ih), k, nchips))
    assets["blank_info.png"] = Image.new("RGBA", (iw, ih))
    extra.append(dict(pid="chip", cell=(20, 603, iw, ih), buttons=btns, overlay=None, focus=False))
    # The eight register cells: plates painted once; per-chip title, hint, knob and readout drawn on top.
    cells = [(xs[i % 4], ys[i // 4]) for i in range(8)]
    for x, y in cells:
        cell = layer()
        ImageDraw.Draw(cell).rectangle((x, y, x + cw - 1, y + ch - 1), fill=(22, 18, 44, 200))
        im.alpha_composite(cell)
        d = ImageDraw.Draw(im)
        d.rectangle((x, y, x + cw - 1, y + ch - 1), outline=(96, 70, 170, 255))
        d.line((x, y, x + cw - 1, y), fill=(255, 90, 210, 255), width=2)
        fx0, fy0, fx1, fy1 = x + 140, y + 70, x + cw - 14, y + 134
        d.rectangle((fx0, fy0, fx1, fy1), fill=(0, 0, 0, 255), outline=(96, 70, 170, 255))
    rw, rh = 138 - 4, 64 - 4
    tw, th = cw - 24, 20
    hw, hh = cw - 24, 12
    kg = CHIPS.index("Keygen")
    classic = ["k_serial", "k_pwm", "k_flt", "k_time"]
    classic_names = ["SERIAL", "PWM DEPTH", "FILTER SWEEP", "SWEEP TIME"]
    classic_hints = ["0 = NO PERFORMANCE LIST", "PULSE WIDTH SWEEP", "WAVE FILTER SWEEP", "TICKS PER SWEEP"]
    for slot, (x, y) in enumerate(cells):
        # titles and hints: per chip, radio images bound to Chip
        tb, hb = [], []
        for k, name in enumerate(CHIPS):
            f = fams[data["chips"][k]["family"]][slot]
            if k == kg and slot < 4:
                title, hint = classic_names[slot], classic_hints[slot]
            elif f:
                title, hint = f["label"], f["hint"]
            else:
                title, hint = "NO REGISTER", f"THE {name.upper()} HAS NOTHING HERE"
            t = Image.new("RGBA", (tw, th))
            ptext(ImageDraw.Draw(t), (0, th / 2), title, 2, (255, 255, 255, 255) if title != "NO REGISTER" else (90, 84, 130, 255),
                  anchor="lm", shadow=(80, 0, 90, 255))
            h = Image.new("RGBA", (hw, hh))
            ptext(ImageDraw.Draw(h), (hw, hh / 2), hint, 1, (150, 140, 200, 255), anchor="rm")
            assets[f"reg_t{slot}_{k}.png"], assets[f"reg_h{slot}_{k}.png"] = t, h
            tb.append((f"reg_t{slot}_{k}.png", "blank_t.png", (0, 0, tw, th), k, nchips))
            hb.append((f"reg_h{slot}_{k}.png", "blank_h.png", (0, 0, hw, hh), k, nchips))
        extra.append(dict(pid="chip", cell=(x + 14, y + 8, tw, th), buttons=tb, overlay=None, focus=False))
        extra.append(dict(pid="chip", cell=(x + 12, y + ch - 20, hw, hh), buttons=hb, overlay=None, focus=False))
        # the controls: one per register family that wires this slot, visible only for its chips
        for fam, chips in sorted(chips_of.items()):
            f = fams[fam][slot]
            if fam == data["chips"][kg]["family"] and slot < 4:
                pid = classic[slot]
                entry = dict(pid=pid, cell=(x, y + 30, cw, ch - 52), overlay="knob overlay",
                             when=[chip_enable(chips, nchips, params['chip'].handle)])
                entry["knob"] = ("knob_keygen.png", (10, 12, 120, 120))
                entry["readout"] = (f"lcd_{pid}.png", (142, 42, rw, rh))
                texts = readout_texts(pid)
                if pid == "k_serial":
                    frames = [[(t, 4, lambda r, i: hsv(.48 + r * .03, .65, 1.0), 20),
                               (serial_key(v), 1, (255, 90, 210, 255), 46)] for t, v in zip(texts, range(256))]
                else:
                    frames = [[(t, 5, lambda r, i: hsv(.48 + r * .03, .6, 1.0), rh / 2)] for t in texts]
                assets[f"lcd_{pid}.png"] = lcd_strip(frames, rw, rh, (60, 200, 255, 255), 3)
                extra.append(entry)
                continue
            if not f:
                continue
            pid = MACROS[slot]
            fn = f"reg_{fam}_{slot}.png"
            assets[fn] = lcd_strip([[(t, 4 if len(t) <= 5 else 3, lambda r, i: hsv(.48 + r * .03, .6, 1.0), rh / 2)]
                                    for t in f["values"]], rw, rh, (60, 200, 255, 255), 3)
            extra.append(dict(pid=pid, cell=(x, y + 30, cw, ch - 52), overlay="knob overlay",
                              when=[chip_enable(chips, nchips, params['chip'].handle)],
                              knob=("knob_keygen.png", (10, 12, 120, 120)), readout=(fn, (142, 42, rw, rh))))
    assets["blank_t.png"], assets["blank_h.png"] = Image.new("RGBA", (tw, th)), Image.new("RGBA", (hw, hh))
    rects = [f"{xs[0] - 6} {y - 6} {xs[3] + cw - xs[0] + 12} {ch + 12}" for y in ys] + \
            [f"{xs[0] - 6} {ys[0] - 6} {xs[3] + cw - xs[0] + 12} {ch + 12}"]
    return im, [], extra, rects


# ---------------------------------------------------------------------------------------------------------------
# MACRO and MACRO 2 (0.4.0): three 8-step lanes, the way tracker drivers' instrument macros worked
# ---------------------------------------------------------------------------------------------------------------
MAC_FACE, MAC_LIGHT, MAC_DARK = (40, 84, 76, 255), (140, 214, 190, 255), (8, 30, 26, 255)
MAC_GREEN, MAC_PALE = (120, 255, 190, 255), (196, 234, 222, 255)


def macro_band(d, assets, params, ids, y, h, title, kind, plan, rects):
    """One lane: eight stepped faders in two Q-Link groups of four, each fader over a readout."""
    cw, gap_x, group_gap, x0 = 146, 4, 24, 30
    ptext(d, (32, y - 12), title, 2, MAC_GREEN, anchor="lm")
    frames = {"vol": 16, "pitch": 49, "shape": 4}[kind]
    fader_h = h - 40 - 62
    key = f"mfader_{kind}.png"
    if key not in assets:
        assets[key] = fader_strip(64, fader_h, frames)
        colour = {"vol": MAC_GREEN, "pitch": (255, 224, 92, 255), "shape": (255, 150, 90, 255)}[kind]
        rows = []
        for t, v in zip(readout_texts(ids[0]), range(frames)):
            lines = [(t, 4, colour if (kind != "pitch" or t.strip("+-0")) else (232, 236, 248, 255), 17)]
            if kind == "vol":
                lines.append((f"{round(v / 15 * 100)}%", 1, (150, 220, 190, 255), 42))
            elif kind == "pitch":
                lines.append((interval(v - 24), 1, (150, 220, 255, 255), 42))
            else:
                lines.append(("SHAPE", 1, (255, 190, 150, 255), 42))
            rows.append(lines)
        assets[f"mlcd_{kind}.png"] = lcd_strip(rows, cw - 24, 52, (120, 255, 190, 255) if kind == "vol" else (255, 200, 60, 255), 3)
    for i, pid in enumerate(ids):
        grp, k = divmod(i, 4)
        x = x0 + grp * (4 * (cw + gap_x) + group_gap) + k * (cw + gap_x)
        bevel(d, (x, y, x + cw - 1, y + h - 1), MAC_LIGHT, MAC_DARK, MAC_FACE, 3)
        bevel(d, (x + 8, y + 7, x + cw - 9, y + 31), MAC_DARK, MAC_LIGHT, (30, 62, 56, 255), 2)
        ptext(d, (x + cw / 2, y + 19), f"STEP {i + 1}", 2, (255, 255, 255, 255), anchor="mm")
        fx = x + (cw - 64) // 2
        d.rectangle((fx - 10, y + 40, fx + 73, y + 40 + fader_h), fill=(14, 40, 35, 255))
        bevel(d, (fx - 10, y + 40, fx + 73, y + 40 + fader_h), MAC_DARK, MAC_LIGHT, None, 2)
        for t in range(9):
            yy = y + 48 + t * (fader_h - 16) / 8
            d.line((fx - 4, yy, fx + (2 if t % 4 else 8), yy), fill=MAC_LIGHT, width=2)
        d.rectangle((x + 10, y + h - 56, x + cw - 11, y + h - 6), fill=(6, 14, 12, 255))
        bevel(d, (x + 10, y + h - 56, x + cw - 11, y + h - 6), MAC_DARK, MAC_LIGHT, None, 2)
        entry = dict(pid=pid, cell=(x, y, cw, h), overlay="pitch overlay" if kind == "pitch" else "knob overlay",
                     drag="Vertical", knob=(key, (fx - x, 40, 64, fader_h)),
                     readout=(f"mlcd_{kind}.png", (12, h - 54, cw - 24, 52 - 0)))
        plan.append(entry)
    for grp in range(2):
        gx = x0 + grp * (4 * (cw + gap_x) + group_gap)
        rects.append(f"{gx - 6} {y - 6} {4 * (cw + gap_x) - gap_x + 12} {h + 12}")


def macro_page(params, assets):
    im = Image.new("RGBA", (W, H), (18, 44, 40, 255))
    header(im, "MACRO LANES", "Volume and pitch per note: 8 steps, one step every Macro Speed ticks (set on MACRO 2)", (14, 30, 28))
    d = ImageDraw.Draw(im)
    plan, rects = [], []
    macro_band(d, assets, params, VOL_STEPS, 96, 250, "VOLUME LANE  0 = SILENT, 15 = FULL LEVEL  (Q-LINK BANKS 1 AND 2)", "vol", plan, rects)
    macro_band(d, assets, params, PITCH_STEPS, 368, 250, "PITCH LANE  SEMITONES ADDED TO THE NOTE  (Q-LINK BANKS 3 AND 4)", "pitch", plan, rects)
    return im, plan, [], rects


def macro2_page(params, assets):
    im = Image.new("RGBA", (W, H), (20, 40, 46, 255))
    header(im, "MACRO LANES 2", "Shape lane, the three lane switches and the speed. Off = lane does nothing", (14, 28, 32))
    d = ImageDraw.Draw(im)
    plan, rects = [], []
    macro_band(d, assets, params, SHAPE_STEPS, 96, 250, "SHAPE LANE  PULSE DUTY / WAVE / PATCH #1 TO #4  (Q-LINK BANKS 1 AND 2)", "shape", plan, rects)
    y, ch, cw = 392, 206, 292
    xs = (30, 339, 649, 958)
    ptext(d, (32, y - 12), "LANE SWITCHES AND SPEED  (Q-LINK BANK 3)", 2, MAC_GREEN, anchor="lm")
    hints = {"m_vol": "OFF / ONCE / LOOP 1-8", "m_pitch": "OFF / ONCE / LOOP 1-8", "m_shape": "OFF / ONCE / LOOP 1-8",
             "m_speed": "TICKS PER STEP"}
    notes = {"m_vol": "ONCE = PLAY 1-8, HOLD 8", "m_pitch": "LOOP N = BACK TO STEP N", "m_shape": "OFF = NO CHANGE TO THE SOUND",
             "m_speed": "SHARED BY ALL THREE LANES"}
    for i, pid in enumerate(list(MODE_IDS) + ["m_speed"]):
        x = xs[i]
        bevel(d, (x, y, x + cw - 1, y + ch - 1), MAC_LIGHT, MAC_DARK, MAC_FACE, 3)
        bevel(d, (x + 8, y + 7, x + cw - 9, y + 31), MAC_DARK, MAC_LIGHT, (30, 62, 56, 255), 2)
        ptext(d, (x + 18, y + 19), params[pid].name.upper(), 2, (255, 255, 255, 255), anchor="lm")
        ptext(d, (x + cw - 18, y + 19), f"{params[pid].index:02X}", 2, MAC_LIGHT, anchor="rm")
        kr = 92
        wx0, wy0, wx1 = x + 124, y + 54, x + cw - 16
        d.rectangle((wx0, wy0, wx1, wy0 + 56), fill=(6, 14, 12, 255))
        bevel(d, (wx0, wy0, wx1, wy0 + 56), MAC_DARK, MAC_LIGHT, None, 2)
        assets[f"mlcd_{pid}.png"] = lcd_strip([[(t, 4, MAC_GREEN, 24)] for t in readout_texts(pid)], wx1 - wx0 - 8, 48,
                                              (120, 255, 190, 255), 3)
        ptext(d, (x + cw / 2 + 50, y + ch - 36), hints[pid], 1, MAC_PALE, anchor="mm")
        ptext(d, (x + cw / 2 + 50, y + ch - 20), notes[pid], 1, MAC_LIGHT, anchor="mm")
        plan.append(dict(pid=pid, cell=(x, y, cw, ch), overlay="knob overlay", knob=("knob_tracker_s.png", (16, 40, kr, kr)),
                         readout=(f"mlcd_{pid}.png", (wx0 - x + 4, wy0 - y + 4, wx1 - wx0 - 8, 48))))
    rects.append(f"{xs[0] - 6} {y - 6} {xs[3] + cw - xs[0] + 12} {ch + 12}")
    return im, plan, [], rects


def fx_page(params, assets):
    """FX bus: a rack unit. Row 1 echo, row 2 the DAC and the filter."""
    face, light, darkc = (52, 50, 58, 255), (120, 118, 130, 255), (16, 16, 20, 255)
    amber = (255, 176, 60, 255)
    im = Image.new("RGBA", (W, H), (24, 24, 28, 255))
    im.alpha_composite(vgrad(W, H - 64, (40, 40, 46, 255), (26, 26, 30, 255)), (0, 64))
    header(im, "EFFECTS BUS", "After every chip: DAC grit, a resonant filter, then a tick-locked echo", (18, 18, 22))
    d = ImageDraw.Draw(im)
    for yy in (78, H - 14):                                    # rack ears with screws
        for xx in (14, W - 14):
            screw(d, xx, yy + 0, 6)
    xs, cw, ys, ch = (30, 339, 649, 958), 292, (102, 372), 226
    hints = {"echo": "WET LEVEL", "echo_t": "DELAY IN REPLAY TICKS", "echo_fb": "0 = AUTO (FOLLOWS ECHO)",
             "echo_dmp": "DARKER REPEATS", "crush": "FEWER DAC BITS", "dsamp": "SLOWER DAC CLOCK",
             "cutoff": "LOW-PASS, 100 = OPEN", "reso": "FILTER PEAK"}
    for r, (y, title) in enumerate(zip(ys, ("ECHO", "DAC AND FILTER"))):
        ptext(d, (32, y - 16), title, 2, amber, anchor="lm")
        ptext(d, (1250, y - 16), f"Q-LINK BANK {r + 1}", 2, light, anchor="rm")
    plan = []
    for i, pid in enumerate(ids_of("FX")):
        x, y = xs[i % 4], ys[i // 4]
        bevel(d, (x, y, x + cw - 1, y + ch - 1), light, darkc, face, 3)
        ptext(d, (x + 16, y + 22), params[pid].name.upper(), 2, (240, 238, 232, 255), anchor="lm")
        ptext(d, (x + cw - 14, y + 22), f"{params[pid].index:02d}", 1, light, anchor="rm")
        kr = 112
        kx, ky = x + (cw - kr) // 2, y + 40
        entry = dict(pid=pid, cell=(x, y, cw, ch), overlay="knob overlay")
        entry["knob"] = ("knob_console.png", (kx - x, ky - y, kr, kr))
        lx0, ly0 = x + 40, y + ch - 66
        d.rounded_rectangle((lx0, ly0, x + cw - 41, y + ch - 26), radius=5, fill=(20, 10, 4, 255),
                            outline=(90, 88, 96, 255), width=2)
        rw, rh = cw - 88, 34
        entry["readout"] = (f"lcd_{pid}.png", (lx0 - x + 4, ly0 - y + 3, rw, rh))
        assets[f"lcd_{pid}.png"] = lcd_strip([[(t, 4, amber, rh / 2)] for t in readout_texts(pid)], rw, rh,
                                             (255, 140, 40, 255), 3)
        ptext(d, (x + cw / 2, y + ch - 12), hints[pid], 1, (170, 168, 176, 255), anchor="mm")
        plan.append(entry)
    rects = [f"{xs[0] - 6} {y - 6} {xs[3] + cw - xs[0] + 12} {ch + 12}" for y in ys]
    return im, plan, [], rects


DIP_TEXT = [
    ("VELOCITY", "Fixed register level", "Key velocity scales level"),
    ("MONO", "Polyphonic up to the chip", "One tracker channel"),
    ("GLIDE", "Notes start on pitch", "Slide from the last note"),
    ("BOUNCE", "Table loops 0 1 2 3 0 1", "Table bounces 0 1 2 3 2 1"),
    ("KEY SYNC", "Sweeps run free", "Sweeps restart per note"),
    ("LED FILTER", "Full band", "FX bus: 3.3 kHz low-pass"),
    ("WIDE", "Centre (mono)", "KEYGEN pans L R R L"),
    ("ECHO PONG", "Echo repeats each side", "FX bus: echo L to R"),
]


def dips_page(params, assets):
    pcb, pcb2 = (14, 58, 40, 255), (10, 44, 30, 255)
    im = Image.new("RGBA", (W, H), pcb)
    im.alpha_composite(vgrad(W, H, pcb, pcb2))
    d = ImageDraw.Draw(im)
    rnd = random.Random(7)
    for _ in range(46):                           # copper traces under the mask
        x, y = rnd.randrange(0, W, 8), rnd.randrange(80, H - 60, 8)
        L = rnd.randrange(60, 300, 8)
        path = [(x, y), (x + L, y)] if rnd.random() < .6 else [(x, y), (x, y + L // 3), (x + L // 3, y + L // 3 + L // 3)]
        d.line(path, fill=(24, 84, 58, 255), width=3)
        d.ellipse((path[-1][0] - 4, path[-1][1] - 4, path[-1][0] + 4, path[-1][1] + 4), fill=(30, 96, 66, 255),
                  outline=(190, 160, 80, 255))
    header(im, "DIP SWITCHES", "Cartridge board, underside  •  saved with every program", (16, 22, 18))
    d = ImageDraw.Draw(im)
    for i in range(46):                           # gold edge connector
        x = 34 + i * 26
        d.rounded_rectangle((x, 600, x + 16, H + 4), radius=3, fill=(214, 174, 72, 255), outline=(150, 112, 40, 255))
        d.line((x + 4, 604, x + 4, H), fill=(246, 214, 130, 255), width=2)
    for sx, sy in ((14, 78), (14, 586), (726, 78), (726, 586)):
        d.ellipse((sx - 7, sy - 7, sx + 7, sy + 7), fill=(200, 170, 80, 255))
        d.ellipse((sx - 3, sy - 3, sx + 3, sy + 3), fill=(10, 30, 20, 255))
    # two DIP blocks, one Q-Link row each
    slot_w, slot_h, pitch = 96, 112, 156
    bx0 = 64
    cw, ch = 150, 222
    ys = (94, 338)
    plan = []
    silk = (236, 240, 232, 255)
    for r, (y, title) in enumerate(zip(ys, ("DSW1  DRIVER  (EVERY CHIP)", "DSW2  KEYGEN AND FX BUS"))):
        ptext(d, (bx0 - 22, y - 14), title, 2, silk, anchor="lm")
        ptext(d, (bx0 + 4 * pitch - 18, y - 14), f"Q-LINK BANK {r + 1}", 2, (150, 200, 170, 255), anchor="rm")
        # the blue block body
        blk = (bx0 - 24, y + 54, bx0 - 30 + 3 * pitch + cw - 6, y + 218)
        rounded_shadow(im, blk, 8, 6, 6, 160)
        d = ImageDraw.Draw(im)
        body = vgrad(blk[2] - blk[0], blk[3] - blk[1], (52, 106, 214, 255), (28, 74, 172, 255))
        m = Image.new("L", body.size, 0)
        ImageDraw.Draw(m).rounded_rectangle((0, 0, body.width - 1, body.height - 1), radius=8, fill=255)
        im.paste(body, blk[:2], m)
        d = ImageDraw.Draw(im)
        d.rounded_rectangle(blk, radius=8, outline=(16, 44, 120, 255), width=2)
        ptext(d, (blk[0] + 10, blk[1] + 8), "ON", 2, (255, 255, 255, 255))
        d.polygon([(blk[0] + 44, blk[1] + 8), (blk[0] + 38, blk[1] + 20), (blk[0] + 50, blk[1] + 20)],
                  fill=(255, 255, 255, 255))
        for k in range(4):
            pid = ids_of("DIPS")[4 * r + k]
            x = bx0 - 30 + k * pitch
            sx = x + (cw - slot_w) // 2
            label = DIP_TEXT[4 * r + k][0]
            ptext(d, (x + cw / 2, y + 22), label, 2, silk, anchor="mm")
            ptext(d, (x + cw / 2, y + 44), f"SW{k + 1}", 1, (150, 200, 170, 255), anchor="mm")
            ptext(d, (sx + slot_w / 2, blk[3] - 13), str(k + 1), 2, (255, 255, 255, 255), anchor="mm")
            entry = dict(pid=pid, cell=(x, y, cw, ch), overlay=None,
                         buttons=[("dip_on.png", "dip_off.png", (sx - x, blk[1] + 26 - y, slot_w, slot_h), 1, 1)])
            plan.append(entry)
    assets["dip_on.png"], assets["dip_off.png"] = dip_switch(slot_w, slot_h, True), dip_switch(slot_w, slot_h, False)
    # operator's settings sheet
    sx0, sy0, sx1, sy1 = 748, 84, 1258, 588
    rounded_shadow(im, (sx0, sy0, sx1, sy1), 6, 8, 8, 170)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((sx0, sy0, sx1, sy1), radius=6, fill=(240, 233, 214, 255))
    d.rectangle((sx0, sy0, sx1, sy0 + 44), fill=(226, 38, 43, 255))
    ptext(d, ((sx0 + sx1) / 2, sy0 + 22), "OPERATOR SETTINGS", 3, (255, 255, 255, 255), anchor="mm")
    cols = (sx0 + 16, sx0 + 150, sx0 + 330)
    yy = sy0 + 64
    ink, mid = (34, 30, 26, 255), (118, 108, 96, 255)
    text(d, (cols[0], yy), "SWITCH", 15, mid, face=FONT_BOLD)
    text(d, (cols[1], yy), "OFF", 15, mid, face=FONT_BOLD)
    text(d, (cols[2], yy), "ON", 15, mid, face=FONT_BOLD)
    yy += 14
    for g, title in enumerate(("DSW1  •  every chip", "DSW2  •  KEYGEN chip and FX bus")):
        yy += 12
        d.line((sx0 + 12, yy, sx1 - 12, yy), fill=(196, 186, 166, 255), width=2)
        yy += 16
        text(d, (cols[0], yy), title, 17, (226, 38, 43, 255), face=FONT_BOLD)
        yy += 26
        for k in range(4):
            name, off, on = DIP_TEXT[4 * g + k]
            pid = ids_of("DIPS")[4 * g + k]
            star = "* " if (pid in BOOL_DEFAULT_ON) else ""
            text(d, (cols[0], yy), f"{k + 1}  {name.title().replace('Led', 'LED')}", 17, ink, face=FONT_BOLD)
            text(d, (cols[1], yy), ("" if star else "* ") + off, 15, ink)
            text(d, (cols[2], yy), star + on, 15, ink)
            yy += 27
    yy += 6
    text(d, (sx0 + 16, sy1 - 30), "* factory setting.  DSW1 works on all eleven chips; LED and Pong on the FX bus.", 13, mid)
    rects = [f"{bx0 - 36} {y - 6} {4 * pitch + 6} {ch + 12}" for y in ys]
    return im, plan, [], rects


# ---------------------------------------------------------------------------------------------------------------
# TUI assembly
# ---------------------------------------------------------------------------------------------------------------
def box(x, y, w, h):
    return f"{x} {y} {w} {h}"


def native(name, typ, data, bounds):
    return ui.entry(name, typ, data, box(*bounds), "No", "Show", "Always")


def frame_of(asset_img, rect, norm, frames):
    k = round(norm * (frames - 1))
    w, h = rect[2], rect[3]
    return asset_img.crop((0, k * h, w, (k + 1) * h))


def visible_at_defaults(entry, params):
    """Evaluate a component's Indexed/RangedEnabling handles at the default parameter values (for the proof)."""
    by_handle = {p.handle: p for p in params.values()}
    for h in entry.get("when") or []:
        parts = h.split("/")
        lo, hi = (int(parts[1]), int(parts[1])) if parts[0] == "IndexedEnabling" else (int(parts[1]), int(parts[2]))
        n, p = int(parts[-2]), by_handle[parts[-1]]
        if not lo <= round(p.default * (n - 1)) <= hi:
            return False
    return True


def build_page(name, bg, plan, extra, params, assets, defs, focus_colour):
    proof = bg.copy()
    children = []
    for n_cell, entry in enumerate(plan + extra):
        pid = entry["pid"]
        p = params[pid]
        x, y, w, h = entry["cell"]
        shown = visible_at_defaults(entry, params)
        kids = []
        if entry.get("focus", True):
            kids.append(ui.entry("focus", "Focus", ui.focus_data(focus_colour), box(0, 0, w, h), "No", "Show", "WhenFocussed"))
        norm = p.default
        for key in ("knob", "readout"):
            if entry.get(key):
                fn, rect = entry[key]
                frames = assets[fn].height // rect[3]
                drag = entry.get("drag") if key == "knob" else "Vertical"
                kids.append(native(key, "Knob", ui.knob_filmstrip_data(fn, frames, drag), rect))
                if shown:
                    proof.alpha_composite(frame_of(assets[fn], rect, norm, frames), (x + rect[0], y + rect[1]))
        n_opts = len(p.choices) if p.choices else 0
        for on, off, rect, bid, group in entry.get("buttons", []):
            kids.append(native(f"button {bid}", "Button", ui.button_data(on, off, bid, group), rect))
            if group == 1:
                active = norm >= .5
            else:
                active = round(norm * (n_opts - 1)) == bid
            if shown:
                proof.alpha_composite(assets[on if active else off], (x + rect[0], y + rect[1]))
        overlay = entry.get("overlay")
        actions = ui.control_actions(overlay) if overlay else [ui.action("Mouse Down", "Q-Link", "Data")]
        cname = f"{name.lower()} {pid} {n_cell}"
        defs[cname] = ui.component_definition(actions, kids, "00000000")
        children.append(ui.entry(p.name if entry.get("focus", True) else p.name + " menu", cname,
                                 ui.obj(("version", 1), ("handleName", "Data")), box(x, y, w, h),
                                 "Yes" if entry.get("focus", True) else "No", "Hide", "Always",
                                 remap=[("Data", p.handle)], invalidating=entry.get("when")))
    return proof, children


def bent_proof(bg, params, assets):
    proof = bg.convert("RGBA")
    for wd in board.widgets(SPEC):
        p = params[wd["param"]]
        if wd["kind"] == "bknob":
            s, i = wd["size"], round(p.default * 126)
            im = assets["knob_bend.png"].crop((0, i * s, s, (i + 1) * s))
            text(ImageDraw.Draw(proof), (wd["vx"], wd["vy"] + wd["vh"] // 2), p.display, 27, (238, 234, 224), face=FONT_BOLD)
        elif wd["kind"] == "bseg":
            active = round(p.default * (wd["n"] - 1)) == wd["idx"]
            im = assets[wd["img"] + ("_on.png" if active else "_off.png")]
        else:
            im = assets["bend_sw_on.png" if p.default >= .5 else "bend_sw_off.png"]
        proof.alpha_composite(im, (wd["x"], wd["y"]))
    return proof


def bent_keycap(w, h, caption, on):
    im = Image.new("RGBA", (w * 2, h * 2))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, w * 2 - 1, h * 2 - 1), radius=8, fill=board.RED if on else (50, 50, 54),
                        outline=(146, 144, 137) if on else (99, 99, 95), width=2)
    size = 22
    while size > 12 and font(size * 2, FONT_BOLD).getlength(caption) > (w - 8) * 2:
        size -= 1
    text(d, (w, h), caption, size * 2, (238, 234, 224), anchor="mm", face=FONT_BOLD)
    return im.resize((w, h), Image.Resampling.LANCZOS)


def bent_extras(bg):
    """Keygen-ness on the board: a socketed EPROM with a hand-written label and a tiny greetz LCD."""
    im = bg.convert("RGBA")
    d = ImageDraw.Draw(im)
    # EPROM with UV window, in the free left margin
    ex, ey, ew, eh = 38, 296, 92, 40
    d.rectangle((ex - 4, ey - 4, ex + ew + 4, ey + eh + 4), fill=(30, 26, 22, 255))
    d.rectangle((ex, ey, ex + ew, ey + eh), fill=(46, 44, 46, 255))
    for k in range(9):
        d.rectangle((ex + 6 + k * 9, ey - 8, ex + 10 + k * 9, ey - 4), fill=(196, 196, 200, 255))
        d.rectangle((ex + 6 + k * 9, ey + eh + 4, ex + 10 + k * 9, ey + eh + 8), fill=(196, 196, 200, 255))
    d.ellipse((ex + 30, ey + 6, ex + 62, ey + 34), fill=(120, 126, 150, 255), outline=(200, 200, 210, 255))
    lab = Image.new("RGBA", (70, 24), (246, 240, 220, 255))
    ld = ImageDraw.Draw(lab)
    text(ld, (35, 12), "keygen", 17, (40, 40, 160, 255), anchor="mm", face=FONT_MARKER)
    lab = lab.rotate(4, expand=True, resample=Image.Resampling.BICUBIC)
    im.alpha_composite(lab, (ex + 12, ey + 10))
    return im


def generate(path):
    params = metadata(path)
    check_layout()
    use_board_fonts()
    assets = {"knob_bend.png": board.knob_strip(), "bend_sw_off.png": board.bend_switch(False),
              "bend_sw_on.png": board.bend_switch(True)}
    for wd in board.widgets(SPEC):
        if wd["kind"] == "bseg":
            for state in ("off", "on"):
                assets[f'{wd["img"]}_{state}.png'] = bent_keycap(wd["w"], wd["h"], wd["text"], state == "on")
    assets["knob_console.png"] = knob_strip(112, "console")
    assets["knob_tracker_s.png"] = knob_strip(92, "tracker")
    assets["knob_keygen.png"] = knob_strip(120, "keygen")
    assets["cart_strip.png"] = cartridge_strip(160, 184)
    defs = {name: ui.overlay_component("KnobOverlay", ui.knob_overlay_data(bipolar), "ff262728")
            for name, bipolar in (("knob overlay", False), ("pitch overlay", True))}
    builders = {"MAIN": (main_page, "ffe2262b"), "ARP": (arp_page, "ffffe05c"), "CHIP": (chip_page, "ff3cdcff"),
                "FX": (fx_page, "ffffb03c"), "DIPS": (dips_page, "ffffffff"),
                "MACRO": (macro_page, "ff78ffbe"), "MACRO 2": (macro2_page, "ff78ffbe")}
    proofs, tabs, sdk_pages = {}, [], []
    for t, (name, ids) in enumerate(PAGES):
        if name == "BENT":
            bg = bent_extras(board.render_page(SPEC))
            more, children, rects = board.tui_page(SPEC, lambda pid: params[pid].handle)
            defs.update(more)
            proof = bent_proof(bg, params, assets)
        else:
            fn, focus = builders[name]
            bg, plan, extra, rects = fn(params, assets)
            if name != "CHIP" and [e["pid"] for e in plan] != ids:
                raise ValueError(f"{name}: drawn cells do not follow the Q-Link order")
            proof, children = build_page(name, bg, plan, extra, params, assets, defs, focus)
        filename = f"bg_{name.lower().replace(' ', '_')}.png"
        assets[filename] = bg.convert("RGB")
        proofs[f"ChipCore - {name}.png"] = proof.convert("RGB")
        tabs.append(ui.obj(("version", 1), ("tabName", name), ("fnKeyIndex", t), ("fnKeySubIndex", 0),
                           ("componentDefinition", ui.component_definition([], children, "ff101012", bg_image=filename)),
                           ("qlinkBoundsData", rects)))
        sdk_pages.append(ui.Page(name, [ui.Control("knob", params[pid]) for pid in ids]))
    reps = [ui.obj(("key", p.handle), ("value", p.choices)) for p in params.values() if p.is_discrete]
    tui = ui.obj(("pageData", ui.obj(("version", 1),
                 ("componentDefinitions", ui.obj(("version", 2), ("importFiles", []),
                  ("localComponentDefinitions", [ui.obj(("key", k), ("value", v)) for k, v in defs.items()]))),
                 ("replacementStrings", reps), ("info", ui.obj(("version", 1), ("type", "CompleteDescription"))),
                 ("tabs", tabs))))
    qlinks = ui.build_qlinks(sdk_pages, list(params.values()), "rows")
    referenced = set()
    ui.referenced_images(tui, referenced)
    if referenced != set(assets):
        raise ValueError(f"Unmatched UI assets: {sorted(referenced.symmetric_difference(assets.keys()))}")
    skins, previews = PROJECT / "skins", PROJECT / "docs/skin-preview"
    for folder in (skins, previews):
        folder.mkdir(parents=True, exist_ok=True)
        for old in folder.glob("*.png"):
            old.unlink()
    for folder, images in ((skins, assets), (previews, proofs)):
        for filename, im in images.items():
            im.save(folder / filename, optimize=True)
    for filename, doc in (("TUI.json", tui), ("Q-Links.json", qlinks)):
        (skins / filename).write_bytes((ui.dump_json(doc) + "\n").encode())
    print(f"ChipCore: {len(PAGES)} pages, {sum(len(i) // 4 for _, i in PAGES)} Q-Link rows, {len(params)} parameters; "
          f"{'host metadata' if path.is_file() else 'pre-build defaults'}.")
    print(f"Skin: {skins}\nPreviews: {previews}")


def fader_strip(w, h, frames=49):
    """Vertical pitch fader: a chunky tracker cap that rides a slot; centre detent at frame 24."""
    strip = Image.new("RGBA", (w, h * frames))
    cap_h = 26
    for f in range(frames):
        im = Image.new("RGBA", (w, h))
        d = ImageDraw.Draw(im)
        d.rectangle((w // 2 - 3, 6, w // 2 + 3, h - 6), fill=(4, 6, 12, 255))
        y = round(6 + (h - 12 - cap_h) * (1 - f / (frames - 1)))
        bevel(d, (6, y, w - 7, y + cap_h), (220, 228, 246, 255), (40, 48, 76, 255), (150, 166, 210, 255), 2)
        d.line((10, y + cap_h // 2, w - 11, y + cap_h // 2), fill=(255, 224, 92, 255) if f != 24 else (255, 255, 255, 255), width=3)
        strip.paste(im, (0, f * h))
    return strip


def check(path):
    """SDK skin validation, then touch bindings vs Q-Link bindings (each a different file)."""
    import validate
    params = metadata(path)
    check_layout()
    skins = PROJECT / "skins"
    report = validate.Report()
    validate.check_skins(report, str(skins), len(params))
    if report.errors or report.warnings:
        raise SystemExit(f"Skin validation: {report.errors} errors, {report.warnings} warnings")
    tabs = json.loads((skins / "TUI.json").read_text(encoding="utf-8"))["pageData"]["tabs"]
    maps = json.loads((skins / "Q-Links.json").read_text(encoding="utf-8"))["Screen Mode Q-Links"]["map"]
    if len(tabs) != len(PAGES) or len(maps) != len(PAGES):
        raise ValueError("Unexpected number of touch or Q-Link pages")
    for (name, ids), tab, qmap in zip(PAGES, tabs, maps):
        expected = [params[pid].index for pid in ids]
        slots = qmap["Q-Links"]
        n = len(ids)
        row_indices = [slots[f"Q-Link {ui.slot_qlink(i // 4, i % 4)}"] for i in range(n)]
        bindings = {a["value"] for c in tab["componentDefinition"]["componentsData"]
                    for a in c["handle remapping"]["map"] if a["key"] == "Data"}
        want = {params[pid].handle for pid in ids} | ({params["chip"].handle} if name == "CHIP" else set())
        if (tab["tabName"] != name or qmap["Bank Direction"] != "RowTopDown" or row_indices != expected
                or any(slots[f"Q-Link {i}"] != -1 for i in range(1, 17 - n)) or len(tab["qlinkBoundsData"]) != n // 4
                or bindings != want):
            raise ValueError(f"{name}: touch and Q-Link assignments do not match the layout rows")
        with Image.open(PROJECT / "docs/skin-preview" / f"ChipCore - {name}.png") as proof:
            if proof.size != (W, H):
                raise ValueError(f"Wrong preview dimensions for {name}: {proof.size}")
    print(f"Validated all {len(params)} touch bindings, {sum(len(i) // 4 for _, i in PAGES)} Q-Link banks and {len(PAGES)} page previews.")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--params", type=Path, help="host_sim dump (default: build/params.json when present)")
    ap.add_argument("--check", action="store_true", help="validate the existing skin without writing files")
    args = ap.parse_args()
    if args.params and not args.params.is_file():
        ap.error(f"Cannot read {args.params}")
    (check if args.check else generate)(args.params or PROJECT / "build/params.json")
