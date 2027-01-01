// Copyright 2026 Timothy Place
//
// accuracy.cpp: the reading in float and in double against the same held words in __float128 (the first
// review's x1.cpp over the revised reader): all nine cookbook responses and the state-variable filter's first
// nine, Q 1/16 to 90, corners from each format's lowest to 0.49989, 401 frequencies a design. Prints the
// worst gain error in dB and the worst |dH| / |H| where the gain is above -20 dB, the worst gain error from
// -20 to -60 dB, and the worst delay error over 1 + |delay| above -20 dB; then each response's delay at DC
// and at Nyquist. The reference's state-variable numerator has no middle term where the row has none.
#include <cstdio>
#include <cmath>
#include <quadmath.h>
#include <vector>
#include <string>
#include "catenae/response.h"
using namespace catenae;
typedef __float128 Q;
struct cq { Q re, im; };
cq mul(cq a, cq b){return {a.re*b.re-a.im*b.im,a.re*b.im+a.im*b.re};}
cq dv(cq a, cq b){Q m=b.re*b.re+b.im*b.im;return {(a.re*b.re+a.im*b.im)/m,(a.im*b.re-a.re*b.im)/m};}
template<class R> Q tq(R f){return f==R(0.5)?1e30Q:tanq(M_PIq*(Q)f);}
struct sec { Q n[3], d[3]; };
cq ev(const Q*c, Q x){return {c[0]-c[2]*x*x, c[1]*x};}
Q dly(const Q*c,Q x){cq h=ev(c,x);Q m=h.re*h.re+h.im*h.im;return m==0?0:c[1]*(c[0]+c[2]*x*x)*(1+x*x)/(2*m);}
template<class W> sec bq(const detail::biquad_row<W>&r){Q b0=r[0],b1=r[1],b2=r[2],a1=r[3],a2=r[4];return {{b0+b1+b2,2*(b0-b2),b0-b1+b2},{1+a1+a2,2*(1-a2),1-a1+a2}};}
template<class W> sec sv(const detail::svf_row<W>&r,const detail::svf_pair<W>&a){Q g=r[0],m0=r[2],m1=r[3],m2=r[4],a1=a[0],a2=a[1],h=1-a1-g*a2;Q n1=(r[2]*r[1]==-r[3])?0:m0*h+m1*a2;return {{(m0+m2)*g*a2,n1,m0*a1},{g*a2,h,a1}};}
struct W { double e=0; std::string s; void add(double v,const char*f,double a,double b,double c,double d){ if(!(v<=e)){e=v;char t[200];snprintf(t,200,f,a,b,c,d);s=t;} } };
static W g_stop;
template<class R,class D> void meas(const D&d,const sec&s,W&w,W&wd,W&wall,int resp,double fc,double q){
  for(int i=0;i<=400;i++){ R f=i==0?R(0):i==400?R(0.5):R(1e-4*std::pow(5000.0,i/400.0)); if(i%3==1) f=R(fc*(1+(i-200)*1e-4)); if(f>R(.5)||f<0)continue;
    Q x=tq(f); cq h=dv(ev(s.n,x),ev(s.d,x)); auto y=response_at(d,f); double m=sqrt((double)(h.re*h.re+h.im*h.im)); double m2=std::hypot((double)y.re,(double)y.im);
    if(m>1e-3&&m<=0.1) g_stop.add(fabs(20*log10(m2/m)),"resp %g fc %g Q %g f %g",resp,fc,q,f);
    if(m>0.1){ double db=fabs(20*log10(m2/m)); w.add(db,"resp %g fc %g Q %g f %g",resp,fc,q,f);
      double e=std::hypot((double)(y.re-h.re),(double)(y.im-h.im))/m; wall.add(e,"resp %g fc %g Q %g f %g",resp,fc,q,f);
      Q t=dly(s.d,x)-dly(s.n,x); double td=group_delay_at(d,f); wd.add(fabs(td-(double)t)/(1+fabs((double)t)),"resp %g fc %g Q %g f %g",resp,fc,q,f);} } }
template<class S,class R> void run(const char*n,double q0,double q1,double fmin){
  W b,bd,ba,s,sd,sa; int nb=0,ns=0; g_stop=W();
  const char* names=0;(void)names;
  for(double fc:{fmin,3e-4,1e-3,3e-3,1e-2,3e-2,0.1,0.25,0.4,0.49,0.499,0.4999-0.00001}) for(double q=q0;q<=q1*1.001;q*=std::sqrt(2.0)) for(int r=0;r<9;r++) for(double g:{-24.,24.}){
     if(r<6&&g>0) continue;
     auto bs=biquad_spec{}.with_response(static_cast<biquad_response>(r)).with_frequency(fc).with_q(q).with_gain_db(g);
     if(auto d=biquad_design<S,1>::from_spec(bs)){ nb++; meas<R>(*d,bq(d->table()[0]),b,bd,ba,r,fc,q);}
     using real=typename svf_spec<S>::real;
     auto ss=svf_spec<S>{}.with_response(static_cast<svf_response>(r)).with_frequency(real(fc)).with_q(real(q)).with_gain_db(real(g));
     if(auto d=svf_design<S,1>::from_spec(ss)){ ns++; meas<R>(*d,sv(d->rows()[0],d->derived()[0]),s,sd,sa,r,fc,q);}
  }
  printf("%s Q %g..%g: -20 to -60 dB, both kinds: %.2e dB (%s)\n",n,q0,q1,g_stop.e,g_stop.s.c_str());
  printf("%s Q %g..%g: %d biquads %.2e dB (%s)\n    |dH|/|H| %.2e (%s)\n    delay %.2e (%s)\n  %d svfs %.2e dB (%s)\n    |dH|/|H| %.2e (%s)\n    delay %.2e (%s)\n",n,q0,q1,nb,b.e,b.s.c_str(),ba.e,ba.s.c_str(),bd.e,bd.s.c_str(),ns,s.e,s.s.c_str(),sa.e,sa.s.c_str(),sd.e,sd.s.c_str());
}
int main(){ run<float,float>("float",0.5,10,1.01e-4); run<float,float>("float",0.0625,0.5,1.01e-4); run<float,float>("float",10,90,1.01e-4);
 run<double,double>("double",0.0625,90,1.01e-5);
 // DC and Nyquist delays of each response
 for(int r=0;r<9;r++) for(double fc:{4e-4,0.02,0.2}){ auto b=biquad_design<float,1>::from_spec(biquad_spec{}.with_response((biquad_response)r).with_frequency(fc).with_gain_db(6)); auto s=svf_design<float,1>::from_spec(svf_spec<float>{}.with_response((svf_response)r).with_frequency((float)fc).with_gain_db(6));
  auto sd=svf_design<double,1>::from_spec(svf_spec<double>{}.with_response((svf_response)r).with_frequency(fc).with_gain_db(6));
  printf("r %d fc %g: ",r,fc); if(b) printf("biquad delay DC %.6g Ny %.6g |",group_delay_at(*b,0.0f),group_delay_at(*b,0.5f)); if(s) printf(" svf DC %.6g Ny %.6g; f=1e-6 %.6g f=1e-5 %.6g f=0.49999 %.6g",group_delay_at(*s,0.0f),group_delay_at(*s,0.5f),group_delay_at(*s,1e-6f),group_delay_at(*s,1e-5f),group_delay_at(*s,0.49999f)); printf(" | svf double DC %.6g Ny %.6g\n",group_delay_at(*sd,0.0),group_delay_at(*sd,0.5)); }
}
