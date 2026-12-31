# in Spotify's pedalboard (a JUCE host): names, rates, block sizes, states, many at once.   python3 pedalboard_host.py <plugin>
import sys, os, numpy as np, time
from pedalboard import load_plugin
from mido import Message
P=os.path.expanduser(sys.argv[1] if len(sys.argv)>1 else "~/.vst3/K_Noisefinder.vst3"); bad=[]
I=os.path.join(P,"Contents","x86_64-win",os.path.basename(P))
if os.name=="nt" and os.path.isfile(I): P=I                # on Windows JUCE's programs open the file inside the folder
AU=P.rstrip("/").endswith(".component")                     # JUCE doesn't tell an AU that it's being rendered, so there it gets its time like in a song that's just been opened
def want(w,ok,x=""): print("ok   " if ok else "WRONG",w,x); ok or bad.append(w)
N=[Message("note_on",note=60,velocity=100,time=.2),Message("note_off",note=60,time=.7),Message("note_on",note=67,velocity=100,time=1),Message("note_off",note=67,time=1.5)]
def opened():
    q=load_plugin(P); q.raw_state=S
    if AU: settle(q,12)
    return q
p=load_plugin(P); time.sleep(.2); want("name and maker",p.name=="K_Noisefinder",(p.name,p.manufacturer_name,p.version,len(p.parameters)))
want("is an instrument",p.is_instrument); print([k for k in p.parameters][-6:])
def settle(q,s=6):
    a=time.time()
    while time.time()-a<s: q([],duration=.05,sample_rate=48000,reset=False); time.sleep(.03)
settle(p, 15 if AU else 6); print(p.parameters.get("sound"),p.parameters.get("surprise"))
a=p(N,duration=2,sample_rate=48000,reset=False); want("plays by itself after opening",abs(a).max()>.003,"%.3f"%abs(a).max())
k=[x for x in p.parameters if x.startswith("variation")][0]; setattr(p,k,0.0); settle(p,1); S=p.raw_state      # no chance in it: each note the same as the last
for sr in (22050,44100,48000,88200,96000,192000):
    q=opened(); x=q(N,duration=2,sample_rate=sr); want("rate %d"%sr,np.isfinite(x).all() and .003<abs(x).max()<=1.5,"%.3f"%abs(x).max())
R=[]
for b in (1,17,64,333,512,1024,4096,8192):
    if b==1: x=opened(); y=x(N[:2],duration=.5,sample_rate=48000,buffer_size=1); want("blocks of 1",np.isfinite(y).all(),"%.3f"%abs(y).max()); continue
    q=opened(); x=q(N,duration=2,sample_rate=48000,buffer_size=b); R.append((b,np.sqrt((x**2).mean()))); want("blocks of %d"%b,np.isfinite(x).all() and abs(x).max()>.003,"%.3f"%abs(x).max())
r=[20*np.log10(v/R[3][1]) for _,v in R]; want("same level at every block size",max(map(abs,r))<1.5,["%.2f"%v for v in r])
Q=[load_plugin(P) for _ in range(12)]
for q in Q: q.raw_state=S
X=[q(N,duration=1,sample_rate=48000) for q in Q]; want("12 at once",all(abs(x).max()>.003 for x in X))
print("PEDALBOARD:",bad or "all right"); sys.exit(bool(bad))
