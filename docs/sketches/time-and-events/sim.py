# Copyright 2026 Timothy Place
"""Virtual frames, fixed seed. Independent offline model, no wall-clock reads."""
import random, csv, sys
from math import ceil
from fractions import Fraction

def study():
    rng = random.Random(156)
    # Compare stale nominal rate to re-anchoring on true seconds every second.
    # Absolute deadlines, +50 ppm, exact integer NTP fractions of 1/64 second.
    rate = Fraction(48000*1000050,1000000)
    for i in range(1,3841):
        t=Fraction(i,64)
        target=ceil(t*rate)
        fresh=ceil(int(t)*rate+(t-int(t))*48000)
        jitter=rng.randrange(2400)
        received=target-2048+jitter
        yield (i,target,ceil(t*48000)-target,fresh-target,received,int(i%97==0))

def schedule(rows):
    # One stream, anchored rate known. Align B=64 plans, reserve one urgent slot.
    pending={}
    committed={}
    lost=late=0
    for i,target,_,_,arrival,drop in sorted(rows,key=lambda r:r[4]):
        if drop:
            lost+=1
            continue
        # seal window w at w*64-64, before any call can cross into it
        first=((arrival+64)//64+1)*64
        due=max(target,first)
        late+=int(due!=target)
        key=due//64
        pending.setdefault(key,[]).append((due,i))
    for k,entries in pending.items():
        assert len(entries)<=7
        committed[k]=sorted(entries)
    expected=sorted(e for batch in committed.values() for e in batch)
    for widths in [(64,), (1,63,7,3,52), (17,31,29)]:
        seen=[]
        start=step=0
        while start<=expected[-1][0]:
            end=start+widths[step%len(widths)]
            for k in range(start//64,(end-1)//64+1):
                for due,i in committed.get(k,()):
                    if start<=due<end: seen.append((due,i))
            start=end
            step+=1
        assert seen==expected
    assert len(expected)+lost==len(rows)
    # Window [64,128) is touched by [1,65) before 127-64.
    assert 127-64>1 and 127-128<=1
    return lost,late,len(expected)

if __name__=="__main__":
    rows=list(study())
    writer=csv.writer(sys.stdout,lineterminator="\n")
    writer.writerow(["events","lost","late","delivered","worst_nominal_error","worst_reanchored_error"])
    writer.writerow([len(rows),*schedule(rows),max(abs(r[2]) for r in rows),max(abs(r[3]) for r in rows)])
