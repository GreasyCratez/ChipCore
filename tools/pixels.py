"""Pixel art for ChipCore's skin: one 426 x 209 grid, every cell 3 x 3 screen pixels (1278 x 627 of the MPC's 1280 x 628).

Only drawing here: colours, the 5 x 7 letters, sliders, knobs, the eleven machines and Chip, the critter.
tools/make_skin.py puts the pieces on the pages. The look is docs/ui-proposal (2026-12-22, approved by the owner).
"""
# SPDX-License-Identifier: MIT
import math

from PIL import Image

W, H, S = 426, 209, 3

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

# One colour set per page: the hues ChipCore already had.
KIT = {
    "PLAY": dict(bg="#a29c8d", bg2="#99937f", face="#cbc6b7", lt="#f0ecdf", dk="#5f5a50", bar="#b1ab9b", tx="#221e1c", mut="#5a544b", band="#26221f", lcd="#0b150e", val="#7dff9c", acc="#e2262b", knob=("#17171a", "#34343a", "#56565e", "#8a8a94"), ptr="#ff3a3f", head="#121114"),
    "CHIP": dict(bg="#0b0918", bg2="#17122c", face="#241c44", lt="#ff5ccf", dk="#5238a8", bar="#33285e", tx="#ffffff", mut="#b7a8ee", band="#ff7ad8", lcd="#04030a", val="#6cf2ff", acc="#ff5ccf", knob=("#0e0c1c", "#2b2546", "#4b4274", "#8478b8"), ptr="#ffffff", head="#0b0918"),
    "ARP": dict(bg="#1b2038", bg2="#20263f", face="#4a5680", lt="#9cabe0", dk="#161b34", bar="#323c60", tx="#ffffff", mut="#c3cef4", band="#ffdf5c", lcd="#070812", val="#ffdc50", acc="#ffdf5c", knob=("#20284a", "#5c6a9c", "#8291c8", "#b6c3f2"), ptr="#ffe05c", head="#12152a"),
    "MACRO": dict(bg="#122c28", bg2="#15332e", face="#28544c", lt="#8cd6be", dk="#081e1a", bar="#1e3e38", tx="#ffffff", mut="#c4eade", band="#78ffbe", lcd="#060e0c", val="#78ffbe", acc="#78ffbe", knob=("#262e52", "#6a78b0", "#8f9ed4", "#bccaf4"), ptr="#ffe05c", head="#0e1e1c"),
    "FX": dict(bg="#231f23", bg2="#29252a", face="#433e4b", lt="#968fa2", dk="#131116", bar="#2f2a35", tx="#ffffff", mut="#cdc6d6", band="#ffb244", lcd="#130b02", val="#ffae38", acc="#ffb244", knob=("#141216", "#38343f", "#5d5866", "#918a9c"), ptr="#ff3a3f", head="#121013"),
    "BENT": dict(bg="#6b3f1e", bg2="#744623", face="#2e1c13", lt="#e8b65c", dk="#120904", bar="#46291a", tx="#fff4de", mut="#e2c49a", band="#ffe2a0", lcd="#0c0503", val="#ff8266", acc="#ffd060", knob=("#0e0a08", "#33271f", "#58463a", "#8f7866"), ptr="#ffffff", head="#1d100a"),
}
KIT["MACRO 2"] = {**KIT["MACRO"], "bg": "#14282e", "bg2": "#182e34", "head": "#0e1c20"}


def rgb(c, a=255):
    return c if isinstance(c, tuple) else tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)) + (a,)


def mix(a, b, t):
    p, q = rgb(a), rgb(b)
    return tuple(round(p[i] + (q[i] - p[i]) * t) for i in range(3)) + (255,)


def tw(s, k=1):
    return (len(s) * 6 - 1) * k if s else 0


