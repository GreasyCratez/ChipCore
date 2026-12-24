"""Old projects must open unchanged: checks this build against what the released ChipCore 0.4.1 saved.

    python tests/compat.py                    against tests/compat_0.4.1.json (part of tools/build_all.py)
    python tests/compat.py --old <0.4.1 dll>  also plays every program, every saved state and automation rides in both
                                              libraries and compares every sample
    python tests/compat.py --record <dll>     writes the json from a 0.4.1 library (done once, 2026-12-22)

What a user can have saved, and what is compared:
  projects and presets  the plugin's state: all 84 controls read the same after loading an old one, and again after
                        this version has saved it
  automation, Q-Links   by index, as a place from 0 to 1: every control shows the same text over its whole travel
  the program number    programs keep their number, name and every value
  going back            a project saved by this version opens in 0.4.1 with the same 84 values (with --old)
  the added values      after the 84, not automatable, zero after any load or program, never saved and never heard
"""
# SPDX-License-Identifier: MIT
import base64, ctypes as C, json, random, sys
from pathlib import Path
import numpy as np
root = Path(__file__).resolve().parents[1]
GOLD = root / "tests/compat_0.4.1.json"
N, STATES = 84, 77
V, P, F, I = C.c_ssize_t, C.c_void_p, C.c_float, C.c_int32


class Effect(C.Structure):
    pass


DISP = C.CFUNCTYPE(V, C.POINTER(Effect), I, I, V, P, F)
SETP = C.CFUNCTYPE(None, C.POINTER(Effect), I, F)
GETP = C.CFUNCTYPE(F, C.POINTER(Effect), I)
PROC = C.CFUNCTYPE(None, C.POINTER(Effect), P, P, I)
HOST = C.CFUNCTYPE(V, P, I, I, V, P, F)
Effect._fields_ = [("magic", I), ("dispatcher", DISP), ("process", P), ("setParameter", SETP), ("getParameter", GETP),
                   ("numPrograms", I), ("numParams", I), ("numInputs", I), ("numOutputs", I), ("flags", I), ("r1", V), ("r2", V),
                   ("initialDelay", I), ("q1", I), ("q2", I), ("q3", F), ("object", P), ("user", P), ("uniqueID", I), ("version", I),
                   ("processReplacing", PROC), ("processDouble", P), ("future", C.c_char * 56)]


class Midi(C.Structure):
    _fields_ = [("type", I), ("size", I), ("delta", I), ("flags", I), ("len", I), ("off", I), ("data", C.c_ubyte * 4),
                ("detune", C.c_byte), ("rel", C.c_ubyte), ("a", C.c_byte), ("b", C.c_byte)]


class Events(C.Structure):
    _fields_ = [("n", I), ("r", V), ("e", C.c_void_p * 2)]


class Plugin:
    def __init__(self, path):
        self.host = HOST(lambda e, op, i, v, p, f: 2400 if op == 1 else 0)
        lib = C.CDLL(str(path))
        lib.VSTPluginMain.restype = C.POINTER(Effect)
        lib.VSTPluginMain.argtypes = [HOST]
        self.e = lib.VSTPluginMain(self.host)
        self.fx = self.e.contents
        self.d(0); self.d(10, f=44100.0); self.d(11, v=128); self.d(12, v=1)

    def d(self, op, i=0, v=0, p=None, f=0.0):
        return self.fx.dispatcher(self.e, op, i, v, p, f)

    def text(self, op, i):
        b = C.create_string_buffer(256)
        self.d(op, i, 0, C.cast(b, P))
        return b.value.decode()

    def shown(self): return [self.text(7, i) for i in range(self.fx.numParams)]
    def names(self): return [self.text(8, i) for i in range(self.fx.numParams)]
    def norm(self, i): return float(self.fx.getParameter(self.e, i))
    def put(self, i, x): self.fx.setParameter(self.e, i, x)

    def save(self):
        p = P()
        n = self.d(23, 0, 0, C.cast(C.byref(p), P))
        return C.string_at(p, n)

    def load(self, data):
        assert self.d(24, 0, len(data), C.cast(C.create_string_buffer(data, len(data)), P)) == 1

    def program(self, i): self.d(2, 0, i)

    def play(self, seconds=1.2, program=0, state=None, ride=None, dirt=()):
        """A phrase with chords, a wheel move and the pedal; ride = {control: f(0..1)} is automation, every block."""
        self.d(12, v=0); self.d(12, v=1)
        self.program(program)
        if state:
            self.load(state)
        for i in dirt:
            self.put(i, .7)
        n = int(seconds * 44100) // 128
        out, ptr = np.zeros((2, n * 128), np.float32), (P * 2)()
        plan = {2: [(0x90, 60, 100), (0x90, 64, 70)], int(n * .25): [(0x90, 67, 110)], int(n * .4): [(0xE0, 0, 90)],
                int(n * .5): [(0x80, 60, 0), (0xB0, 64, 127)], int(n * .6): [(0x80, 64, 0), (0xE0, 0, 64)],
                int(n * .7): [(0x90, 48, 90)], int(n * .8): [(0xB0, 64, 0), (0x80, 67, 0)], int(n * .9): [(0x80, 48, 0)]}
        for b in range(n):
            for j, f in (ride or {}).items():
                self.put(j, f(b / (n - 1.0)))
            for msg in plan.get(b, ()):
                m = Midi(1, C.sizeof(Midi), 5, 0, 0, 0, (C.c_ubyte * 4)(*msg, 0), 0, 0, 0, 0)
                ev = Events(1, 0, (C.c_void_p * 2)(C.addressof(m), None))
                self.d(25, 0, 0, C.cast(C.byref(ev), P))
            for c in range(2):
                ptr[c] = out[c, b * 128:].ctypes.data
            self.fx.processReplacing(self.e, None, C.cast(ptr, P), 128)
        return out


