#!/usr/bin/env python3
"""Draw ChipCore's MPC skin (PLAY / CHIP / ARP / MACRO / MACRO 2 / FX / BENT) and its page previews.

0.5.0: pixel art on one grid (tools/pixels.py), every page built from the cells of the MACRO 2 page: eight sliders or a
picture on top, four wide knob cells below, one Q-Link row per row of four. A control that does nothing right now has
a strip of tape on it that says why. Register names and values come from build/chip_controls.json (tools/dump_controls.cpp).
See docs/skin.md.
"""
# SPDX-License-Identifier: MIT
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import sys

from PIL import Image

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
SDK = Path(os.environ.get("MPC_SDK") or PROJECT.parent.parent).resolve()
if not (SDK / "tools/gen_ui.py").is_file():
    raise SystemExit("Set MPC_SDK to the MPC Plugin SDK checkout containing tools/gen_ui.py.")
sys.path.insert(0, str(SDK / "tools"))
import gen_ui as ui  # noqa: E402
import gc_mark  # noqa: E402
from pixels import H, KIT, W, Pix, critter, dip, knob_frame, machine, mix, slider_frame, tw, wave  # noqa: E402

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

# Added after the 84 controls in 0.5.0 (src/ChipCore.cpp): pictures only. Id -> highest value.
SCREEN = {"ui_arp": 4, "ui_vol": 8, "ui_pitch": 8, "ui_shape": 8, "ui_help": 255}

# Q-Link rows of four, top to bottom. Rows, not the house's columns, because the owner locked MACRO 2 (2026-12-22):
# "keep this as it is": its order, slider placement and rows stay, and the other pages follow its pattern.
PAGES = [
    ("PLAY", ["chip", "lane", "shape", "vol", "level", "decay", "noise", "stack", "d_vel", "d_mono", "d_glide", "d_bounce"]),
    ("CHIP", MACROS + ["k_serial", "k_pwm", "k_flt", "k_time"]),
    ("ARP", ["s1", "s2", "s3", "s4", "length", "ticks", "clock", "run", "arp_mode", "arp_ord", "vib", "vib_spd"]),
    ("MACRO", VOL_STEPS + PITCH_STEPS),
    ("MACRO 2", SHAPE_STEPS + list(MODE_IDS) + ["m_speed"]),
    ("FX", ["echo", "echo_t", "echo_fb", "echo_dmp", "crush", "dsamp", "cutoff", "reso", "d_sync", "d_led", "d_wide", "d_pong"]),
    ("BENT", ["b_clock", "b_data", "b_row", "b_tick", "b_gate", "b_bleed", "b_pins", "b_on"]),
]
KEYS = [(0, 0), (1, 0), (2, 0), (3, 0), (3, 1), (4, 0), (5, 0)]        # function key, page under it: six keys
TAB_NAMES = {"PLAY": "PLAY", "CHIP": "CHIP", "ARP": "ARP", "MACRO": "MACRO", "MACRO 2": "MACRO 2", "FX": "FX", "BENT": "BENT"}


def metadata(path):
    """Parameter table from the host dump (build/params.json) when present, else from the tables above."""
    rows = json.loads(path.read_text(encoding="utf-8"))["params"] if path.is_file() else None
    if rows is not None and len(rows) != len(IDS) + len(SCREEN):
        raise ValueError(f"{path}: expected {len(IDS) + len(SCREEN)} ChipCore parameters, found {len(rows)}")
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
    for i, (pid, top) in enumerate(SCREEN.items(), len(IDS)):
        if rows is not None and rows[i].get("id") not in (None, pid):
            raise ValueError(f"{path}: expected {pid} at {i}")
        out[pid] = ui.Param(i, pid, "int", None, 0., "")
    return out


def check_layout():
    source = json.loads((PROJECT / "ui.json").read_text(encoding="utf-8"))
    names = dict(zip(IDS, NAMES))
    pages = [(p["name"], [c["param"] for c in p["controls"]]) for p in source["pages"]]
    if source.get("qlinkGroups") != "rows" or pages != [(n, [names[i] for i in ids]) for n, ids in PAGES]:
        raise ValueError("ui.json and make_skin.PAGES disagree (pages, order or qlinkGroups rows)")
    if sorted(i for _, ids in PAGES for i in ids) != sorted(IDS):
        raise ValueError("Every control must sit on exactly one page")


# ---------------------------------------------------------------------------------------------------------------
# Words. What the chips are called, what their voices are and what every control does.
# ---------------------------------------------------------------------------------------------------------------
CHIP = [("TV 60", "TV CONSOLE", "2A03"), ("TV 50", "TV CONSOLE EU", "2A07"), ("POCKET", "POCKET", "DMG"),
        ("PCOLOR", "POCKET COLOR", "CGB"), ("MICRO", "HOME MICRO", "3-8910"), ("ARCADE", "ARCADE", "76489"),
        ("KEYGEN", "KEYGEN", "TRACKER"), ("16-BIT", "16-BIT FM", "2612"), ("HOME64", "HOME 64", "6581"),
        ("BEEPER", "BEEPER", "1-BIT"), ("BLOCK", "NOTE BLOCK", "25 KEYS")]
# chip family -> voice (Lane 0..2) -> name, notes at once on one chip, what it is good for
VOICE = [
    [("PULSE", 2, "BRIGHT LEADS AND CHORDS"), ("TRIANGLE", 1, "SOFT ROUND BASS"), ("NOISE", 1, "DRUMS AND WIND")],
    [("PULSE", 2, "BRIGHT LEADS AND CHORDS"), ("WAVE", 1, "SMALL DRAWN WAVES"), ("NOISE", 1, "DRUMS AND WIND")],
    [("SQUARE", 3, "HOLLOW LEADS AND CHORDS"), ("BUZZER", 3, "ENVELOPE USED AS A BASS"), ("NOISE", 3, "HISS AND DRUMS")],
    [("SQUARE", 3, "CLEAN LEADS AND CHORDS"), ("RASP", 1, "METAL BASS FROM NOISE"), ("NOISE", 1, "HISS AND DRUMS")],
    [("LEAD", 4, "MOVING TRACKER LEADS"), ("TWINS", 4, "TWO DETUNED VOICES"), ("DRUMS", 4, "KICK SNARE HAT ZAP")],
    [("FM", 4, "BASS LEAD PIANO BRASS"), ("METAL", 4, "BELLS AND CLANGS"), ("DRUMS", 4, "CRUNCHY 8-BIT KIT")],
    [("WAVE", 3, "TRI SAW PULSE NOISE"), ("COMBO", 3, "TWO WAVES AT ONCE"), ("DRUMS", 3, "FAST WAVE SWITCHING")],
    [("CHORD", 4, "NOTES TAKING TURNS"), ("PIN", 4, "THIN PIN PULSES"), ("CLICKS", 4, "TINY DRUM CLICKS")],
    [("BLOCKS A", 4, "HARP BASS BELLS FLUTE"), ("BLOCKS B", 4, "CHIME XYLO PLING GUITAR"), ("DRUMS", 4, "KICK SNARE CLICK HAT")]]
DUTY, HISS = (["12%", "25%", "50%", "75%"], ["d12", "d25", "d50", "d75"]), (["HISS", "BUZZ", "HISS", "BUZZ"], ["noise"] * 4)
DRUM = ["drum", "noise", "noise", "drum"]
KG, FM, BL = ["TRI", "SAW", "PULSE", "METAL"], ["BASS", "LEAD", "PIANO", "BRASS"], ["sin", "fm", "sin", "sin"]
# family -> voice -> (names of the four Shapes, their pictures); None = the voice has one shape
SHAPE = [
    [DUTY, None, HISS],
    [DUTY, (["WAVE 1", "WAVE 2", "WAVE 3", "WAVE 4"], ["tri", "saw", "ring", "fm"]), HISS],
    [None, (["SAW DN", "TRI", "SAW UP", "DECAY"], ["sawdn", "tri", "saw", "decay"]), None],
    [None, None, None],
    [(KG, ["tri", "saw", "d30", "fm"]), (KG, ["tri", "saw", "d30", "fm"]), (["KICK", "SNARE", "HAT", "ZAP"], DRUM)],
    [(FM, ["fm", "saw", "sin", "saw"]), (FM, ["fm", "saw", "sin", "saw"]), (["KICK", "SNARE", "TOM", "HAT"], DRUM)],
    [(["TRI", "SAW", "PULSE", "NOISE"], ["tri", "saw", "d50", "noise"]), (["TRI+SAW", "PUL+SAW", "PUL+TRI", "RING"], ["tri", "saw", "d40", "ring"]), (["KICK", "SNARE", "HAT", "TOM"], DRUM)],
    [(["50%", "25%", "12%", "6%"], ["d50", "d25", "d12", "d6"]), (["50%", "25%", "12%", "6%"], ["d50", "d25", "d12", "d6"]), (["TINY", "SHORT", "MID", "LONG"], ["drum"] * 4)],
    [(["HARP", "BASS", "BELLS", "FLUTE"], BL), (["CHIME", "XYLO", "PLING", "GUITAR"], BL), (["KICK", "SNARE", "CLICK", "HAT"], DRUM)]]
# registers that do nothing on a voice (measured on the 0.4.1 engine), slots a..h
OFF = [["f", "abcdh", "acdfg"], ["f", "abcd", "acdfg"], ["d", "c", "abcdg"], ["", "g", "g"], ["h", "h", "efg"],
       ["", "d", "abcdefgh"], ["", "", "b"], ["", "a", "ab"], ["", "", "ad"]]
REG_NAME = {"DUTY SEQ": "DUTY", "HW ENVELOPE": "ENV", "SWEEP RATE": "RATE", "PITCH DROP": "DROP", "WAVE RAM": "WAVE",
            "ENV SHAPE": "ENV", "ENV RATE": "RATE", "NOISE MIX": "NOISE", "BUZZ TUNE": "BUZZ", "WAVE BITS": "BITS",
            "LIST SPEED": "LIST", "DRUM TUNE": "TUNE", "ALGORITHM": "ALGO", "FEEDBACK": "FBACK", "MOD LEVEL": "BRIGHT",
            "MOD RATIO": "RATIO", "PULSE WIDTH": "WIDTH", "RESONANCE": "RESO", "MUX RATE": "TURNS", "PIN WIDTH": "PIN",
            "KEY CLICK": "CLICK", "SPEAKER": "CONE", "TICK LOCK": "TICKS"}
