# both versions through the same doors: "ref" = the .jsfx in REAPER's own published compiler, "new" = the translated C++
import ctypes as C, numpy as np, re, os
H=os.environ["NF_BUILD"]+"/"; D=C.c_double; P=C.POINTER(D)
src=open(os.environ["NF"],encoding="utf-8").read(); q=re.split(r"^(@\w+).*$",src,flags=re.M); head,sec=q[0],dict(zip(q[1::2],q[2::2]))
SL=[(int(a),(b or"slider"+a).lower(),float(c),float(lo),float(hi),float(st or 0)) for a,b,c,lo,hi,st in re.findall(r"^slider(\d+):(?:([A-Za-z_]\w*)=)?([-\d.]+)<([-\d.]+),([-\d.]+)(?:,([-\d.]+))?",head,re.M)]
KINDS=max(map(int,re.findall(r"k == (\d+) \?",re.search(r"^function kindname\(k\) \((.*)$",src,re.M).group(1))))+1; KIT=(7,8,11,19,20)
code=[sec.get("@"+s,"") for s in("init","slider","block","sample","serialize")]
MEM=int(re.search(r"maxmem=(\d+)",head).group(1))
def arr(t,x): return (t*len(x))(*x)
class I:
    def __init__(s,which,srate=48000,state=None,like=None):
        s.d=d=C.CDLL(H+"lib%s.so"%which); s.w=which; d.nf_new.restype=C.c_void_p; d.nf_var.restype=P; d.nf_rd.restype=D; d.nf_save.restype=C.c_long; d.nf_state.restype=C.POINTER(C.c_float); d.nf_oob.restype=C.c_long
        s.o=C.c_void_p(d.nf_new(arr(C.c_char_p,[c.encode() for c in code]),arr(C.c_char_p,[x[1].encode() for x in SL]),arr(D,[x[2] for x in SL]),arr(C.c_int,[x[0] for x in SL]),len(SL),MEM)); assert s.o.value
        s.v={}; d.nf_seed(s.o,C.c_uint(0x4141f00d)); (which=="new" and like) and d.nf_like(s.o,like.o); s.beat=0; s.play=0; s.bpm=120; s.put(srate=srate,samplesblock=512,tempo=120,ts_num=4,ts_denom=4); d.nf_run(s.o,0); d.nf_run(s.o,1)
        if state is not None: s.load(state)
    def p(s,n):
        if n not in s.v: s.v[n]=s.d.nf_var(s.o,n.encode())
        return s.v[n]
    def get(s,n): return s.p(n)[0]
    def put(s,**k):
        for n,x in k.items(): s.p(n)[0]=float(x)
    def run(s,x): s.d.nf_run(s.o,x)
    def slide(s,**k): s.put(**k); s.run(1)
    def time(s,t): s.d.nf_time(s.o,D(t))
    def mem(s,a,n=1): return np.array([s.d.nf_rd(s.o,C.c_long(int(a+i))) for i in range(n)])
    def wr(s,a,x): x=np.asarray(x,np.float64); s.d.nf_wr(s.o,C.c_long(int(a)),x.ctypes.data_as(P),C.c_long(len(x)))
    def sound(s,x,sr): s.wr(s.get("stg"),x); s.put(stg_n=len(x),stg_sr=sr,stg_kept=0,stg_ready=1)
    def save(s): n=s.d.nf_save(s.o); return np.ctypeslib.as_array(s.d.nf_state(s.o),(n,)).copy()
    def load(s,f): s.d.nf_load(s.o,f.ctypes.data_as(C.POINTER(C.c_float)),C.c_long(len(f)))
    def play_(s,n,ev=(),bs=512):   # ev: (sample, status, d1, d2)
        L=np.zeros(n);R=np.zeros(n); ev=sorted(ev,key=lambda e:e[0]); i=0; sr=s.get("srate")
        while i<n:
            m=min(bs,n-i); e=[(a-i,b,c,d) for a,b,c,d in ev if i<=a<i+m]; a=np.array(e,np.float64).reshape(-1); s.d.nf_midi(s.o,a.ctypes.data_as(P),len(e))
            s.put(samplesblock=m,play_state=s.play,beat_position=s.beat,tempo=s.bpm,play_position=s.beat*60/s.bpm); s.run(2)
            l=L[i:i+m];r=R[i:i+m]; s.d.nf_audio(s.o,l.ctypes.data_as(P),r.ctypes.data_as(P),m); i+=m
            if s.play: s.beat+=m*s.bpm/60/sr
        return np.stack([L,R])
def pair(like=None,**k): return I("ref",**k),I("new",like=like,**k)
def worst(a,b): return float(np.abs(a-b).max())
