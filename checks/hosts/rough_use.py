# Rough use in pedalboard: random notes, wheels, knobs, sounds, types, surprises, rates, block sizes and reopened songs, in the middle of playing.
#   python3 rough_use.py <plugin> <seconds> <seed>
import sys, os, time, random, numpy as np
from pedalboard import load_plugin
from mido import Message as M
V, SEC, SEED = os.path.expanduser(sys.argv[1]), float(sys.argv[2]), int(sys.argv[3]); r = random.Random(SEED); bad = []
def rss():
    try: return int(open("/proc/self/statm").read().split()[1]) * 4096 / 1e6
    except OSError: return 0
P = [load_plugin(V)]; S = []; end = time.time() + SEC; n = 0; top = 0; quiet = 0; done = {}; m0 = None; sr = 48000; skip = ("bypass", "about")
while time.time() < end:
    p = r.choice(P); a = r.choices(["play", "knob", "sound", "type", "surprise", "save", "open", "new", "drop", "rate"], [40, 20, 6, 5, 6, 4, 4, 2, 2, 2])[0]; done[a] = done.get(a, 0) + 1; K = p.parameters
    if a == "knob":
        for k in r.sample([k for k in K if k not in skip and k not in ("sound", "sound_type", "surprise")], 3): K[k].raw_value = r.choice([0, 1, r.random()])
    if a == "sound": K["sound"].raw_value = r.randint(0, 36) / 36
    if a == "type": K["sound_type"].raw_value = r.randint(0, 20) / 20
    if a == "surprise": K["surprise"].raw_value = r.randint(1, 3) / 3
    if a == "save": S = (S + [p.raw_state])[-6:]
    if a == "open" and S: p.raw_state = r.choice(S)
    if a == "new" and len(P) < 6: P.append(load_plugin(V))
    if a == "drop" and len(P) > 1: P.remove(p); del p; continue
    if a == "rate": sr = r.choice([44100, 48000, 96000, 192000])
    ev = [M("note_on", note=r.randint(24, 96), velocity=r.randint(1, 127), time=r.random() * .3) for _ in range(r.randint(0, 6))]
    ev += [M("control_change", control=r.choice([1, 7, 64, 123]), value=r.randint(0, 127), time=r.random() * .3), M("pitchwheel", pitch=r.randint(-8192, 8191), time=r.random() * .3)]
    ev += [M("note_off", note=e.note, time=.3 + r.random() * .1) for e in ev if e.type == "note_on"]
    x = p(sorted(ev, key=lambda e: e.time), duration=.4, sample_rate=sr, buffer_size=r.choice([16, 32, 127, 512, 1024, 4096]), reset=r.random() < .1); n += 1
    if not np.isfinite(x).all(): bad.append("not a number after " + a); break
    top = max(top, abs(x).max()); time.sleep(.01)
    if n == 150: m0 = rss()
p = load_plugin(V)                                       # and afterwards a new one works as ever
for _ in range(120): p([], duration=.05, sample_rate=48000, reset=False); time.sleep(.03)
x = p([M("note_on", note=60, velocity=100, time=.1), M("note_off", note=60, time=.8)], duration=1.5, sample_rate=48000, reset=False)
if abs(x).max() < .003: bad.append("a new one afterwards is silent")
print("ROUGH seed %d: %d rounds, loudest %.2f, a new one after it %.3f, memory %s to %.0f MB with %d open," % (SEED, n, top, abs(x).max(), "%.0f" % m0 if m0 else "?", rss(), len(P)), done, bad or "all right"); sys.exit(bool(bad))