REG_HELP = {"DUTY SEQ": "PULSE WIDTH CHANGES BY ITSELF", "HW ENVELOPE": "THE CHIP'S OWN FADE", "SWEEP": "PITCH SLIDES UP OR DOWN: LASERS",
            "SWEEP RATE": "HOW FAST IT SLIDES", "LENGTH": "CUTS THE NOTE SHORT", "LINEAR": "SHORT, STABBY TRIANGLE NOTES",
            "PITCH DROP": "NOTE STARTS HIGH AND FALLS", "TREMOLO": "LOUDNESS WOBBLE", "WAVE RAM": "15 MORE DRAWN WAVES",
            "ENV SHAPE": "THE REPEATING ENVELOPE'S SHAPE", "ENV RATE": "KEY = FOLLOWS YOUR NOTE", "NOISE MIX": "HISS ON TOP OF THE TONE",
            "BUZZ TUNE": "BUZZ PITCH AGAINST THE NOTE", "ATTACK": "HOW SLOWLY THE NOTE STARTS", "UNISON": "HOW FAR APART THE TWINS ARE",
            "WAVE BITS": "LESS BITS = ROUGHER WAVE", "LIST SPEED": "HOW FAST THE SERIAL LIST PLAYS", "DRUM TUNE": "DRUMS HIGHER OR LOWER",
            "ALGORITHM": "HOW THE 4 PARTS ARE WIRED", "FEEDBACK": "MORE EDGE, THEN NOISE", "MOD LEVEL": "HOW BRIGHT THE FM IS",
            "MOD RATIO": "WARM, HOLLOW OR METAL", "DECAY": "HOW FAST IT FALLS TO SUSTAIN", "RELEASE": "HOW LONG IT RINGS AFTER THE KEY",
            "LFO": "VIBRATO AND TREMOLO TOGETHER", "PULSE WIDTH": "HOW THIN THE PULSE IS", "PWM": "THE WIDTH MOVES BY ITSELF",
            "CUTOFF": "THE FAMOUS FILTER. OPEN = OFF", "RESONANCE": "A PEAK AT THE CUTOFF", "SUSTAIN": "THE LEVEL WHILE YOU HOLD",
            "MUX RATE": "HOW LONG EACH NOTE'S TURN LASTS", "PIN WIDTH": "THIN PULSES = THIN SOUND", "KEY CLICK": "A CLICK WHEN THE NOTE STARTS",
            "SPEAKER": "HOW BIG THE CONE IS", "RANGE": "STAY IN 25 KEYS, OR PLAY THEM ALL", "TICK LOCK": "NOTES WAIT FOR THE GAME'S TICK",
            "RING": "HOW LONG THE BLOCK RINGS", "TONE": "HOW BRIGHT THE BLOCK IS"}
TITLE = {"chip": "MACHINE", "lane": "VOICE", "shape": "SHAPE", "vol": "VOLUME", "level": "LEVEL", "decay": "FADE", "noise": "NOISE PITCH",
         "stack": "CHIPS", "d_vel": "VELOCITY", "d_mono": "MONO", "d_glide": "GLIDE", "d_bounce": "BOUNCE", "length": "LENGTH",
         "ticks": "SPEED", "clock": "CLOCK", "run": "RUN", "arp_mode": "PLAYS", "arp_ord": "ORDER", "vib": "VIBRATO", "vib_spd": "VIB SPEED",
         "k_serial": "SERIAL", "k_pwm": "PWM DEPTH", "k_flt": "FILTER SWEEP", "k_time": "SWEEP TIME", "echo": "ECHO", "echo_t": "TIME",
         "echo_fb": "REPEATS", "echo_dmp": "DARKEN", "crush": "CRUSH", "dsamp": "SLOW", "cutoff": "CUTOFF", "reso": "RESO",
         "d_sync": "KEY SYNC", "d_led": "LED FILTER", "d_wide": "WIDE", "d_pong": "ECHO PONG", "b_clock": "CLOCK", "b_data": "DATA",
         "b_row": "ROW", "b_tick": "TICK", "b_gate": "GATE", "b_bleed": "BLEED", "b_pins": "PINS", "b_on": "BEND",
         "m_vol": "VOL MACRO", "m_pitch": "PITCH MACRO", "m_shape": "SHAPE MACRO", "m_speed": "MACRO SPEED",
         **{f"s{n}": f"STEP {n}" for n in range(1, 5)}, **{f"m{q}{n}": f"STEP {n}" for q in "vpd" for n in range(1, 9)}}
STEPPED, LOUD, SHAPED = "NOTES UP OR DOWN FROM THE KEY", "LOUDNESS ON THIS STEP. 0 = SILENT", "THE SHAPE ON THIS STEP"
LANE_MODE = "OFF, PLAY ONCE, OR LOOP FROM A STEP"
HELP = {"chip": "PICK A SOUND CHIP. IT RESETS THE NOTES", "lane": "WHICH PART OF THE CHIP YOUR KEYS PLAY", "shape": "THE TONE COLOUR OF THIS VOICE",
        "vol": "HOW LOUD CHIPCORE IS", "level": "THE 16 LOUDNESS STEPS OF THE CHIP", "decay": "HOLD THE NOTE, OR FADE FAST TO SLOW",
        "noise": "HISS HIGH OR RUMBLE LOW", "stack": "ADD A SECOND CHIP: TWICE THE NOTES", "d_vel": "HIT HARDER = LOUDER",
        "d_mono": "ONE NOTE AT A TIME", "d_glide": "SLIDE FROM NOTE TO NOTE", "d_bounce": "ARP STEPS GO UP, THEN BACK DOWN",
        "length": "HOW MANY STEPS BEFORE IT REPEATS", "ticks": "TICKS PER STEP: LESS IS FASTER", "clock": "THE CHIP'S HEARTBEAT. SONG = MPC TEMPO",
        "run": "TURN THE ARP ON", "arp_mode": "THESE STEPS, OR THE CHORD YOU HOLD", "arp_ord": "WHICH WAY THE NOTES GO", "vib": "PITCH WOBBLE",
        "vib_spd": "HOW FAST IT WOBBLES", "k_serial": "255 SECRET NOTE STARTS. 0 = NONE", "k_pwm": "HOW FAR THE PULSE WIDTH MOVES",
        "k_flt": "HOW FAR THE FILTER MOVES", "k_time": "HOW LONG ONE SWEEP TAKES", "echo": "HOW LOUD THE ECHO IS",
        "echo_t": "TIME BETWEEN ECHOES, IN CHIP TICKS", "echo_fb": "HOW LONG THE ECHO GOES ON", "echo_dmp": "EACH REPEAT GETS DARKER",
        "crush": "FEWER BITS = MORE CRUNCH", "dsamp": "A SLOWER OUTPUT CHIP = MORE GRIT", "cutoff": "TAKE THE TOP OFF THE SOUND",
        "reso": "A PEAK AT THE CUTOFF", "d_sync": "KEYGEN SWEEPS RESTART ON EACH NOTE", "d_led": "THE OLD COMPUTER'S SOFT FILTER",
        "d_wide": "KEYGEN VOICES SPREAD LEFT AND RIGHT", "d_pong": "ECHO JUMPS LEFT TO RIGHT", "b_clock": "SLOW THE CHIP: PITCH FALLS",
        "b_data": "GROUND A DATA BIT NOW AND THEN", "b_row": "THE ARP JUMPS TO WRONG STEPS", "b_tick": "THE HEARTBEAT DRAGS",
        "b_gate": "TICKS GO MISSING", "b_bleed": "OUTPUT LEAKS BACK INSIDE OUT", "b_pins": "WHICH PINS THE FAULTS TOUCH",
        "b_on": "UP = BENT. DOWN = CLEAN AGAIN", "m_vol": LANE_MODE, "m_pitch": LANE_MODE, "m_shape": LANE_MODE,
        "m_speed": "TICKS PER STEP, FOR ALL THREE LANES", **{f"s{n}": STEPPED for n in range(1, 5)},
        **{f"mv{n}": LOUD for n in range(1, 9)}, **{f"mp{n}": STEPPED for n in range(1, 9)}, **{f"md{n}": SHAPED for n in range(1, 9)}}
IDLE_HELP = {"PLAY": "PICK A MACHINE UP HERE, THEN PLAY", "CHIP": "THESE CONTROLS CHANGE WITH THE MACHINE",
             "ARP": "ONE KEY PLAYS A RUN OF NOTES", "MACRO": "EVERY NOTE WALKS THROUGH THESE STEPS",
             "MACRO 2": "THE SHAPE LANE, AND THE LANE SWITCHES", "FX": "ECHO, GRIT AND FILTER FOR EVERY MACHINE",
             "BENT": "NOTHING HERE CAN HURT YOUR MPC"}
IVL = ["ROOT", "MIN 2", "MAJ 2", "MIN 3", "MAJ 3", "4TH", "TRITONE", "5TH", "MIN 6", "MAJ 6", "MIN 7", "MAJ 7", "OCTAVE"]
FOCUS = {"PLAY": "ffe2262b", "CHIP": "ff6cf2ff", "ARP": "ffffe05c", "MACRO": "ff78ffbe", "MACRO 2": "ff78ffbe", "FX": "ffffb244", "BENT": "ffffd060"}
MARK = (1140, 11, 118)          # the Greasy.wtf mark: x, y, width on the 1280 x 628 page
X8, X4 = (10, 60, 110, 160, 218, 268, 318, 368), (10, 113, 216, 319)


