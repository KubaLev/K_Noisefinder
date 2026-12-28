#include "nf_engine.h"
struct E:NfEngine{std::vector<float> st;};
extern "C" {
void* nf_new(const char**,const char**,const double*,const int*,int,int){return new E;}
double* nf_var(void*o,const char*n){return !strcmp(n,"spl0")?&((E*)o)->spl0:((E*)o)->find(n);}
double nf_rd(void*o,long a){return ((E*)o)->M[a];}
void nf_wr(void*o,long a,const double*d,long n){memcpy(((E*)o)->M+a,d,8*n);}
void nf_time(void*o,double t){((E*)o)->hostTime=t;}
void nf_run(void*o,int s){E*e=(E*)o;s==0?e->init():s==1?e->slider():s==2?e->block():s==3?e->sample():e->serialize();}
void nf_midi(void*o,const double*d,int n){E*e=(E*)o;e->midiIn.clear();e->midiPos=0;for(int i=0;i<n;i++)e->midiIn.push_back({d[4*i],(int)d[4*i+1],(int)d[4*i+2],(int)d[4*i+3]});}
void nf_audio(void*o,double*l,double*q,int n){E*e=(E*)o;for(int i=0;i<n;i++){e->spl0=l[i];e->spl1=q[i];e->sample();l[i]=e->spl0;q[i]=e->spl1;}}
long nf_save(void*o){E*e=(E*)o;e->st.clear();e->state=&e->st;e->stateReading=false;e->serialize();return (long)e->st.size();}
float* nf_state(void*o){return ((E*)o)->st.data();}
void nf_load(void*o,const float*f,long n){E*e=(E*)o;e->st.assign(f,f+n);e->state=&e->st;e->statePos=0;e->stateReading=true;e->serialize();}
void nf_seed(void*o,unsigned s){((E*)o)->seed(s);}
void nf_like(void*o,void*q){E*a=(E*)o;E*b=(E*)q;memcpy(a->mt,b->mt,sizeof a->mt);a->mti=b->mti;}   // the random numbers go on where another copy left them, as in REAPER, where all copies share them
void nf_dump(void*o,long a,double*d,long n){memcpy(d,((E*)o)->M+a,8*n);}
#ifdef NF_COV
extern int __llvm_profile_write_file(void);
void nf_cov(){__llvm_profile_write_file();}
#endif
long nf_oob(void*o){return ((E*)o)->outOfRange;}
}
