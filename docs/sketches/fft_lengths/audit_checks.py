# The lead's checks for the audit of docs/design/fft_lengths.md that need no compiler: the gather's
# cycles in place (finding 3), the counts behind findings 2, 8, 11 and 14 and the 44.1 kHz lengths
# (finding 5). Usage: python3 audit_checks.py ROOT [cycles|counts]
#
# Copyright 2026 Timothy Place
import json
import pathlib
import sys

root = pathlib.Path(sys.argv[1])
section = sys.argv[2] if len(sys.argv) > 2 else ""


def in_set(n):
    if n < 8 or n % 8:
        return False
    while n % 2 == 0:
        n //= 2
    return n in (3, 5, 15)


def new_lengths(top):
    return [n for n in range(8, top + 1, 8) if in_set(n)]


def split(m):
    f = m
    while f % 2 == 0:
        f //= 2
    return f, m // f


def gather_cycles(f, l):
    """The gather a[k1 + f k2] = s[L k1 + k2] over M = f L positions as a permutation, its cycles of
    two or more: the value at p = L k1 + k2 goes to f p mod (M - 1), and M - 1 stays."""
    m = f * l
    seen = [False] * m
    cycles = []
    for p in range(m):
        if seen[p]:
            continue
        length, q = 0, p
        while not seen[q]:
            seen[q] = True
            q = (f * q) % (m - 1) if q != m - 1 else q
            length += 1
        if length > 1:
            cycles.append((p, length))
    return cycles


def in_place(f, l, leaders):
    """Cycle-following from the leaders with one temporary, against the gather into a second array."""
    m = f * l
    s = list(range(m))
    want = [0] * m
    for k1 in range(f):
        for k2 in range(l):
            want[k1 + f * k2] = s[l * k1 + k2]
    a = list(s)
    for p in leaders:
        carried, q = a[p], (f * p) % (m - 1)
        while True:
            a[q], carried = carried, a[q]
            if q == p:
                break
            q = (f * q) % (m - 1)
    return a == want


if section in ("", "cycles"):
    rows = []
    for n in new_lengths(1 << 20):
        f, l = split(n // 2)
        c = gather_cycles(f, l)
        rows.append((n, f, len(c), max(x[1] for x in c)))
    const = [r for r in rows if r[0] <= 65536]
    print(f"cycles: the gather in place, every new length to 2^20 ({len(rows)}): most leaders "
          f"{max(r[2] for r in rows)} (N = {max(rows, key=lambda r: r[2])[0]}); to 65536 ({len(const)}): most "
          f"{max(r[2] for r in const)}, {sum(r[2] for r in const)} in all")
    for n in (120, 240, 480, 960, 1920, 3840, 7680):
        r = next(x for x in rows if x[0] == n)
        f, l = split(n // 2)
        ok = in_place(f, l, [p for p, _ in gather_cycles(f, l)])
        print(f"cycles: N = {n:5d}, f = {f:2d}: {r[2]:3d} leaders, the longest cycle {r[3]:4d}; "
              f"in place equals the gather: {ok}")
    every = all(in_place(f, l, [p for p, _ in gather_cycles(f, l)]) for f in (3, 5, 15) for l in
                (4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048))
    print(f"cycles: in place equals the gather at every f in 3, 5, 15 and L from 4 to 2048: {every}")

if section in ("", "counts"):
    # 44.1 kHz: whole and half milliseconds that are whole numbers of frames.
    lens = sorted({441 * h // 20 for h in range(1, 2001) if (441 * h) % 20 == 0})
    print(f"counts: 44.1 kHz, every whole or half millisecond to 100 ms that is a whole number of frames is a "
          f"multiple of 441: {all(n % 441 == 0 for n in lens)}; the first: {lens[:4]}; in the set: "
          f"{[n for n in lens if in_set(n)]}; the first a multiple of 8: {next(n for n in lens if n % 8 == 0)}")
    # vDSP's real DFT: f 2^n with n at least 4 (Apple's documentation of vDSP_DFT_zrop_CreateSetup).
    new = new_lengths(1 << 20)
    vdsp = [n for n in new if n % 16 == 0]
    print(f"counts: of {len(new)} new lengths to 2^20, a multiple of 16 (vDSP's real DFT): {len(vdsp)}; not: "
          f"{[n for n in new if n % 16]}")
    # square-root Hann reads its angles on the 2N grid (src/window.cpp).
    print(f"counts: new lengths whose 2N is past 2^20: {[n for n in new if 2 * n > (1 << 20)]}")
    # The windows' constants, five named shapes, N/2 + 1 values each.
    w_new = [n for n in new if 16 <= n <= 8192]
    p2 = [1 << k for k in range(4, 14)]
    b = lambda ns, bytes_: sum((n // 2 + 1) * bytes_ * 5 for n in ns)
    print(f"counts: window constants, five shapes: today float and double {b(p2, 12):,} bytes, all four "
          f"formats {b(p2, 18):,}; the {len(w_new)} new lengths in float and double {b(w_new, 12):,}; "
          f"15 x 2^j alone {b([n for n in w_new if split(n)[0] == 15], 12):,}")
    # The fft probe's ceilings (bench/ceilings.json): what make() and the core may grow by.
    c = json.loads((root / "bench" / "ceilings.json").read_text())
    for key in sorted(c):
        fft = c[key].get("fft", {})
        parts = [f"{k} {v['recorded']} / {v['ceiling']} ({v['ceiling'] - v['recorded']})" for k, v in
                 sorted(fft.items()) if k in ("code.make", "core.text")]
        print(f"counts: ceilings, fft probe, {key}: " + "; ".join(parts))