def words(pid):
    """What the read-out says at each frame, frame k = k / (frames - 1) of the control's travel."""
    if pid in MODE_IDS:
        return ["OFF", "ONCE"] + [f"LOOP{n}" for n in range(1, 9)]
    lo, hi, steps, _ = RANGES[pid]
    n = steps or 101
    vals = [round(lo + (hi - lo) * k / (n - 1)) for k in range(n)]
    if pid in ("s1", "s2", "s3", "s4") or pid in PITCH_STEPS:
        return [f"+{v}" if v > 0 else str(v) for v in vals]
    if pid == "decay":
        return ["HOLD", "FAST", "2", "3", "4", "5", "6", "7", "SLOW"]
    if pid == "cutoff":
        hz = [40 * 450 ** (v / 100) for v in vals]
        return ["OPEN" if v >= 100 else f"{h / 1000:.1f}K" if h >= 1000 else f"{round(h)}HZ" for v, h in zip(vals, hz)]
    f = {"k_serial": lambda v: f"#{v}" if v else "OFF", "echo_fb": lambda v: f"{v}%" if v else "AUTO",
         "length": lambda v: f"{v} STEP" + ("S" if v > 1 else ""), "crush": lambda v: f"{16 - v}BIT" if v else "OFF",
         "dsamp": lambda v: f"/{v + 1}" if v else "OFF", "vib": lambda v: str(v) if v else "OFF"}.get(pid)
    if not f:
        f = (lambda v: f"{v}TK") if pid in ("echo_t", "ticks", "m_speed", "k_time") else (lambda v: f"{v}%") if not steps else str
    return [f(v) for v in vals]


def register_word(s):
    """A register's value from the engine ("RATE 5", "FADE 2") as it fits 42 cells."""
    s = s.replace("12-25-50", "12..50")
    m = re.fullmatch(r"(FADE|LOOP|SWELL|DEPTH|RATE|DOWN|UP|NOISE|WAVE|CLICK|CONE|PIN|PWM|RES|LFO|ALG|LVL|S|FB) (\d+)", s)
    if not m:
        return s
    a, n = m.groups()
    return n if a not in ("FADE", "LOOP", "SWELL", "DOWN", "UP") else ("DN" if a == "DOWN" else a) + n


# ---------------------------------------------------------------------------------------------------------------
# A page: the painted background, then three layers of components. "under": moving pictures that take no touches,
# "cells": the controls, "over": sticky tape on a control that does nothing right now, and the step lights.
# ---------------------------------------------------------------------------------------------------------------
def box(x, y, w, h, page=True):
    return f"{x * 3 + (1 if page else 0)} {y * 3} {w * 3} {h * 3}"


class Skin:
    def __init__(self, params, controls):
        self.p, self.controls = params, controls
        self.assets, self.defs, self.known = {}, {}, {}
        self.fam = [c["family"] for c in controls["chips"]]
        self.knobs, self.films = 0, 0

    def add(self, name, im):
        """Keep a picture once, whatever name asks for it."""
        im = im if isinstance(im, Image.Image) else im.big()
        name = re.sub(r"[^A-Za-z0-9 -]+", "_", name)               # plain file names only
        key = (im.size, hashlib.sha1(im.tobytes()).digest())
        if key not in self.known:
            if f"{name}.png" in self.assets:
                raise ValueError(f"two pictures called {name}")
            self.assets[f"{name}.png"] = im
            self.known[key] = f"{name}.png"
        return self.known[key]

    def strip(self, name, frames):
        ims = [f.big() for f in frames]
        out = Image.new("RGBA", (ims[0].width, ims[0].height * len(ims)))
        for k, im in enumerate(ims):
            out.paste(im, (0, k * im.height))
        if out.height > 16384:
            raise ValueError(f"{name}: film strip {out.height} px tall")
        return self.add(name, out)

    # conditions: a component is there only while all of them hold
    def when(self, pid, lo, hi=None):
        p = self.p[pid]
        n = len(p.choices) if p.choices else SCREEN[pid] + 1 if pid in SCREEN else RANGES[pid][2] or 101
        hi = lo if hi is None else hi
        return f"IndexedEnabling/{lo}/{n}/{p.handle}" if lo == hi else f"RangedEnabling/{lo}/{hi}/{n}/{p.handle}"

    def family(self, *fams):
        ks = [k for k, f in enumerate(self.fam) if f in fams]
        if ks[-1] - ks[0] + 1 != len(ks):
            raise ValueError("families must be neighbours")
        return self.when("chip", ks[0], ks[-1])


