# Uses the plugin's window the way a person does: loads, presses every button, saves a preset, looks for noises, plays a random clip. Everything happens in a folder of its own.
#   python3 window_use.py <nf_check> <a sound> <folder for the pictures> [mac]
import os, sys, subprocess, wave, struct, math, random, shutil
C, S, D = (os.path.abspath(x) for x in sys.argv[1:4]); MAC = "mac" in sys.argv[4:]; H = D + "/home"; shutil.rmtree(D, ignore_errors=True); os.makedirs(H + "/Downloads/Private things"); os.makedirs(H + "/Downloads/films")
rnd = random.Random(3)
def film(n, secs, sr=22050):
    x = [rnd.gauss(0, .0005) for _ in range(secs * sr)]
    for i in range(int(secs / 2.2)):
        a = int((i * 2.2 + rnd.random()) * sr); f, q = rnd.uniform(150, 1500), rnd.uniform(6, 30)
        for t in range(min(sr // 2, len(x) - a)): x[a + t] += [rnd.gauss(0, .3) * math.exp(-t / sr * q), .5 * math.sin(6.283 * f * t / sr) * min(1, t / 800, (sr // 2 - t) / 800), rnd.gauss(0, .15)][i % 3]
    w = wave.open(n, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes(struct.pack("<%dh" % len(x), *[int(max(-1, min(1, v)) * 32767) for v in x])); w.close()
film(H + "/Downloads/WhatsApp Audio 1.wav", 45); film(H + "/Downloads/films/voice memo é.wav", 60); film(H + "/Downloads/Private things/secret.wav", 9)
more = H + "/Downloads/films/IMG_1.wav"; film(more, 30)
if MAC:          # a film from a phone: macOS turns it into sound
    subprocess.run(["afconvert", "-f", "m4af", "-d", "aac", more, more[:-3] + "m4a"], check=True); os.rename(more[:-3] + "m4a", more[:-3] + "mov"); os.remove(more); more = more[:-3] + "mov"
last = ["answer 1", "click 495 32", "wait 25000", "answer 0", "click 495 32", "menu", "say", "picture found.png"]
orders = ["rate 48000", "window 960 640", "picture empty.png 2", "load " + S, "wait 5000", "picture keys.png 2", "say",
  "click 303 256", "wait 1500", "click 396 256", "wait 1500", "click 468 256", "wait 1500", "click 350 32", "wait 800", "click 382 32", "wait 800",
  "drag 76 506 76 480", "drag 156 506 170 490", "drag 402 515 402 500", "drag 450 515 450 470", "click 145 306", "wait 300", "click 211 306", "wait 300", "click 73 306", "drag 520 424 480 424", "wheel 640 515 0.3", "twice 640 515",
  "click 92 608", "wait 600", "picture layers.png 2", "drag 140 319 100 319", "click 92 608",
  "answer 2", "click 170 256", "wait 5000", "click 168 420", "wait 200", "drag 500 348 520 380", "wait 300", "picture pads.png 2",
  "click 900 32", "name 1 My first one", "answer 3", "click 170 256", "wait 5000", "answer 1", "click 820 32", "wait 4000", "menu", "say",
  "answer 4", "click 495 32", "wait 3000", "picture bird.png 2", "drop " + more, "wait 6000", "picture film.png 2", "answer 1", "click 735 32", "wait 2500", "say", "picture mic.png 2", "close", "window 1440 960", "picture large.png 1", "close", "window", "wait 300"] + last
open(D + "/orders.txt", "w").write("\n".join(orders) + "\n")
env = dict(os.environ, K_NOISEFINDER_FOLDER=D + "/own", HOME=H, CFFIXED_USER_HOME=H)
r = subprocess.run([C, D + "/orders.txt", D + "/raw"], cwd=D, env=env, capture_output=True, text=True, timeout=600); print("\n".join(l for l in (r.stdout + r.stderr).splitlines() if not l[1:2] == "_" and not l.startswith("p_"))[:6000])
bad = [w for w, ok in {"finished": r.returncode == 0, "preset saved": "menu: My first one|" in r.stdout, "noises found": "WhatsApp 1, 0:45" in r.stdout and "voice memo" in r.stdout, "the film found": "IMG_1" in r.stdout, "private stays private": "secret" not in r.stdout}.items() if not ok]
print("WINDOW:", "all right" if not bad else "WRONG: " + ", ".join(bad)); sys.exit(bool(bad))
