// The original .jsfx run by REAPER's own published compiler (WDL eel2), with the same doors as engine.cpp
#include <cstdio>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include "WDL/eel2/ns-eel-int.h"
#include "WDL/eel2/eel_fft.h"
extern "C" { void NSEEL_HOSTSTUB_EnterMutex(){} void NSEEL_HOSTSTUB_LeaveMutex(){} }
struct Ev{double o;int s,a,b;};
struct R { NSEEL_VMCTX vm; NSEEL_CODEHANDLE c[5]={}; double*sl[65]={}; void*gram=nullptr; double t=0; std::vector<Ev> mi; size_t mp=0; unsigned long long touched=0; std::vector<float> st; size_t sp=0; bool rd=false; double dummy=0; double*spl0,*spl1,*sb; };
static EEL_F* NSEEL_CGEN_CALL x_slider(void*o,EEL_F*n){R*r=(R*)o;int i=(int)(*n+0.00001);if(i>0&&i<65&&r->sl[i])return r->sl[i];r->dummy=0;return &r->dummy;}
static EEL_F NSEEL_CGEN_CALL x_chg(void*o,EEL_F*n){R*r=(R*)o;if(*n>0)r->touched|=(unsigned long long)*n;return *n;}
static EEL_F NSEEL_CGEN_CALL x_time(void*o,EEL_F*n){return ((R*)o)->t;}
static EEL_F NSEEL_CGEN_CALL x_recv(void*o,INT_PTR n,EEL_F**p){R*r=(R*)o;if(r->mp>=r->mi.size())return 0;Ev e=r->mi[r->mp++];*p[0]=e.o;*p[1]=e.s;*p[2]=e.a;*p[3]=e.b;return e.s;}
static EEL_F NSEEL_CGEN_CALL x_send(void*o,INT_PTR n,EEL_F**p){return 0;}
static EEL_F NSEEL_CGEN_CALL x_fvar(void*o,EEL_F*h,EEL_F*v){R*r=(R*)o;if(!r->rd)r->st.push_back((float)*v);else *v=r->sp<r->st.size()?r->st[r->sp++]:0;return 1;}
static EEL_F NSEEL_CGEN_CALL x_avail(void*o,EEL_F*h){R*r=(R*)o;return r->rd?(double)(r->st.size()-r->sp):-1;}
static EEL_F NSEEL_CGEN_CALL x_fmem(void*o,INT_PTR np,EEL_F**p){R*r=(R*)o;long a=(long)(*p[1]+.0001),k=(long)(*p[2]+.0001);for(long i=0;i<k;i++){int vc=0;double*m=NSEEL_VM_getramptr(r->vm,(unsigned)(a+i),&vc);if(!m)return i;if(!r->rd)r->st.push_back((float)*m);else if(r->sp<r->st.size())*m=r->st[r->sp++];else return i;}return k;}
static eel_function_table tab;
extern "C" {
void* nf_new(const char**code,const char**names,const double*defs,const int*nums,int ns,int mem){
  static bool once=false; if(!once){once=true;NSEEL_init();EEL_fft_register();
    NSEEL_addfunc_retptr("slider",1,NSEEL_PProc_THIS,&x_slider);NSEEL_addfunc_retval("sliderchange",1,NSEEL_PProc_THIS,&x_chg);NSEEL_addfunc_retval("slider_automate",1,NSEEL_PProc_THIS,&x_chg);
    NSEEL_addfunc_retval("time_precise",1,NSEEL_PProc_THIS,&x_time);
    NSEEL_addfunc_varparm("midirecv",3,NSEEL_PProc_THIS,&x_recv);NSEEL_addfunc_varparm("midisend",3,NSEEL_PProc_THIS,&x_send);
    NSEEL_addfunc_retval("file_var",2,NSEEL_PProc_THIS,&x_fvar);NSEEL_addfunc_retval("file_avail",1,NSEEL_PProc_THIS,&x_avail);NSEEL_addfunc_varparm("file_mem",3,NSEEL_PProc_THIS,&x_fmem);}
  R*r=new R; r->vm=NSEEL_VM_alloc(); NSEEL_VM_SetCustomFuncThis(r->vm,r); NSEEL_VM_SetGRAM(r->vm,&r->gram); NSEEL_VM_setramsize(r->vm,mem);
  for(int i=0;i<ns;i++){r->sl[nums[i]]=NSEEL_VM_regvar(r->vm,names[i]);*r->sl[nums[i]]=defs[i];}
  r->spl0=NSEEL_VM_regvar(r->vm,"spl0");r->spl1=NSEEL_VM_regvar(r->vm,"spl1");r->sb=NSEEL_VM_regvar(r->vm,"samplesblock");
  for(int i=0;i<5;i++){ if(!code[i][0])continue; r->c[i]=NSEEL_code_compile_ex(r->vm,code[i],0,i==0?NSEEL_CODE_COMPILE_FLAG_COMMONFUNCS:0); if(!r->c[i]){fprintf(stderr,"section %d: %s\n",i,NSEEL_code_getcodeerror(r->vm));return nullptr;} }
  return r; }
double* nf_var(void*o,const char*n){return NSEEL_VM_regvar(((R*)o)->vm,n);}
double nf_rd(void*o,long a){int vc=0;double*m=NSEEL_VM_getramptr(((R*)o)->vm,(unsigned)a,&vc);return m?*m:0;}
void nf_wr(void*o,long a,const double*d,long n){for(long i=0;i<n;i++){int vc=0;double*m=NSEEL_VM_getramptr(((R*)o)->vm,(unsigned)(a+i),&vc);if(m)*m=d[i];}}
void nf_time(void*o,double t){((R*)o)->t=t;}
void nf_run(void*o,int s){R*r=(R*)o;if(r->c[s])NSEEL_code_execute(r->c[s]);}
void nf_midi(void*o,const double*d,int n){R*r=(R*)o;r->mi.clear();r->mp=0;for(int i=0;i<n;i++)r->mi.push_back({d[4*i],(int)d[4*i+1],(int)d[4*i+2],(int)d[4*i+3]});}
void nf_audio(void*o,double*l,double*q,int n){R*r=(R*)o;for(int i=0;i<n;i++){*r->spl0=l[i];*r->spl1=q[i];NSEEL_code_execute(r->c[3]);l[i]=*r->spl0;q[i]=*r->spl1;}}
long nf_save(void*o){R*r=(R*)o;r->st.clear();r->rd=false;NSEEL_code_execute(r->c[4]);return (long)r->st.size();}
float* nf_state(void*o){return ((R*)o)->st.data();}
void nf_load(void*o,const float*f,long n){R*r=(R*)o;r->st.assign(f,f+n);r->sp=0;r->rd=true;NSEEL_code_execute(r->c[4]);}
void nf_seed(void*,unsigned){}
void nf_dump(void*o,long a,double*d,long n){for(long i=0;i<n;i++){int vc=0;double*m=NSEEL_VM_getramptr_noalloc(((R*)o)->vm,(unsigned)(a+i),&vc);d[i]=m?*m:0;}}
long nf_oob(void*){return 0;}
}
