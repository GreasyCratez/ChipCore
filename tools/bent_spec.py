"""ChipCore voice/pattern daughterboard. Registration stays here; bent_board.py is the family master."""

from PIL import Image, ImageDraw
import bent_board as bb

# Analog amber-brown solder mask over copper. The pixel moth is the "bug in the register."
bb.MASKS["umber"] = dict(sub=(48, 27, 15), pour=(105, 61, 31), hi=(131, 79, 43),
                        hi2=(166, 108, 61), hatch=(153, 94, 51), panel=(30, 21, 17),
                        line=(212, 187, 150), dim=(221, 193, 159), edge=(38, 21, 13),
                        bevel=(139, 86, 47))
_family_mascot = bb.mascot_mask


def pixel_moth(kind, x, y, s=1.0):
    if kind != "pixel moth":
        return _family_mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K))
    d = ImageDraw.Draw(m)
    wing = ("#.......", "###....#", ".###...#", ".#####..", "..###.##",
            "...##.##", "....####", "...#####", "..##..##", ".##....#")
    pitch = 7 * s * bb.K
    for row, left in enumerate(wing):
        for col, cell in enumerate(left + left[::-1]):
            if cell == "#":
                xx, yy = x * bb.K + col * pitch, y * bb.K + row * pitch
                d.rectangle((round(xx), round(yy), round(xx+pitch)-1, round(yy+pitch)-1), fill=255)
    return m, [], []


bb.mascot_mask = pixel_moth


def parts(d, _layer):
    bb.crystal(d, 157, 250, "X1")
    bb.trimpot(d, 212, 244, 30)
    bb.dip(d, 336, 300, 24, 140, 50, ["VOICE", "COUNTER"], print_size=14)
    bb.dip(d, 624, 278, 28, 158, 54, ["U2", "ROW MEMORY"], print_size=14)
    bb.dip(d, 977, 275, 16, 113, 44, ["DIVIDER"], print_size=14)
    bb.resistor(d, 1060, 1150, 290)
    bb.ceramic(d, 1160, 265, 13, "33p")
    bb.dip(d, 468, 406, 14, 122, 42, ["GATE"], print_size=14)
    bb.dip(d, 755, 388, 16, 116, 44, ["OUT BUS"], print_size=14)
    bb.electrolytic(d, 856, 374, 14, "")
    bb.trimpot(d, 212, 382, 24, 115)
    bb.silk_text(d, (232, 379), "GATE", 13)
    bb.silk_text(d, (454, 262), "D0–D7", 12)
    bb.silk_text(d, (728, 250), "A0–A1", 12)
    for i in range(3):
        bb.body_contact(d, 864 + i*30, 420, 8)


def ctrl(pid, name, target, **kw):
    return dict(kind="knob", param=pid, name=name, to=target, **kw)


SPEC = dict(
    mask="umber", mascot=("pixel moth", 1061, 347, 1.13), title="CHIP//CORE", rev="REV GC-18", seed=18,
    top=[ctrl("b_clock", "Clock Lift", (212, 229)),
         ctrl("b_data", "Data Line", (375, 267)),
         ctrl("b_row", "Row Short", (666, 240)),
         ctrl("b_tick", "Tick Drag", (977, 244))],
    bottom=[ctrl("b_gate", "Gate Tear", (212, 394), pad_dx=80),
            ctrl("b_bleed", "Bus Bleed", (714, 419), pad_dx=226),
            dict(kind="seg", param="b_pins", name="Pins", options=["Low", "Mid", "High"], to=(894, 430)),
            dict(kind="toggle", param="b_on", name="Bend")],
    traces=[
        [(157, 250), (180, 273), (234, 273), (263, 302)],
        *[[(406, 287+i*6), (490-i*6, 287+i*6), (522-i*6, 255+i*6), (545, 255+i*6)] for i in range(4)],
        *[[(702, 273+i*6), (786+i*6, 273+i*6), (816+i*6, 243+i*6), (880, 243+i*6),
           (911, 274+i*6), (921, 274+i*6)] for i in range(2)],
        [(157, 250), (157, 365), (200, 408), (407, 408)],
        [(445, 330), (445, 346), (461, 362), (708, 362), (730, 384)],
        [(529, 406), (570, 406), (588, 388), (696, 388)],
        [(813, 388), (831, 388), (845, 374)],
        [(1000, 297), (1000, 336), (949, 387), (949, 420), (924, 420)],
    ],
    vias=[(144, 319), (239, 333), (484, 317), (783, 304), (871, 330), (1014, 351)],
    parts=parts,
    wires=[((212, 243), (238, 199), (285, 208), (312, 266), (234, 221, 187)),
           ((350, 266), (359, 203), (456, 210), (382, 265), (92, 175, 193)),
           ((649, 240), (685, 214), (695, 220), (674, 240), (229, 184, 70)),
           ((500, 377), (513, 319), (688, 341), (720, 358), (220, 202, 166))],
    leads=[((980, 249), (1110, 288), 245, 205, (172, 49, 42), 49)],
    glue=[(518, 351, 12, 8)], kapton=[(594, 345, 43, 16, -9, 18)],
    tape=[(1007, 454, 118, 31, -5, 23)],
    # 0.2.0: cracktro-style marker notes for the six bends.
    notes=[(50, 175, "crack X1", 20, -4), (356, 161, "patch the byte", 20, 2),
           (673, 171, "NOP the loop", 20, -4), (1000, 164, "+5 lag", 20, 4),
           (53, 431, "kill gate", 21, -4), (592, 431, "greetz leak", 19, -4)],
    arrows=[[(112, 203), (130, 212), (148, 232)]],
    stars=[(36, 226), (1230, 416)], sticker=(1199, 192, -6), tag=(969, 434),
    legend=(167, 448),
)