class Page:
    def __init__(self, skin, name, title):
        self.s, self.name, self.k = skin, name, KIT[name]
        self.under, self.cells, self.over, self.rects, self.count = [], [], [], [], 0
        k = self.k
        b = self.bg = Pix(W, H)
        b.dither(0, 23, W, H - 23, k["bg"], k["bg2"])
        b.R(0, 0, W, 21, k["head"]); b.R(0, 21, W, 1, k["lt"]); b.R(0, 22, W, 1, k["dk"])
        if name == "CHIP":                          # the keygen's copper bars
            for q, y in (("#c0262b", 1), ("#d0782a", 3), ("#2a78c0", 16), ("#7a2ac0", 18)):
                b.R(0, y, W, 1, mix(q, k["head"], .35)); b.R(0, y + 1, W, 1, mix(q, k["head"], .7))
        chrome = ("#ffffff", "#dfe4f4", "#9aa4c8", "#5c668c", "#f2d49a", "#fff2cc", "#c9a468")
        x = 7
        for part in ("CHIP", "//", "CORE"):
            b.T(part, x, 4, "#ff3a3f" if part == "//" else (lambda r: chrome[r]), 2, sh="#000000")
            x += len(part) * 12
        if title:
            b.T(title, 134, 3, "#ffffff")

    # ---- components
    def comp(self, layer, name, definition, bounds, pid=None, when=(), focus="No"):
        """definition is kept once per different content."""
        text = json.dumps(definition)
        key = self.s.known.get(text)
        if not key:
            key = self.s.known[text] = f"c{len(self.s.defs)} {name}"
            self.s.defs[key] = definition
        layer.append(ui.entry(name, key, ui.obj(("version", 1), ("handleName", "Data")), bounds, focus, "Show" if pid is None else "Hide",
                              "Always", remap=[("Data", self.s.p[pid].handle)] if pid else (), invalidating=list(when) or None))

    def pic(self, layer, name, p, when=()):
        """A still picture (a Pix that knows where it is on the page), cut to its ink. Takes no touches."""
        cut = p.im.getbbox()
        if not cut:
            raise ValueError(f"{name}: empty picture")
        im = p.im.crop(cut).resize(((cut[2] - cut[0]) * 3, (cut[3] - cut[1]) * 3), Image.NEAREST)
        file = self.s.add(name, im)
        self.comp(layer, name, ui.component_definition([], [], "00000000", ignore_mouse=True, bg_image=file),
                  box(p.ox + cut[0], p.oy + cut[1], cut[2] - cut[0], cut[3] - cut[1]), None, when)

    def film(self, layer, name, pid, frames, when=()):
        """A picture per value of a control, cut to the ink of all frames together. Takes no touches."""
        cuts = [c for c in (f.im.getbbox() for f in frames) if c]
        cut = (min(c[0] for c in cuts), min(c[1] for c in cuts), max(c[2] for c in cuts), max(c[3] for c in cuts))
        small = []
        for f in frames:
            q = Pix(1, 1); q.im = f.im.crop(cut); q.w, q.h = q.im.size
            small.append(q)
        file = self.s.strip(name, small)
        x, y, w, h = frames[0].ox + cut[0], frames[0].oy + cut[1], cut[2] - cut[0], cut[3] - cut[1]
        data = ui.obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file), ("numFrames", len(frames)), ("handleName", "Data"))
        self.comp(layer, name, ui.component_definition([], [ui.entry("film", "Image", data, box(0, 0, w, h, False), "No", "Show", "Always")],
                                                       "00000000", ignore_mouse=True), box(x, y, w, h), pid, when)

    def cell(self, pid, x, y, w, h, kids, overlay="knob overlay", when=()):
        focus = ui.entry("focus", "Focus", ui.focus_data(FOCUS[self.name]), box(0, 0, w, h, False), "No", "Show", "WhenFocussed")
        actions = ui.control_actions(overlay) if overlay else [ui.action("Mouse Down", "Q-Link", "Data")]
        self.comp(self.cells, self.s.p[pid].name, ui.component_definition(actions, [focus] + kids, "00000000"), box(x, y, w, h), pid, when, "Yes")
        self.count += 1

    def button(self, on, off, bid, group, rect):
        return ui.entry(f"button {bid}", "Button", ui.button_data(on, off, bid, group), box(*rect, False), "No", "Show", "Always")

    def texts(self, name, pid, ws, x, y, w, h, col, sub=None, pics=None, when=()):
        frames = []
        for i, s in enumerate(ws):
            p = Pix(w, h, ox=x, oy=y)
            if pics or sub:
                p.T(s, x + w / 2, y + 1, col, 1, "m")
                if tw(s) > w:
                    raise ValueError(f"{s!r} is too wide for {name}")
                if pics:
                    wave(p, pics[i], x + (w - 30) // 2, y + 10, 30, 5, mix(col, self.k["lcd"], .25))
                else:
                    p.T(sub[i], x + w / 2, y + 9, self.k["mut"], 1, "m")
            elif tw(s) > w and s.count(" ") == 1:           # two words, two lines
                for j, part in enumerate(s.split()):
                    p.T(part, x + w / 2, y + 1 + j * 8, col, 1, "m")
            else:
                p.fit(s, x, y, w, h, col)
            frames.append(p)
        self.film(self.under, name, pid, frames, when)

    # ---- tape over a control that does nothing right now: it says why, and lets touches through
    def tape(self, x, y, w, h, lines, when, lcd):
        """lcd: the read-out's rectangle, left clear so the value can still be read."""
        p = Pix(w, h, ox=x, oy=y)
        p.im.paste(mix(self.k["bg"], "#000000", .1)[:3] + (150,), (1, 1, w - 1, h - 1))
        lx, ly, lw, lh = lcd
        p.im.paste((0, 0, 0, 0), (lx - x, ly - y, lx - x + lw, ly - y + lh))
        th = 16 if h > 60 and w > 60 else len(lines) * 9 + 3
        tx, tyw = (x + 1, w - 2)
        ty = y + 14 + (ly - y - 15 - th) // 2 if w < 60 else y + h - th - 1
        p.R(tx, ty, tyw, th, "#f3e7b4"); p.R(tx, ty, tyw, 1, "#fffbe4"); p.R(tx, ty + th - 1, tyw, 1, "#a8925a")
        for j in range(0, th, 2):
            p.R(tx, ty + j, 1, 1, "#a8925a"); p.R(tx + tyw - 1, ty + j, 1, 1, "#a8925a")
        for i, s in enumerate(lines):
            if tw(s) > tyw - 1:
                raise ValueError(f"tape text {s!r} is too wide")
            p.T(s, x + w / 2, ty + (th - len(lines) * 9 + 1) // 2 + i * 9, "#2a2014", 1, "m")
        for c in (when if when and isinstance(when[0], (list, tuple)) else [when]):
            self.pic(self.over, "tape " + " ".join(lines).lower() + f" {self.name.lower()} {w}x{h}", p, c)

    # ---- the slider cell of the locked MACRO 2 page: title plate, ruler and slider, read-out. 48 wide.
    def slider(self, pid, x, y, h, title=None, col=None, bi=False, cap="#9aa8dc", sub=None, readout=True):
        k, col, w = self.k, col or self.k["val"], 48
        self.bg.bev(x, y, w, h, k["lt"], k["dk"], k["face"])
        self.bg.plate(x, y, w, TITLE[pid] if title is None else title, k)
        wh = h - 35
        n = len(self.s.p[pid].choices) if self.s.p[pid].choices else RANGES[pid][2] or 61
        key = f"slider {self.name.lower()} {wh} {n} {col[1:]}{' bi' if bi else ''}"
        file = self.s.films_cache.get(key)
        if not file:
            file = self.s.films_cache[key] = self.s.strip(key, [slider_frame(k, wh, n, i / (n - 1), col, bi, cap) for i in range(n)])
        self.bg.lcd(x + 2, y + h - 20, w - 4, 18, k)
        self.cell(pid, x, y, w, h, [ui.entry("slider", "Knob", ui.knob_filmstrip_data(file, n, "Vertical"), box(10, 14, 28, wh, False), "No", "Show", "Always")],
                  "pitch overlay" if bi else "knob overlay")
        if readout:
            self.texts(f"say {pid}", pid, words(pid), x + 3, y + h - 20, 42, 18, col, sub=sub)
        return x + 2, y + h - 20, 44, 18

    def knob(self, pid, x, y, kx, ky):
        p = self.s.p[pid]
        n = len(p.choices) if p.choices else RANGES[pid][2] or 61
        n = 61 if n > 61 else n
        key = f"knob {self.name.lower()} {n}"
        file = self.s.films_cache.get(key)
        if not file:
            file = self.s.films_cache[key] = self.s.strip(key, [knob_frame(self.k, n, i / (n - 1), self.name == "PLAY") for i in range(n)])
        return ui.entry("knob", "Knob", ui.knob_filmstrip_data(file, n), box(kx, ky, 29, 29, False), "No", "Show", "Always")

    # ---- knob cell of the locked page: title, knob left, read-out right. 97 wide.
    def wide(self, pid, x, y, h, right=" ", ws=None, pips=True, paint=None, when=(), say=True):
        k, w, p = self.k, 97, paint or self.bg
        p.bev(x, y, w, h, k["lt"], k["dk"], k["face"]); p.plate(x, y, w, TITLE[pid], k, right=right)
        ky = 16 if h > 60 else 14
        p.lcd(x + 34, y + ky + 1, 61, 18, k)
        self.cell(pid, x, y, w, h, [self.knob(pid, x, y, 4, ky)], when=when)
        if say:
            self.texts(f"say {pid}", pid, ws or words(pid), x + 35, y + ky + 1, 58, 18, k["val"], when=when)
        if pips:
            n = len(ws) if ws else RANGES[pid][2] if RANGES[pid][2] and RANGES[pid][2] <= 16 else 11
            cw, on, off = 55 // n, k["acc"] if self.name == "PLAY" else k["val"], mix(k["face"], k["dk"], .5)
            frames = []
            for f in range(n):
                q = Pix(55, 4, ox=x + 38, oy=y + ky + 23)
                for i in range(n):
                    q.R(x + 38 + i * cw, y + ky + 23, cw - 1, 4, on if (i == f if ws else i <= f) else off)
                frames.append(q)
            self.film(self.under, f"pips {self.name.lower()} {n}{' pick' if ws else ''}", pid, frames, when)
        return x + 34, y + ky + 1, 61, 18

    # ---- a two-way switch: the whole cell is the button
    def switch(self, pid, x, y, h, say, right=None):
        k, w, files = self.k, 97, []
        self.bg.bev(x, y, w, h, k["lt"], k["dk"], k["face"])
        for on in (1, 0):
            p = Pix(w - 4, h - 4, k["face"], ox=x + 2, oy=y + 2)
            if h < 30:
                if right: p.T(right, x + 5, y + 14, k["mut"])
                p.T(TITLE[pid], x + 5, y + 4, k["tx"]); p.T(say[on], x + (23 if right else 5), y + 14, "#a3161b" if on else k["mut"])
                dip(p, x + 74, y + 3, on, 16, 20)
            else:
                p.plate(x, y, w, TITLE[pid], k, right=right if right else ("ON" if on else "OFF"))
                if h < 60:
                    dip(p, x + 9, y + 16, on, 18, 26)
                    p.lcd(x + 34, y + 15, 61, 18, k); p.fit(say[on], x + 35, y + 15, 58, 18, k["val"])
                else:
                    dip(p, x + 8, y + 20, on, 22, 40)
                    p.lcd(x + 38, y + 22, 55, 34, k)
                    for j, s in enumerate(say[on]):
                        p.T(s, x + 65.5, y + 29 + j * 11, k["val"], 1, "m")
            files.append(self.s.add(f"switch {pid} {'on' if on else 'off'}", p))
        self.cell(pid, x, y, w, h, [self.button(*files, 1, 1, (2, 2, w - 4, h - 4))], None)
        return (x + 34, y + 15, 61, 18) if h < 60 else (x + 38, y + 22, 55, 34)

    # ---- captions
    def tag(self, x, y, n):
        k = self.k
        self.bg.R(x, y, 15, 9, k["dk"]); self.bg.T(f"Q{n}", x + 2, y + 1, "#ffffff" if self.name == "PLAY" else k["band"])

    def band(self, y, n1, s1, n2=None, s2="", paint=None):
        self.tag(10, y, n1); self.bg.T(s1, 29, y + 1, self.k["band"])
        if n2:
            self.tag(218, y, n2); self.bg.T(s2, 237, y + 1, self.k["band"])

    def frame(self, x, y, w, h, pad=2):
        self.rects.append(box(x - pad, y - pad, w + 2 * pad, h + 2 * pad))

    def line(self, name, s, x, y, col, al="l", when=(), layer=None):
        w = tw(s)
        x = x - w if al == "r" else round(x - w / 2) if al == "m" else x
        p = Pix(w, 7, ox=x, oy=y)
        p.T(s, x, y, col)
        self.pic(self.under if layer is None else layer, name, p, when)

    def helps(self):
        """One line under the title that follows the control being turned (Help Line, sent by the plugin)."""
        k = self.k
        col = mix("#d0cabb" if self.name == "PLAY" else k["mut"], k["head"], .1)
        mine = {}
        for pid in dict(PAGES)[self.name]:
            if pid in MACROS:
                for f, regs in enumerate(self.s.controls["families"]):
                    r = regs[MACROS.index(pid)]
                    mine[100 + 8 * f + MACROS.index(pid)] = REG_HELP[r["label"]] if r else "THIS CHIP HAS NOTHING HERE"
            else:
                mine[1 + IDS.index(pid)] = HELP[pid]
        runs, last = [], None                       # neighbours with the same words share one picture
        for n in range(256):
            s = mine.get(n, IDLE_HELP[self.name])
            if s == last:
                runs[-1][1] = n
            else:
                runs.append([n, n, s])
            last = s
        for lo, hi, s in runs:
            if len(s) > 40:
                raise ValueError(f"help line over 40 letters: {s}")
            self.line(f"help {self.name.lower()} {s[:18].lower()}", s, 134, 12, col, when=[self.s.when("ui_help", lo, hi)])

    def lights(self, pid, light, n, x, y, when=()):
        """The title plate of the step that is playing lights up."""
        p = Pix(44, 10, ox=x + 2, oy=y + 2)
        p.plate(x, y, 48, TITLE[pid], self.k, True)
        self.pic(self.over, f"lit {self.name.lower()} {TITLE[pid].lower()}", p, [self.s.when(light, n), *when])

    def wake(self, mode, y):
        """The lane's own switch: tap a sleeping lane and it loops, tap again and it sleeps."""
        k, x, w, s = self.k, 250, 166, self.s
        text, tag = "LANE OFF: TAP TO WAKE", Pix(w, 16, ox=x, oy=y - 17)
        t = tw(text) + 8
        tag.R(416 - t, y - 10, t, 9, "#e2262b"); tag.T(text, 416 - t / 2, y - 9, "#ffffff", 1, "m")
        s.films_cache.setdefault("clear", s.add("clear", Pix(w, 16)))
        self.pic(self.under, "lane off", tag, [s.when(mode, 0)])
        frames = [Pix(w, 16, ox=x, oy=y - 17)]
        for m in ["ONCE"] + [f"LOOP {n}" for n in range(1, 9)]:
            p, z = Pix(w, 16, ox=x, oy=y - 17), f"{m}: TAP TO SLEEP"
            t = tw(z) + 8
            p.R(416 - t, y - 10, t, 9, k["acc"]); p.T(z, 416 - t / 2, y - 9, "#06140f", 1, "m")
            frames.append(p)
        self.film(self.under, "lane on", mode, frames)
        blank = s.films_cache["clear"]
        for lo, hi, to in ((0, 0, 2), (1, 9, 0)):
            self.comp(self.cells, f"{s.p[mode].name} wake", ui.component_definition([], [self.button(blank, blank, to, 10, (0, 0, w, 16))], "00000000"),
                      box(x, y - 17, w, 16), mode, [s.when(mode, lo, hi)])


# ---------------------------------------------------------------------------------------------------------------
# The pages
# ---------------------------------------------------------------------------------------------------------------
def shapes():
    """Every different set of Shape names with the (families, voice) that use it."""
    out = []
    for f, voices in enumerate(SHAPE):
        for lane, sh in enumerate(voices):
            for g in out:
                if g[0] is sh and g[2] == lane and g[1][-1] == f - 1:
                    g[1].append(f)
                    break
            else:
                out.append((sh, [f], lane))
    return out


def play(s):
    g = Page(s, "PLAY", "PICK A MACHINE AND PLAY")
    k, b, w = g.k, g.bg, s.when
    b.R(5, 23, 416, 41, "#2a2624"); b.R(5, 23, 1, 41, "#5f5a50"); b.R(420, 23, 1, 41, "#f0ecdf")
    kids = []
    for i in range(11):                             # the cartridge shelf
        x, files = int(8 + i * 37.4), []
        for on in (1, 0):
            p = Pix(36, 40, "#2a2624", ox=x, oy=23)
            y = 24 if on else 27
            p.R(x, y, 36, 36, "#d9d4c6" if on else "#6d675c"); p.R(x, y, 36, 1, "#ffffff" if on else "#8f887a")
            for j in range(5):
                p.R(x + 5 + j * 6, y + 2, 2, 2, "#8f887a" if on else "#4d4842")
            p.R(x + 2, y + 6, 32, 19, "#1a1c2c" if on else "#38342f"); machine(p, i, x + 6, y + 8, 1, None if on else "#38342f")
            p.R(x + 1, y + 26, 34, 9, "#e2262b" if on else "#4d4842"); p.T(CHIP[i][0], x + 18, y + 27, "#ffffff" if on else "#cfc8b8", 1, "m")
            files.append(s.add(f"cart {i} {'on' if on else 'off'}", p))
        kids.append(g.button(*files, i, 11, (x - 8, 0, 36, 40)))
    g.comp(g.cells, "machine shelf", ui.component_definition([], kids, "00000000"), box(8, 23, 410, 40), "chip")
    b.R(5, 63, 416, 4, "#7a5a3a"); b.R(5, 63, 416, 1, "#b08a5c")
    frames = []
    for m in CHIP:
        p = Pix(130, 7, ox=10, oy=70)
        p.T(f"{m[1]} ({m[2]})", 10, 70, "#a3161b"); frames.append(p)
        if tw(f"{m[1]} ({m[2]})") > 121:
            raise ValueError(f"{m[1]}: name runs into the note count")
    g.film(g.under, "machine name", "chip", frames)
    for f, voices in enumerate(VOICE):
        for lane, (name, n, what) in enumerate(voices):
            at = [s.family(f), w("lane", lane)]
            g.line(f"about {f} {lane}", f"{name}: {what}", 416, 70, k["band"], "r", at)
            for two in (0, 1):
                g.line(f"notes {n * (1 + two)}", f"UP TO {n * (1 + two)} NOTES" if n * (1 + two) > 1 else "ONE NOTE", 134, 70, k["band"],
                       when=at + [w("stack", two), w("d_mono", 0)])
    g.line("notes 1", "ONE NOTE", 134, 70, k["band"], when=[w("d_mono", 1)])
    y1, y2, h = 81, 131, 47
    g.wide("chip", X4[0], y1, h, "Q1", ws=[c[0] for c in CHIP])
    g.wide("lane", X4[1], y1, h, ws=["", "", ""], say=False)
    for f, voices in enumerate(VOICE):
        g.texts(f"voice {f}", "lane", [v[0] for v in voices], X4[1] + 35, y1 + 15, 58, 18, k["val"], when=[s.family(f)])
    lcd = g.wide("shape", X4[2], y1, h, pips=False, say=False)
    for i, (sh, fams, lane) in enumerate(shapes()):
        at = [s.family(*fams), w("lane", lane)]
        if sh:
            g.texts(f"shape {i}", "shape", sh[0], X4[2] + 35, y1 + 15, 58, 18, k["val"], when=at)
            frames = []
            for kind in sh[1]:
                p = Pix(42, 7, ox=X4[2] + 44, oy=y1 + 36)
                wave(p, kind, X4[2] + 44, y1 + 36, 42, 7, k["tx"]); frames.append(p)
            g.film(g.under, f"shape wave {i}", "shape", frames, at)
            # The shape lane, a DUTY sequence or the buzzer's own ENV shape plays instead of this knob: say where it is set.
            own = [s.family(*fams), w("lane", lane)] if (fams[0], lane) in ((0, 0), (2, 1)) else None
            if own:
                g.tape(X4[2], y1, 97, h, ["SET ON CHIP"], own + [w("c_a", 1, 15)] + ([w("m_shape", 0)] if lane == 0 else []), lcd)
            g.tape(X4[2], y1, 97, h, ["SET ON MACRO 2"], at + [w("m_shape", 1, 9)] + ([w("c_a", 0)] if (fams[0], lane) == (2, 1) else []), lcd)
        else:
            g.texts("shape fixed", "shape", ["FIXED"] * 4, X4[2] + 35, y1 + 15, 58, 18, k["val"], when=at)
            g.tape(X4[2], y1, 97, h, ["HAS ONE SHAPE"], at, lcd)
    g.wide("vol", X4[3], y1, h)
    g.wide("level", X4[0], y2, h, "Q2")
    lcd = g.wide("decay", X4[1], y2, h)
    g.tape(X4[1], y2, 97, h, ["NOT ON CLICKS"], [s.family(7), w("lane", 2)], lcd)
    lcd = g.wide("noise", X4[2], y2, h)
    g.tape(X4[2], y2, 97, h, ["NOT THIS VOICE"], [[s.family(0, 1), w("lane", 0, 1)], [s.family(2, 3), w("lane", 0)],
                                                  [s.family(4), w("lane", 0, 1)], [s.family(5, 6, 7, 8)]], lcd)
    g.switch("stack", X4[3], y2, h, ("X1", "X2"), " ")
    for i, pid in enumerate(("d_vel", "d_mono", "d_glide", "d_bounce")):
        g.switch(pid, X4[i], 181, 26, ("OFF", "ON"), "Q3" if i == 0 else None)
    g.frame(10, y1, 406, h, 1); g.frame(10, y2, 406, h, 1); g.frame(10, 181, 406, 26, 1)
    return g


def chip(s):
    g = Page(s, "CHIP", None)
    k, b, w = g.k, g.bg, s.when
    for i in range(40):
        sx, sy = (i * 97) % W, 24 + (i * 53) % 184
        if sx < 5 or 30 < sy < 119 and 8 < sx < 418:
            continue
        b.R(sx, sy, 1, 1, "#4a3f80" if i % 3 else "#ffffff")
    frames = []
    for m in CHIP:
        p = Pix(200, 7, ox=134, oy=3)
        p.T("INSIDE THE " + m[1], 134, 3, "#ffffff"); frames.append(p)
    g.film(g.under, "inside", "chip", frames)
    g.band(23, 1, "THIS MACHINE'S OWN CONTROLS", 2)
    y, h = 33, 84
    regs = s.controls["families"]
    for i, pid in enumerate(MACROS):
        x = X8[i]
        lcd = g.slider(pid, x, y, h, title="", cap="#c58af4", readout=False)
        for f, fam in enumerate(regs):
            at, r = [s.family(f)], fam[i]
            if not r:
                p = Pix(48, h, k["face"], ox=x, oy=y)          # nothing plugged in here
                p.bev(x, y, 48, h, mix(k["lt"], k["bg"], .6), k["dk"], mix(k["face"], k["bg"], .55))
                p.R(x + 14, y + 10, 20, 46, "#08061a"); p.bev(x + 14, y + 10, 20, 46, k["dk"], mix(k["lt"], k["bg"], .5))
                for j in range(7):
                    p.R(x + 9, y + 13 + j * 6, 5, 2, "#8f7bd0"); p.R(x + 34, y + 13 + j * 6, 5, 2, "#8f7bd0")
                p.R(x + 22, y + 10, 4, 2, "#8f7bd0")
                p.T("EMPTY", x + 24, y + 63, k["mut"], 1, "m"); p.T("SOCKET", x + 24, y + 72, k["mut"], 1, "m")
                g.pic(g.over, "empty socket", p, at)
                continue
            p = Pix(44, 10, ox=x + 2, oy=y + 2)
            p.T(REG_NAME.get(r["label"], r["label"]), x + 24, y + 4, k["tx"], 1, "m")
            g.pic(g.under, "reg " + r["label"].lower(), p, at)
            g.texts(f"reg {f} {i}", pid, [register_word(v) for v in r["values"]], x + 3, y + h - 20, 42, 18, k["val"], when=at)
            off = [lane for lane in range(3) if "abcdefgh"[i] in OFF[f][lane]]
            if off:
                g.tape(x, y, 48, h, ["NOT ON", "THIS", "VOICE"], [at + [w("lane", lane)] for lane in off], lcd)
            live = [at + [w("lane", lane)] for lane in range(3) if lane not in off]
            need = {"SWEEP RATE": ("SWEEP", [[w("c_c", 0)], [w("c_c", 8)]]), "LIST SPEED": ("SERIAL", [[w("k_serial", 0)]]),
                    "RESONANCE": ("CUTOFF", [[w("c_c", 0)]])}.get(r["label"])
            if f == 6 and r["label"] == "DECAY":
                need = ("SUSTAIN", [[w("c_g", 0)]])
            if f == 2 and r["label"] == "ENV SHAPE":
                need, live = ("RATE", [[w("c_b", 0)]]), live[:1]
            if r["label"] == "DUTY SEQ":
                g.tape(x, y, 48, h, ["SHAPE", "LANE", "IS ON"], at + [w("lane", 0), w("m_shape", 1, 9)], lcd)
            if f == 6 and r["label"] in ("PULSE WIDTH", "PWM"):
                still = w("m_shape", 0)
                g.tape(x, y, 48, h, ["NEEDS", "PULSE"], [at + [w("lane", 0), w("shape", 0, 1), still], at + [w("lane", 0), w("shape", 3), still],
                                                         at + [w("lane", 1), w("shape", 0), still], at + [w("lane", 1), w("shape", 3), still]], lcd)
            elif need:
                g.tape(x, y, 48, h, ["NEEDS", need[0]], [a + c for a in live for c in need[1]], lcd)
    # below: what the keys play, one line per voice. KEYGEN has four controls of its own there instead.
    y, h = 131, 70
    b.T("WHAT YOUR KEYS PLAY", 113, 122, k["band"]); b.T("TAP A VOICE", 416, 122, k["mut"], 1, "r")
    b.bev(10, y, 97, h, k["lt"], k["dk"], "#0a0a20")
    for j in range(0, h - 2, 2):
        b.R(11, y + 1 + j, 95, 1, "#10102c")
    frames = []
    for i in range(11):
        p = Pix(95, 66, ox=11, oy=y + 2)
        machine(p, i, 22, y + 5, 3); p.T(CHIP[i][2], 58, y + 59, k["val"], 1, "m"); frames.append(p)
    g.film(g.under, "big machine", "chip", frames)
    for i in range(3):
        yy = y + i * 24
        b.bev(113, yy, 303, 22, k["dk"], k["dk"], k["face"])
        p = Pix(303, 22, ox=113, oy=yy)
        p.bev(113, yy, 303, 22, "#6cf2ff", k["dk"], "#3b2f70")
        p.R(117, yy + 7, 2, 7, k["ptr"]); p.R(119, yy + 8, 1, 5, k["ptr"]); p.R(120, yy + 9, 1, 3, k["ptr"])
        g.pic(g.under, "voice chosen", p, [w("lane", i)])
        for f, voices in enumerate(VOICE):
            if f == 4:
                continue
            name, n, what = voices[i]
            p = Pix(290, 14, ox=122, oy=yy + 4)
            p.T(name, 126, yy + 8, k["val"])
            for j in range(n):
                p.R(182 + j * 8, yy + 8, 6, 6, "#ffe05c"); p.R(183 + j * 8, yy + 9, 2, 2, "#ffffff")
            p.T(what, 222, yy + 8, k["tx"])
            g.pic(g.under, f"voice {f} {i} line", p, [s.family(f)])
    clear = s.add("clear row", Pix(303, 22))
    for lo, hi in ((0, 5), (7, 10)):
        g.comp(g.cells, "voice list", ui.component_definition([], [g.button(clear, clear, i, 3, (0, i * 24, 303, 22)) for i in range(3)], "00000000"),
               box(113, y, 303, h), "lane", [w("chip", lo, hi)])
    at = [w("chip", 6)]
    p = Pix(408, 9, ox=10, oy=120)
    p.dither(10, 120, 408, 9, k["bg"], k["bg2"])
    p.R(10, 120, 15, 9, k["dk"]); p.T("Q3", 12, 121, k["band"]); p.T("KEYGEN EXTRAS", 29, 121, k["band"])
    g.pic(g.under, "keygen caption", p, at)
    p = Pix(410, 74, ox=8, oy=129)
    p.dither(8, 129, 410, 74, k["bg"], k["bg2"])
    say = {"k_serial": ("SECRET", "NOTE STARTS"), "k_pwm": ("PULSE WIDTH", "MOVES"), "k_flt": ("FILTER", "MOVES"), "k_time": ("LENGTH OF", "ONE SWEEP")}
    for i, pid in enumerate(say):
        lcd = g.wide(pid, X4[i], y, h, pips=False, paint=p, when=at)
        for j, t in enumerate(say[pid]):
            p.T(t, X4[i] + 48.5, y + h - 21 + j * 9, k["mut"] if j else k["tx"], 1, "m")
        g.tape(X4[i], y, 97, h, ["NOT ON DRUMS"], at + [w("lane", 2)], lcd)
    words_ = [e for e in g.under if e[1][1][1][1].startswith("say k_")]          # the read-outs go on top of the picture
    g.under = [e for e in g.under if e not in words_]
    g.pic(g.under, "keygen extras", p, at)
    g.under += words_
    g.frame(10, 33, 198, 84); g.frame(218, 33, 198, 84); g.frame(10, y, 406, h)
    return g


def arp(s):
    g = Page(s, "ARP", "ARPEGGIO")
    k, b, w = g.k, g.bg, s.when
    g.band(23, 1, "FOUR STEPS")
    pids, ws = ("s1", "s2", "s3", "s4"), words("s1")
    interval = [IVL[abs(v) % 12 or (12 if v else 0)] for v in range(-24, 25)]
    x0, y0, sw, sh = 218, 33, 198, 74
    b.R(x0, y0, sw, sh, "#0b1030"); b.bev(x0, y0, sw, sh, k["dk"], k["lt"])

    def stars(p):
        for i in range(26):
            p.R(x0 + 3 + (i * 61) % (sw - 6), y0 + 3 + (i * 37) % 40, 1, 1, "#3d4a86" if i % 4 else "#ffffff")
    stars(b)
    ground = [max(y0 + 16, min(y0 + sh - 8, y0 + 47 - round(v * .95))) for v in range(-24, 25)]
    off, chord = [w("run", 0)], [w("run", 1), w("arp_mode", 1, 3)]
    for i, pid in enumerate(pids):
        lcd = g.slider(pid, X8[i], 33, 74, bi=True, sub=interval)
        g.tape(X8[i], 33, 48, 74, ["CHORD", "MODE"], chord, lcd)
        if i:
            g.tape(X8[i], 33, 48, 74, ["PAST", "LENGTH"], [w("run", 1), w("arp_mode", 0), w("length", 0, i - 1)], lcd)
        x, plats, idle, sing = x0 + 10 + i * 46, [], [], []
        for y in ground:
            p = Pix(38, 60, ox=x, oy=y0 + 13)
            p.R(x, y, 38, 2, "#8df08a"); p.R(x, y + 2, 38, 2, "#3f9e4c")
            for j in range(0, 38, 6):
                p.R(x + j, y + 4, 5, 2, "#8a5a34")
            plats.append(p)
            for out, on in ((idle, False), (sing, True)):
                p = Pix(12, 62, ox=x + 13, oy=y0 + 4)
                critter(p, x + 13, y - 11, 1, "#e2262b", sing=on); out.append(p)
        g.film(g.under, "platform", pid, plats)
        if i == 0:
            g.film(g.under, "chip waits", pid, idle, [w("ui_arp", 0)])
        g.film(g.under, "chip sings", pid, sing, [w("ui_arp", i + 1)])
        g.lights(pid, "ui_arp", i + 1, X8[i], 33, [w("arp_mode", 0)])
        if i:
            p = Pix(40, 58, (11, 16, 48, 170), ox=x - 1, oy=y0 + 14)
            g.pic(g.under, "past length", p, [w("length", 0, i - 1)])
    p = Pix(sw - 2, sh - 2, "#0b1030", ox=x0 + 1, oy=y0 + 1)            # chord mode: the held notes take turns
    stars(p)
    p.T("HOLD A CHORD:", x0 + sw / 2, y0 + 8, k["val"], 1, "m"); p.T("THE NOTES TAKE TURNS", x0 + sw / 2, y0 + 18, "#ffffff", 1, "m")
    for i in range(3):
        yy = y0 + 62 - i * 9
        p.R(x0 + 40 + i * 42, yy, 34, 4, "#5fd070"); p.R(x0 + 40 + i * 42, yy + 4, 34, 2, "#8a5a34")
    g.pic(g.under, "chord stage", p, chord)
    for n in range(5):
        q = (n - 1) % 3 if n else 0
        p = Pix(12, 12, ox=x0 + 51 + q * 42, oy=y0 + 51 - q * 9)
        critter(p, p.ox, p.oy, 1, "#e2262b", sing=n > 0)
        g.pic(g.under, "chip sings small" if n else "chip waits small", p, chord + [w("ui_arp", n)])
    p = Pix(sw - 2, sh - 2, (11, 16, 48, 150), ox=x0 + 1, oy=y0 + 1)
    p.R(x0 + 22, y0 + 3, 154, 11, "#e2262b"); p.T("RUN IS OFF: TURN RUN ON", x0 + sw / 2, y0 + 5, "#ffffff", 1, "m")
    g.pic(g.under, "run is off", p, off)
    y1, y2, h = 109, 159, 47
    lcd = g.wide("length", X4[0], y1, h, "Q2")
    g.tape(X4[0], y1, 97, h, ["RUN IS OFF"], off, lcd); g.tape(X4[0], y1, 97, h, ["CHORD MODE"], chord, lcd)
    lcd = g.wide("ticks", X4[1], y1, h); g.tape(X4[1], y1, 97, h, ["RUN IS OFF"], off, lcd)
    g.wide("clock", X4[2], y1, h, ws=["50 HZ", "60 HZ", "SONG", "100 HZ", "GAME 20", "10 HZ"])
    g.switch("run", X4[3], y1, h, ("OFF", "ON"), " ")
    lcd = g.wide("arp_mode", X4[0], y2, h, "Q3", ws=["STEPS", "CHORD", "CHORD X2", "CHORD X3"]); g.tape(X4[0], y2, 97, h, ["RUN IS OFF"], off, lcd)
    lcd = g.wide("arp_ord", X4[1], y2, h, ws=["UP", "DOWN", "UP/DN", "PLAYED", "RANDOM"]); g.tape(X4[1], y2, 97, h, ["RUN IS OFF"], off, lcd)
    g.wide("vib", X4[2], y2, h)
    lcd = g.wide("vib_spd", X4[3], y2, h); g.tape(X4[3], y2, 97, h, ["NEEDS VIBRATO"], [w("vib", 0)], lcd)
    g.frame(10, 33, 198, 74, 1); g.frame(10, y1, 406, h, 1); g.frame(10, y2, 406, h, 1)
    return g


def macro(s):
    g = Page(s, "MACRO", "MACRO LANES")
    h = 77
    for y, n, name, pre, mode, light, bi in ((33, 1, "VOLUME LANE", "mv", "m_vol", "ui_vol", False), (128, 3, "PITCH LANE", "mp", "m_pitch", "ui_pitch", True)):
        g.band(y - 10, n, name, n + 1)
        for i in range(8):
            pid = f"{pre}{i + 1}"
            g.slider(pid, X8[i], y, h, col="#ffe05c" if bi else "#78ffbe", bi=bi,
                     sub=[IVL[abs(v) % 12 or (12 if v else 0)] for v in range(-24, 25)] if bi else None)
            g.lights(pid, light, i + 1, X8[i], y)
        g.wake(mode, y)
        g.frame(10, y, 198, h, 1); g.frame(218, y, 198, h, 1)
    return g


def macro2(s):
    """LOCKED by the owner (2026-12-22): 0.4.1's cells, order, sliders and Q-Link rows. Only the artwork changed."""
    g = Page(s, "MACRO 2", "MACRO LANES 2")
    k, b, w = g.k, g.bg, s.when
    y, h, col = 33, 83, "#ff965a"
    g.band(23, 1, "SHAPE LANE", 2)
    for i, pid in enumerate(SHAPE_STEPS):
        g.slider(pid, X8[i], y, h, col=col, readout=False)
        for j, (sh, fams, lane) in enumerate(shapes()):
            at = [s.family(*fams), w("lane", lane)]
            if sh:
                g.texts(f"step shape {j}", pid, sh[0], X8[i] + 3, y + h - 20, 42, 18, col, pics=sh[1], when=at)
            else:
                g.texts("step shape fixed", pid, ["#1", "#2", "#3", "#4"], X8[i] + 3, y + h - 20, 42, 18, col, when=at)
        g.lights(pid, "ui_shape", i + 1, X8[i], y)
    for sh, fams, lane in shapes():
        if not sh:
            g.line("one shape", "VOICE HAS ONE SHAPE", 95, 24, k["mut"], when=[s.family(*fams), w("lane", lane)])
    g.wake("m_shape", y)
    y, h = 131, 70
    g.band(121, 3, "LANE SWITCHES AND SPEED")
    for i, (pid, light) in enumerate((("m_vol", "ui_vol"), ("m_pitch", "ui_pitch"), ("m_shape", "ui_shape"))):
        x = X4[i]
        g.wide(pid, x, y, h, pips=False)
        dots, lines = [], []
        for m in range(10):
            p, px, py = Pix(56, 11, ox=x + 21, oy=173), x + 21, 173
            for j in range(8):
                p.R(px + j * 7, py, 5, 5, k["dk"] if m == 0 else mix(k["val"], k["face"], .55) if m >= 2 and j < m - 2 else k["val"])
            if m >= 2:                                      # where the lane jumps back to
                a, z = px + (m - 2) * 7 + 2, px + 51
                p.R(a, py + 9, z - a + 1, 1, k["ptr"]); p.R(z, py + 6, 1, 3, k["ptr"]); p.R(a, py + 7, 1, 2, k["ptr"]); p.R(a - 1, py + 7, 3, 1, k["ptr"])
            if m == 1:
                p.R(px + 47, py + 7, 7, 1, k["ptr"]); p.R(px + 53, py + 6, 1, 3, k["ptr"])
            dots.append(p)
            p = Pix(93, 7, ox=x + 2, oy=y + h - 14)
            p.T("LANE IS ASLEEP" if m == 0 else "HOLDS STEP 8" if m == 1 else f"BACK TO STEP {m - 1}", x + 48.5, y + h - 14, k["tx"], 1, "m")
            lines.append(p)
        g.film(g.under, "lane dots", pid, dots); g.film(g.under, "lane words", pid, lines)
        for j in range(8):
            g.pic(g.under, "dot", Pix(5, 5, "#ffffff", ox=x + 21 + j * 7, oy=173), [w(light, j + 1)])
    x = X4[3]
    lcd = g.wide("m_speed", x, y, h, pips=False)
    pips = []
    for m in range(12):
        p = Pix(71, 5, ox=x + 13, oy=173)
        for j in range(12):
            p.R(x + 13 + j * 6, 173, 4, 5, k["val"] if j <= m else k["dk"])
        pips.append(p)
    g.film(g.under, "speed dots", "m_speed", pips)
    b.T("FOR ALL 3 LANES", x + 48.5, y + h - 14, k["tx"], 1, "m")
    g.tape(x, y, 97, h, ["LANES ARE OFF"], [w("m_vol", 0), w("m_pitch", 0), w("m_shape", 0)], lcd)
    g.frame(10, 33, 198, 83, 1); g.frame(218, 33, 198, 83, 1); g.frame(10, y, 406, h, 1)
    return g


def fx(s):
    g = Page(s, "FX", "EFFECTS")
    w, ids = s.when, dict(PAGES)["FX"]
    g.band(23, 1, "ECHO", 2, "GRIT AND FILTER")
    dry = [w("echo", 0)]
    for i, pid in enumerate(ids[:8]):
        lcd = g.slider(pid, X8[i], 33, 84)
        if pid.startswith("echo_"):
            g.tape(X8[i], 33, 48, 84, ["NEEDS", "ECHO"], dry, lcd)
    g.band(121, 3, "SWITCHES")
    say = {"d_sync": (("SWEEPS", "RUN FREE"), ("RESTART", "PER NOTE")), "d_led": (("FULL", "BRIGHT"), ("SOFT", "TOP")),
           "d_wide": (("ALL IN", "CENTRE"), ("SPREAD", "L AND R")), "d_pong": (("ECHO ON", "BOTH"), ("JUMPS", "L TO R"))}
    for i, pid in enumerate(ids[8:]):
        lcd = g.switch(pid, X4[i], 131, 70, say[pid])
        if pid in ("d_sync", "d_wide"):
            g.tape(X4[i], 131, 97, 70, ["KEYGEN ONLY"], [[w("chip", 0, 5)], [w("chip", 7, 10)]], lcd)
        if pid == "d_pong":
            g.tape(X4[i], 131, 97, 70, ["NEEDS ECHO"], dry, lcd)
    g.frame(10, 33, 198, 84); g.frame(218, 33, 198, 84); g.frame(10, 131, 406, 70)
    return g


def bent(s):
    g = Page(s, "BENT", "BENT")
    k, b, w = g.k, g.bg, s.when
    g.band(23, 1, "CROSS THE WIRES", 2)
    ids = dict(PAGES)["BENT"]
    y, h = 33, 84
    wires = ("#ff5a48", "#ffd23f", "#6cf2ff", "#8df08a", "#ff8ad0", "#ff9a3a")
    cx, cy = 213, 150
    b.R(0, 118, W, H - 118, k["bg"]); b.dither(0, 118, W, H - 118, k["bg"], k["bg2"])
    for yy in (153, 163, 173):
        b.R(106, yy, 83, 1, "#e8b65c"); b.R(237, yy, 73, 1, "#e8b65c")
    for x, name in ((30, "VOICE"), (310, "OUT")):
        b.R(x, 148, 76, 30, "#101014"); b.R(x, 148, 76, 1, "#4a4a54")
        for i in range(9):
            b.R(x + 4 + i * 8, 145, 4, 3, "#d8d8e0"); b.R(x + 4 + i * 8, 178, 4, 3, "#d8d8e0")
        b.T(name, x + 38, 160, "#ffffff", 1, "m")
    b.T("REV GC-18", 30, 192, "#e2c49a")
    buzzing = []
    for i, pid in enumerate(ids):
        x = X8[i]
        if pid == "b_on":
            b.bev(x, y, 48, h, k["lt"], k["dk"], k["face"]); b.plate(x, y, 48, TITLE[pid], k)
            files = []
            for on in (1, 0):                       # a big two-way lever: the whole cell is the button
                p = Pix(44, h - 15, k["face"], ox=x + 2, oy=y + 13)
                p.R(x + 10, y + 14, 28, 49, mix(k["lcd"], k["face"], .35)); p.bev(x + 10, y + 14, 28, 49, k["dk"], k["lt"])
                p.R(x + 17, y + 19, 14, 39, "#050508")
                p.bev(x + 18, y + 20 if on else y + 39, 12, 18, "#ffffff", "#7a1512", "#ff4038" if on else "#b9b0a4")
                p.lcd(x + 2, y + h - 20, 44, 18, k); p.fit("ON" if on else "OFF", x + 3, y + h - 20, 42, 18, "#ff5a48" if on else "#e2c49a")
                files.append(s.add(f"lever {'on' if on else 'off'}", p))
            g.cell(pid, x, y, 48, h, [g.button(*files, 1, 1, (2, 13, 44, h - 15))], None)
            continue
        g.slider(pid, x, y, h, cap="#d9a24c", readout=pid != "b_pins")
        if pid == "b_pins":
            g.texts("say b_pins", pid, ["LOW", "MID", "HIGH"], x + 3, y + h - 20, 42, 18, k["val"])
            continue
        wx, ty, tx = x + 23, 126 + (i if i < 4 else 5 - i) * 3, round(cx + (i - 2.5) * 9)
        for live in (0, 1):
            p = Pix(W, 40, ox=0, oy=116) if live else b
            t, col = (2, wires[i]) if live else (1, "#3c2210")
            p.R(wx, 118, t, ty - 118, col); p.R(min(wx, tx), ty, abs(tx - wx) + 2, t, col); p.R(tx, ty, t, cy - ty, col); p.R(wx - 1, 118, 4, 3, "#e8b65c")
            if live:
                g.pic(g.under, f"wire {i}", p, [w(pid, 1, 100)])
        buzzing.append([w("b_on", 1), w(pid, 1, 100)])
    for name, col, how, at in (("chip off", "#6a6a74", dict(blink=True), [[w("b_on", 0)]]), ("chip on", "#e2262b", {}, [[w("b_on", 1)]]),
                               ("chip bent", "#ffd23f", dict(sing=True), buzzing)):
        p = Pix(96, 60, ox=cx - 48, oy=cy - 6)
        critter(p, cx - 24, cy, 4, col, **how)
        if name == "chip bent":
            for i in range(14):
                q = i * 71
                sx, sy = cx - 44 + q % 88, cy + (q * 7) % 42
                if not cx - 26 < sx < cx + 26:
                    p.R(sx, sy, 2, 2, "#ffd23f" if i % 2 else "#ffffff")
        for c in at:
            g.pic(g.under, name, p, c)
    p = Pix(210, 10, "#e2262b", ox=108, oy=198)
    p.T("BEND IS OFF: FLIP BEND UP", 213, 200, "#ffffff", 1, "m"); g.pic(g.under, "bend is off", p, [w("b_on", 0)])
    g.line("void", "WARRANTY VOID", 213, 200, "#ffe2a0", "m", [w("b_on", 1)])
    g.frame(10, y, 198, h, 1); g.frame(218, y, 198, h, 1)
    return g


DRAW = {"PLAY": play, "CHIP": chip, "ARP": arp, "MACRO": macro, "MACRO 2": macro2, "FX": fx, "BENT": bent}


# ---------------------------------------------------------------------------------------------------------------
# Putting it together
# ---------------------------------------------------------------------------------------------------------------
def assemble(path):
    params = metadata(path)
    check_layout()
    controls = json.loads((PROJECT / "build/chip_controls.json").read_text(encoding="utf-8"))
    if [c["name"] for c in controls["chips"]] != CHIPS:
        raise ValueError("build/chip_controls.json chip list differs from make_skin.CHIPS")
    s = Skin(params, controls)
    s.films_cache = {}
    for name, bipolar in (("knob overlay", False), ("pitch overlay", True)):
        s.defs[name] = ui.overlay_component("KnobOverlay", ui.knob_overlay_data(bipolar), "ff262728")
    tabs, maps = [], []
    for (name, ids), (key, sub) in zip(PAGES, KEYS):
        g = DRAW[name](s)
        g.helps()
        if g.count != len(ids):
            raise ValueError(f"{name}: {g.count} controls drawn, {len(ids)} on the Q-Links")
        small = g.bg.big()
        bg = Image.new("RGBA", (1280, 628), small.getpixel((small.width - 1, small.height - 1)))
        bg.paste(small.crop((0, 0, 1, small.height)), (0, 0)); bg.paste(small, (1, 0)); bg.paste(small.crop((small.width - 1, 0, small.width, small.height)), (1279, 0))
        bg.paste(bg.crop((0, 626, 1280, 627)), (0, 627))
        gc_mark.stamp(bg, *MARK, (226, 38, 43))
        file = f"bg {name.lower()}.png"
        s.assets[file] = bg.convert("RGB")
        tabs.append(ui.obj(("version", 1), ("tabName", TAB_NAMES[name]), ("fnKeyIndex", key), ("fnKeySubIndex", sub),
                           ("componentDefinition", ui.component_definition([], g.under + g.cells + g.over, "ff101012", bg_image=file)),
                           ("qlinkBoundsData", g.rects)))
        slots = {ui.slot_qlink(i // 4, i % 4): params[pid].index for i, pid in enumerate(ids)}
        maps.append(ui.obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "RowTopDown"),
                           ("Q-Links", ui.Obj((f"Q-Link {q}", slots.get(q, -1)) for q in range(1, 17)))))
    reps = [ui.obj(("key", p.handle), ("value", p.choices)) for p in params.values() if p.is_discrete]
    info = ui.obj(("version", 1), ("type", "CompleteDescription"))
    tui = ui.obj(("pageData", ui.obj(("version", 1), ("componentDefinitions", ui.obj(("version", 2), ("importFiles", []),
                 ("localComponentDefinitions", [ui.obj(("key", n), ("value", v)) for n, v in s.defs.items()]))),
                 ("replacementStrings", reps), ("info", info), ("tabs", tabs))))
    # Program mode keeps the first 16 parameters, as every version before it.
    qlinks = ui.obj(("version", 4), ("info", info), ("Screen Mode Q-Links", ui.obj(("version", 4), ("map", maps))),
                    ("Program Mode Q-Links", ui.Obj((f"Q-Link {q + 1}", q) for q in range(16))))
    used = set()
    ui.referenced_images(tui, used)
    if used != set(s.assets):
        raise ValueError(f"Unmatched UI assets: {sorted(used ^ set(s.assets))}")
    return s, tui, qlinks


def generate(path):
    s, tui, qlinks = assemble(path)
    skins = PROJECT / "skins"
    skins.mkdir(exist_ok=True)
    for old in skins.glob("*.png"):
        old.unlink()
    for name, im in s.assets.items():
        im.save(skins / name, optimize=True)
    for name, doc in (("TUI.json", tui), ("Q-Links.json", qlinks)):
        (skins / name).write_bytes((ui.dump_json(doc) + "\n").encode())
    mb = sum(im.width * im.height * 4 for im in s.assets.values()) / 1e6
    print(f"ChipCore skin: {len(PAGES)} pages, {len(s.assets)} pictures, {mb:.0f} MB unpacked, {len(s.defs)} components, "
          f"TUI.json {(skins / 'TUI.json').stat().st_size // 1024} KB")


PROOFS = {  # docs/skin-preview: the page at its defaults, and the states worth looking at
    "PLAY": {"": []}, "CHIP": {"": [], "HOME 64": ["Chip=6581"], "KEYGEN": ["Chip=Keygen"]},
    "ARP": {"": ["Run=On", "Arp Light=0.5"]}, "MACRO": {"": ["Vol Macro=Loop 1", "Vol Light=0.375"]},
    "MACRO 2": {"": ["Shape Macro=Loop 1", "Shape Light=0.25"]}, "FX": {"": ["Echo=0.4"]}, "BENT": {"": ["Bend=On", "Data Line=0.5", "Gate Tear=0.3"]}}


def proofs(path):
    """Page pictures drawn by the SDK's own skin renderer from the finished files, so they show what is really there."""
    import shutil
    import subprocess
    import tempfile
    out = PROJECT / "docs/skin-preview"
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob("*.png"):
        old.unlink()
    trouble = []
    with tempfile.TemporaryDirectory(dir=PROJECT / "build") as tmp:
        folder = Path(tmp) / "GreasyCratez - VST - ChipCore"
        shutil.copytree(PROJECT / "skins", folder / "Plugin Skins")
        shutil.copy(PROJECT / "plugin.json", folder)
        jobs = [(n, name, state, sets) for n, (name, _) in enumerate(PAGES) for state, sets in PROOFS[name].items()]

        def draw(job):
            n, name, state, sets = job
            shots = Path(tmp) / f"shots {n} {state}".strip()
            cmd = [sys.executable, str(SDK / "tools/preview_ui.py"), str(folder), "--file", "TUI.json", "--params", str(path), "--no-states", "--out", str(shots)]
            r = subprocess.run(cmd + [a for v in sets for a in ("--set", v)], capture_output=True, text=True, encoding="utf-8", errors="replace",
                               env={**os.environ, "PYTHONIOENCODING": "utf-8"})
            pages = sorted(shots.glob("*.png"))
            if r.returncode or len(pages) != len(PAGES):
                raise SystemExit(f"preview_ui.py: {name} {state}: {len(pages)} pages\n{r.stdout[-2000:]}{r.stderr[-2000:]}")
            shutil.copy(pages[n], out / f"ChipCore - {name}{' ' + state if state else ''}.png")
            return [l for l in r.stdout.splitlines() if l.startswith(("WARN", "ERROR"))]
        with ThreadPoolExecutor(4) as pool:
            for lines in pool.map(draw, jobs):
                trouble += lines
    for l in sorted(set(trouble)):
        print(l)
    print("Previews:", out)
    if trouble:
        raise SystemExit("preview_ui.py has warnings; fix the skin")


def check(path):
    """SDK skin validation, then: every control on one page, its touch cell and its Q-Link the same parameter."""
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
    if not len(tabs) == len(maps) == len(PAGES):
        raise ValueError("Unexpected number of touch or Q-Link pages")
    for (name, ids), key, tab, qmap in zip(PAGES, KEYS, tabs, maps):
        slots = qmap["Q-Links"]
        rows = [slots[f"Q-Link {ui.slot_qlink(i // 4, i % 4)}"] for i in range(16)]
        cells = [c for c in tab["componentDefinition"]["componentsData"] if c["bounds"]["acceptsHWFocus"] == "Yes"]
        touch = [a["value"] for c in cells for a in c["handle remapping"]["map"]]
        if (rows != [params[i].index for i in ids] + [-1] * (16 - len(ids)) or touch != [params[i].handle for i in ids]
                or (tab["fnKeyIndex"], tab["fnKeySubIndex"]) != key or (qmap["Tab"] - 1, qmap["SubTab"] - 1) != key
                or qmap["Bank Direction"] != "RowTopDown" or len(tab["qlinkBoundsData"]) != len(ids) // 4):
            raise ValueError(f"{name}: touch and Q-Link assignments do not match the layout rows")
        for i, c in enumerate(cells):               # each cell lies inside its own Q-Link rectangle
            x, y, w, h = map(int, c["bounds"]["bounds"].split())
            rx, ry, rw, rh = map(int, tab["qlinkBoundsData"][i // 4].split())
            if not (rx <= x and ry <= y and x + w <= rx + rw and y + h <= ry + rh):
                raise ValueError(f"{name}: {ids[i]} is outside its Q-Link frame")
    print(f"Validated {len(IDS)} touch cells and Q-Links on {len(PAGES)} pages.")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--params", type=Path, help="host_sim dump (default: build/params.json when present)")
    ap.add_argument("--check", action="store_true", help="validate the existing skin without writing files")
    args = ap.parse_args()
    dump = args.params or PROJECT / "build/params.json"
    if args.params and not args.params.is_file():
        ap.error(f"Cannot read {args.params}")
    if args.check:
        check(dump)
    else:
        generate(dump)
        check(dump)
        proofs(dump)
