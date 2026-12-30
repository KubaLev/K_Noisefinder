# The plugin's own folder in every bad shape: does a new one still open with a sound, and play? Linux.   python3 broken_folder.py <plugin> <python with pedalboard> <a used folder of the plugin>
import subprocess,os,shutil,sys,random
from concurrent.futures import ThreadPoolExecutor
D="/tmp/nf_broken"; shutil.rmtree(D,ignore_errors=True); r=random.Random(3); V,PY,G=sys.argv[1:4]
T='''
import sys,time,numpy as np
from pedalboard import load_plugin
from mido import Message as M
p=load_plugin(sys.argv[1])
for _ in range(140): p([],duration=.05,sample_rate=48000,reset=False); time.sleep(.03)
x=p([M("note_on",note=60,velocity=100,time=.1),M("note_off",note=60,time=.8)],duration=1.5,sample_rate=48000,reset=False)
print(p.parameters["sound"].string_value,"| loudest %.3f"%abs(x).max()); sys.exit(not (np.isfinite(x).all() and abs(x).max()>.003))
'''
def case(k):
    n,f=k; h=D+"/"+n; o=h+"/.config/K_Noisefinder"; shutil.copytree(G,o); h=f(h,o) or h
    q=subprocess.run([PY,"-c",T,V],env=dict(os.environ,HOME=h,XDG_CONFIG_HOME=h+"/.config"),capture_output=True,text=True,timeout=90)
    return ("ok   " if q.returncode==0 else "WRONG"),n,q.returncode,q.stdout.strip() or q.stderr[-200:]
def w(p,b): open(p,"wb").write(b)
def cut(o,n): b=open(o+"/last.wav","rb").read(); w(o+"/last.wav",b[:n])
C=[("as it was",lambda h,o:None),("empty files",lambda h,o:[w(o+"/"+f,b"") for f in os.listdir(o) if os.path.isfile(o+"/"+f)] and None),
 ("rubbish in every file",lambda h,o:[w(o+"/"+f,r.randbytes(5000)) for f in os.listdir(o) if os.path.isfile(o+"/"+f)] and None),
 ("sound cut off",lambda h,o:cut(o,3001)),("only the settings",lambda h,o:os.remove(o+"/last.wav")),("huge numbers",lambda h,o:w(o+"/last.txt",b"1e308 "*400)),
 ("not numbers",lambda h,o:w(o+"/last.txt",b"nan inf -inf "*150)),("a file where the folder should be",lambda h,o:(shutil.rmtree(o),w(o,b"x"))[0]),
 ("letters from other languages",lambda h,o:(os.rename(h,D+"/Łukasz ü 音"),D+"/Łukasz ü 音")[1]),("no home folder at all",lambda h,o:"/nowhere/at/all")]
with ThreadPoolExecutor(3) as p: R=list(p.map(case,C))
for x in R: print(*x)
print("BROKEN FOLDER:","all right" if all(x[2]==0 for x in R) else "WRONG"); sys.exit(any(x[2] for x in R))
