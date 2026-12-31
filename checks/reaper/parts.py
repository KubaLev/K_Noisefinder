# songs for the test in REAPER: one saved state for each sound type, and what the plugin's own code plays from it.   python3 parts.py <nf_check> <folder>
import sys, os, subprocess, wave, numpy as np
C, D = map(os.path.abspath, sys.argv[1:3]); os.makedirs(D, exist_ok=True)
NOTES = [(24000, 60), (72000, 64), (120000, 48), (168000, 67)]; KIT = {7: 6, 8: 0, 11: 9, 19: 0, 20: 0}
for k in range(21):
    r = np.random.default_rng(700 + k); n = 96000; t = np.arange(n) / 48000; x = np.zeros(n)
    for _ in range(8):
        a = int(r.integers(0, n - 9000)); u = t[:n - a]; x[a:] += np.exp(-u * r.uniform(2, 30)) * (np.sin(2 * np.pi * r.uniform(80, 2500) * u) + .4 * r.normal(size=n - a) * np.exp(-u * 20))
    w = wave.open(f"{D}/s{k}.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000); w.writeframes((x / abs(x).max() * 28000).astype("<i2").tobytes()); w.close()
    ev = sorted(z for i, (a, p) in enumerate(NOTES) for z in ((a, 144, 36 + KIT[k] + i if k in KIT else p, 100), (a + 24000, 128, 36 + KIT[k] + i if k in KIT else p, 0)))
    open(f"{D}/n{k}.txt", "w", newline="\n").write("\n".join(f"{a} {p}" for a, s, p, v in ev if s == 144) + "\n")
    L = ["rate 48000", f"load s{k}.wav", "run 400 512", f"press kind {k + 1}", "run 500 512", "knob p_var 0", "knob p_qst 0", "run 300 512", f"save k{k}.state"]
    open(f"{D}/a.txt", "w").write("\n".join(L) + "\n"); subprocess.run([C, "a.txt", os.devnull], cwd=D, check=True, stdout=subprocess.DEVNULL)
    L = ["rate 48000", f"open k{k}.state", "run 1500 512"]; S = len(L)
    for b in range(0, 480000 // 512): L += [f"midi {a - b * 512} {s} {p} {v}" for a, s, p, v in ev if b * 512 <= a < b * 512 + 512] + ["time 1 120 %r" % (b * 512 / 24000), "run 1 512"]
    open(f"{D}/a.txt", "w").write("\n".join(L) + "\n"); subprocess.run([C, "a.txt", "a.raw"], cwd=D, check=True, stdout=subprocess.DEVNULL)
    a = np.fromfile(f"{D}/a.raw", np.float32).reshape(-1, 2, 512)[1500:].transpose(1, 0, 2).reshape(2, -1); assert abs(a).max() > .01, k; a.tofile(f"{D}/want{k}.raw")
os.remove(f"{D}/a.raw")
