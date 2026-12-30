# what REAPER rendered, against what the plugin's own code plays.   python3 results.py <out> <parts>
import sys, os, struct, glob, base64, subprocess, numpy as np
O, P = sys.argv[1:3]; bad = 0
for f in sorted(glob.glob(f"{O}/*.png")):                             # small pictures, readable from the run's log
    j = subprocess.run(["convert", f, "-resize", "1000x1000>", "-quality", "55", "jpg:-"], capture_output=True).stdout; print("PICTURE", os.path.basename(f).replace(" ", "_"), base64.b64encode(j).decode())
if not os.path.exists(f"{O}/log.txt"): sys.exit("WRONG: REAPER never ran the test")
print(open(f"{O}/log.txt", errors="replace").read())
def wav(f):
    d = open(f, "rb").read(); i = 12
    while i < len(d):
        c, n = d[i:i + 4], struct.unpack("<I", d[i + 4:i + 8])[0]
        if c == b"fmt ": fmt, ch, sr, _, _, bits = struct.unpack("<HHIIHH", d[i + 8:i + 24])
        if c == b"data": x = d[i + 8:i + 8 + n]; break
        i += 8 + n + (n & 1)
    assert bits == 32; return np.frombuffer(x, "<f4" if fmt != 1 else "<i4").reshape(-1, ch).T.astype(float) / (1 if fmt != 1 else 2 ** 31)
def rms(x): return np.sqrt(np.mean(x ** 2)) + 1e-12
def under(a, b): return 20 * np.log10(rms(a) / rms(a - b))
def bands(x): s = np.abs(np.fft.rfft(x.mean(0))) ** 2; e = np.geomspace(60, 16000, 13) * x.shape[1] / 48000; return 10 * np.log10([s[int(a):int(b)].sum() + 1e-9 for a, b in zip(e, e[1:])])
if os.path.exists(f"{O}/user before.wav") and os.path.exists(f"{O}/user after.wav"):
    a, b = wav(f"{O}/user before.wav"), wav(f"{O}/user after.wav"); u = under(a, b); print("the friend's way: peak %.3f, after opening the song again: difference %.0f dB under the sound, level %+.2f dB" % (abs(a).max(), u, 20 * np.log10(rms(b) / rms(a)))); bad += abs(a).max() < .003 or abs(b).max() < .003      # which sound comes out is left to chance, some sway
else: print("WRONG: no renders of the friend's way"); bad += 1
H = [abs(wav(f)).max() if os.path.exists(f := f"{O}/outside {k}.wav") else 0 for k in (1, 2)]; T = open(f"{O}/log.txt", errors="replace").read(); w = min(H) < .003 or "OUTSIDE WRONG" in T or T.count("OUTSIDE ok") != 5; bad += w
print("WRONG" if w else "same ", "turned from outside: peaks %.3f and %.3f" % tuple(H))
if len(sys.argv) > 3: sys.exit(bool(bad))                             # the AU: only the friend's way
LOOSE = (9, 12, 14, 17)                                               # these sway by chance on purpose, so their level and colour count
for k in [*range(19), "18 again"]:
    f = f"{O}/type {k}.wav"; k = int(str(k).split()[0])
    if not os.path.exists(f): print("WRONG: missing", k); bad += 1; continue
    a = np.fromfile(f"{P}/want{k}.raw", np.float32).reshape(2, -1).astype(float); b = wav(f); n = min(a.shape[1], b.shape[1]); a, b = a[:, :n], b[:, :n]; u = under(a, b); d = 20 * np.log10(rms(b) / rms(a)); c = np.abs(bands(a) - bands(b)); loud = bands(a) > bands(a).max() - 30
    w = (abs(d) > 1.5 or c[loud].max() > 4) if k in LOOSE else u < 60; bad += bool(w)
    print("WRONG" if w else "same ", "sound type", k, "difference %.0f dB under the sound, level %+.2f dB, largest band %.1f dB, peak %.3f" % (u, d, c[loud].max(), abs(b).max()))
    if w:                                                             # where: each note by itself, moved a few samples
        for z in open(f"{P}/n{k}.txt"):
            at = int(z.split()[0]); A = a[:, at:at + 30000]; best = max((under(A, b[:, at + g:at + g + 30000]), g) for g in range(-40, 41)); print("   note at", at, "moved by", best[1], "%.0f dB under, level %+.2f" % (best[0], 20 * np.log10(rms(b[:, at:at + 30000]) / rms(A))), "first ms", [round(20 * np.log10(rms(b[:, at + q:at + q + 2400]) / rms(a[:, at + q:at + q + 2400])), 2) for q in range(0, 24000, 4800)])
        if k in (2, 7): print("   ", open(f"{O}/knobs {k}.txt", errors="replace").read())
ok = "END" in open(f"{O}/log.txt", errors="replace").read(); print("REAPER reached the end:", ok, " wrong:", bad); sys.exit(bool(bad or not ok))

