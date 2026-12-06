#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's checks for the audit of docs/design/svf.md (docs/audits/2026-12-06-svf-design.md).

Each section re-runs, with a program of the lead's own over model.py's helpers, what a reviewer
reported; the audit's record quotes its lines. Throwaway evidence, as model.py is.

    python3 docs/sketches/svf/audit_checks.py            # every section, some minutes
    python3 docs/sketches/svf/audit_checks.py design     # one of: design fixed cycles float tails
"""

import math
import random
import sys
from fractions import Fraction

import numpy as np

import model_as_audited as M


def design():

    def gain2(row, x):
        g,k,m0,m1,m2 = row; n2,n1,n0 = m0, m0*k+m1, m0+m2
        if math.isinf(x): return n2*n2
        return ((n0-n2*x*x)**2 + n1*n1*x*x)/((1-x*x)**2 + k*k*x*x)
    def deviation(rows, pts, nominal, everything=False, thr=0.5):
        G = [math.prod(gain2(r,x) for r in rows) for x in pts]
        top = max(G)
        best = 0.0; n=0
        for x,gg in zip(pts,G):
            if everything or gg >= thr*top:
                n+=1
                d = sum(M.section_delay_at(r,x) for r in rows)
                best = max(best, abs(d-nominal))
        return best, n
    P67 = [0.0]+[2.0**(j/8) for j in range(-32,33)]+[math.inf]
    DENSE = [0.0]+[10**(-4+8*i/200000) for i in range(200001)]+[math.inf]
    print("V1 deviation, 67 points against dense, same rule")
    for name, rows, ref in (("bandpass Q10 f1e-3", [M.section("bandpass",1e-3,10.0)], 1.0),
                            ("notch Q20 f0.01", [M.section("notch",0.01,20.0)], 0.0),
                            ("lowpass Q0.5 f0.01", [M.section("lowpass",0.01,0.5)], 0.0),
                            ("allpass Q2 f0.01", [M.section("allpass",0.01,2.0)], 0.0)):
        nominal = sum(M.section_delay_at(r,ref) for r in rows)
        ev = name.startswith("allpass")
        a,na = deviation(rows,P67,nominal,ev); b,nb = deviation(rows,DENSE,nominal,ev)
        print(f"  {name}: 67 points {a:.3f} ({na} in set), dense {b:.3f}")
    print("V2 the tie at x = 1")
    for n in (2,4):
        for resp in ("lowpass","highpass"):
            rows = M.cascade(resp,0.01,n)
            G=[math.prod(gain2(r,x) for r in rows) for x in P67]; g1=math.prod(gain2(r,1.0) for r in rows)
            nominal = sum(M.section_delay_at(r, 0.0 if resp=="lowpass" else math.inf) for r in rows)
            a,_ = deviation(rows,P67,nominal,thr=0.5*(1-1e-9)); b,_ = deviation(rows,P67,nominal,thr=0.5*(1+1e-9))
            print(f"  {resp} x{n}: G(1)/Gmax - 1/2 = {g1/max(G)-0.5:+.2e}; deviation with x=1 in {a:.2f}, out {b:.2f}")
    print("V3 the morph's nominal by the DC rule")
    for pos in (0.2,0.249,0.249999,0.25):
        g,k,m0,m1,m2 = M.section("morph",0.01,0.7071,morph=pos); n1,n0=m0*k+m1,m0+m2
        print(f"  position {pos}: n0 {n0:.3g}; DC form {(k-n1/n0)/(2*g) if n0 else float('nan'):.1f}")
    print("V4 float32 words: a1 + g a2 < 1 needed")
    f32=np.float32
    def words(f,q):
        g=f32(math.tan(math.pi*f)); k=f32(1.0/q); a1=f32(1)/(f32(1)+g*(g+k)); a2=g*a1
        return g,k,a1,a2
    for f,q in ((0.4999,1e4),(1e-5,1000.0),(0.01,100.0),(1e-4,100.0)):
        g,k,a1,a2 = words(f,q)
        G,K,A1,A2 = (Fraction(float(v)) for v in (g,k,a1,a2))
        a3=G*A2
        # C = [[2a1-1,-2a2],[2a2,1-2a3]]; det = radius^2 for complex poles
        det=(2*A1-1)*(1-2*a3)+4*A2*A2
        ideal=(1-float(G*K)+float(G*G))/(1+float(G*K)+float(G*G))
        print(f"  f {f} Q {q}: a1 == 1: {a1==1}; det(C) - 1 = {float(det-1):+.3e} (ideal {ideal-1:+.3e})")
    print("V12 decay of the float words against the ideal, f 1.0211e-4 Q 97.38")
    g,k,a1,a2 = words(1.0211e-4,97.38)
    G,K,A1,A2 = (float(v) for v in (g,k,a1,a2)); a3=G*A2
    det=(2*A1-1)*(1-2*a3)+4*A2*A2
    gi=math.tan(math.pi*1.0211e-4); ki=1/97.38
    print(f"  -ln(rho): words {-0.5*math.log(det):.6e}, ideal {-0.5*math.log((1-gi*ki+gi*gi)/(1+gi*ki+gi*gi)):.6e}")
    print("V9 high shelf +24 dB mixes")
    for q in (0.7071,0.5,1.0):
        print(f"  Q {q}: m = {tuple(round(v,3) for v in M.section('high_shelf',0.01,q,24.0)[2:])}")
    print("V10 fixed ramp step, g words at 48 kHz")
    w=lambda hz: round(math.tan(math.pi*hz/48000)*(1<<26))
    for a,b,R in ((20,30,48000),(20,40,48000),(100,200,480000)):
        print(f"  {a} -> {b} Hz over {R}: words {w(a)} -> {w(b)}, step {(w(b)-w(a))//R}")
    print("V11 float span:", math.log(3.4028234e38)-math.log(1.17549435e-38))



def fixed():
    F = M.Fixed(16)
    def settle(row, level, n=60000):
        y = F.run(row, np.full(n, level, dtype=object)); return int(y[-1]), {int(v) for v in y[-2000:]}
    print("V6 q15 steps through a low-pass at 1e-3")
    for q, level in ((0.7071,327),(0.7071,-7345),(1.0,32767),(0.7071,32767),(0.7071,1)):
        last, tailset = settle(M.section("lowpass",1e-3,q), level)
        print(f"  Q {q} step {level}: settles at {sorted(tailset)}")
    print("V7 q15 zero input after a burst")
    rng = np.random.default_rng(5)
    def after_burst(row, n=40000):
        x = np.concatenate([rng.integers(-20000,20000,3000), np.zeros(n,dtype=np.int64)]).astype(object)
        y = F.run(row, x); return sorted({int(v) for v in y[-4000:]})
    for name,row in (("lowpass 0.01 Q 64", M.section("lowpass",0.01,64.0)),
                     ("lowpass 1e-3 Q 0.5", M.section("lowpass",1e-3,0.5)),
                     ("low_shelf +24 dB 2e-3 Q .7071", M.section("low_shelf",2e-3,0.7071,24.0)),
                     ("low_shelf +24 dB 1e-3 Q .5412", M.section("low_shelf",1e-3,0.5412,24.0)),
                     ("lowpass 0.1 Q .7071", M.section("lowpass",0.1,0.7071))):
        outs=set()
        for _ in range(6): outs |= set(after_burst(row))
        print(f"  {name}: output values at rest over 6 bursts: {sorted(outs)}")
    print("V8 the sum of magnitudes to each state, per unit input (double)")
    def l1(g,k,n=400000):
        a1,a2 = M.derived(g,k); ic=[0.0,0.0]; s=[0.0,0.0]; v0=1.0
        for i in range(n):
            v3=v0-ic[1]; v1=a1*ic[0]+a2*v3; v2=ic[1]+g*v1; ic=[2*v1-ic[0],2*v2-ic[1]]; v0=0.0
            s[0]+=abs(ic[0]); s[1]+=abs(ic[1])
            if i>2000 and abs(ic[0])+abs(ic[1])<1e-13: break
        return max(s)
    for f,q in ((0.45,4.0),(0.40,2.0),(0.01,8.0),(0.01,100.0),(0.25,64.0),(0.49,3.13)):
        g=math.tan(math.pi*f); k=1/q
        print(f"  f {f} Q {q}: sum |h| {l1(g,k):.3f}; (1+g)max(1,1/k) {(1+g)*max(1,q):.3f}")



def cycles():
    F = M.Fixed(16)
    def rnd(v,s): return (v+(1<<(s-1)))>>s
    def wrap(v): return ((v+(1<<31)) & 0xffffffff) - (1<<31)
    def free_run(row, ic1, ic2, n, tail, do_wrap=False):
        gq,kq,m0,m1,m2 = F.quantise(row); a1=F.reciprocal(gq,kq); a2=rnd(gq*a1,26)
        outs=set(); states=set(); top=0
        for i in range(n):
            v3=-ic2
            if do_wrap: v3=wrap(v3)
            v1=rnd(a1*ic1+a2*v3,30); v2=ic2+rnd(gq*v1,26)
            ic1=2*v1-ic1; ic2=2*v2-ic2
            if do_wrap: v1=wrap(v1); v2=wrap(v2); ic1=wrap(ic1); ic2=wrap(ic2)
            if i>=n-tail:
                out=rnd(m1*v1+m2*v2,27+9); outs.add(max(-32768,min(32767,out))); states.add((ic1,ic2)); top=max(top,abs(ic1),abs(ic2))
        return outs, len(states), top
    random.seed(11)
    print("V7b q15 zero input from random states within one full scale (Q7.24: 2^24)")
    for name,row in (("lowpass 0.01 Q 64", M.section("lowpass",0.01,64.0)), ("lowpass 1e-3 Q 0.5", M.section("lowpass",1e-3,0.5))):
        bad=0; cyc=0; worst=0
        for _ in range(120):
            o,ns,_ = free_run(row, random.randint(-(1<<24),1<<24), random.randint(-(1<<24),1<<24), 30000, 3000)
            if o!={0}: bad+=1; worst=max(worst,max(abs(v) for v in o))
            if ns>1: cyc+=1
        print(f"  {name}: output not 0 at rest in {bad} of 120 (largest {worst} LSB); states cycling in {cyc}")
    print("V8b zero input from random states anywhere in the word, with the word's wrap, lowpass 0.01 Q 50")
    row=M.section("lowpass",0.01,50.0); locked=0
    for _ in range(400):
        o,ns,top = free_run(row, random.randint(-(1<<31),(1<<31)-1), random.randint(-(1<<31),(1<<31)-1), 60000, 500, True)
        if top > (100<<24): locked+=1
    print(f"  still above 100 full scales after 60,000 frames of zero input: {locked} of 400")



def float_checks():
    f32=np.float32
    def svf32(f,q,x):
        g=f32(math.tan(math.pi*f)); k=f32(1/q); a1=f32(1)/(f32(1)+g*(g+k)); a2=g*a1
        ic1=f32(0); ic2=f32(0); two=f32(2); y=np.empty(len(x),dtype=f32)
        for n,v0 in enumerate(x):
            v3=v0-ic2; v1=a1*ic1+a2*v3; v2=ic2+g*v1; ic1=two*v1-ic1; ic2=two*v2-ic2; y[n]=v2
        return y
    print("V14 a tone at f/4 on a DC of 0.5 through a float low-pass, Q 0.7071: tone's gain in dB")
    for f,db,n in ((1e-3,-60,60000),(1e-3,-80,60000),(1e-3,-100,60000),(1e-4,-60,400000),(1e-4,-80,400000)):
        amp=0.5*10**(db/20); t=np.arange(n); x=(0.5+amp*np.sin(2*math.pi*(f/4)*t)).astype(f32)
        y=svf32(f,0.7071,x).astype(np.float64); seg=slice(n//2,n); tt=t[seg]
        yy=y[seg]-np.mean(y[seg]); c=2*np.mean(yy*np.cos(2*math.pi*(f/4)*tt)); s=2*np.mean(yy*np.sin(2*math.pi*(f/4)*tt))
        got=math.hypot(c,s); print(f"  f {f} tone {db} dB under the DC: {20*math.log10(got/amp) if got>0 else -math.inf:+.3f} dB")
    print("V15 steady designs on the model's noise: largest node, largest state")
    rng=np.random.default_rng(1); x=rng.uniform(-1.0,1.0,20000)
    for name,row in (("lowpass 0.0005 Q 20",M.section("lowpass",0.0005,20.0)),("lowpass 0.49 Q 20",M.section("lowpass",0.49,20.0)),
                     ("bandpass 0.2 Q 50",M.section("bandpass",0.2,50.0)),("lowpass 0.02 Q 0.5",M.section("lowpass",0.02,0.5))):
        g,k=row[0],row[1]; a1,a2=M.derived(g,k); ic=[0.0,0.0]; node=0.0; st=0.0
        for v0 in x:
            v3=v0-ic[1]; v1=a1*ic[0]+a2*v3; v2=ic[1]+g*v1; ic=[2*v1-ic[0],2*v2-ic[1]]
            node=max(node,abs(v1),abs(v2)); st=max(st,abs(ic[0]),abs(ic[1]))
        print(f"  {name}: node {node:.2f}, state {st:.2f}")



def tails():
    f32=np.float32; MIN=float(np.finfo(f32).tiny)
    def z(v):                       # flush-to-zero: a result below the smallest normal is 0
        return f32(0) if abs(float(v)) < MIN else v
    print("V16 float kernel, zero input, every result flushed to zero below FLT_MIN, from states of 1e-30")
    for f,q,n in ((0.01,0.7071,20000),(0.001,0.7071,60000),(1e-4,0.7071,400000)):
        g=f32(math.tan(math.pi*f)); k=f32(1/q); a1=f32(1)/(f32(1)+g*(g+k)); a2=g*a1
        ic1=f32(1e-30); ic2=f32(1e-30); two=f32(2); top=0.0
        for i in range(n):
            v3=z(-ic2); v1=z(z(a1*ic1)+z(a2*v3)); v2=z(ic2+z(g*v1)); ic1=z(z(two*v1)-ic1); ic2=z(z(two*v2)-ic2)
            if i>=n-1000: top=max(top,abs(float(ic1)),abs(float(ic2)))
        print(f"  f {f}: largest state over the last 1000 of {n} frames: {top/MIN:.1f} FLT_MIN (residue bound is 256)")
    print("V17 -ln(rho) formed in float32 against double")
    for f,q in ((1e-4,100.0),(1e-4,1000.0),(1e-5,1000.0)):
        g=math.tan(math.pi*f); k=1/q
        d=-0.5*math.log((1-g*k+g*g)/(1+g*k+g*g))
        g3,k3=f32(g),f32(k); r=np.sqrt((f32(1)-g3*k3+g3*g3)/(f32(1)+g3*k3+g3*g3)); s=-float(np.log(r))
        print(f"  f {f} Q {q}: float {s:.4e}, double {d:.4e}, tail ratio {d/s if s else float('inf'):.4f}")
    print("V18 the recurrence at the deadbeat row g = 1, k = 2")
    try:
        print("  ", M.bound_tail([(1.0,2.0,0.0,0.0,1.0)], 176.06))
    except Exception as e:
        print("  ", type(e).__name__, e)
    print("   float32 tan(pi/4):", float(f32(math.tan(math.pi*0.25))), " 1/0.5:", float(f32(1/0.5)))



SECTIONS = {"design": design, "fixed": fixed, "cycles": cycles, "float": float_checks, "tails": tails}

if __name__ == "__main__":
    for name in (sys.argv[1:] or SECTIONS):
        SECTIONS[name]()
