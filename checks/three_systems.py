# the same orders to the plugin's own code on Linux, Mac and Windows. "make" writes recordings, orders and what Linux plays; "check" plays them here and compares.
#   python3 three_systems.py make|check <nf_check> <folder>
import sys, os, subprocess, wave, numpy as np
CHK, D = os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3]); os.makedirs(D, exist_ok=True); N = 21
def run(txt, raw): return subprocess.run([CHK, txt, raw], capture_output=True, text=True, timeout=600, cwd=D)
if sys.argv[1] == "make":
    for k in range(N):
        r = np.random.default_rng(700 + k); n = 48000 * 4; t = np.arange(n) / 48000; x = np.zeros(n)
        for _ in range(12):
            a = int(r.integers(0, n - 9000)); u = t[:n - a]; x[a:] += np.exp(-u * r.uniform(2, 30)) * (np.sin(2 * np.pi * r.uniform(80, 2500) * u) + .4 * r.normal(size=n - a) * np.exp(-u * 20))
        w = wave.open(f"{D}/s{k}.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000); w.writeframes((x / abs(x).max() * 28000).astype("<i2").tobytes()); w.close()
        L = ["rate 48000", f"load s{k}.wav", "run 400 512", f"press kind {k + 1}", "run 500 512"]
        for p in ("", "press mega"):
            L += [p, "run 400 512", "knob p_dirt 40", "knob p_amb 30", "run 200 512"]
            for i in range(8): L += [f"midi {int(r.integers(0, 512))} 144 {int(r.integers(36, 52)) + (0 if k in (7, 8, 11, 19, 20) else 12)} {int(r.integers(30, 127))}", "run 40 512", f"midi 5 176 1 {int(r.integers(0, 127))}", "run 10 512"]
        open(f"{D}/o{k}.txt", "w", newline="\n").write("\n".join(l for l in L + ["reopen", "midi 0 144 48 100", "run 100 512"] if l) + "\n")
        q = run(f"o{k}.txt", f"linux{k}.raw"); assert q.returncode == 0, q.stderr
        a = np.fromfile(f"{D}/linux{k}.raw", np.float32); assert abs(a).max() > .001; a.tofile(f"{D}/linux{k}.raw")
else:
    bad = 0
    for k in range(N):
        q = run(f"o{k}.txt", f"here{k}.raw"); a, b = (np.fromfile(f"{D}/{w}{k}.raw", np.float32).astype(float) for w in ("linux", "here"))
        if q.returncode or len(a) != len(b): print("WRONG", k, "code", q.returncode, len(a), len(b), q.stderr[-300:]); bad += 1; continue
        e = np.sqrt(np.mean((a - b) ** 2)) / np.sqrt(np.mean(a ** 2)); db = 20 * np.log10(max(e, 1e-12)); wrong = db > -80 or not np.isfinite(b).all(); bad += wrong
        print("WRONG" if wrong else "same ", "sound type", k, "largest difference %.1e" % abs(a - b).max(), "difference %.0f dB under the sound" % -db, flush=True)
    print("sound types", N, "wrong", bad); sys.exit(bad > 0)
