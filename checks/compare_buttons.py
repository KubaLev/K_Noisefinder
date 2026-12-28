# the rest of the buttons: undo, redo, back, a second sound, layers muted, reordered, added and taken away, one step after another
from compare_sounds import *
def case7(k):
    try:
        r=np.random.default_rng(9000+k); sr=[48000,44100][k%2]; A=pair(srate=sr); W=[]; did=[]; T=r.uniform(0,1000)
        for o in A: o.time(T); o.bpm=117.0
        def go(n,ev=()):
            for o in A:
                if o.get("want_undo")!=0 and o.get("an")==0: o.put(want_undo=0,rq_snap=1)
            Y=[o.play_(n,ev) for o in A]; W.append(worst(*Y)); return Y
        def still():
            for i in range(150):
                go(sr//10)
                if i>3 and all(o.get("working")==0 and o.get("lv_st")==0 and o.get("an")==0 and o.get("stg_ready")==0 for o in A): break
        for o in A: o.sound(*snd(k))
        still(); pk=0
        for j in range(9):
            w=["kind","second","rq_undo","rq_undo","rq_redo","rq_back","mute","order","rq_add","rq_del","rq_mega","rq_auto"][int(r.integers(0,12))] if j else "kind"; did.append(w)
            if w=="kind": q_=int(r.integers(1,KINDS+1)); [o.put(rq_kind=q_) for o in A]
            elif w=="second":
                x2=snd(k+int(r.integers(1,9)))
                for o in A: o.run and (o.d.nf_run,o.sound(*x2))
            elif w in("mute","order"):
                L=int(A[0].get("lpr")); N=int(A[0].get("lpn")); perm=r.permutation(4)
                for i in range(4):
                    z=float((i==int(perm[0])) if w=="mute" else 2*(int(perm[i])+1)); [o.wr(L+i*N+31,[z]) for o in A]
                [o.put(want_undo=1) for o in A]
            else: v=int(r.integers(1,5)) if w=="rq_del" else 1; [o.put(**{w:v}) for o in A]
            still(); Y=go(int(sr*1.5),notes(r,int(sr*1.5),A[0].get("kind") in KIT)); pk=max(pk,abs(Y[0]).max())
        S=[o.save() for o in A]; same=len(S[0])==len(S[1]) and bool(np.all(np.abs(S[0]-S[1])<=0))
        if hasattr(A[1].d,"nf_cov"): A[1].d.nf_cov()
        return k,did,max(W),pk,same,A[1].d.nf_oob(A[1].o),bool(np.isfinite(Y[1]).all())
    except Exception: return k,traceback.format_exc().strip().split("\n")[-1],9,0,False,0,False
if __name__=="__main__":
    bad=N=0; mx=0
    with mp.Pool(int(os.environ.get("JOBS","4")),maxtasksperchild=1) as p:
        for z in p.imap_unordered(case7,range(int(sys.argv[1]),int(sys.argv[2]))):
            N+=1; wrong=z[2]>1e-290 or not z[4] or z[5]>0 or not z[6]; bad+=wrong; mx=max(mx,z[2])
            if wrong: print("WRONG",*z,flush=True)
    print("cases",N,"wrong",bad,"largest difference %.1e"%mx)
