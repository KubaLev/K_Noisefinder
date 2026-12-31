# the pad kits (hi-hats, drum kit, crash cymbals): an envelope and a length for single pads, kits from before v1.41, long crashes, the mod wheel
from compare_sounds import *
def case(k):
    try:
        r=np.random.default_rng(12000+k); sr=[48000,44100,96000][k%3]; A=pair(srate=sr); W=[]; pk=0; T=r.uniform(0,1000); kind=KIT[k//3%len(KIT)]; old=k%4==3
        for o in A: o.time(T); o.bpm=123.0; o.sound(*snd(k))
        def go(n,ev=()): Y=[o.play_(n,ev) for o in A]; W.append(worst(*Y)); return Y
        def still():
            for i in range(200):
                go(sr//10)
                if i>3 and all(o.get("working")==0 for o in A): break
        still(); [o.put(rq_kind=kind+1) for o in A]; still(); L=int(A[0].get("lpr")); N=int(A[0].get("lpn")); at=lambda i: L+N*(1+i//6)+(1+4*(i%6) if i%6<4 else 20+4*(i%6-4)); ln=lambda j: L+N*(1+j%3)+(17 if j<3 else 29)
        marks=[A[0].mem(L+N+28)[0],A[0].mem(L+2*N+28)[0]]
        for j in range(3):
            if old and j==0: [o.wr(L+2*N+28,[0.0]) for o in A]
            U=lambda a,b: int(r.integers(a,b+1))
            for i in range(16):
                if r.random()<.5: z=[U(0,3000)*101+U(0,100),U(10,20000)*101+U(0,100),U(10,20000)*201+U(0,200),U(0,200)*201+U(0,200)+1.0] if r.random()<.7 else [0.0]*4; [o.wr(at(i),z) for o in A]
            for q_ in range(6): z=float(sum((0 if r.random()<.4 else U(10,200))*m for m in(1,201,40401)[:3 if q_<5 else 1])); [o.wr(ln(q_),[z]) for o in A]
            ch={nm:float(r.uniform(lo,hi)) for n,nm,d,lo,hi,st in SL if n in(2,11,12,13,14) and r.random()<.5}
            for o in A: o.slide(**ch); o.play=j%2
            if j: still()
            n=sr*4; e=[(int(n*.1*i+q_),144,U(36,51),U(20,127)) for i in range(8) for q_ in(0,U(100,9000))]; e+=[(min(n-1,a+U(400,30000)),128,c,0) for a,b,c,d in e]
            Y=go(n,e+[(int(n*.2),176,1,U(0,127)),(int(n*.6),176,1,U(0,127))]); pk=max(pk,abs(Y[0]).max())
            for o in A: o.play=0
        S=[o.save() for o in A]; same=np.array_equal(*S)
        X=pair(srate=sr,like=A[1])
        for o,f in zip(X,S): o.time(T); o.put(**{nm:A[0].get(nm) for _,nm,*_ in SL if nm not in SKIP}); o.load(f); o.run(1)
        A=X; still(); Y=go(sr*3,notes(r,sr*3,True))
        return k,kind,marks,max(W),pk,same,A[1].d.nf_oob(A[1].o),bool(np.isfinite(Y[1]).all())
    except Exception: return k,traceback.format_exc().strip().split("\n")[-1],0,9,0,False,0,False
if __name__=="__main__":
    bad=N=0
    with mp.Pool(int(os.environ.get("JOBS","4")),maxtasksperchild=1) as p:
        for z in p.imap_unordered(case,range(int(sys.argv[1]),int(sys.argv[2]))):
            N+=1; wrong=z[3]>1e-290 or not z[5] or z[6]>0 or not z[7] or z[4]<1e-4; bad+=wrong
            if wrong or z[0]<6: print("WRONG" if wrong else "same ",*z,flush=True)
    print("pad cases",N,"wrong",bad)
