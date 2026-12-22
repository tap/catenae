# Copyright 2026 Timothy Place
"""Finite oracle comparisons. Host-only algorithms, not firmware."""
import heapq, itertools, re, bisect, collections

def accepts(pattern, name):
    # Each bit is a position. Epsilon closure skips any run of stars.
    def closure(mask):
        for j,c in enumerate(pattern):
            if c=='*' and mask & (1<<j):
                mask |= 2<<j
        return mask
    mask=closure(1)
    for ch in name:
        new=0
        for j,c in enumerate(pattern):
            if mask & (1<<j):
                if c=='*': new |= 1<<j
                elif c in ('?',ch): new |= 2<<j
        mask=closure(new)
    return bool(mask & (1<<len(pattern)))

def words(chars):
    return [''.join(w) for n in range(1,5) for w in itertools.product(chars,repeat=n)]

def patterns():
    count=0
    names=words('ab')
    for p in words('ab?*'):
        ref=re.compile(p.replace('?', '.').replace('*','.*'))
        for n in names:
            assert bool(ref.fullmatch(n))==accepts(p,n)
            count+=1
    def expand(branches,budget):
        dest=[n for n in names if any(accepts(p,n) for p in branches)]
        return dest if len(dest)<=budget else None
    assert expand(['a*','a'],15)==expand(['a*'],15)
    assert expand(['a*','a'],14) is None
    print(count,"single-segment pattern comparisons passed")

def schedulers():
    totals=collections.Counter()
    for dates in itertools.product(range(4),repeat=6):
        fifo=collections.deque()
        calendar=[]
        heap=[]
        for i,t in enumerate(dates):
            fifo.append((t,i))
            bisect.insort(calendar,(t,i))
            heapq.heappush(heap,(t,i))
        ref=sorted((t,i) for i,t in enumerate(dates))
        assert calendar==ref==[heapq.heappop(heap) for _ in dates]
        late=0
        for frame in range(4):
            while fifo and fifo[0][0]<=frame:
                late+=int(fifo.popleft()[0]<frame)
        totals['late_items']+=late
        totals['late_traces']+=int(late>0)
        totals['traces']+=1
    print(dict(totals))
if __name__=="__main__":
    patterns()
    schedulers()