def sweep(a, i):
    was, out = a.norm(i), []
    for k in range(257):
        a.put(i, k / 256.0)
        out.append(a.text(7, i))
    a.put(i, was)
    return out


def record(path):
    a = Plugin(path)
    assert a.fx.numParams == N and a.fx.version == 4010, "not the 0.4.1 library"
    gold = {"params": a.names(), "places": [], "states": [], "programs": []}
    for i in range(N):
        gold["places"].append(sweep(a, i))
    random.seed(41)
    for k in range(STATES):             # every chip on every voice, then every control anywhere
        for i in range(N):
            a.put(i, random.random())
        if k < 66:
            a.put(1, (k % 11) / 10.0); a.put(2, (k // 11 % 3) / 2.0); a.put(0, .8); a.put(5, 1.0)
        if k < 33:
            a.put(23, 0.0)              # a third of them not bent
        gold["states"].append([base64.b64encode(a.save()).decode(), a.shown(), [a.norm(i) for i in range(N)]])
    for k in range(a.fx.numPrograms):
        a.program(k)
        gold["programs"].append([a.text(5, 0), a.shown(), [a.norm(i) for i in range(N)]])
    GOLD.write_text(json.dumps(gold, separators=(",", ":")) + "\n", encoding="utf8")
    print("recorded", len(gold["states"]), "states,", len(gold["programs"]), "programs")


def main():
    if "--record" in sys.argv:
        return record(sys.argv[sys.argv.index("--record") + 1])
    ext = {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
    new, gold, bad = Plugin(root / ("build/native/chipcore" + ext)), json.loads(GOLD.read_text(encoding="utf8")), []

    def check(what, was, now):
        if was != now:
            bad.append("%s: was %r, is %r" % (what, was, now))
    late = range(N, new.fx.numParams)
    check("control names", gold["params"], new.names()[:N])
    check("programs", len(gold["programs"]), new.fx.numPrograms)
    check("unique id", 0x47786266, new.fx.uniqueID)
    check("automatable", [1] * N + [0] * len(late), [new.d(26, i) for i in range(new.fx.numParams)])
    for i, shown in enumerate(gold["places"]):
        check("travel of " + gold["params"][i], shown, sweep(new, i))
    block = np.zeros((2, 128), np.float32)
    ptr = (P * 2)(block[0].ctypes.data, block[1].ctypes.data)

    def settle():                       # the host's next audio block, where a load takes effect
        new.fx.processReplacing(new.e, None, C.cast(ptr, P), 128)
    for k, (chunk, shown, norms) in enumerate(gold["states"]):
        for i in late:
            new.put(i, 1.0)
        new.load(base64.b64decode(chunk)); settle()
        check("state %d" % k, shown, new.shown()[:N])
        check("state %d places" % k, norms, [new.norm(i) for i in range(N)])
        check("state %d added values" % k, [0.0] * len(late), [new.norm(i) for i in late])
        for i in late:
            new.put(i, 1.0)
        again = new.save()              # the lights are lit now, and still not saved
        check("state %d saved byte for byte like 0.4.1" % k, True, again == base64.b64decode(chunk))
        new.program(0); new.load(again); settle()
        check("state %d saved again" % k, norms, [new.norm(i) for i in range(N)])
    for k, (name, shown, norms) in enumerate(gold["programs"]):
        for i in late:
            new.put(i, 1.0)
        new.program(k); settle()
        check("program %d name" % k, name, new.text(5, 0))
        check("program " + name, [shown, norms], [new.shown()[:N], [new.norm(i) for i in range(N)]])
        check("program %s added values" % name, [0.0] * len(late), [new.norm(i) for i in late])
    print("compat: %d controls over their whole travel, %d projects (each saved again), %d programs of 0.4.1"
          % (N, len(gold["states"]), len(gold["programs"])))
    if "--old" in sys.argv:
        old = Plugin(sys.argv[sys.argv.index("--old") + 1])
        for k, (chunk, _, norms) in enumerate(gold["states"]):      # and back again
            new.load(base64.b64decode(chunk)); settle()
            old.program(0); old.load(new.save())
            check("state %d back in 0.4.1" % k, norms, [old.norm(i) for i in range(N)])
        jobs = [("program " + g[0], dict(program=k)) for k, g in enumerate(gold["programs"])]
        jobs += [("project %d" % k, dict(state=base64.b64decode(g[0]))) for k, g in enumerate(gold["states"])]
        for i in range(N):                                          # every control automated from end to end
            for k in (0, 17, 38):
                jobs.append(("%s automated on program %d" % (gold["params"][i], k + 1), dict(program=k, ride={i: lambda x: x})))
        same = silent = 0
        for name, how in jobs:
            a, b = old.play(**how), new.play(dirt=late, **how)
            if not np.array_equal(a, b):
                bad.append("%s sounds different (peak difference %g)" % (name, np.abs(a - b).max()))
            else:
                same += 1
                silent += float(np.abs(a).max()) < 1e-4
        print("sound: %d of %d phrases identical to the sample (%d of them silent in both)" % (same, len(jobs), silent))
    for line in bad[:20]:
        print("FAIL", line[:400])
    print("compat: %s" % ("%d FAIL" % len(bad) if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
