# The "New version available" note, against a page of its own on this computer: newer, same, older, rubbish, slow, missing; once a day; the switch. With "online" also over the real internet.
#   python3 update_note.py <nf_check> <folder> [online]
import sys, os, subprocess, threading, time, shutil, http.server
C, D = (os.path.abspath(x) for x in sys.argv[1:3]); shutil.rmtree(D, ignore_errors=True); os.makedirs(D)
page = {"code": 200, "body": b"", "wait": 0}; asked = []
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        asked.append((s.path, dict(s.headers))); time.sleep(page["wait"])
        try: s.send_response(page["code"]); s.send_header("Content-Length", str(len(page["body"]))); s.end_headers(); s.wfile.write(page["body"])
        except OSError: pass
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
here = "http://127.0.0.1:%d/versions.txt" % srv.server_port; wrong = []; n = 0
def go(orders, own, url=here):
    env = {k: v for k, v in os.environ.items() if k.lower() not in ("http_proxy", "https_proxy", "all_proxy") or url != here}; env.update(K_NOISEFINDER_FOLDER=own, K_NOISEFINDER_VERSIONS=url)
    open(D + "/o.txt", "w").write("\n".join(["rate 48000"] + orders) + "\n"); t = time.time()
    r = subprocess.run([C, "o.txt", "raw"], cwd=D, env=env, capture_output=True, text=True, timeout=120)
    if r.returncode: wrong.append("stopped with %d" % r.returncode); print(r.stderr[-500:])
    return [l[6:].strip() for l in r.stdout.splitlines() if l.startswith("news: ")], time.time() - t
def own(): global n; n += 1; return D + "/own%d" % n
def say(what, ok, more=""): print("  %-46s %s %s" % (what, "right" if ok else "WRONG", more)); ok or wrong.append(what)
NOTE, NAME = "click 60 54", "click 60 32"; LINES = "Open the download page|Don't look for new versions"
def shows(body, code=200, url=here, wait=1200):
    page.update(code=code, body=body if isinstance(body, bytes) else body.encode(), wait=0); f = own()
    out, _ = go(["window", "wait %d" % wait, "answer 1", NOTE, "news"], f, url); return LINES in out[0] and "opened https://kubalev.github.io/K_Noisefinder/" in out[0], f
real = "K_Noisefinder %s\r\nK_Tape 1.03\r\n"
for v, want in (("1.0.1", 1), ("1.0.10", 1), ("1.1", 1), ("2", 1), ("10.0.0", 1), ("1.0.0", 0), ("1.0", 0), ("1", 0), ("0.9.9", 0)): say("the page says " + v, shows(real % v)[0] == bool(want))
for what, body, code in (("empty", "", 200), ("a web page", "<html><body>K_Noisefinder 9 is here</body></html>", 200), ("not found", real % "9.0", 404), ("server fault", real % "9.0", 500), ("letters", real % "9.0b", 200), ("too long a number", real % "99999999999.9", 200), ("dots", real % "9..1", 200),
    ("minus", real % "-9", 200), ("only K_Tape", "K_Tape 9.0\n", 200), ("another name", "K_Noisefinder2 9.0\n", 200), ("bytes", os.urandom(5000), 200), ("no end", b"K_Noisefinder " + b"9" * 3000000, 200)): say("rubbish: " + what, not shows(body, code)[0])
say("no internet", not shows("", url="http://127.0.0.1:9/versions.txt")[0])
# once a day, and the number is remembered
f = own(); page.update(code=200, body=(real % "1.0.2").encode()); asked.clear(); go(["window", "wait 1000", "close", "window", "wait 600"], f); one = len(asked); page["body"] = b""
out, _ = go(["window", "wait 600", "answer 0", NOTE, "news"], f); say("asked once in three openings", one == 1 and len(asked) == 1, str(len(asked))); say("still shown without asking", LINES in out[0])
t = open(f + "/updates.txt").read(); open(f + "/updates.txt", "w").write(t.replace("day ", "day 1")); go(["window", "wait 800"], f); say("asks again another day", len(asked) == 2)
print("  the request:", asked[0]); say("nothing about anybody in it", not set(k.lower() for k in asked[0][1]) - {"host", "user-agent", "connection", "accept", "accept-language", "accept-encoding", "cache-control", "pragma", "content-length"})
# the switch
f = own(); page["body"] = (real % "1.0.2").encode(); asked.clear()
out, _ = go(["window", "wait 1000", "picture note.png 2", "answer 0", NAME, "news", "answer 2", NOTE, "news", "answer 0", NAME, "news", "hover 500 580", "answer 0", NOTE, "news", "picture off.png 2"], f)
say("ticked at first", out[0].startswith("menu !Look for new versions")); say("switched off from the note", LINES in out[1]); say("then not ticked", out[2].startswith("menu Look for new versions")); say("and the note is gone", out[3].startswith("menu Look for new versions"))
t = open(f + "/updates.txt").read(); open(f + "/updates.txt", "w").write(t.replace("day ", "day 1")); asked.clear(); out, _ = go(["window", "wait 800", "answer 0", NOTE, "news"], f); say("off: never asks, shows nothing", not asked and LINES not in out[0])
out, _ = go(["window", "answer 1", NAME, "wait 1000", "answer 0", NOTE, "news"], f); say("on again: asks and shows it", len(asked) == 1 and LINES in out[0])
f = own(); os.makedirs(f); open(f + "/updates.txt", "wb").write(os.urandom(700)); out, _ = go(["window", "wait 800", "answer 0", NOTE, "news"], f); say("a damaged settings file", LINES in out[0])
# closing the window while the page doesn't answer
_, quick = go(["window", "close"], own(), "http://127.0.0.1:9/x"); page["wait"] = 20; _, slow = go(["window", "wait 300", "close"], own()); say("closes at once while waiting", slow - quick < 2, "%.1f s against %.1f s" % (slow, quick))
if "online" in sys.argv[3:]:
    import subprocess; print("  the same page without the plugin:", subprocess.run(["curl", "-sS", "-m", "30", "-o", os.devnull, "-w", "%{http_code} after %{time_total} s", "https://raw.githubusercontent.com/KubaLev/K_Noisefinder/main/checks/versions.txt"], capture_output=True, text=True, errors="replace"))
    say("over the real internet", shows("", url="https://raw.githubusercontent.com/KubaLev/K_Noisefinder/main/checks/versions.txt", wait=20000)[0]); say("a page that isn't there, for real", not shows("", url="https://raw.githubusercontent.com/KubaLev/K_Noisefinder/main/checks/none.txt", wait=6000)[0])
print("UPDATE NOTE:", "all right" if not wrong else "WRONG: " + ", ".join(wrong)); sys.exit(bool(wrong))