class Pix:
    """A small picture in grid cells. ox, oy: draw in page coordinates on a piece cut out of the page."""

    def __init__(self, w, h, fill=None, ox=0, oy=0):
        self.im = Image.new("RGBA", (w, h), rgb(fill) if fill else (0, 0, 0, 0))
        self.w, self.h, self.ox, self.oy = w, h, ox, oy

    def R(self, x, y, w, h, col):
        x0, y0 = round(x) - self.ox, round(y) - self.oy
        x1, y1 = min(self.w, x0 + round(w)), min(self.h, y0 + round(h))
        x0, y0 = max(0, x0), max(0, y0)
        if x1 > x0 and y1 > y0:
            self.im.paste(rgb(col), (x0, y0, x1, y1))

    def T(self, s, x, y, col, k=1, al="l", sh=None):
        s = str(s).upper()
        x = round(x - tw(s, k) / 2 if al == "m" else x - tw(s, k) if al == "r" else x)
        if sh:
            self.T(s, x + 1, y + 1, sh, k)
        for ch in s:
            if ch not in GLYPHS:
                raise ValueError(f"no pixel letter for {ch!r} in {s!r}")
            for r, row in enumerate(GLYPHS[ch]):
                for q, bit in enumerate(row):
                    if bit == "1":
                        self.R(x + q * k, y + r * k, k, k, col(r) if callable(col) else col)
            x += 6 * k

    def fit(self, s, x, y, w, h, col):
        k = 2 if tw(s, 2) <= w and h >= 14 else 1
        if tw(s, k) > w:
            raise ValueError(f"{s!r} does not fit {w} cells")
        self.T(s, x + w / 2, y + (h - 7 * k) // 2, col, k, "m")

    def bev(self, x, y, w, h, lt, dk, face=None):
        if face:
            self.R(x, y, w, h, face)
        self.R(x, y, w, 1, lt); self.R(x, y, 1, h, lt); self.R(x, y + h - 1, w, 1, dk); self.R(x + w - 1, y, 1, h, dk)

    def dither(self, x, y, w, h, a, b):
        self.R(x, y, w, h, a)
        for j in range(0, h, 2):
            for i in range(j % 4, w, 4):
                self.R(x + i, y + j, 1, 1, b)

    def lcd(self, x, y, w, h, k):
        self.R(x, y, w, h, k["lcd"])
        self.bev(x, y, w, h, k["dk"], k["lt"])
        for j in range(2, h - 1, 2):
            self.R(x + 1, y + j, w - 2, 1, mix(k["lcd"], k["val"], .05))

    def plate(self, x, y, w, s, k, lit=False, right=None):
        self.R(x + 2, y + 2, w - 4, 10, k["acc"] if lit else k["bar"])
        self.R(x + 2, y + 2, w - 4, 1, k["acc"] if lit else k["dk"])
        col = "#100c10" if lit else k["tx"]
        if right is not None:
            self.T(s, x + 5, y + 4, col); self.T(right, x + w - 5, y + 4, k["mut"], 1, "r")
        else:
            self.T(s, x + w / 2, y + 4, col, 1, "m")

    def big(self):
        return self.im.resize((self.w * S, self.h * S), Image.NEAREST)


# ---- slider and knob: the moving parts as one frame -------------------------------------------------------------
def slider_window(p, x, y, wh, k):
    """The dark slot of a slider cell, 28 wide; its moving part is slider_frame."""
    p.R(x, y, 28, wh, mix(k["lcd"], k["face"], .35)); p.bev(x, y, 28, wh, k["dk"], k["lt"])


def slider_frame(k, wh, n, f, col, bi=False, cap="#9aa8dc"):
    p = Pix(28, wh)
    slider_window(p, 0, 0, wh, k)
    top, run = 5, wh - 11
    ticks = n if n <= 5 else 9
    for j in range(ticks):
        p.R(3, top + run * j / (ticks - 1), 5 if ticks < 9 or j % 4 == 0 else 3, 1, k["lt"])
    p.R(16, top - 1, 2, run + 3, "#050508")
    cy = round(top + run * (1 - f)); mid = round(top + run / 2) if bi else top + run
    p.R(16, min(cy, mid), 2, abs(cy - mid) + 1, col)
    p.bev(8, cy - 4, 18, 9, "#dfe6ff", "#2a3258", cap)
    p.R(10, cy, 14, 1, "#ffffff" if bi and cy == mid else "#ffe05c")
    return p


def knob_frame(k, n, f, play=False):
    """29 x 29: a ring of dots round a pixel cap. n: positions (more than 16 = continuous, 16 dots)."""
    p = Pix(29, 29)
    dots = n if n <= 16 else 16
    on = round(f * (dots - 1))
    for i in range(dots):
        a = math.radians(-135 + 270 * i / (dots - 1))
        p.R(14 + math.sin(a) * 13.4 - .1, 14 - math.cos(a) * 13.4 - .1, 1, 1,
            (k["acc"] if play else k["val"]) if i <= on else mix(k["face"], k["dk"], .55))
    c = k["knob"]
    for j in range(-10, 11):
        for i in range(-10, 11):
            r = math.hypot(i, j)
            if r <= 10.4:
                li = (-i - j) / 14 + (.12 if (i + j) & 1 else 0)
                p.R(14 + i, 14 + j, 1, 1, c[0] if r > 8.6 else c[3] if li > .45 else c[2] if li > -.1 else c[1])
    a = math.radians(-135 + 270 * f)
    for q in range(4, 17):
        r = q / 2
        p.R(14 + math.sin(a) * r - .5, 14 - math.cos(a) * r - .5, 2, 2, k["ptr"])
    return p


def dip(p, x, y, on, w=14, h=26):
    p.R(x, y, w, h, "#0c1c50"); p.bev(x - 1, y - 1, w + 2, h + 2, "#5a86f0", "#0a1640")
    p.bev(x + 1, y + 1 if on else y + h // 2, w - 2, h // 2 - 1, "#ffffff", "#8a8474", "#f8f4e8" if on else "#b9b4a6")
    p.R(x + 3, (y if on else y + h // 2 - 1) + h // 4 + 1, w - 6, 1, "#e2262b" if on else "#6b665a")


def wave(p, kind, x, y, w, h, col):
    """Two cycles of a waveform, one cell thick."""
    last = None
    for i in range(w):
        ph = (i / w * 2) % 1
        if kind[0] == "d" and kind[1:].isdigit():
            s = 1 if ph < int(kind[1:]) / 100 else -1
        else:
            s = {"tri": lambda: round((4 * ph - 1 if ph < .5 else 3 - 4 * ph) * 4) / 4, "saw": lambda: 2 * ph - 1,
                 "sawdn": lambda: 1 - 2 * ph, "sin": lambda: math.sin(ph * 6.283),
                 "fm": lambda: math.sin(ph * 6.283 + 2.2 * math.sin(ph * 12.566)),
                 "noise": lambda: ((i * 7919 + (i >> 1) * 104729) % 13) / 6 - 1,
                 "ring": lambda: math.sin(ph * 6.283) * math.sin(ph * 25),
                 "drum": lambda: math.sin(18 / (1 + i / w * 5) * 4) * math.exp(-i / w * 3.4),
                 "decay": lambda: 1 - 2 * min(1, i / w * 1.6)}[kind]()
        yy = round(y + (h - 1) * (1 - s) / 2)
        a, b = (yy, yy) if last is None else (min(last, yy), max(last, yy))
        p.R(x + i, a, 1, b - a + 1, col)
        last = yy


# ---- the eleven machines (24 x 16) and Chip, the critter ------------------------------------------------------------
C = dict(k="#101014", d="#3a3a42", g="#8c8c94", l="#d6d2c6", w="#ffffff", r="#e2262b", b="#2f6fe0", n="#8bac0f", m="#306230",
         t="#8a6a4a", T="#d2bd94", y="#ffd23f", p="#a04ae0", c="#3fd8e8", o="#ff8a2a", v="#5a2a9a", e="#4f9e46")
ART = [
    [[1, 2, 22, 5, "l"], [1, 7, 22, 3, "d"], [5, 3, 10, 1, "g"], [17, 3, 4, 2, "k"], [2, 8, 2, 1, "r"], [6, 11, 13, 5, "g"], [7, 12, 11, 3, "k"], [8, 13, 3, 1, "l"], [9, 12, 1, 3, "l"], [13, 13, 1, 1, "r"], [15, 13, 1, 1, "r"]],
    [[1, 2, 22, 5, "l"], [1, 7, 22, 3, "d"], [5, 3, 10, 1, "g"], [17, 3, 4, 2, "k"], [2, 8, 2, 1, "b"], [6, 11, 13, 5, "g"], [7, 12, 11, 3, "k"], [8, 13, 3, 1, "l"], [9, 12, 1, 3, "l"], [13, 13, 1, 1, "b"], [15, 13, 1, 1, "y"]],
    [[7, 0, 11, 16, "l"], [8, 1, 9, 7, "d"], [10, 2, 6, 5, "n"], [11, 4, 2, 2, "m"], [14, 3, 1, 2, "m"], [9, 11, 3, 1, "k"], [10, 10, 1, 3, "k"], [13, 11, 1, 1, "r"], [15, 10, 1, 1, "r"], [14, 14, 2, 1, "g"]],
    [[7, 0, 11, 16, "p"], [8, 1, 9, 7, "k"], [10, 2, 6, 1, "r"], [10, 3, 6, 1, "o"], [10, 4, 6, 1, "y"], [10, 5, 6, 1, "e"], [10, 6, 6, 1, "c"], [9, 11, 3, 1, "k"], [10, 10, 1, 3, "k"], [13, 11, 1, 1, "y"], [15, 10, 1, 1, "y"], [14, 14, 2, 1, "v"]],
    [[1, 3, 22, 11, "k"], [1, 3, 22, 1, "d"], [3, 5, 14, 1, "g"], [3, 7, 14, 1, "g"], [3, 9, 14, 1, "g"], [5, 11, 9, 1, "l"], [18, 12, 1, 2, "r"], [19, 10, 1, 3, "y"], [20, 8, 1, 3, "e"], [21, 6, 1, 3, "c"]],
    [[6, 0, 13, 16, "b"], [7, 0, 11, 3, "y"], [9, 1, 7, 1, "r"], [8, 4, 9, 5, "k"], [10, 5, 1, 1, "e"], [12, 5, 1, 1, "e"], [14, 5, 1, 1, "e"], [12, 7, 1, 1, "w"], [6, 10, 13, 2, "d"], [8, 9, 1, 2, "r"], [13, 10, 1, 1, "y"], [15, 10, 1, 1, "r"], [10, 13, 5, 2, "k"]],
    [[1, 1, 22, 14, "v"], [1, 1, 22, 2, "c"], [20, 1, 2, 2, "r"], [3, 5, 18, 3, "k"], [4, 6, 2, 1, "y"], [7, 6, 2, 1, "y"], [10, 6, 2, 1, "y"], [13, 6, 2, 1, "y"], [3, 10, 4, 3, "y"], [4, 11, 2, 1, "v"], [7, 11, 7, 1, "y"], [12, 12, 1, 1, "y"], [16, 10, 5, 3, "p"]],
    [[1, 4, 22, 10, "k"], [1, 4, 22, 1, "d"], [6, 5, 12, 7, "d"], [8, 6, 8, 5, "k"], [10, 7, 4, 2, "g"], [3, 12, 3, 1, "r"], [19, 6, 2, 1, "b"], [19, 8, 2, 1, "w"], [2, 14, 20, 1, "d"]],
    [[3, 3, 18, 2, "T"], [1, 5, 22, 9, "T"], [1, 13, 22, 1, "t"], [3, 6, 14, 5, "d"], [4, 7, 12, 1, "t"], [4, 9, 12, 1, "t"], [6, 11, 8, 1, "d"], [18, 6, 3, 1, "t"], [18, 8, 3, 1, "t"], [18, 10, 3, 1, "t"], [4, 4, 2, 1, "r"], [6, 4, 2, 1, "y"], [8, 4, 2, 1, "b"]],
    [[5, 1, 12, 14, "d"], [7, 3, 8, 10, "k"], [8, 4, 6, 8, "g"], [10, 6, 2, 4, "k"], [6, 2, 1, 1, "l"], [15, 2, 1, 1, "l"], [6, 13, 1, 1, "l"], [15, 13, 1, 1, "l"], [19, 6, 1, 4, "y"], [21, 4, 1, 8, "y"]],
    [[4, 0, 16, 16, "t"], [4, 0, 16, 2, "T"], [4, 0, 2, 16, "T"], [4, 14, 16, 2, "d"], [18, 0, 2, 16, "d"], [10, 4, 1, 7, "w"], [15, 4, 1, 6, "w"], [10, 4, 6, 2, "w"], [8, 10, 3, 2, "w"], [13, 9, 3, 2, "w"]]]


def machine(p, i, x, y, s=1, gray=None):
    for a, b, w, h, q in ART[i]:
        p.R(x + a * s, y + b * s, w * s, h * s, mix(C[q], gray, .62) if gray else C[q])


def critter(p, x, y, s, body, blink=False, sing=False, step=False):
    p.R(x + 2 * s, y + 9 * s, 2 * s, (1 if step else 2) * s, C["k"]); p.R(x + 8 * s, y + 9 * s, 2 * s, (2 if step else 1) * s, C["k"])
    p.R(x + s, y + s, 10 * s, 8 * s, C["k"]); p.R(x + 2 * s, y + 2 * s, 8 * s, 6 * s, body)
    for j in (2, 4, 6):
        p.R(x, y + j * s, s, s, "#d8d8e0"); p.R(x + 11 * s, y + j * s, s, s, "#d8d8e0")
    for ex in (3, 7):
        if blink:
            p.R(x + ex * s, y + 5 * s, 2 * s, s, C["k"])
        else:
            p.R(x + ex * s, y + 3 * s, 2 * s, 3 * s, C["w"]); p.R(x + (ex + 1) * s, y + 4 * s, s, 2 * s, C["k"])
    if sing:
        p.R(x + 5 * s, y + 6 * s, 2 * s, 2 * s, C["k"])
