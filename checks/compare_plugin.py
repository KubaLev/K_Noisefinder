# the plugin's own code against the original in REAPER's published compiler: loading a file, knobs, buttons, notes, the song's time, saving and opening again
import sys,os,subprocess,wave
from both import *; from compare_sounds import made
import multiprocessing as mp
CHK=os.environ["NF_BUILD"]+"/plugin/nf_check_artefacts/Release/nf_check"
def go(k):
    r=np.random.default_rng(5000+k); sr=[48000,44100,96000][k%3]; bs=[512,128,441][k%3]; fs=[48000,44100,96000][(k//3)%3]; x,_=made(k,48000); d=os.environ["NF_BUILD"]+"/pc%d"%k
    y=np.round(x*32767).astype(np.int16); st=np.stack([y,np.roll(y,3)],1)
    w=wave.open(d+".wav","wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(fs); w.writeframes(st.tobytes()); w.close()
    dv=fs//44000 if fs>50000 else 1; m=(st[:,0]/32768+st[:,1]/32768); n=len(m)//dv; m=np.array([sum(float(st[i*dv+j,c])/32768 for j in range(dv) for c in range(2))/(2*dv) for i in range(n)])
    R=I("ref",srate=sr); L=["rate %d"%sr]; O=[]; play=0; bpm=float(r.integers(70,170)); beat=0.0
    def run(nb,ev=()):
        for i in range(nb):
            e=[(a-i*bs,b,c,d_) for a,b,c,d_ in ev if i*bs<=a<(i+1)*bs]; L.extend("midi %d %d %d %d"%q_ for q_ in e); R.play=play; R.bpm=bpm; 
            if R.get("want_undo")!=0 and R.get("an")==0: R.put(want_undo=0,rq_snap=1)
            O.append(R.play_(bs,e,bs)); L.append("run 1 %d"%bs)
    L.append("load "+d+".wav"); R.sound(m,fs/dv); run(int(sr*6/bs)); kinds=[int(r.integers(1,KINDS+1)) for _ in range(2)]
    for q_ in kinds:
        L.append("press kind %d"%q_); R.put(rq_kind=q_); run(int(sr*3/bs)); L.append("turned")
        for _,nm,df,lo,hi,s in SL:
            if nm in("p_want","p_mic","p_ticket","p_rem") or r.random()>.3: continue
            v=round(round(float(r.uniform(lo,hi))/s)*s,4); pv=float(np.float32(v)); L.append("knob %s %r"%(nm,v)); t=min(max(round(pv/s)*s,lo),hi)
            if abs(t-R.get(nm))>.51*s: R.put(**{nm:t})
        R.run(1); run(int(sr*3/bs)); play=int(r.integers(0,2)); R.beat=beat=8.0; L.append("time %d %r %r"%(play,bpm,beat))
        N=int(sr*2/bs)*bs; run(N//bs,[z for _ in range(8) for a in [int(r.integers(0,N*.7))] for p in [int(r.integers(36,80))] for z in ((a,144,p,int(r.integers(20,127))),(min(N-1,a+int(r.integers(2000,20000))),128,p,0))])
        play=0; L.append("time 0 %r 8"%bpm); R.beat=8.0
    s_=R.save(); L.append("reopen"); L.append("run 1 %d"%bs)
    open(d+".txt","w").write("\n".join(L)); q=subprocess.run([CHK,d+".txt",d+".raw"],capture_output=True,text=True); Z=np.fromfile(d+".raw",np.float32).reshape(-1,2,bs); O=np.array(O).astype(np.float32); e=np.abs(Z[:len(O)]-O)
    left=[l for l in q.stdout.split("\n") if len(l.split())==3 and abs(float(l.split()[1])-float(l.split()[2]))>.051*max(1,abs(float(l.split()[2])))*.1]
    f=np.flatnonzero(e.max((1,2))>0)
    return k,kinds,"rate %d block %d file %d"%(sr,bs,fs),"difference %.1e"%e.max(),"first at block",(int(f[0]) if len(f) else None),"of",len(O),"peak %.3f"%np.abs(O).max(),q.stderr[-200:],"knobs not shown right:",left[:4]
if __name__=="__main__":
    N=bad=0
    with mp.Pool(int(os.environ.get("JOBS","4")),maxtasksperchild=1) as p:
        for z in p.imap_unordered(go,range(int(sys.argv[1]),int(sys.argv[2]))):
            N+=1; w=float(z[3].split()[-1])>1.2e-38 or z[-1] or z[-3]; bad+=bool(w)      # under 1.2e-38 the plugin's 32-bit sound is 0
            if w: print("WRONG",*z,flush=True)
    print("plugin cases",N,"wrong",bad)
