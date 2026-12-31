# The four parameters outside the window (Sound, Sound type, Surprise, About), turned the way a host or an AI tool turns them. About a minute.
#   python3 outside.py <nf_check> <folder>
import os, sys, subprocess, shutil, wave, struct, math, random
from concurrent.futures import ThreadPoolExecutor
C, D = (os.path.abspath(x) for x in sys.argv[1:3]); shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
def film(n, secs, seed, sr=22050):
    r = random.Random(seed); x = [0.0] * (secs * sr)
    for i in range(int(secs / 2.2)):
        a = int((i * 2.2 + r.random()) * sr); f, q = r.uniform(150, 1500), r.uniform(6, 30)
        for t in range(min(sr // 2, len(x) - a)): x[a + t] += [r.gauss(0, .3) * math.exp(-t / sr * q), .5 * math.sin(6.283 * f * t / sr) * min(1, t / 800, (sr // 2 - t) / 800), r.gauss(0, .15)][i % 3]
    w = wave.open(n, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes(struct.pack("<%dh" % len(x), *[int(max(-1, min(1, v)) * 32767) for v in x])); w.close()
long, short = D + "/WhatsApp Video 1.wav", D + "/voice memo é.wav"; film(long, 45, 1); film(short, 8, 2)
slow = []
def run(name, orders, home=None):                     # what the four read at every "list"
    orders = sum([[o, "settle"] if o.startswith("audio ") and int(o[6:]) >= 3000 else [o] for o in orders], [])      # a slow computer gets the time it needs
    d = D + "/" + (home or name); os.makedirs(d + "/own/finder", exist_ok=True)
    open(d + "/own/finder/recordings.txt", "w", encoding="utf-8").write("".join("%.2f\t1,1.000,0.5;2,3.000,0.5;3,5.0,0.4;\t%s\n" % (l, p) for p, l in ((long, 45), (short, 8), (D + "/gone.wav", 9))))
    open(d + "/" + name + ".txt", "w", encoding="utf-8").write("\n".join(orders) + "\n")
    q = subprocess.run([C, name + ".txt", name + ".raw"], cwd=d, env=dict(os.environ, K_NOISEFINDER_FOLDER=d + "/own", HOME=d), capture_output=True, text=True, encoding="utf-8", timeout=280)
    L = [dict(y.split(" = ", 1) for y in l[8:].split(" | ") if " = " in y) | {"end": l.split(" | ")[-1]} for l in q.stdout.split("\n") if l.startswith("list:")]
    slow.extend(int(l.split()[2]) for l in q.stdout.split("\n") if l.startswith("settled"))
    return q.returncode, L, [float(l.split()[-1]) for l in q.stdout.split("\n") if l.startswith("audio:")], sorted(l for l in q.stdout.split("\n") if l.startswith("p_"))      # and where the knobs stood at the end
A = "audio 3000"; S = ["rate 48000", "helper", A]; N = ["midi 0 144 60 100", "audio 900", "midi 0 128 60 0"]; bad = []
def want(what, ok): print("ok   " if ok else "WRONG", what); bad.append(what) if not ok else None
def is_(l, s, t, p="Ready"): return l["Sound"] == s and l["Sound type"] == t and l["Surprise"] == p
J = {"scan": ["helper", "wait 1500", "list"], "first": S + ["list"] + N, "still": ["rate 48000", "helper", "wait 6000", "list"],
  "choose": S + ["outside x_sound 6", "outside x_kind 3", "outside x_press 2", "turned", "list", "audio 8000", "list"] + N + ["asks x_sound memo", A, "list", "outside x_sound 15", A, "list", "outside x_sound 30", A, "list", "outside x_about 1", A, "list"],
  "kits": S + ["outside x_sound 13", "outside x_kind 8", "outside x_press 2", "audio 9000", "list", "outside x_press 1", "audio 4000", "list", "outside x_press 3", "audio 4000", "list"],
  "window": S + ["window 960 640", "outside x_sound 3", "wait 5000", "list", "drop " + short, "wait 4000", "list", "close"],
  "songs": ["rate 48000", "save empty.bin", "helper", A, "outside x_sound 13", "outside x_kind 3", "audio 6000", "save one.bin", "outside x_sound 6", A, "list", "open one.bin", A, "list", "outside x_sound 14", "outside x_press 2", "turned", "open one.bin", "audio 5000", "list", "open empty.bin", A, "list"],
  "last": S + ["outside x_sound 5", "outside x_kind 3", "audio 5000"] + N + ["knob p_vol -36", "audio 5000"] + N + ["audio 5000", "list"]}
for g in range(4): J["types%d" % g] = S + sum([["outside x_kind %d" % k, "audio 5000", "list"] for k in range(1 + g * 6, min(7 + g * 6, 21))], [])
with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as p: R = dict(zip(J, p.map(lambda k: run(k, J[k]), J)))
R["last2"] = run("last2", ["rate 48000", "seed 5", "helper", A, "list"] + N + ["outside x_press 3", "audio 4000", "list"] + N, "last")
E = lambda k, s, *w: run(k, ["rate 48000", "seed %d" % s, *w, "helper", "audio 5000", "list"] + N + ["audio 3000"], "last")
for k, s, w in (("next1", 6, ()), ("next2", 7, ()), ("next3", 8, ("window 960 640",))): R[k] = E(k, s, *w)
want("nothing crashed", all(r[0] == 0 for r in R.values())); L = {k: r[1] for k, r in R.items()}
want("whole texts for an Audio Unit too, which asks for length 0", L["first"][0]["About"].endswith("Then play notes."))
want("only being looked at: nothing loads", L["scan"][0]["Sound"] == "0. Nothing loaded"); want("not more than 64 parameters", int(L["scan"][0]["end"].split()[-1]) <= 63)      # and the host's own Bypass
want("a new one opens with a bird, and plays", L["first"][0]["Sound"] == "0. As loaded: Robin" and R["first"][2][-1] > .01); want("also when the host sends no audio", L["still"][0]["Sound"] == "0. As loaded: Robin")
c = L["choose"]; want("a wish shows until it's done", c[0]["Surprise"] == "Mega surprise me"); want("bird, type and surprise in one go", is_(c[1], "6. Bird: Crow", "Bass") and R["choose"][2][2] > .01)
want("a found recording by a part of its name", is_(c[2], "14. voice memo é, 0:08", "Bass")); want("a file that has gone changes nothing", is_(c[3], "0. As loaded: voice memo é", "Bass")); want("nor does an empty place", is_(c[4], "0. As loaded: voice memo é", "Bass")); want("nor does About", is_(c[5], "0. As loaded: voice memo é", "Bass"))
want("drum pads, surprises and back", all(is_(x, "13. WhatsApp Video 1, 0:45", "16-pad drum kit") for x in L["kits"][:2]) and L["kits"][2]["Surprise"] == "Ready")
want("the window sees it, and what the window loads shows outside", L["window"][0]["Sound"] == "3. Bird: Canary" and L["window"][1]["Sound"] == "0. As loaded: voice memo é.wav")
s = L["songs"]; want("a song opens with its own sound", s[0]["Sound"] == "6. Bird: Crow" and is_(s[1], "0. As loaded: WhatsApp Video 1", "Bass")); want("also with a wish still on its way", is_(s[2], "0. As loaded: WhatsApp Video 1", "Bass")); want("one saved empty stays empty", s[3]["Sound"] == "0. Nothing loaded")
new = ("last2", "next1", "next2", "next3"); want("each new one opens with the recording and type of the one before", all(is_(L[k][0], "0. As loaded: Crane", "Bass") for k in new))
want("but with another sound every time, that plays", len({tuple(R[k][3]) for k in new}) == 4 and all(R[k][2][1] > .01 for k in new)); vol = lambda k, v: any(l.startswith("p_vol ") and all(abs(float(x) - v) < .05 for x in l.split()[1:]) for l in R[k][3]); V = lambda k: [l for l in R[k][3] if not l.startswith("p_vol")]; want("at its normal volume, however low the last one was", vol("last", -36) and all(vol(k, 0) for k in new))
want("Back is the sound of the one before", len(R["last"][3]) >= 30 and V("last2") == V("last") and is_(L["last2"][1], "0. As loaded: Crane", "Bass"))
print("     loudest:", *["%.3f" % R[k][2][1] for k in new])
names = "Kick,Snare,Bass,Mallet,Keys,Lead,Hi-hats,16-pad drum kit,Strings,Riser,Crash cymbals,Pad,808,Choir,Organ,Flute,Drone,Downer,Kicks,Snares".split(",")
want("every sound type", [x["Sound type"] for g in range(4) for x in L["types%d" % g]] == names and all(x["Surprise"] == "Ready" and x["end"].startswith("kind %d " % (g * 6 + i + 1)) for g in range(4) for i, x in enumerate(L["types%d" % g])))
if bad:
    for k, x in L.items(): print("    ", k, R[k][0], ["%.3f" % v for v in R[k][2]], *[" | ".join(v for n, v in l.items() if n not in ("About",)) for l in x], sep="\n       ")
print("     longest wait after the usual one: %.1f s" % (max(slow) / 1000)); print("OUTSIDE:", "all right" if not bad else "WRONG: " + ", ".join(bad)); sys.exit(bool(bad))
