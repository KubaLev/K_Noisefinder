# every sound type, then random settings, on several recordings, both versions side by side; each case in a process of its own (random numbers start equal)
from both import *
import sys, glob, wave, multiprocessing as mp, traceback
def wav(f):
    w=wave.open(f); n=w.getnframes(); x=np.frombuffer(w.readframes(n),np.int16).reshape(-1,w.getnchannels()).mean(1)/32768; return x[:20*w.getframerate()],w.getframerate()
def made(k,sr=48000):
    r=np.random.default_rng(k); n=int(sr*r.uniform(.3,12)); t=np.arange(n)/sr; x=np.zeros(n)
    for _ in range(int(r.integers(2,30))):
        a=int(r.integers(0,max(1,n-500))); m=n-a; u=np.arange(m)/sr; f=r.uniform(60,3000); x[a:]+=np.exp(-u*r.uniform(1,40))*(r.uniform(0,1)*np.sin(2*np.pi*f*u)+r.uniform(0,1)*r.normal(size=m)*np.exp(-u*r.uniform(5,60)))
    return x*r.uniform(.05,.95)/max(abs(x).max(),1e-9),int(sr)
B=sorted(glob.glob(os.environ.get("NF_WAVS","")+"/*.wav"))
def snd(k): return wav(B[k%len(B)]) if k%2 and B else made(k,[48000,44100,22050,96000//2][k//2%4])
def notes(r,n,kit): 
    e=[(0,176,64,0)]
    for _ in range(int(r.integers(3,14))):
        a=int(r.integers(0,n*.7)); k=int(r.integers(36,52) if kit else r.integers(30,90)); e+=[(a,144,k,int(r.integers(1,128))),(a+int(r.integers(200,n*.5)),128,k,0)]
    if r.random()<.4: e+=[(int(n*.3),224,int(r.integers(0,128)),int(r.integers(0,128))),(int(n*.6),224,0,64)]
    if r.random()<.3: e+=[(int(n*.2),176,64,127),(int(n*.8),176,64,0)]
    if r.random()<.35: e+=[(int(n*z),176,1,int(r.integers(0,128))) for z in(.05,.3,.33,.7)]      # the mod wheel
    return e
SKIP={"p_want","p_mic","p_ticket","p_rem"}
def case(a):
    k,mode=a
    try:
        r=np.random.default_rng(1000+k); sr=[48000,44100,96000][k%3] if mode else 48000; bs=int([512,64,1024,333,2048][k%5]) if mode else 512
        A=pair(srate=sr); x,s=snd(k); W=[]; info=""
        T=r.uniform(0,1000); play=mode and r.random()<.6; bpm=float(r.uniform(60,180)); beat=float(r.uniform(0,16))
        for o in A: o.time(T); o.bpm=bpm; o.beat=beat; o.sound(x,s)
        def go(n,ev=()): Y=[o.play_(n,ev,bs) for o in A]; W.append(worst(*Y)); return Y
        def still():
            for i in range(120):
                go(sr//10)
                if i>3 and all(o.get("working")==0 and o.get("lv_st")==0 for o in A): break
        still(); kind=(k%KINDS) if not mode else int(r.integers(0,KINDS)); info="kind %d"%kind
        for o in A: o.put(rq_kind=kind+1)
        still(); pk=0
        for j in range(3 if mode==0 else 4):
            if j: 
                w=["rq_sur","rq_mega","rq_mega","rq_back","rq_add","rq_undo","rq_way"][int(r.integers(0,7))] if mode else "rq_mega"; v=int(r.integers(1,5)) if w=="rq_way" else 1
                for o in A: o.put(**{w:v})
                go(bs*2); still()
            if mode:
                ch={}
                for n,nm,d,lo,hi,st in SL:
                    if nm in SKIP or r.random()>.35: continue
                    z=float(r.uniform(lo,hi)); ch[nm]=round(z/st)*st if st>=1 else z
                for o in A: o.slide(**ch)
                still()
            for o in A: o.play=int(play)
            n=int(sr*2.5); Y=go(n,notes(r,n,kind in KIT)); pk=max(pk,abs(Y[0]).max())
            for o in A: o.play=0
        S=[o.save() for o in A]; same=len(S[0])==len(S[1]) and bool(np.all(np.abs(S[0]-S[1])<=0)); info+=" exact" if np.array_equal(S[0],S[1]) else " saved numbers apart by %.1e in %d places"%(np.abs(S[0]-S[1]).max(),(S[0]!=S[1]).sum())
        # a song opened again: a fresh copy gets the saved state and the sliders
        N=pair(srate=sr,like=A[1])
        for o,f in zip(N,S): 
            o.time(T); o.put(**{nm:q_ for nm,q_ in ((n_,A[0].get(n_)) for _,n_,*_ in SL) if nm not in SKIP}); o.load(f); o.run(1)
        A=N; still(); n=sr*2; Y=go(n,notes(r,n,kind in KIT))
        return k,mode,info,max(W),pk,same,A[1].d.nf_oob(A[1].o),bool(np.isfinite(Y[1]).all())
    except Exception: return k,mode,traceback.format_exc().strip().split("\n")[-1],9,0,False,0,False
if __name__=="__main__":
    mode=int(sys.argv[1]); a,b=int(sys.argv[2]),int(sys.argv[3]); bad=0; N=0; mx=0
    with mp.Pool(int(os.environ.get("JOBS","4")),maxtasksperchild=1) as p:
        for q_ in p.imap_unordered(case,[(k,mode) for k in (range(a,b) if len(sys.argv)<5 else map(int,sys.argv[4].split(",")))]):
            k,m,i,w,pk,s,oob,fin=q_; N+=1; mx=max(mx,w); wrong=w>1e-290 or not s or oob or not fin; bad+=wrong
            if wrong or mode==0: print("WRONG" if wrong else "same ",k,i,"difference %.1e"%w,"peak %.3f"%pk,"state same",s,"outside memory",oob,flush=True)
    print("cases",N,"wrong",bad,"largest difference %.1e"%mx)
