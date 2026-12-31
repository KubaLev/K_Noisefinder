# What two other AIs asked about when they read the code (31 Dec 2026). About 20 seconds.
#   python3 second_look.py <nf_check> <folder>
import os, sys, subprocess, shutil, wave, struct, math, threading
C, D = (os.path.abspath(x) for x in sys.argv[1:3]); shutil.rmtree(D, ignore_errors=True); os.makedirs(D); bad = 0
def sound(n, secs, hz):
    w = wave.open(D + "/" + n, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(b"".join(struct.pack("<h", int(12000 * math.exp(-(i % 12000) / 4000) * math.sin(i * hz * 6.283 / 48000))) for i in range(int(secs * 48000)))); w.close()
sound("one.wav", 2, 300); sound("two.wav", 3, 700)
def run(name, orders, own):
    open(f"{D}/{name}.txt", "w").write("\n".join(orders) + "\n")
    q = subprocess.run([C, name + ".txt", name + ".raw"], cwd=D, env=dict(os.environ, K_NOISEFINDER_FOLDER=D + "/" + own, HOME=D), capture_output=True, text=True, encoding="utf-8", timeout=120)
    if q.returncode: print("WRONG", name, "ended with", q.returncode, q.stderr[-300:])
    return [l for l in q.stdout.split("\n") if l.startswith(("list:", "loudest", "idle:", "pads:"))]
def check(ok, what, *more):
    global bad; bad += not ok; print("ok   " if ok else "WRONG", what, *([] if ok else more), flush=True)
# two instruments at the same time; the first changes only a knob after the second has written its own sound
last = lambda: os.path.getsize(D + "/both/last.wav") // 4
a = threading.Thread(target=run, args=("first", ["rate 48000", "helper", "load one.wav", "audio 5000", "audio 7000", "knob p_tone 20", "press kind 3", "audio 2000", "midi 0 144 60 100", "audio 300", "midi 0 128 60 0", "audio 5000"], "both"))
b = threading.Thread(target=run, args=("second", ["rate 48000", "helper", "audio 6000", "load two.wav", "audio 5000"], "both"))
a.start(); b.start(); b.join(); mid = last(); a.join(); end = last()
check(abs(mid - 144000) < 100, "the second instrument leaves its own sound", mid); check(abs(end - 96000) < 100, "the first one, changed later, leaves its own again", end)
# saved right after a sound was handed over, with no audio in between
l = run("quick", ["rate 48000", "helper", "load one.wav", "audio 4000", "load two.wav", "save s.bin", "open s.bin", "audio 2000", "list"], "q")
check(l and "two" in l[0] and "sound 144000" in l[0], "saved at once: name and sound belong together", l)
# a song that was cut short: no crash, and nothing of the sound before
s = open(D + "/s.bin", "rb").read(); n, = struct.unpack("<i", s[8:12]); at = 12 + n * 12; m, = struct.unpack("<i", s[at:at + 4]); keep = m - 100000
open(D + "/cut.bin", "wb").write(s[:at] + struct.pack("<i", keep) + s[at + 4:at + 4 + keep * 4]); open(D + "/none.bin", "wb").write(s[:8] + struct.pack("<ii", 0, 0))
l = run("cut", ["rate 48000", "helper", "load one.wav", "audio 3000", "open cut.bin", "audio 2000", "list", "open none.bin", "audio 2000", "list", "load two.wav", "audio 2000", "list"], "c")
check(len(l) == 3 and "sound 144000" in l[2], "damaged songs: it goes on working", l)
# a file that says 200 channels
f = open(D + "/wide.wav", "wb"); f.write(b"RIFF" + struct.pack("<I", 36 + 400000) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 200, 48000, 48000 * 400, 400, 16) + b"data" + struct.pack("<I", 400000) + bytes(400000)); f.close()
l = run("wide", ["rate 48000", "helper", "load wide.wav", "load two.wav", "audio 2000", "list"], "w"); check(l and "sound 144000" in l[0], "a file with 200 channels", l)
# the host stops: a held note, the pedal and the room around it end at once
l = run("stop", ["rate 48000", "helper", "load one.wav", "audio 3000", "press kind 13", "audio 3000", "knob p_amb 100", "audio 2000", "midi 0 176 64 127", "midi 0 144 60 110", "loudest 700", "midi 0 128 60 0", "loudest 200", "reset", "loudest 60", "loudest 1500"], "p")
top = [float(x.split()[1]) for x in l]; check(len(top) == 4 and top[1] > 0.003 and top[3] < 1e-4, "stop means silence", l)
# a state asked for before the host has started it: only the knobs, and it still opens with a sound of its own
l = run("early", ["knob p_tone 30", "save e.bin", "rate 48000", "helper", "open e.bin", "audio 3000", "list"], "e"); check(l and "sound 0 " not in l[0] and "Nothing" not in l[0], "a state from before the start", l)
# the drum pads' names, for the piano roll: another kit, other names; a sound without pads has none; a song opened again has them
l = run("names", ["rate 48000", "helper", "load one.wav", "audio 3000"] + sum([[f"press kind {k}", "audio 4000", "settle", "pads"] for k in (12, 20, 3)], []) + ["press kind 21", "audio 4000", "settle", "save n.bin", "open n.bin", "audio 1500", "settle", "pads"], "n")
check(len(l) == 4 and all(x in l[0] for x in ("36=Splash;", "41=Vintage crash;", "47=China;", "51=Crash ride;")) and "36=Punchy kick;" in l[1] and l[2].strip() == "pads:" and "37=Tight snare;" in l[3] and "52=" not in l[0], "names of the drum pads", l)
# how long the first moment of a song takes, for each kind of table
l = run("first", sum([["rate 48000"] if k == 0 else [] for k in range(1)], []) + ["helper", "load one.wav", "audio 3000"] + sum([[f"press kind {k}", "audio 2500", f"save k{k}.bin"] for k in (1, 8, 13)], []), "f")
for k in (1, 8, 13): print("     opening kind", k, run("open%d" % k, ["rate 48000", f"open k{k}.bin", "loudest 50", f"open k{k}.bin", "loudest 50"], "f"))
print("SECOND LOOK, wrong:", bad); sys.exit(bad > 0)
