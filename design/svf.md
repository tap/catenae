<!-- Copyright 2026 Timothy Place -->

# The state-variable filter: its design

This is the detailed design of `svf<S, Ch, Sections>` and of its designer, `svf_design<S,
Sections>`: every formula, every type and what the maintainer chose of it (section 15). `PLAN.md`
says what is decided (D58); where the two disagree, `PLAN.md` is right and this notebook is wrong.
It was written as `docs/design/svf.md`, the document milestone CS was built from, and became this
notebook in CA's third pull request, its sections numbered as they were.

**Revised 2026-12-06, after its audit** (`docs/audits/2026-12-06-svf-design.md`, 53 findings, 18
of them major) and the maintainer's agreement the same day to the ten choices that record left
him (A to J, section 15). The filter's shape and its formulas held and are as they were. What
changed is what was stated of the ideal row and is now stated of the words a stage holds: the
bounds on Q and the check of the words' damping (2.2, 5.2), the tails and the residue (7), the
latency deviation's definition (6), what a moving design does to the states (8.4), and fixed
point, which became one 64-bit kernel in three formats, saturating, with its acceptance counted
(10), and then q15 on 32-bit states (10.10, 10.11).
`docs/audits/2026-12-06-svf-design-response.md` says what was done for each finding.

**Where its numbers come from.** A number here is printed by a cell, never typed into the prose,
and a claim the prose makes of one is pinned by a cell tagged `assert`, with its tolerance, which
cites the units it checks (section 13). Each cell runs one of three things:

- **the C++**, through the design bridge (`design/catenae_design_py.py` over
  `design/bridge/svf.cpp`): `make()` in every format, the stage run over a signal with its design
  changed at given frames, and the kernel's own pieces. A figure of `float` or of fixed point is
  always the C++'s, whose bits are the battery's;
- **the model**, a second implementation of this design in `double` (numpy's `float64` and
  Python's own floats and integers), labelled as such where it is defined. It was
  `docs/sketches/svf/model.py`; its `double` code is in the cells below, and where it emulated
  `float` with numpy's `float32` the C++ stands in its place. Its prototype of the fixed-point
  kernel is kept as one (10.3);
- **a record**, a cell holding what was measured once and cannot be measured again here: the
  ratchet's counts on cores the notebook does not run on, a removed sketch's tables. Each names
  its run or its commit.

The long sweeps (`tails`, `stall`, `latency` and `fixed`) are the data path: `python3
scripts/notebooks.py execute design/svf --full` runs them and writes `design/data/svf/`, which an
ordinary execution reads, and `check design/svf --full` runs them and compares what they write with
those files. Each data file records numpy's version and the CPU features its loops dispatched to on
the host that wrote it, since the model's `double` results move with them: the record below was
measured by running the sweeps again with numpy's dispatched loops turned off, as
`NPY_DISABLE_CPU_FEATURES="X86_V4 AVX512_ICL AVX512_SPR"` (no AVX-512) and then
`NPY_DISABLE_CPU_FEATURES="X86_V3 X86_V4 AVX512_ICL AVX512_SPR"` (the baseline alone) before
`python3 scripts/notebooks.py check design/svf --full`. `check --full` compares results exactly, so
it holds only on a host whose loops are the writer's. The default path's printed figures and
figures' data are held to what the record's hosts agree on: none moves.

```{code-cell} ipython3
# A record: the four sweeps run again on the host that wrote design/data/svf/ (numpy 2.5.5, its
# baseline X86_V2, its loops dispatched to X86_V3, X86_V4, AVX512_ICL and AVX512_SPR) with numpy's
# dispatch turned off, at commit ce7c3d2: each sweep's count of numbers that moved, and the largest
# relative move. With dispatch on they write the same files again.
DISPATCH_RECORD = {
    "without AVX-512": {"tails": (0, 0.0), "stall": (0, 0.0), "latency": (1, 5.23e-12), "fixed": (0, 0.0)},
    "the baseline alone": {"tails": (0, 0.0), "stall": (0, 0.0), "latency": (1, 5.23e-12), "fixed": (8, 4.72e-05)},
}
for host, sweeps in DISPATCH_RECORD.items():
    moved = ", ".join(f"{name} {count} ({largest:.1e})" if count else f"{name} none"
                      for name, (count, largest) in sweeps.items())
    print(f"{host}: numbers moved, and the largest relative move: {moved}")
```

Contents: 1 scope and sources; 2 the filter; 3 the responses; 4 the public surface; 5 the
designer; 6 latency; 7 tails; 8 the ramp; 9 floating point; 10 fixed point; 11 where it sits; 12
the battery; 13 the units; 14 the four pull requests, file by file; 15 what was decided and what
is open; 16 what would stop the work; 17 a cutoff at signal rate.

```{code-cell} ipython3
import json
import math
import pathlib
from fractions import Fraction

import matplotlib.pyplot as plt
import numpy as np

import catenae_design_py as design
import figures

figures.install("svf")
lib = design.load()
FIXED = ("q15", "q31", "q4_27")


def made(fmt, response, f, sections=1, q=0.70710678118654752, resonance=0.0, gain_db=0.0, position=0.0,
         ramp_frames=0):
    """The C++ design, `svf_design<S, sections>::make()` in `fmt`, or the name of the status it refused
    with. Beside what make() holds, its `words`: each section's (g, k, m0, m1, m2, a1, a2) as numbers,
    a fixed format's Q5.26 and Q1.30 words scaled to them, exactly."""
    m = lib.svf_make(fmt, sections, design.svf_spec(response, f, q, resonance, position, gain_db, ramp_frames))
    if isinstance(m, str):
        return m
    row, pair = (2.0 ** 26, 2.0 ** 30) if fmt in FIXED else (1.0, 1.0)
    m["words"] = [tuple(float(v) / row for v in m["rows"][s]) + tuple(float(v) / pair for v in m["derived"][s])
                  for s in range(sections)]
    return m


def spec(response, f, q=0.70710678118654752, resonance=0.0, gain_db=0.0, position=0.0, ramp_frames=0):
    return design.svf_spec(response, f, q, resonance, position, gain_db, ramp_frames)


def db(v):
    return 20.0 * math.log10(v)


print(f"the bridge: {lib.path.name}; numpy {np.__version__}")
```

## 1. Scope and sources

**In.** A recursive filter of 1, 2 or 4 second-order sections whose design may be replaced while
it runs, the stage moving to the new design over a ramp; ten responses; `float`, `double`, q15,
q31 and Q4.27; its designer; its harness rows, example, C ABI section, notebook and guide chapter.

A cutoff that follows a signal, pull request 4, which waited on the control input of D61 and
is section 17.

**Out.** Nonlinear or self-oscillating variants,
a one-pole section, odd orders. Oversampling (the caller's, with `oversample`). A ramp whose law is
anything but linear in the design's own numbers. A Q above 100 or below 1/16.

**Sources.** The filter is Simper's: A. Simper, "Solving the continuous SVF equations using
trapezoidal integration and equivalent currents" (Cytomic, 2013), whose kernel, mixes and names
sections 2 and 3 use; and V. Zavalishin, "The Art of VA Filter Design" (rev. 2.1.2, 2020),
chapters 3 and 4, for the trapezoidal integrator, its transfer function and its behaviour when its
coefficients move. The eight responses that are also the cookbook's are checked against R.
Bristow-Johnson, "Cookbook formulae for audio EQ biquad filter coefficients", which
`biquad_design.h` already cites. The Butterworth Qs are Oppenheim and Schafer's (7.2), as
`butterworth_design`'s are. The product whose rounding error is recovered exactly (section 7.1) is
Dekker's: T. J. Dekker, "A floating-point technique for extending the available precision"
(Numerische Mathematik 18, 1971). Nothing else is used.

**From TapTools at `a2b2260`.** Two choices are carried as ideas, not as code, and `NOTICE.md`
records them: how a resonance is spread over two or four sections (section 3.2), and the morph
(section 3.3). The trial's `svf.h` is not ported: its kernel calls `tan` and `pow` on the audio
path, ramps in hertz and decibels, and has no latency or tail. Its findings (T4, T8, T11 and T14
of `trial/README.md`) are what this design answers.


## 2. The filter

### 2.1 One section

A section has five numbers, its *row*: `g`, `k`, and three *mixes* `m0`, `m1`, `m2`; two numbers
derived from them, `a1 = 1 / (1 + g (g + k))` and `a2 = g a1`; and two states a channel, `ic1` and
`ic2`. A frame, input `v0`, output `y`:

```
v3  = v0 - ic2
v1  = a1 ic1 + a2 v3          # the band-pass node
v2  = ic2 + g v1              # the low-pass node
ic1 = 2 v1 - ic1
ic2 = 2 v2 - ic2
y   = m0 v0 + m1 v1 + m2 v2
```

This is the second of Simper's two listings. His first has `v2 = ic2 + a2 ic1 + a3 v3`, with `a3 = g
a2`; the second, `ic2 + g v1` once `v1` is known, is one multiplication fewer and leaves `a1` and
`a2` the only derived numbers. He notes of it that `g` is not bounded as `a2` and `a3` are, which is
what section 10's words and limits answer in fixed point; in `float` the audit found the two forms'
errors within a few dB of each other up to 0.4999 of the rate. Six multiplications, two doublings
and seven additions a frame a section.

`g = tan(pi f)` for a corner at `f` cycles per sample, and `k = 1 / Q`. With `s` the prototype's
frequency variable, `s = (1/g) (z - 1) / (z + 1)`, the nodes are

```
v1 / v0 = s / (s^2 + k s + 1)        v2 / v0 = 1 / (s^2 + k s + 1)
```

so the section is

```
H(s) = (n2 s^2 + n1 s + n0) / (s^2 + k s + 1),   n2 = m0,  n1 = m0 k + m1,  n0 = m0 + m2
```

and as a biquad, with `a0 = 1 + k g + g^2`:

```
b0 = (n2 + n1 g + n0 g^2) / a0     a1' = 2 (g^2 - 1) / a0
b1 = (-2 n2 + 2 n0 g^2) / a0       a2' = (1 - k g + g^2) / a0
b2 = (n2 - n1 g + n0 g^2) / a0
```

The model below is these formulas and those of section 3 in `double`. It designs a section's row as
the designer does and holds what a `double` stage would; with it, the biquad above and the
cookbook's own coefficients, which the battery compares the stage with.

```{code-cell} ipython3
# The model, in double: not the library's. Sections 2 and 3's formulas over Python's floats.
K_MIN, K_MAX = 1.0 / 100.0, 16.0                 # the bounds on k = 1 / Q in every format
RESPONSES = ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak", "bell", "low_shelf", "high_shelf")
BUTTERWORTH_Q = {
    1: (0.70710678118654752,),
    2: (0.54119610014619698, 1.30656296487637653),
    4: (0.50979557910415917, 0.60134488693504529, 0.89997622313641570, 2.56291544774150618),
}


def g_of(f):
    """g = tan(pi f), by its reciprocal above a quarter of the rate."""
    return math.tan(math.pi * f) if f <= 0.25 else 1.0 / math.tan(math.pi * (0.5 - f))


def row_of(response, g, k, a, position):
    """A section's row (g, k, m0, m1, m2) from its g, its k and the gain's A, by section 3."""
    mixes = {"lowpass": (0.0, 0.0, 1.0), "highpass": (1.0, -k, -1.0), "bandpass": (0.0, 1.0, 0.0),
             "notch": (1.0, -k, 0.0), "peak": (1.0, -k, -2.0), "allpass": (1.0, -2.0 * k, 0.0)}
    if response in mixes:
        return (g, k) + mixes[response]
    if response == "bell":
        k = k / a
        return (g, k, 1.0, k * (a * a - 1.0), 0.0)
    if response == "low_shelf":
        return (g / math.sqrt(a), k, 1.0, k * (a - 1.0), a * a - 1.0)
    if response == "high_shelf":
        return (g * math.sqrt(a), k, a * a, k * (1.0 - a) * a, 1.0 - a * a)
    stop = ((0.0, 0.0, 1.0), (0.0, 1.0, 0.0), (1.0, -k, -1.0), (1.0, -k, 0.0), (0.0, 0.0, 1.0))
    p = min(max(position, 0.0), 1.0) * 4.0       # the morph
    i = min(int(p), 3)
    t = p - i
    return (g, k) + tuple(stop[i][j] + t * (stop[i + 1][j] - stop[i][j]) for j in range(3))


def ideal_rows(response, f, sections=1, q=0.70710678118654752, resonance=0.0, gain_db=0.0, position=0.0):
    """The sections' rows: one section at its Q, or the Butterworth spread with a resonance (3.2)."""
    g = g_of(f)
    a = math.exp(gain_db * math.log(10.0) / 40.0)
    if sections == 1:
        return [row_of(response, g, 1.0 / q, a, position)]
    rows = []
    for i, bq in enumerate(BUTTERWORTH_Q[sections]):
        k = 1.0 / bq
        if i == sections - 1:
            k = max(k * (1.0 - resonance), K_MIN)
        rows.append(row_of(response, g, k, a, position))
    return rows


def stored(rows):
    """What a double stage holds: each row with a1 and a2 beside it."""
    out = []
    for g, k, m0, m1, m2 in (r[:5] for r in rows):
        a1 = 1.0 / (1.0 + g * (g + k))
        out.append((g, k, m0, m1, m2, a1, g * a1))
    return out


def biquad_of(row):
    """A section as b0, b1, b2, a1, a2 (2.1)."""
    g, k, m0, m1, m2 = (float(v) for v in row[:5])
    n2, n1, n0 = m0, m0 * k + m1, m0 + m2
    a0 = 1.0 + k * g + g * g
    return ((n2 + n1 * g + n0 * g * g) / a0, (-2.0 * n2 + 2.0 * n0 * g * g) / a0, (n2 - n1 * g + n0 * g * g) / a0,
            2.0 * (g * g - 1.0) / a0, (1.0 - k * g + g * g) / a0)


def response_of(rows, f):
    """The cascade's frequency response at f cycles per sample, by its biquads."""
    z = np.exp(-2j * np.pi * np.asarray(f, dtype=np.float64))
    h = np.ones_like(z)
    for row in rows:
        b0, b1, b2, a1, a2 = biquad_of(row)
        h = h * (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z)
    return h


def cookbook(response, f, q, gain_db):
    """Bristow-Johnson's section, normalised."""
    w = 2.0 * math.pi * f
    c, s = math.cos(w), math.sin(w)
    al = s / (2.0 * q)
    a = 10.0 ** (gain_db / 40.0)
    r = 2.0 * math.sqrt(a) * al
    table = {
        "lowpass": ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al),
        "highpass": ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al),
        "bandpass": (s / 2, 0.0, -s / 2, 1 + al, -2 * c, 1 - al),
        "notch": (1.0, -2 * c, 1.0, 1 + al, -2 * c, 1 - al),
        "allpass": (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al),
        "bell": (1 + al * a, -2 * c, 1 - al * a, 1 + al / a, -2 * c, 1 - al / a),
        "low_shelf": (a * ((a + 1) - (a - 1) * c + r), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - r),
                      (a + 1) + (a - 1) * c + r, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - r),
        "high_shelf": (a * ((a + 1) + (a - 1) * c + r), -2 * a * ((a - 1) + (a + 1) * c),
                       a * ((a + 1) + (a - 1) * c - r), (a + 1) - (a - 1) * c + r, 2 * ((a - 1) - (a + 1) * c),
                       (a + 1) - (a - 1) * c - r),
    }
    b0, b1, b2, a0, a1, a2 = table[response]
    return (b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0)


def peak_db(rows, points=1 << 17):
    """The cascade's largest gain over the band, in dB, on a grid of `points`."""
    f = (np.arange(points) + 0.5) / (2.0 * points)
    return db(float(np.max(np.abs(response_of(rows, f)))))
```

The stage's kernel computes this transfer function. Below, the `double` stage's impulse response,
from the C++, against the transfer function of the row its own `make()` made, over designs of every
response from a hundredth of the rate to near half of it:

```{code-cell} ipython3
n = 1 << 15
impulse = np.zeros(n)
impulse[0] = 1.0
kernel_cases, kernel_worst = 0, 0.0
for response in RESPONSES + ("morph",):
    for f in (0.01, 0.1, 0.25, 0.4, 0.49):
        for q in (0.5, 0.7071, 2.0):
            for gain in ((-12.0, 6.0, 24.0) if response in ("bell", "low_shelf", "high_shelf") else (0.0,)):
                m = made("double", response, f, 1, q, gain_db=gain, position=0.3)
                h = np.fft.rfft(lib.svf_run("double", 1, [(0, spec(response, f, q, gain_db=gain, position=0.3))],
                                            impulse))
                err = float(np.max(np.abs(h - response_of(m["words"], np.arange(len(h)) / n))))
                kernel_worst, kernel_cases = max(kernel_worst, err), kernel_cases + 1
# Its one digit: numpy's FFT and complex arithmetic move the second with the CPU features they dispatch to.
print(f"the double stage's impulse response against its row's transfer function, {kernel_cases} designs: "
      f"largest difference {kernel_worst:.0e}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U01)
design.bounded("the kernel against its transfer function, largest difference", kernel_worst, 1e-10, "{:.0e}")
```

### 2.2 What the form gives, and what it does not

Four properties decide the design. Each is stated twice: of the row, where it is algebra, and of
the words a stage holds, where it is what the stage does.

1. **The row is stable for every `g > 0`, `k > 0`; the words a stage holds are stable within
   bounds that `make()` checks.** The row's poles are the bilinear images of the roots of
   `s^2 + k s + 1`, in the left half-plane for any `k > 0`. A stage does not run the row: it runs
   `g` with an `a1` and an `a2` that were each rounded, and the determinant of the transition
   those three give is `1 - 2 (1 - a1 - g a2)` (section 7.1), which rounding can put above 1. In
   `float` at 1e-5 of the rate and Q 1000 it does: `a1` rounds to 1 and the filter grows. So the
   design is bounded and checked, not assumed (choice C): `k` is from 1/100 to 16 in every
   format, and `make()` and `from_table()` refuse a design whose words' damping,
   `2 (1 - a1 - g a2)`, is not within an eighth of the row's, `2 k a2` (5.2). The cell below
   makes `float` designs across the frequency bounds at five Qs from the bounds' ends and holds
   each one's words to the row: within the bounds `make()` refuses none, and the words' damping,
   in exact arithmetic, is the row's within the fraction it prints, worst at Q 100. Outside them
   the check is what stands. The C++ designer refuses such a spec before it computes a row, so
   there the words are the `double` row rounded to `float`, `g` and `k`, with `a1`, `a2` and the
   check computed from them by the C++ kernel's own functions: between 1e-5 and 1e-4 of the rate
   at Q 1000 some designs are not stable, more are refused, and none that is not stable is
   accepted.

```{code-cell} ipython3
def exact_damping(g, a1, a2):
    """2 (1 - a1 - g a2) of three binary numbers, exactly."""
    return 2 * (1 - Fraction(a1) - Fraction(g) * Fraction(a2))


bound_freqs = ([10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 80)]
               + [0.5 - 10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 80)])
damping_rows = []
for q in (1.0 / K_MAX, 0.7071, 10.0, 50.0, 1.0 / K_MIN):
    worst, at, refused = 0.0, None, 0
    for f in bound_freqs:
        m = made("float", "lowpass", f, 1, q)
        if isinstance(m, str):
            refused += 1
            continue
        g, k, _, _, _, a1, a2 = m["words"][0]
        ideal = 2 * Fraction(k) * Fraction(a2)
        err = abs(float((exact_damping(g, a1, a2) - ideal) / ideal))
        if err > worst:
            worst, at = err, f
    damping_rows.append((q, worst, at, refused))
    print(f"Q {q:8.4f}, {len(bound_freqs)} corners from 1e-4 to 1/2 - 1e-4: the words' damping off the row's "
          f"by at most {100 * worst:.3f} % (at {at:.6g}); refused {refused}")

outside = {}
for q, lo in ((1000.0, 1e-4), (1e4, 1e-4), (1000.0, 1e-5), (100.0, 1e-5)):
    fs = [10.0 ** e for e in np.linspace(math.log10(lo), math.log10(lo * 10.0), 400)]
    g = np.array([np.float32(g_of(f)) for f in fs], dtype=np.float64)          # the double row, rounded to float
    k = np.full(len(fs), float(np.float32(1.0 / q)))
    d = lib.svf_derive("float", g, k)
    unstable = np.array([exact_damping(gi, a1, a2) <= 0 for gi, a1, a2 in zip(g, d["a1"], d["a2"])])
    outside[(q, lo)] = (int(unstable.sum()), int((~d["damped"]).sum()), int((unstable & d["damped"]).sum()))
    print(f"outside the bounds, Q {q:g} from {lo:g} to {10 * lo:g}, {len(fs)} designs: {outside[(q, lo)][0]} not stable, "
          f"{outside[(q, lo)][1]} refused, {outside[(q, lo)][2]} not stable and accepted")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U02, CAT-SVF-DESIGN-U06)
assert all(r[3] == 0 for r in damping_rows), "a float design inside the bounds was refused"
design.bounded("the words' damping off the row's inside the bounds, largest fraction", max(r[1] for r in damping_rows),
               0.02, "{:.4f}")
assert max(damping_rows, key=lambda r: r[1])[0] == 1.0 / K_MIN, "the worst is not at Q 100"
assert outside[(1000.0, 1e-5)][0] > 0 and outside[(1000.0, 1e-5)][1] > outside[(1000.0, 1e-5)][0]
assert all(v[2] == 0 for v in outside.values()), "a design that is not stable was accepted"
```

2. **The row's gain at DC is exact, whatever `g` rounds to; a `float` stage has a dead band
   beneath it.** Settled on a constant input, `ic1` is constant, so `v1 = ic1` and then `v1 = 0`;
   so `v2 = ic2`, `v3 = 0`, and `v2 = v0`: no cancellation among coefficients, where the direct
   form's `1 + a1 + a2` is `g^2`-small and is what `min_frequency<float>` guards. That is the
   algebra's fixed point. In `float` the integrator's step `g v1` is added to an `ic2` near the
   input's level, and a step below half that level's last bit is lost: about `1e-7 / f` of a
   large DC is the band in which the filter does not move. A step settles well, which is the
   measure kindest to the form: the first table below is an order-2 Butterworth low-pass in
   `float` settling on a step at three corners and three levels, beside a `float` direct form
   whose coefficients were made in `double`. A small signal riding on a large one does not: the
   second is a tone at a quarter of the corner under a DC of 0.5, which comes out low when it is
   far enough under, and at the lowest corner is gone. The card states the band with that table.
   In fixed point the states have 10 to 24 bits below the sample's last, and a step settles on
   its input exactly from each response's lowest corner (section 10).

```{code-cell} ipython3
settled = {}
print("settled gain in dB of an order-2 Butterworth low-pass from a step (exactly 0), in float:")
print("  corner   level    svf       direct form (transposed II, its coefficients made in double)")
for f in (1e-3, 2e-4, 1e-4):
    n = int(40.0 / f)
    b = biquad_of(ideal_rows("lowpass", f)[0])
    for level_db in (0.0, -40.0, -80.0):
        level = 10.0 ** (level_db / 20.0)
        x = np.full(n, level)
        a = float(np.mean(lib.svf_run("float", 1, [(0, spec("lowpass", f))], x)[-n // 8:]))
        d = float(np.mean(lib.svf_direct_form(b, x)[-n // 8:]))
        settled[(f, level_db)] = (db(abs(a) / level), db(abs(d) / level))
        print(f"  {f:6.0e}  {level_db:5.0f}  {settled[(f, level_db)][0]:+9.5f}  {settled[(f, level_db)][1]:+9.5f}")


def tone_gain(f, under_db, n):
    """The gain in dB of a tone at a quarter of the corner, `under_db` under a DC of 0.5, through the float
    low-pass at f; None where the tone is gone."""
    t = np.arange(n)
    amp = 0.5 * 10.0 ** (under_db / 20.0)
    w = 2.0 * math.pi * (f / 4.0)
    y = lib.svf_run("float", 1, [(0, spec("lowpass", f))], 0.5 + amp * np.sin(w * t))[n // 2:]
    y = y - np.mean(y)
    got = math.hypot(2.0 * np.mean(y * np.cos(w * t[n // 2:])), 2.0 * np.mean(y * np.sin(w * t[n // 2:])))
    return db(got / amp) if got > 0.0 else None


dead_band = {}
print("a tone at a quarter of the corner under a DC of 0.5, through the same low-pass: the tone's gain in dB")
for f, n in ((1e-3, 60000), (1e-4, 400000)):
    dead_band[f] = {under: tone_gain(f, under, n) for under in (-40, -60, -80, -100)}
    print(f"  at {f:g}: " + "; ".join(f"{u} dB under: " + ("gone" if v is None else f"{v:+.3f}")
                                      for u, v in dead_band[f].items()))
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U01)
design.bounded("svf, the settled gain's largest distance from 0 dB", max(abs(v[0]) for v in settled.values()), 0.001,
               "{:.5f}")
direct_least = min(abs(settled[(1e-4, level)][1]) for level in (0.0, -40.0, -80.0))
print(f"the direct form at 1e-4: at least {direct_least:.2f} dB from 0 at each level")
assert direct_least > 0.5
assert dead_band[1e-3][-80] < -0.5 and dead_band[1e-4][-60] < -0.5 and dead_band[1e-4][-80] is None
```

The dead band is a limit of the card (CAT-SVF-006), and the figure is its table drawn: the tone's
gain against how far it is under the DC, at the two corners.

```{code-cell} ipython3
:alt: The tone's gain against its level under a DC of 0.5, one line per corner of a float low-pass, a point missing where the dead band removes the tone
fig, ax = plt.subplots(figsize=(6.4, 3.2))
for f, cells in dead_band.items():
    xs = [u for u in cells]
    ax.plot(xs, [np.nan if v is None else v for v in cells.values()], marker="o", label=f"corner {f:g}")
ax.set_xlabel("the tone under a DC of 0.5 (dB)")
ax.set_ylabel("the tone's gain (dB)")
ax.set_title("A float low-pass's dead band (a point missing: the tone is gone)")
ax.legend()
plt.show()
```

3. **A row part way between two rows is a row within the bounds.** `g` and `k` between two
   values inside their bounds are inside them, and a frame of a ramp derives `a1` and `a2` from
   them as a design does. It does not check their damping again: that a frame of a ramp between
   two accepted designs is as well damped as a design rests on the grid of property 1, which
   spans the box of `g` and `k` (160 corners by five Qs), and not on a check a frame. (A biquad's
   coefficients part way between two stable sets are stable as well: the stable set of `a1'`,
   `a2'` is a triangle, which is convex. What the row gives over them is the fourth property, and
   values part way that are a corner and a Q part way.)
4. **The states are the integrators' own, and with no input no design can add to them.**
   `ic1` and `ic2` are twice the trapezoidal integrators' states, the same quantities whatever
   `g` is, so a design that changes does not reinterpret what the states hold (Zavalishin's
   topology preservation). With `E = ic1^2 + ic2^2`, a frame of the kernel with `a1` and `a2`
   exact changes it by

   ```
   E' - E = 4 g (v0 v1 - k v1^2)
   ```

   which is an identity in `g` and `k`: with zero input `E` falls or stays, whatever `g > 0` and
   `k > 0` each frame brings, so **no sequence of designs makes a silent filter louder**. Below,
   the model's kernel in `double`, given a new random `g` and `k` every frame from random starts:
   its largest growth of `E`, as a fraction of `E`, is below zero. With an input the identity
   bounds nothing, and no bound on the states under a moving design is claimed: section 8.4 states
   what is measured.

```{code-cell} ipython3
# The model, in double: the kernel with zero input and a new g and k every frame.
rng = np.random.default_rng(3)
energy_growth = -math.inf
for _ in range(400):
    ic1, ic2 = rng.uniform(-1.0, 1.0, 2)
    for _ in range(200):
        g = 10.0 ** rng.uniform(-4.0, 3.5)
        k = 10.0 ** rng.uniform(-2.0, math.log10(K_MAX))
        a1 = 1.0 / (1.0 + g * (g + k))
        a2 = g * a1
        before = ic1 * ic1 + ic2 * ic2
        v1 = a1 * ic1 - a2 * ic2
        v2 = ic2 + g * v1
        ic1, ic2 = 2.0 * v1 - ic1, 2.0 * v2 - ic2
        energy_growth = max(energy_growth, (ic1 * ic1 + ic2 * ic2 - before) / before)
print(f"zero input, a new g and k every frame, 80,000 frames: ic1^2 + ic2^2 grows by at most {energy_growth:.1e} of itself")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05)
design.bounded("the model: E's largest growth a frame, with zero input and a new design each frame", energy_growth,
               0.0, "{:.1e}")
```

### 2.3 A cascade

Two or four sections run in series, the first's output the second's input, each with its own row
and states. Sections of one design share `g`, except that a shelf's `g` is its own (section 3.1)
and a shelf is one section only.

## 3. The responses

### 3.1 One section

`A = 10^(gain_db / 40)`. Each response gives the row's `k` and mixes from the spec's `q` and
`gain_db`, and may change `g`:

| Response | `g` | `k` | `m0` | `m1` | `m2` | It is |
|---|---|---|---|---|---|---|
| `lowpass` | | `1/Q` | 0 | 0 | 1 | the cookbook's low-pass |
| `highpass` | | `1/Q` | 1 | `-k` | -1 | the cookbook's high-pass |
| `bandpass` | | `1/Q` | 0 | 1 | 0 | the cookbook's band-pass of skirt gain: its peak is Q |
| `notch` | | `1/Q` | 1 | `-k` | 0 | the cookbook's notch |
| `allpass` | | `1/Q` | 1 | `-2k` | 0 | the cookbook's all-pass |
| `peak` | | `1/Q` | 1 | `-k` | -2 | high-pass less low-pass: unity far from the corner, 2Q at it |
| `bell` | | `1/(Q A)` | 1 | `k (A^2 - 1)` | 0 | the cookbook's peaking EQ |
| `low_shelf` | `g / sqrt(A)` | `1/Q` | 1 | `k (A - 1)` | `A^2 - 1` | the cookbook's low shelf, Q form |
| `high_shelf` | `g sqrt(A)` | `1/Q` | `A^2` | `k (1 - A) A` | `1 - A^2` | the cookbook's high shelf, Q form |
| `morph` | | `1/Q` | | section 3.3 | | a blend of two neighbours |

The eight the cookbook has are the cookbook's coefficients through section 2.1's five, to the
differences printed below, from the rows the C++ makes in `double` at six frequencies, four Qs and,
for the bell and the shelves, three gains. `peak` and `morph` have no cookbook counterpart and are
held to their transfer functions alone (2.1). The names are Simper's, the maintainer's choice (O1);
the table's last column, which the card carries, says which of `biquad_response`'s each is.

```{code-cell} ipython3
cookbook_worst = {}
for response in RESPONSES:
    if response == "peak":
        continue
    for f in (0.001, 0.01, 0.1, 0.25, 0.4, 0.49):
        for q in (0.5, 0.7071, 2.0, 10.0):
            for gain in ((-12.0, 6.0, 24.0) if response in ("bell", "low_shelf", "high_shelf") else (0.0,)):
                m = made("double", response, f, 1, q, gain_db=gain)
                err = max(abs(u - v) for u, v in zip(biquad_of(m["words"][0]), cookbook(response, f, q, gain)))
                cookbook_worst[response] = max(cookbook_worst.get(response, 0.0), err)
for response, err in cookbook_worst.items():
    print(f"{response:10s} the C++ row's biquad against the cookbook's, largest difference: {err:.2e}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U01)
for response, err in cookbook_worst.items():
    design.bounded(f"{response}: against the cookbook", err, 1e-13 if "shelf" in response else 1e-15, "{:.1e}")
```

The bounds of section 5.2 are on the row, so a bell's are on `1 / (Q A)` and a shelf's on its own
`g`: a bell of +24 dB takes a Q up to 25, and a shelf of 24 dB a corner within a factor of 2 of
the frequency bounds.

### 3.2 Two or four sections

The spec's `q` is not read. Section `i` of `N` takes the Butterworth Q of order `2N`,

```
N = 2:  0.54119610014619698, 1.30656296487637653
N = 4:  0.50979557910415917, 0.60134488693504529, 0.89997622313641570, 2.56291544774150618
```

in that order. The last section's `k` is then `max(k (1 - resonance), 1/100)`, with `resonance`
from 0 to 1. Every section takes the response's mixes with its own `k`.

What that is, response by response, is on the card in these words, and the cells below print it
from the rows the C++ makes in `double`:

- **`lowpass`, `highpass`**: at resonance 0 the Butterworth of order `2N`, -3.0103 dB at its
  cutoff at 1, 2 and 4 sections. Toward 1 the last section's Q rises to 100, and the cascade
  peaks, less at four sections than at two.
- **`bandpass`**: the product of `N` band-pass sections of those Qs, not a Butterworth band-pass:
  its peak at resonance 0 is -3.01 dB, at the corner.
- **`notch`, `allpass`**: unity away from the corner at every resonance; the notch deepens and
  the all-pass turns `N` times as far.
- **`peak`**: the sections' peaks multiply, more at four sections than at two, and more again at
  resonance 1.
- **The floor on `k`** is reached before resonance 1: above `1 - Q_last / 100`, `Q_last` the last
  section's Butterworth Q, a larger resonance changes nothing.
- **`morph`** at two or four sections is each section's blend, so between two stops its level
  falls further than one section's (3.3).

```{code-cell} ipython3
cutoff_worst = 0.0
for response in ("lowpass", "highpass"):
    for sections in (1, 2, 4):
        for f in (0.001, 0.02, 0.1, 0.25, 0.4):
            h = abs(response_of(made("double", response, f, sections)["words"], [f])[0])
            cutoff_worst = max(cutoff_worst, abs(db(h) + 10.0 * math.log10(2.0)))
print(f"low-pass and high-pass at 1, 2 and 4 sections, five corners: from -3.0103 dB at the cutoff by at most "
      f"{cutoff_worst:.1e} dB")

cascade_peaks = {}
print("a cascade at resonance 0 and 1 (corner 0.05), its largest gain in dB:")
for response in ("lowpass", "bandpass", "notch", "allpass", "peak"):
    for sections in (2, 4):
        for r in (0.0, 1.0):
            cascade_peaks[(response, sections, r)] = peak_db(made("double", response, 0.05, sections, resonance=r)["words"])
    cells = [cascade_peaks[(response, s, r)] for s in (2, 4) for r in (0.0, 1.0)]
    print(f"  {response:9s} 2 sections {cells[0]:+7.2f} {cells[1]:+7.2f}   4 sections {cells[2]:+7.2f} {cells[3]:+7.2f}")
floors = {s: 1.0 - K_MIN * BUTTERWORTH_Q[s][-1] for s in (2, 4)}
for s, r in floors.items():
    print(f"{s} sections: a resonance above {r:.5f} changes nothing (the floor on k)")
same = {s: np.array_equal(made("double", "lowpass", 0.05, s, resonance=floors[s] + 1e-3)["rows"],
                          made("double", "lowpass", 0.05, s, resonance=1.0)["rows"]) for s in (2, 4)}
print("the C++ rows just above the floor and at resonance 1 are the same: " + str(same))
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U01)
design.bounded("the Butterworth's -3.0103 dB at its cutoff, largest miss in dB", cutoff_worst, 1e-9, "{:.1e}")
design.agrees("a band-pass cascade's peak at resonance 0, two sections", cascade_peaks[("bandpass", 2, 0.0)], -3.01,
              0.01)
assert cascade_peaks[("lowpass", 2, 1.0)] > cascade_peaks[("lowpass", 4, 1.0)] > 20.0
assert cascade_peaks[("peak", 4, 0.0)] > cascade_peaks[("peak", 2, 0.0)] > 6.0
assert cascade_peaks[("peak", 4, 1.0)] > cascade_peaks[("peak", 2, 1.0)] > cascade_peaks[("peak", 4, 0.0)]
for s in (2, 4):
    assert abs(cascade_peaks[("notch", s, 1.0)]) < 0.01 and abs(cascade_peaks[("allpass", s, 1.0)]) < 0.01
assert all(same.values())
```

A cascade of the other responses is a limit of the card (CAT-SVF-DESIGN-006): what each is, drawn
at both resonances and both section counts.

```{code-cell} ipython3
:alt: Gain against frequency for the low-pass, band-pass, all-pass and peak at two and four sections, without resonance and at full resonance
f_axis = np.logspace(-3, math.log10(0.5), 800)
fig, axes = plt.subplots(1, 4, figsize=(12.8, 3.2), sharey=True)
for ax, response in zip(axes, ("lowpass", "bandpass", "allpass", "peak")):
    for sections in (2, 4):
        for r in (0.0, 1.0):
            h = np.abs(response_of(made("double", response, 0.05, sections, resonance=r)["words"], f_axis))
            # To a nanodecibel, and -0 as 0: the all-pass's 0 dB is otherwise numpy's rounding, which its loops move.
            gain_db = np.round(20.0 * np.log10(np.maximum(h, 1e-12)), 9) + 0.0
            ax.semilogx(f_axis, gain_db, label=f"{sections} sections, resonance {r:g}")
    ax.set_title(response)
    ax.set_xlabel("frequency (cycles per sample)")
    ax.set_ylim(-60, 60)
axes[0].set_ylabel("gain (dB)")
axes[0].legend(fontsize=7)
plt.show()
```

**The order** is the sharpest section last (choice J), so its peak meets a signal the earlier
sections have already shaped and its states stay small: a low-pass of four sections at resonance
0 drives no state far past a full-scale input (10.5's table of cascades). The cost is noise: what
the earlier sections add passes through the last one's peak. The cell below sends white noise of
equal power into every section, in this order and with the sharpest first, and prints how much
louder this order is; in `float` that noise is rounding, far below the signal, and the card states
both sides.

```{code-cell} ipython3
f_dense = (np.arange(1 << 18) + 0.5) / (1 << 19)
order_cost = {}
for r in (0.0, 0.9, 1.0):
    rows = made("double", "lowpass", 0.05, 4, resonance=r)["words"]
    last = sum(float(np.mean(np.abs(response_of(rows[i:], f_dense)) ** 2)) for i in range(4))
    first = sum(float(np.mean(np.abs(response_of(rows[::-1][i:], f_dense)) ** 2)) for i in range(4))
    order_cost[r] = 10.0 * math.log10(last / first)
    print(f"low-pass, 4 sections, resonance {r}: noise power {last:8.3f} sharpest last and {first:8.3f} sharpest first "
          f"({order_cost[r]:+.1f} dB)")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U01)
assert 0.0 < order_cost[0.0] < order_cost[0.9] < order_cost[1.0], order_cost
```

`bell`, `low_shelf` and `high_shelf` are one section only: a cascade of them is not a bell or a
shelf of the spec's gain, and `make()` at 2 or 4 sections returns `unsupported` for them (O3).
At one section `resonance` is not read.

### 3.3 The morph

`position` from 0 to 1 walks five *stops*, low-pass, band-pass, high-pass, notch and low-pass
again, each a quarter apart, and between two neighbours the mixes are their linear blend:
`p = 4 position`, `i = min(floor(p), 3)`, `t = p - i`, `m = stop[i] + t (stop[i+1] - stop[i])`.
It is a blend of two outputs of one section, which the card says in those words; it is not a path
through a family of designs with a name, and its level is not constant along the walk: half way
between low-pass and band-pass, and between band-pass and high-pass, the largest gain falls, and
falls further at two sections and at four. The cells print the C++'s mixes along the walk and that
largest gain, and the figure (CAT-SVF-DESIGN-008, a limit) draws it along the whole walk.

```{code-cell} ipython3
for p in (0.0, 0.125, 0.25, 0.5, 0.75, 1.0):
    w = made("double", "morph", 0.05, 1, 2.0, position=p)["words"][0]
    print(f"morph at {p:5.3f}: mixes {w[2]:+.3f} {w[3]:+.3f} {w[4]:+.3f}")
morph_dips = {}
for s, q in ((1, 0.7071), (2, 1.0), (4, 1.0)):
    morph_dips[s] = [peak_db(made("double", "morph", 0.05, s, q, position=p)["words"]) for p in (0.125, 0.375)]
    print(f"the morph's largest gain in dB half way between two stops, at 0.125 and 0.375, {s} section(s): "
          f"{morph_dips[s][0]:+6.2f} {morph_dips[s][1]:+6.2f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U01)
w = made("double", "morph", 0.05, 1, 2.0, position=0.125)["words"][0]
assert w[2:5] == (0.0, 0.5, 0.5), w
assert -6.0 < morph_dips[1][0] < -3.0 and morph_dips[4][0] < morph_dips[2][0] < morph_dips[1][0]
```

```{code-cell} ipython3
:alt: The morph's largest gain along its walk at one, two and four sections
positions = np.linspace(0.0, 1.0, 97)
fig, ax = plt.subplots(figsize=(6.4, 3.2))
for s, q in ((1, 0.7071), (2, 1.0), (4, 1.0)):
    ax.plot(positions, [peak_db(made("double", "morph", 0.05, s, q, position=float(p))["words"], 1 << 13)
                        for p in positions], label=f"{s} section{'s' if s > 1 else ''}")
for stop in (0.25, 0.5, 0.75):
    figures.mark_x(ax, stop)
ax.set_xlabel("position")
ax.set_ylabel("largest gain (dB)")
ax.set_title("The morph's level along its walk (corner 0.05)")
ax.legend()
plt.show()
```


## 4. The public surface

Two public headers, `catenae/svf_design.h` and `catenae/svf.h`, the kernel in
`catenae/detail/svf_kernel.h`, the designer compiled in `src/svf_design.cpp`. Both public headers
are in `catenae/catenae.h`. All of it is in the library's namespace between the two macros.

### 4.1 The response and the spec

```cpp
enum class svf_response : std::uint8_t {
    lowpass, highpass, bandpass, notch, allpass, peak, bell, low_shelf, high_shelf, morph,
};

template <typename S>
struct svf_spec {
    using real = svf_real_t<S>;          // double for double, float for every other format

    svf_response  response;     ///< which of the ten
    real          frequency;    ///< the corner, in cycles per sample
    real          q;            ///< one section: its Q, 1/16 to 100; unread at two or four
    real          resonance;    ///< two or four sections: 0 to 1; unread at one
    real          position;     ///< morph: 0 to 1; unread otherwise
    real          gain_db;      ///< bell and shelves: the gain in dB, -24 to +24; unread otherwise
    std::uint32_t ramp_frames;  ///< frames a stage takes to reach this design from another, at most 2^24

    constexpr svf_spec with_response(svf_response value) const noexcept;   // and one for each member
};
```

The spec is a template because **the designer works in the stage's type**: a `float` stage's spec
holds `float`, so a `float` design is made without one operation in `double`, the conversion of
its arguments included (on a core with no double-precision unit `__aeabi_d2f` is software double,
and the link gate would see it). This is the one place the surface differs from `biquad_spec`,
whose members are `double`. A fixed-point format's spec holds `float` (section 10.6).

The default spec, `svf_spec<S>{}`, is all zeros and is not a design: `make()` refuses a frequency
of 0. A spec is written by name, as every spec is:
`svf_spec<float>{}.with_response(svf_response::lowpass).with_frequency(0.01f).with_q(0.7071f)`.

### 4.2 The design

```cpp
struct svf_numbers {
    float       nominal_latency;        ///< frames; below 0 for a boost referred to DC (section 6)
    float       latency_deviation;      ///< frames
    std::size_t tail_frames;            ///< the exact tail
    std::size_t practical_tail_frames;  ///< 120 dB of decay
    float       flush_residue;          ///< the bound after the exact tail
};

template <typename S, std::size_t Sections = 1>
class svf_design {
  public:
    using word_type                       = svf_word_t<S>;                 ///< one of a row's numbers
    using row_type                        = std::array<word_type, 5>;      ///< g, k, m0, m1, m2
    using table_type                      = std::array<row_type, Sections>;
    using derived_type                    = std::array<std::array<word_type, 2>, Sections>;   ///< a1, a2
    static constexpr std::size_t sections = Sections;

    static expected<svf_design, status> make(const svf_spec<S>& spec) noexcept;
    static constexpr svf_design from_table(const table_type& rows, const svf_numbers& numbers,
                                           std::uint32_t ramp_frames = 0) noexcept;

    constexpr const table_type& rows() const noexcept;
    constexpr const derived_type& derived() const noexcept;
    constexpr const svf_numbers& numbers() const noexcept;
    constexpr std::uint32_t ramp_frames() const noexcept;
    constexpr svf_design with_ramp_frames(std::uint32_t value) const noexcept;
    constexpr stage_latency latency() const noexcept;
    constexpr std::size_t tail_frames() const noexcept;
    constexpr std::size_t practical_tail_frames() const noexcept;
    constexpr float flush_residue() const noexcept;
};
```

`svf_word_t<S>` is the sample's own type in floating point and `std::int32_t` in fixed point
(section 10.2). `Sections` is 1, 2 or 4, any other a `static_assert`. The shape is
`biquad_design`'s: the same aliases, and `from_table(d.rows(), d.numbers(), d.ramp_frames())` is
`d` again, bit for bit, which a test holds (CAT-SVF-DESIGN-020).

The design holds `a1` and `a2` beside the rows (O7). A stage that is not ramping then divides
nothing, `reset()` computes nothing, and a ramp's last frame copies the design's `a1` and `a2`
and does not derive them, so a stage that has landed holds the bits of one that never moved,
under any compiler flags (section 8.2). Its size: seven words a section, the numbers and the
ramp, printed below for every format and section count on this host, all inside the 512 bytes a
configuration may be (a target whose `size_t` is 32 bits holds its two `size_t` numbers in half
the room); the stage asserts its own size, as every stage does.

```{code-cell} ipython3
sizes = {(fmt, s): lib.svf_sizes(fmt, s) for fmt in ("float", "double") + FIXED for s in (1, 2, 4)}
print("bytes on this host: the design, a mono stage, its state")
for (fmt, s), v in sizes.items():
    print(f"  {fmt:6s} {s} section(s): {v['design']:4d} {v['stage']:4d} {v['state']:4d}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U06)
design.bounded("the largest design", max(v["design"] for v in sizes.values()), 512, "{:d}")
assert all(v["stage"] == v["design"] for v in sizes.values()), "a stage's size is not its design's"
```

`from_table()` takes the rows and derives `a1` and `a2` in a constant expression, in floating
point by the one division and one multiplication the designer uses and in fixed point by the
kernel's reciprocal (10.4). It checks what can be checked in a constant expression, exactly:
each word finite, `g` and `k` inside the bounds of 5.2, the words' damping within an eighth of
`2 k a2` (7.1's forms, which are additions and multiplications), the numbers finite and
`ramp_frames` at most 2^24. A failing table does not initialise a constant, and one met at run
time reaches `check::table_rejected`, as `biquad_design`'s does. It does not compute the numbers
and, in fixed point, does not count section 10.5's sums: a table's numbers are its author's, as
`biquad_design`'s are, and a table is written from a design `make()` accepted.

### 4.3 The stage

```cpp
template <typename S, std::size_t Ch, std::size_t Sections = 1>
class svf : public one_to_one {
  public:
    using input_port  = port<S, Ch>;
    using output_port = port<S, Ch>;
    using design_type = svf_design<S, Sections>;

    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false;

    struct state {
        std::array<row_type, Sections>                               goal;      // the design it is at or going to
        std::array<detail::svf_row<detail::svf_step_t<S>>, Sections> step;      // a frame's change of each
        std::array<detail::svf_ramp_memo<S>, Sections>               memo;      // what a ramp keeps beside its steps
        std::array<pair_type, Sections>                              derived;   // a1 and a2 now
        std::uint32_t                                                remaining; // frames of ramp left
        std::array<std::array<detail::svf_pair<detail::svf_state_t<S>>, Sections>, Ch> ic; // ic1 and ic2
    };

    using workspace = no_workspace;

    constexpr explicit svf(const design_type& design) noexcept;
    static expected<svf, status> make(const svf_spec<S>& spec) noexcept;     // made.h

    constexpr const design_type& design() const noexcept;
    constexpr void set_design(const design_type& design) noexcept;

    void reset(state& st) const noexcept;       // goal = the design's rows, derived = its a1 and a2, the rest 0
    stage_latency latency() const noexcept;     // the design's
    std::size_t tail_frames() const noexcept;
    std::size_t practical_tail_frames() const noexcept;
    float flush_residue() const noexcept;

    std::size_t run(state& st, workspace&, span<const storage_t<S>> in, span<storage_t<S>> out) const noexcept;
};
```

The members `one_to_one` gives are not repeated. A ramp's memo is, in floating point, the lower
end of `g` and of `k` (8.1's `floor`), and in fixed point the divisor of the frame before (10.4).
The state is a plain aggregate with no constructor; all-zero storage is "not yet reset", and
`reset()` is written (the stage does not rest at zero: `goal` and `derived` are the design's). The
sample type is the first template argument and always written. The stage is trivially copyable
and its size is its design's.

`run()` is `biquad`'s in shape, in place or not. The audit level checks what `biquad` checks:
the indices, and on each call that the thread flushes subnormals to zero when
`CATENAE_FLUSH_TO_ZERO` says it does; in fixed point it also checks that no node left its word
(10.3).

### 4.4 Traits, and the formats before they run

`is_stage` is specialised for `svf<S, Ch, Sections>` as `biquad`'s is. The class was written for
every format in pull request 1, so `tests/q31_traits.cpp` gained
`static_assert(contract<catenae::svf<catenae::q31, 2>>(), ...)` there and not later; until pull
request 2 a fixed-point `make()` returned `status::unsupported` and a fixed-point `run()` was a
`static_assert` whose words a compile-fail case expected.

`status::unsupported` reads "a combination the build or the format does not provide" in
`expected.h`. A bell at two sections is a combination the *stage* does not provide, so that
comment gained "or the stage" in pull request 1, the one change this design makes outside its own
files' contracts, and `docs/contracts/c_abi.md` says the same where pull request 3 gave the
stage its section.

## 5. The designer

### 5.1 The steps

`svf_design<S, Sections>::make(spec)` calls one compiled function, declared in `detail` and
defined in `src/svf_design.cpp` for each real type `R`, `float` and `double`, which fills the
sections' rows and the numbers or returns a status. It is built with contraction off, as the core
is. In `R` throughout, every constant written in `R`:

1. Refuse what section 5.2 lists of the spec.
2. `g = tan(pi f)` for `f <= 1/4`, and `g = 1 / tan(pi (1/2 - f))` above it, so the argument of
   `tan` is never near its pole. The cell below holds the `float` designer's `g` against the `g`
   of the frequency the `float` holds, computed in `double`, over 400 frequencies across the
   bounds, beside the plain form in `float`, which the two forms improve on by three orders.
3. `A = exp(gain_db ln(10) / 40)` where the response reads the gain; `sqrt(A)` for the shelves.
4. For each section: its Q (the spec's, or 3.2's), `k`, the last section's resonance, the mixes
   by 3.1 or 3.3, then `a1 = 1 / (1 + g (g + k))` and `a2 = g a1`.
5. Refuse what section 5.2 lists of the row and of its words' damping.
6. The numbers: the latency by section 6, the tails and the residue by section 7.
7. In a fixed-point format, round the row to its words and refuse what section 10.5 lists; `a1`
   and `a2` are then made from the rounded `g` and `k` by the kernel's reciprocal as it is made
   once (10.4); the damping of step 5 is computed from the words in integers; and section 10.5's
   sums are counted.

```{code-cell} ipython3
tan_freqs = np.array([10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 200)]
                     + [0.5 - 10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 200)])
held = tan_freqs.astype(np.float32).astype(np.float64)                 # the frequency the float holds
exact_g = np.array([math.tan(math.pi * f) for f in held])
designer_g = np.array([made("float", "lowpass", f)["words"][0][0] for f in tan_freqs])
plain_g = lib.svf_tan_float(tan_freqs)
tan_errors = {"the designer's two forms": float(np.max(np.abs(designer_g - exact_g) / exact_g)),
              "tan(pi f) in one form": float(np.max(np.abs(plain_g - exact_g) / exact_g))}
for name, err in tan_errors.items():
    print(f"g in float by {name}, {len(tan_freqs)} frequencies from 1e-4 to 1/2 - 1e-4, against the g of the "
          f"float's own frequency: {err:.1e} relative")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U01)
design.bounded("g by the designer's two forms, relative error", tan_errors["the designer's two forms"], 2e-7, "{:.1e}")
assert tan_errors["tan(pi f) in one form"] > 100.0 * tan_errors["the designer's two forms"]
```

It calls `tan`, `exp`, `sqrt`, `log` and `log1p` in `R` and nothing else of the maths library:
not `fma`, which newlib computes in `double` for a `float`, and section 7.1's exact product is
Dekker's for that reason. A floating-point design is a few thousand operations (step 6's points,
under a hundred a design, each evaluated as it is made and none kept, and at most 64 passes of
7.2's recurrence), scans no grid of a thousand points and searches nothing; its frames are
inside the compiled core's `-Wstack-usage=512`. A fixed-point design also counts, and that is a
loop over the frames of its practical tail (10.5): its cost is the design's, not a constant, and
is stated there. The instruction count and stack of each on the Cortex-M33 are measured by
`bench/icount/design_main.cpp` and the designers' probe and written on the card. Beside them,
the ratchet's baselines (`bench/baselines.json`, whose runs `bench/README.md` names) hold
`biquad_design`'s cookbook section, nearly all of it its 1,025-point latency scan in software
double; what these forms save against it is printed under 14.1's As built.

```{code-cell} ipython3
BASELINES = json.loads((design.ROOT / "bench" / "baselines.json").read_text())
KEYS = ("m4-softfp", "m4f", "m33", "m55", "hexagon", "host")
print(f"the M33's baselines: biquad_design's cookbook section {BASELINES['m33']['callmax_design_cookbook']:,} "
      f"instructions; svf_design's largest float make() {BASELINES['m33']['callmax_design_svf']:,} and double "
      f"{BASELINES['m33']['callmax_design_svf_double']:,}")
```

### 5.2 What it refuses

| Status | When |
|---|---|
| `invalid_argument` | a member the response reads is NaN or infinite; `q` not above 0 at one section |
| `out_of_range` | `frequency` below `svf_min_frequency<S>` or above `svf_max_frequency<S>`; a shelf's own `g` outside the `g` of those bounds; `q` outside 1/16 to 100 at one section, and a row's `k` outside 1/100 to 16 (a bell's is `1 / (Q A)`); `resonance` or `position` outside 0 to 1; `gain_db` outside -24 to +24; `ramp_frames` above 2^24; a row that in `S` is not finite; words whose damping `2 (1 - a1 - g a2)` is not above 0 and within an eighth of `2 k a2`; in fixed point, section 10.5 |
| `unsupported` | `bell`, `low_shelf` or `high_shelf` at two or four sections |

A member the response does not read is not looked at, NaN included, as `biquad_spec`'s `gain_db`
is not.

The damping check is the first property of 2.2 made a test: it is computed exactly (7.1), costs
a dozen operations, and inside the bounds refuses nothing (2.2's grid, and the tails' grid of
section 7). It is there for the bounds' edges in a type or on a compiler the model did not run,
and for `from_table()`, whose rows no designer made.

```{code-cell} ipython3
refusals = {
    "a NaN q": made("float", "lowpass", 0.01, q=float("nan")),
    "a NaN gain on a low-pass, which does not read it": made("float", "lowpass", 0.01, gain_db=float("nan")),
    "a corner below the bound": made("float", "lowpass", 0.5e-4),
    "Q 101": made("float", "lowpass", 0.01, q=101.0),
    "a bell at two sections": made("float", "bell", 0.01, 2, gain_db=6.0),
    "a ramp of 2^24 + 1 frames": made("float", "lowpass", 0.01, ramp_frames=(1 << 24) + 1),
}
for what, m in refusals.items():
    print(f"{what}: {m if isinstance(m, str) else 'made'}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U06)
assert [m if isinstance(m, str) else "made" for m in refusals.values()] == [
    "invalid_argument", "made", "out_of_range", "out_of_range", "unsupported", "out_of_range"]
```

### 5.3 The frequencies

`svf_min_frequency<S>` and `svf_max_frequency<S>` are constants of `svf_design.h`, of type
`svf_real_t<S>`, in cycles per sample. Their values were measured before they were written, each
by a test that prints the table its comment quotes, as `min_frequency`'s is:

| S | Lowest | Highest | By |
|---|---|---|---|
| `double` | 1e-5 | 1/2 - 1e-5 | PR 1: the stage against its transfer function at the bounds |
| `float` | 1e-4 | 1/2 - 1e-4 | PR 1: the words' damping, the settled gain and the dead band's table down to 1e-4 (2.2) |
| q15, q31, Q4.27 | 1e-4 | 0.49 (`g` below 32) | PR 2: a step of 1 LSB and of full scale, and the error against the words' model, at the bounds (10.3, 10.9) |

A `float` corner at 1e-4 has the dead band of 2.2 with it. The float row is section 13's open
question of `PLAN.md` ("whether `svf`'s form holds it"), and its answer, with the dead band's
table, is recorded there.


## 6. Latency

A stage reports `{nominal, deviation}` in frames. Both come from the section's group delay as a
function of the prototype frequency `x = tan(pi f) / g`, which is rational in `x`:

```
D(x) = [ k (1 + x^2) / ((1 - x^2)^2 + k^2 x^2)
       - n1 (n0 + n2 x^2) / ((n0 - n2 x^2)^2 + n1^2 x^2) ] (1 + g^2 x^2) / (2 g)
```

the first term the denominator's delay, the second the numerator's (zero where its own
denominator is, the numerator then being a constant or a pure `s` or `s^2`), the factor the
bilinear map's `dx / d omega`. A cascade's delay is the sum over its sections, which share `x`.

**The nominal** is `D` at the response's reference, which the response names and the numerator
does not decide (choice E):

| Reference | Responses | One section's delay there |
|---|---|---|
| DC, `x = 0` | `lowpass`, `notch`, `allpass`, `peak`, `bell`, the shelves; a `morph` past its high-pass stop (`position` above 1/2) | `(k - n1 / n0) / (2 g)` |
| the corner, `x = 1` | `bandpass`; a `morph` up to its high-pass stop | `D(1)`; a band-pass's is `(1 + g^2) / (g k)` |
| Nyquist, `x` infinite | `highpass` | `(k - n1 / n2) g / 2`, which is `k g` for a high-pass |

The model's forms of `D`, its reference and the deviation's points, in `double`:

```{code-cell} ipython3
# The model, in double: section 6's group delay, its reference and the deviation's points.
def numerator(row):
    g, k, m0, m1, m2 = row[:5]
    return m0, m0 * k + m1, m0 + m2              # n2, n1, n0


def section_delay_at(row, x):
    """A section's group delay in frames at prototype frequency x = tan(pi f) / g; x may be inf."""
    g, k = row[0], row[1]
    n2, n1, n0 = numerator(row)
    if math.isinf(x):
        num = n1 / n2 if n2 != 0.0 else (n0 / n1 if n1 != 0.0 else 0.0)
        return (k - num) * g / 2.0
    warp = (1.0 + g * g * x * x) / (2.0 * g)
    den = k * (1.0 + x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
    re, im = n0 - n2 * x * x, n1 * x
    num = n1 * (n0 + n2 * x * x) / (re * re + im * im) if (re * re + im * im) > 0.0 else 0.0
    return (den - num) * warp


def gain2_at(rows, x):
    """The cascade's power gain at the prototype frequency x."""
    out = 1.0
    for row in rows:
        k = row[1]
        n2, n1, n0 = numerator(row)
        if math.isinf(x):
            out *= n2 * n2
        else:
            out *= ((n0 - n2 * x * x) ** 2 + n1 * n1 * x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
    return out


def delay_at(rows, x):
    return sum(section_delay_at(row, x) for row in rows)


def group_delay(rows, f, h=1e-7):
    """The group delay by a numeric derivative of the phase."""
    ph = np.unwrap(np.angle(response_of(rows, [f - h, f + h])))
    return float(-(ph[1] - ph[0]) / (2.0 * h * 2.0 * math.pi))


GRID = [0.0] + [2.0 ** (j / 8.0) for j in range(-32, 33)] + [math.inf]
THRESHOLD = 0.5 * (1.0 - 1.0 / 64.0)             # half power less a sixty-fourth


def reference_of(response, position):
    """Where the nominal is taken: 0 is DC, 1 the corner, inf Nyquist."""
    if response == "highpass":
        return math.inf
    if response == "bandpass" or (response == "morph" and position <= 0.5):
        return 1.0
    return 0.0


def known_points(rows):
    """The frequencies a design knows its features are at: its peaks, its numerator's corner, their skirts."""
    pts = []
    for row in rows:
        k = row[1]
        n2, n1, n0 = numerator(row)
        centres = [(1.0, k)]
        if n0 * n2 > 0.0:
            centres.append((math.sqrt(n0 / n2), abs(n1) / math.sqrt(n0 * n2)))
        for c, width in centres:
            for step in (0.0, 0.25, 0.5, 1.0, 2.0):
                for sign in (-1.0, 1.0):
                    x = c * (1.0 + sign * step * min(width, 1.0) / 2.0)
                    if x > 0.0:
                        pts.append(x)
        if k * k < 2.0:
            x = math.sqrt(1.0 - k * k / 2.0)
            pts += [x, 1.0 / x]
    return pts


def everything_of(response):
    return response in ("allpass", "bell", "low_shelf", "high_shelf")


def latency_numbers(rows, response, position=0.0, points=None):
    """(nominal, deviation, points used) by section 6: the grid, the points the design knows and the
    band's edges, or the `points` given alone."""
    everything = everything_of(response)
    nominal = delay_at(rows, reference_of(response, position))
    pts = sorted(set(GRID + known_points(rows))) if points is None else points
    gains = [gain2_at(rows, x) for x in pts]
    floor = THRESHOLD * max(gains)
    inside = [everything or gg >= floor for gg in gains]
    extra = []
    for i in range(len(pts) - 1):
        if points is None and inside[i] != inside[i + 1] and not math.isinf(pts[i + 1]) and pts[i] > 0.0:
            lo, hi = (pts[i], pts[i + 1]) if inside[i] else (pts[i + 1], pts[i])
            for _ in range(24):
                mid = math.sqrt(lo * hi)
                if gain2_at(rows, mid) >= floor:
                    lo = mid
                else:
                    hi = mid
            extra.append(lo)
    best = max(abs(delay_at(rows, x) - nominal) for x, ok in list(zip(pts, inside)) + [(x, True) for x in extra] if ok)
    return nominal, best, len(pts) + len(extra)
```

Against a numeric derivative of the phase of 2.1's transfer function, the closed forms hold, at DC
over designs of seven responses, at Nyquist for a high-pass and at the corner for a band-pass; and
the C++'s nominal, a `float` in its numbers, is the closed form to `float`'s precision:

```{code-cell} ipython3
closed_worst, cxx_worst = 0.0, 0.0
closed_count = 0
for response in ("lowpass", "notch", "allpass", "bell", "low_shelf", "high_shelf", "peak"):
    for f in (0.001, 0.01, 0.1, 0.3):
        for q in (0.5, 0.7071, 4.0):
            m = made("double", response, f, 1, q, gain_db=6.0)
            numeric = group_delay(m["words"], 1e-6)
            closed = delay_at(m["words"], 0.0)
            closed_worst = max(closed_worst, abs(closed - numeric) / max(abs(numeric), 1e-3))
            cxx_worst = max(cxx_worst, abs(m["nominal_latency"] - closed) / max(abs(closed), 1e-3))
            closed_count += 1
print(f"the nominal at DC by its closed form against a numeric derivative at 1e-6, {closed_count} designs: "
      f"{closed_worst:.2e} relative; the C++'s nominal against the closed form: {cxx_worst:.1e} relative")
hp = made("double", "highpass", 0.01, 1, 0.7071)
hp_closed, hp_numeric = delay_at(hp["words"], math.inf), group_delay(hp["words"], 0.5 - 1e-6)
bp = made("double", "bandpass", 0.01, 1, 4.0)
bp_closed, bp_numeric = delay_at(bp["words"], 1.0), group_delay(bp["words"], 0.01)
print(f"high-pass at Nyquist: closed {hp_closed:.6f}, numeric {hp_numeric:.6f}, the C++ {hp['nominal_latency']:.6f}")
print(f"band-pass at its corner: closed {bp_closed:.4f}, numeric {bp_numeric:.4f}, the C++ {bp['nominal_latency']:.4f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U02)
design.bounded("the closed form against the numeric derivative, relative", closed_worst, 1e-4, "{:.1e}")
design.bounded("the C++'s nominal against the closed form, relative", cxx_worst, 1e-6, "{:.1e}")
design.agrees("high-pass at Nyquist, closed against numeric", hp_closed, hp_numeric, 1e-6, "{:.6f}")
design.agrees("band-pass at its corner, closed against numeric", bp_closed, bp_numeric, 1e-3, "{:.4f}")
```

A morph is referred to the corner over the first half of its walk and to DC over the second
because those are where its level is. Referred to DC throughout, as its numerator would have it,
its nominal runs away as `n0` passes through 0 beside the band-pass stop (the first lines below,
the model's DC delay ever nearer the stop; the audit found millions of frames). By the table it
moves along the walk within the range the C++ prints next, with a step where the reference
changes at the high-pass stop, which the card states.

```{code-cell} ipython3
for p in (0.25 - 1e-3, 0.25 - 1e-5, 0.25 - 1e-7):
    print(f"referred to DC at position {p}: {delay_at(made('double', 'morph', 0.01, 1, 0.7071, position=p)['words'], 0.0):.4g} "
          "frames")
morph_nominal = {p: made("double", "morph", 0.01, 1, 0.7071, position=p)["nominal_latency"]
                 for p in (0.2, 0.249999, 0.25, 0.4, 0.5, 0.500001, 0.75)}
for p, v in morph_nominal.items():
    print(f"the morph's nominal at position {p}: {v:.3f} frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U02)
assert 10.0 < min(morph_nominal.values()) and max(morph_nominal.values()) < 30.0
assert morph_nominal[0.5] != morph_nominal[0.500001]
assert abs(delay_at(made("double", "morph", 0.01, 1, 0.7071, position=0.25 - 1e-7)["words"], 0.0)) > 1e5
```

**A nominal can be below 0.** The group delay at DC of a boost is negative: below, a bell of +12
dB at 0.01 and Q 0.7071, a low shelf of -12 dB and a high shelf of +12 dB. It is the truth of the
filter and is reported; `stage_latency`'s `nominal` is a `float` and a chain adds it as it is. The
card says so, and a test pins the three. The figure (CAT-SVF-DESIGN-016, a limit) draws their
group delay across the band.

```{code-cell} ipython3
boosts = {}
for response, gain in (("bell", 12.0), ("low_shelf", -12.0), ("high_shelf", 12.0)):
    boosts[response] = made("double", response, 0.01, 1, 0.7071, gain_db=gain)
    print(f"a nominal below 0: {response} of {gain:+.0f} dB at 0.01, Q 0.7071: "
          f"{boosts[response]['nominal_latency']:.1f} frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U02)
assert all(m["nominal_latency"] < -10.0 for m in boosts.values())
design.agrees("the two shelves' nominals agree", boosts["low_shelf"]["nominal_latency"],
              boosts["high_shelf"]["nominal_latency"], 0.05, "{:.1f}")
```

```{code-cell} ipython3
:alt: Each boost's group delay against frequency, below 0 toward DC
fig, ax = plt.subplots(figsize=(6.4, 3.2))
f_axis = np.logspace(-4, math.log10(0.49), 600)
for response, m in boosts.items():
    w = m["words"]
    ax.semilogx(f_axis, [delay_at(w, math.tan(math.pi * f) / w[0][0]) for f in f_axis], label=response)
figures.mark_y(ax, 0.0)
ax.set_xlabel("frequency (cycles per sample)")
ax.set_ylabel("group delay (frames)")
ax.set_title("A boost's group delay is below 0 at DC (corner 0.01)")
ax.legend()
plt.show()
```

**The deviation** is the largest `|D(x) - nominal|` over the points of a set that are in the
band. The set (choice E) is a fixed grid and the points the design itself knows:

- the grid: `x = 0`, `x = 2^(j/8)` for `j` from -32 to 32 (four octaves each side of the corner,
  eight points an octave), and the limit at Nyquist: 67 points;
- for each section, about its corner: `1 +- s min(k, 1) / 2` for `s` of 1/4, 1/2, 1 and 2, and
  where `k^2 < 2` the peak of its gain, `sqrt(1 - k^2 / 2)`, and that value's reciprocal;
- for each section whose numerator has a corner of its own (`n0 n2 > 0`): `x_z = sqrt(n0 / n2)`
  and `x_z (1 +- s min(k_z, 1) / 2)` with `k_z = |n1| / sqrt(n0 n2)`, which is where a notch's, a
  bell's and a shelf's delay turns;
- each edge of the band: between two neighbouring points of the above, one in the band and one
  not, the edge found by 24 bisections of their geometric mean, the point just inside taken.

**The band** is the points whose power gain is at least `(1 - 1/64) / 2` of the largest over the
set, the gain being `((n0 - n2 x^2)^2 + n1^2 x^2) / ((1 - x^2)^2 + k^2 x^2)` a section; for an
all-pass, a bell and a shelf it is every point. The threshold is half power less a sixty-fourth,
-3.08 dB, and is stated so: at half power exactly, a Butterworth's cutoff is a tie that a `float`
design and a `double` design break differently, and their deviations then differ by a fifth (the
audit's finding). With the tie inside, a high-pass of two and of four sections at 0.01 has one
deviation in either type, which the C++ prints:

```{code-cell} ipython3
tie = {s: (made("float", "highpass", 0.01, s)["latency_deviation"], made("double", "highpass", 0.01, s)["latency_deviation"])
       for s in (2, 4)}
for s, (a, b) in tie.items():
    print(f"high-pass, {s} sections at 0.01: the float design's deviation {a:.3f} and the double's {b:.3f} frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U02)
for s, (a, b) in tie.items():
    design.agrees(f"{s} sections, float against double", a, b, 0.01 * b, "{:.3f}")
```

It is a definition over those points, at most 86 of them a design, and not a bound over the
continuum. The sweep below holds the C++'s deviation, made in `double`, against the model's over
400,002 points across eight decades under the same band rule, over designs of every response, Qs
from 1/16 to 100, gains to 24 dB, morphs and cascades at four resonances, and prints by how much
it is under or over, response by response. The card states the definition and the battery pins
both margins. The 67 grid points alone, which the audited design had, miss a band-pass of Q 10
whose band lies between two of them (the last line).

```{code-cell} ipython3
# The model, in double: the deviation over 400,002 points, the C++'s against it.
DENSE = np.concatenate(([0.0], 10.0 ** np.linspace(-4.0, 4.0, 400001)))


def dense_deviation(rows, response, position=0.0):
    nominal = delay_at(rows, reference_of(response, position))
    x = DENSE
    gain = np.ones_like(x)
    delay = np.zeros_like(x)
    for row in rows:
        g, k = row[0], row[1]
        n2, n1, n0 = numerator(row)
        gain *= ((n0 - n2 * x * x) ** 2 + n1 * n1 * x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
        den = k * (1.0 + x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
        mag = (n0 - n2 * x * x) ** 2 + (n1 * x) ** 2
        num = np.where(mag > 0.0, n1 * (n0 + n2 * x * x) / np.where(mag > 0.0, mag, 1.0), 0.0)
        delay += (den - num) * (1.0 + g * g * x * x) / (2.0 * g)
    inside = np.ones_like(x, dtype=bool) if everything_of(response) else gain >= THRESHOLD * float(np.max(gain))
    return float(np.max(np.abs(delay[inside] - nominal)))


def latency_sweep():
    out = {"under": {}, "over": {}, "designs": 0, "most_points": 0}

    def score(response, m, position=0.0, key=None):
        key = key or response
        _, _, used = latency_numbers(m["words"], response, position)
        dense = dense_deviation(m["words"], response, position)
        out["most_points"] = max(out["most_points"], used)
        out["designs"] += 1
        mine = m["latency_deviation"]
        if dense > 1e-9:
            out["under"][key] = max(out["under"].get(key, 0.0), (dense - mine) / dense)
            out["over"][key] = max(out["over"].get(key, 0.0), (mine - dense) / dense)

    for f in (1e-3, 0.01, 0.1, 0.25, 0.4):
        for q in (1.0 / K_MAX, 0.3, 0.5, 0.7071, 2.0, 5.8, 10.0, 20.0, 50.0, 100.0):
            for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                score(response, made("double", response, f, 1, q))
            for response in ("bell", "low_shelf", "high_shelf"):
                for gain in (-24.0, -7.3, 6.0, 12.0, 24.0):
                    m = made("double", response, f, 1, q, gain_db=gain)
                    if not isinstance(m, str):
                        score(response, m)
            for p in (0.05, 0.125, 0.3, 0.45, 0.55, 0.7, 0.9):
                score("morph", made("double", "morph", f, 1, q, position=p), p)
        for s in (2, 4):
            for r in (0.0, 0.5, 0.9, 1.0):
                for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                    score(response, made("double", response, f, s, resonance=r), key=response + " cascade")
    return out


latency_found = design.sweep("latency", latency_sweep)
print(f"{latency_found['designs']} designs against 400,002 points under the same rule; at most "
      f"{latency_found['most_points']} points a design:")
for response in latency_found["under"]:
    print(f"  {response:17s} at most {100 * latency_found['under'][response]:6.2f} % under, "
          f"{100 * latency_found['over'][response]:5.2f} % over")
narrow = made("double", "bandpass", 1e-3, 1, 10.0)
grid_only = latency_numbers(narrow["words"], "bandpass", points=GRID[:-1])[1]
print(f"a band-pass of Q 10 at 1e-3: the 67 grid points alone {grid_only:.3f} frames; the C++'s deviation "
      f"{narrow['latency_deviation']:.1f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U02)
design.bounded("the deviation under the dense search, largest fraction", max(latency_found["under"].values()), 0.02,
               "{:.4f}")
design.bounded("the deviation over the dense search, largest fraction", max(latency_found["over"].values()), 0.015,
               "{:.4f}")
design.bounded("points a design", latency_found["most_points"], 86, "{:d}")
assert grid_only < 1.0 < 1000.0 < narrow["latency_deviation"]
```

## 7. Tails

`tail_frames()` is the *exact* tail: zero frames of input after which, from any state the type
can hold, the output is within `flush_residue()` (the stage contract's words; short, as
`biquad`'s definition is, of a state so near the type's largest that its first frame overflows).
`practical_tail_frames()` is 120 dB of decay. `biquad_design` finds its tails by multiplying a
cascade's transition in; this designer bounds them from the words the stage holds, and the oracle
its battery holds them against is this stage's own kernel, run in `S` (choice A): `biquad`'s
search is of another filter's states.

### 7.1 One section's transition, from its words

A stage holds `g`, `a1` and `a2` as its type rounds them, and those three, not the row, are the
filter (choice D). In the stage's own states a frame of zero input is `ic' = C ic`, a frame of
input `v0` adds `b v0`, and the section's output is `c . ic + d v0`:

```
C = [ 2 a1 - 1       -2 a2     ]     b = (2 a2, 2 g a2)
    [ 2 g a1      1 - 2 g a2   ]     c = (m1 a1 + m2 g a1,  -m1 a2 + m2 (1 - g a2))
                                     d = m0 + m1 a2 + m2 g a2
```

With `q = g a2` and `h = 1 - a1 - q`, the trace of `C` is `2 (a1 - q)` and its determinant
`1 - 2 h`, both exactly, so `2 h` is the section's *damping*: what a frame takes from the
determinant. For the row it is `2 k a2`. The poles are `a1 - q +- sqrt(h^2 - 4 a1 q)`.

**The damping, exactly.** `h` is a difference of nearly equal numbers and is computed with no
rounding that matters: `p = 1 - a1` and the part that subtraction rounded away,
`e_p = (1 - p) - a1`, which is exact because `a1 <= 1`; `q` and the part its product rounded away,
`e_q`, by Dekker's split (the factor 4097 in `float`, 134217729 in `double`), which is exact
without a fused multiply; then `h = (p - q) + (e_p - e_q)`. It is what `make()` and `from_table()`
compare with `2 k a2`, and what the tails are made from. In `float`, the kernel's
`svf_half_damping` against the exact damping of the same words, over the designs of 2.2's bounds:

```{code-cell} ipython3
half_worst = 0.0
for q in (1.0 / K_MAX, 0.7071, 10.0, 50.0, 1.0 / K_MIN):
    ws = [made("float", "lowpass", f, 1, q)["words"][0] for f in bound_freqs]
    g = np.array([w[0] for w in ws])
    d = lib.svf_derive("float", g, np.array([w[1] for w in ws]))
    for gi, a1, a2, half in zip(g, d["a1"], d["a2"], d["half"]):
        exact = exact_damping(gi, a1, a2) / 2
        half_worst = max(half_worst, abs(float((Fraction(half) - exact) / exact)))
print(f"the float kernel's damping against the exact damping of its words, {5 * len(bound_freqs)} designs: "
      f"{half_worst:.1e} relative")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U02)
design.bounded("the float damping, relative to the exact", half_worst, 2.4e-7, "{:.1e}")
```

**The decay**, in nepers a frame, of the slower pole:

```
h <= 0:                 none: the design is refused (5.2)
h^2 < 4 a1 q:           complex poles of radius sqrt(1 - 2 h):  decay = -log1p(-2 h) / 2
otherwise, r = sqrt(h^2 - 4 a1 q):
                        margin = 2 min( q (1 + 2 a1 / (h + r)),  a1 (1 + 2 q / (h + r)) )
                        decay  = -log1p(-margin)
```

The two margins are 1 less the upper pole and 1 plus the lower, each written as a sum of positive
terms. Nothing here subtracts nearly equal numbers and nothing passes through a pole radius: a
radius within `1e-6` of 1, formed and then given to a logarithm, loses the digits the decay is
made of, which is how the audited design's float tails came out half as long as the filter's.
The argument of `log1p` is capped at `1 - 2^-20`, so the deadbeat row (`g = 1`, `k = 2`, both
poles at 0, which is what `float` makes of 0.25 of the rate and Q 0.5) has a finite decay, not
an infinite one, and a tail of a few frames.

`rho = exp(-decay)`. `C` is a contraction in the 2-norm for the row; its eigenvectors' condition
is `kappa = sqrt((2 + k) / |2 - k|)`, taken as 1e6 where `|2 - k|` is below 1e-6; and for every
`m`, `||C^m|| <= min(kappa, (1 + sqrt(2) m) / rho) rho^m`, the second bound serving where the
poles are close to coincident and `kappa` is large.

The model of 7.1 to 7.3, in `double` over the words the C++ made, `h` exact by fractions:

```{code-cell} ipython3
# The model, in double: a section's transition, its decay, the tail's bound and the level, from
# the words a stage holds. Not the library's: the library's is src/svf_design.cpp, in the design's type.
MARGIN_CAP = 1.0 - 2.0 ** -20
RANGE_NEPERS = {"float": math.log(3.4028234663852886e38) - math.log(1.1754943508222875e-38),
                "double": math.log(1.7976931348623157e308) - math.log(2.2250738585072014e-308)}
PRACTICAL_NEPERS = math.log(1e6)
TINY = 1.1754943508222875e-38                    # float's smallest normal value


def kernel_matrix(words):
    """Zero input: the cascade's states a frame on, from its words, exactly as the kernel's algebra has it."""
    count = len(words)
    t = np.zeros((2 * count, 2 * count))
    u = np.zeros(2 * count)                      # this section's input as a row over the old state
    for i, (g, k, m0, m1, m2, a1, a2) in enumerate(words):
        o = 2 * i
        v3 = u.copy()
        v3[o + 1] -= 1.0
        v1 = a2 * v3
        v1[o] += a1
        v2 = g * v1
        v2[o + 1] += 1.0
        t[o] = 2.0 * v1
        t[o, o] -= 1.0
        t[o + 1] = 2.0 * v2
        t[o + 1, o + 1] -= 1.0
        u = m0 * u + m1 * v1 + m2 * v2
    return t


def true_tail(words, nepers):
    """One past the last n at which ln ||T^n||_inf is not below -nepers, T the words' transition, walked
    three periods of the lowest corner past the crossing so that a ringing norm is not caught on a dip."""
    t = kernel_matrix(words)
    goal = -nepers

    def scaled(m, scale):
        s = float(np.max(np.abs(m)))
        return (m / s, scale + math.log(s)) if s > 0.0 else (m, -math.inf)

    def power(n):
        result, scale = np.eye(len(t)), 0.0
        base, bscale = t.copy(), 0.0
        while n:
            if n & 1:
                result, scale = scaled(result @ base, scale + bscale)
            base, bscale = scaled(base @ base, 2.0 * bscale)
            n >>= 1
        return result, scale

    def norm_log(m, scale):
        s = float(np.max(np.sum(np.abs(m), axis=1)))
        return scale + math.log(s) if s > 0.0 else -math.inf

    hi = 1
    while norm_log(*power(hi)) >= goal:
        hi *= 2
    lo = hi // 2
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if norm_log(*power(mid)) >= goal:
            lo = mid
        else:
            hi = mid
    last_fail = lo
    period = max(math.pi / math.atan(w[0]) for w in words)
    m, scale = power(hi)
    for n in range(hi, hi + int(min(max(2048.0, 3.0 * period), 40000.0))):
        if norm_log(m, scale) >= goal:
            last_fail = n
        m, scale = scaled(m @ t, scale)
    return last_fail + 1


def section_constants(w):
    """What the tail and the residue take from a section's words: its decay, rho, 1 - rho, kappa, |b|, |c|, |d|."""
    g, k, m0, m1, m2, a1, a2 = w
    h = float(1 - Fraction(a1) - Fraction(g) * Fraction(a2))
    if not h > 0.0:
        return None
    q = g * a2
    disc = h * h - 4.0 * a1 * q
    if disc < 0.0:
        taken = min(2.0 * h, MARGIN_CAP)
        dec, away = -math.log1p(-taken) / 2.0, taken / (1.0 + math.sqrt(1.0 - taken))
    else:
        r = math.sqrt(disc)
        away = min(2.0 * min(q * (1.0 + 2.0 * a1 / (h + r)), a1 * (1.0 + 2.0 * q / (h + r))), MARGIN_CAP)
        dec = -math.log1p(-away)
    gap = abs(2.0 - k)
    return {"dec": dec, "rho": math.exp(-dec), "away": away,
            "kappa": math.sqrt((2.0 + k) / gap) if gap > 1e-6 else 1e6, "b": 2.0 * a2 * math.sqrt(1.0 + g * g),
            "c": math.hypot(m1 * a1 + m2 * g * a1, -m1 * a2 + m2 * (1.0 - q)), "d": abs(m0 + m1 * a2 + m2 * q)}


def tail_bound(words, nepers):
    """Section 7.2's bound: frames for every state to fall by exp(-nepers)."""
    consts = [section_constants(w) for w in words]
    slowest = min(c["dec"] for c in consts)
    need = nepers + 0.5 * math.log(2.0)

    def growth(n):
        drive, radius, worst = 0.0, 0.0, 0.0
        for c in consts:
            kap = min(c["kappa"], (1.0 + math.sqrt(2.0) * n) / c["rho"])
            top = max(c["rho"], radius)
            gap = abs(c["rho"] - radius)
            conv = (n if gap * n <= top else top / gap) / top
            mine = kap * (1.0 + c["b"] * drive * conv)
            drive, radius, worst = c["c"] * mine + c["d"] * drive, top, max(worst, mine)
        return math.log(worst)

    n = need / slowest
    for _ in range(64):
        after = (need + growth(n)) / slowest
        settled = after - n < 0.5
        n = after
        if settled:
            break
    n *= 1.0 + 2.0 ** -10
    return (1 << 64) - 1 if not n < 2.0 ** 62 else int(math.ceil(n)) + 2 * len(words)


def stall_numbers(words):
    """Section 7.3: (the least section's own level, each section's states' bound, the output's bound), in units
    of float's smallest normal value."""
    own, states, feed = [], [], 0.0
    for w in words:
        c = section_constants(w)
        g, k, m0, m1, m2, a1, a2 = w
        total = min(c["kappa"] / c["away"], 1.0 / (c["rho"] * c["away"]) + math.sqrt(2.0) / c["away"] ** 2)
        level = total * math.hypot(7.0, 6.0 * g + 5.0)
        state = 2.0 * level + total * c["b"] * feed
        v1 = (a1 + a2) * state + a2 * feed + 3.0
        v2 = state + g * v1 + 2.0
        feed = abs(m0) * feed + abs(m1) * v1 + abs(m2) * v2 + 5.0
        own.append(level)
        states.append(state)
    return min(own), states, feed


def exact_nepers(fmt, words):
    """The span of the exact tail: from the type's largest value down to the least section's level."""
    return RANGE_NEPERS[fmt] - math.log(stall_numbers(words)[0])


def tail_grid(fmt):
    """The designs the tails are measured over, made by the C++ in fmt: (key, design), refusals skipped."""
    for f in (1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49, 0.4999):
        cases = []
        for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
            cases += [((1, f, response, q), dict(q=q)) for q in (1.0 / K_MAX, 0.3, 0.5, 0.52, 0.7071, 2.0, 20.0, 100.0)]
        for response in ("bell", "low_shelf", "high_shelf"):
            cases += [((1, f, response, q, gain), dict(q=q, gain_db=gain)) for q in (0.5, 0.7071, 20.0)
                      for gain in (-24.0, 12.0, 24.0)]
        cases += [((1, f, "morph", q, p), dict(q=q, position=p)) for p in (0.1, 0.3, 0.6, 0.9) for q in (0.5, 20.0)]
        for sections in (2, 4):
            for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak", "morph"):
                cases += [((sections, f, response, r), dict(resonance=r, position=0.3)) for r in (0.0, 0.5, 0.95, 1.0)]
        for key, members in cases:
            m = made(fmt, key[2], f, key[0], **members)
            if not isinstance(m, str):
                yield key, m
```

The deadbeat row in `float`, and what the model makes of it:

```{code-cell} ipython3
deadbeat = made("float", "lowpass", 0.25, 1, 0.5)
deadbeat_decay = section_constants(deadbeat["words"][0])["dec"]
print(f"float, 0.25 of the rate and Q 0.5: g {deadbeat['words'][0][0]}, k {deadbeat['words'][0][1]}; its decay "
      f"{deadbeat_decay:.2f} nepers a frame, the cap's -ln(2^-20) being {20 * math.log(2.0):.2f}; the C++'s tails "
      f"{deadbeat['tail_frames']} and {deadbeat['practical_tail_frames']} frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03)
design.agrees("the deadbeat row's decay, nepers", deadbeat_decay, 20 * math.log(2.0), 1e-9, "{:.2f}")
assert deadbeat["tail_frames"] < 64
```

### 7.2 The bound

Over the sections in order, with `need = nepers + ln(2) / 2` (`nepers` the logarithm of the ratio
the tail spans) and `slowest` the least of the sections' decays, iterate from `n = need / slowest`:

```
growth(n):  drive = 0, radius = 0, worst = 0
            for each section (rho, kappa, |b|, |c|, |d|):
                kap   = min(kappa, (1 + sqrt(2) n) / rho)
                top   = max(rho, radius)
                gap   = |rho - radius|
                conv  = (gap n <= top ? n : top / gap) / top
                mine  = kap (1 + |b| drive conv)
                drive = |c| mine + |d| drive;  radius = top;  worst = max(worst, mine)
            return ln(worst)

n <- (need + growth(n)) / slowest        until it moves by less than half a frame, at most 64 times
tail = ceil(n (1 + 2^-10)) + 2 Sections, and the largest size_t where that does not fit
```

`mine` bounds a section's state, in units of `top^n`, from its own start and from what the
sections before it feed it; `drive` is what it feeds the next. `|b| = 2 a2 sqrt(1 + g^2)`. `conv`
is written with no test of two floats for equality. The two frames a section are the deadbeat
design's, whose states are zero after two frames. The tail saturates, as `decay_frames` does: a
`double` cascade of four sections at 1e-5 of the rate and resonance 1 is past a 32-bit `size_t`:

```{code-cell} ipython3
long_one = made("double", "lowpass", 1e-5, 4, resonance=1.0)
print(f"double, four sections at 1e-5, resonance 1: the exact tail {long_one['tail_frames']:,} frames, the model's "
      f"bound over the type's whole range {tail_bound(long_one['words'], RANGE_NEPERS['double']):,}; 2^32 is {1 << 32:,}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03)
assert long_one["tail_frames"] > (1 << 32)
```

**Against the words' own transition.** The model multiplies the transition of the words in, in
`double`, and walks three periods of the lowest corner past the crossing so that a ringing norm
is not caught on a dip. The sweep holds the C++'s two tails, made in the design's own type,
against that transition over the designs of `tail_grid` in `float` and the same in `double` (1, 2
and 4 sections; eight frequencies from 1e-4 to 0.4999; every response, the bell, the shelves and
the morph among them; Qs from 1/16 to 100 at one section, gains to 24 dB, resonances of 0, 0.5,
0.95 and 1): the exact tail against the frames the transition takes from the type's largest value
to the design's level, and the practical tail against 120 dB. It also holds the model's bound,
evaluated in `double` over the same words, against the C++'s, which a design evaluates in its own
type. The document's model evaluated its bound in the design's type, emulated; this one stays in
`double`, so in `float` the two differ by the bound's own arithmetic: by a frame where a `ceil`
falls between them, and at the slowest decays by what float's rounding of the decay moves. In
`double` they are the same. The sweep prints both.

```{code-cell} ipython3
def tails_sweep():
    rows = []
    for fmt in ("float", "double"):
        for key, m in tail_grid(fmt):
            w = m["words"]
            nep = exact_nepers(fmt, w)
            rows.append([fmt, " ".join(str(v) for v in key), m["tail_frames"], m["practical_tail_frames"],
                         true_tail(w, nep), true_tail(w, PRACTICAL_NEPERS), tail_bound(w, nep),
                         tail_bound(w, PRACTICAL_NEPERS)])
    # The float kernel itself, rounding as it does, from starts of norm 1, against the bound for 12 nepers.
    rng = np.random.default_rng(5)
    kernel = []
    for f in (1e-4, 1.3e-4, 2e-4, 5e-4, 1e-3, 0.499, 0.4995, 0.4999):
        for q in (0.7071, 10.0, 50.0, 100.0):
            m = made("float", "lowpass", f, 1, q)
            bound = tail_bound(m["words"], 12.0)
            for angle in rng.uniform(0.0, 2.0 * math.pi, 6):
                start = np.array([[math.cos(angle), math.sin(angle)]])
                rec = lib.svf_trace("float", 1, [(0, spec("lowpass", f, q))], np.zeros(bound + 512), start=start,
                                    every=256)["states"]
                above = np.nonzero(np.hypot(rec[:, 0, 0], rec[:, 0, 1]) >= math.exp(-12.0))[0]
                last = int(above[-1]) * 256 + 1 if len(above) else 0
                kernel.append([f, q, last, bound])
    return {"rows": rows, "kernel": kernel}


tails_found = design.sweep("tails", tails_sweep)
TAILS = tails_found["rows"]
tails_summary = {}
for fmt in ("float", "double"):
    mine = [r for r in TAILS if r[0] == fmt]
    exact_short = sum(r[2] < r[4] for r in mine)
    practical_short = sum(r[3] < r[5] for r in mine)
    exact_long = max((r for r in mine if r[4] > 64), key=lambda r: r[2] / r[4])
    practical_long = max((r for r in mine if r[5] > 64), key=lambda r: r[3] / r[5])
    apart = [max(abs(r[6] - r[2]), abs(r[7] - r[3])) for r in mine]
    model_frames = max(apart)
    model_off, model_row = max((max(0, d - 1) / max(r[2], r[3]), r[1]) for d, r in zip(apart, mine))
    tails_summary[fmt] = (len(mine), exact_short, practical_short, exact_long[2] / exact_long[4],
                          practical_long[3] / practical_long[5], model_frames, model_off)
    print(f"{fmt}, {len(mine)} designs: the exact tail shorter than the transition's in {exact_short}, the practical "
          f"in {practical_short}")
    print(f"  the exact tail longer by at most {exact_long[2] / exact_long[4]:.3f} times ({exact_long[1]}: "
          f"{exact_long[2]:,} frames against {exact_long[4]:,})")
    print(f"  the practical tail longer by at most {practical_long[3] / practical_long[5]:.3f} times "
          f"({practical_long[1]}: {practical_long[3]:,} frames against {practical_long[5]:,})")
    print(f"  the model's bound in double against the C++'s: the same in {apart.count(0)}, a frame apart in "
          f"{apart.count(1)}, at most {model_frames} frames; beyond one frame, at most {model_off:.1e} of the tail"
          + (f" ({model_row})" if model_off else ""))
kernel_worst = max((last + 256) / bound for _, _, last, bound in tails_found["kernel"])
print(f"the float kernel from {len(tails_found['kernel'])} starts of norm 1 (8 corners from 1e-4 to 0.4999, Qs to "
      f"100): it falls 12 nepers in at most {kernel_worst:.4f} of the bound's frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03)
for fmt, (count, exact_short, practical_short, exact_long, practical_long, model_frames, model_off) in tails_summary.items():
    assert exact_short == 0 and practical_short == 0, f"a {fmt} tail is shorter than its transition's"
    design.bounded(f"{fmt}: the practical tail over the transition's", practical_long, 1.6, "{:.3f}")
# In double the model is the C++'s arithmetic over the same words and agrees to the frame; in float the
# C++ evaluates the bound in float, and the two are a frame apart where a ceil falls between them and
# further apart, at the slowest decays, by what float's rounding of the decay moves.
assert tails_summary["double"][5] == 0
design.agrees("float: the model against the C++ beyond a frame, of the tail", tails_summary["float"][6], 5.4e-5, 0.5e-5,
              "{:.1e}")
design.agrees("float: the exact tail over the transition's", tails_summary["float"][3], 1.060, 0.005, "{:.3f}")
design.agrees("double: the exact tail over the transition's", tails_summary["double"][3], 1.382, 0.005, "{:.3f}")
design.bounded("the float kernel's 12 nepers, of the bound", kernel_worst, 1.0, "{:.4f}")
```

The tail is a bound and so is longer than the decay it bounds; the figure draws how much
(CAT-SVF-DESIGN-022, a limit), the exact tail and the practical one, design by design, against the
frames the words' own transition takes.

```{code-cell} ipython3
:alt: The exact and the practical tail over the frames the words' transition takes, in float and double, never below 1
fig, axes = plt.subplots(1, 2, figsize=(7.2, 3.2), sharey=True)
for ax, (which, truth, label) in zip(axes, ((2, 4, "the exact tail"), (3, 5, "the practical tail, 120 dB"))):
    for fmt, marker in (("float", "o"), ("double", "x")):
        mine = [r for r in TAILS if r[0] == fmt]
        ax.semilogx([r[truth] for r in mine], [r[which] / r[truth] for r in mine], marker, ms=3, label=fmt,
                    fillstyle="none")
    figures.mark_y(ax, 1.0)
    ax.set_xlabel("frames the words' transition takes")
    ax.set_title(label)
axes[0].set_ylabel("the tail over them")
axes[0].legend()
plt.show()
```

**Against the kernel itself.** The transition is exact arithmetic on the words; the stage rounds
every operation. The `float` kernel run from starts of norm 1 at the corners nearest the frequency
bounds and Qs up to 100 falls 12 nepers within the bound's frames (the sweep's last line):
rounding does not slow the decay past the bound where it was looked for. That is measured and not
proven, and the battery's `Tails` test is this run again, in `float` and in `double`, over the
whole of each range for the designs short enough to run.

A float low-pass of one section at 0.01, both tails beside the transition's:

```{code-cell} ipython3
one = made("float", "lowpass", 0.01)
one_nepers = exact_nepers("float", one["words"])
print(f"float low-pass at 0.01: the exact tail spans {one_nepers:.2f} nepers, {one['tail_frames']:,} frames against "
      f"{true_tail(one['words'], one_nepers):,}; over the type's whole range, {RANGE_NEPERS['float']:.2f} nepers, the "
      f"bound would be {tail_bound(one['words'], RANGE_NEPERS['float']):,}; 120 dB, {one['practical_tail_frames']:,} "
      f"against {true_tail(one['words'], PRACTICAL_NEPERS):,}")
```

### 7.3 The level, the exact tail and the residue

The states of a `float` filter do not decay to zero and do not reach the smallest normal value.
Under flush-to-zero a result below the smallest normal value becomes 0, and once `a2 v3` or
`g v1` flushes the integrators stop being fed: the states stay where they are, for good. The
level they stop at is the design's, not the type's (choice D), and the design states a bound on
it that is proven, not fitted.

**The bound.** A flushed result is wrong by less than one smallest normal value, `t`. A frame of
the kernel has three results that can flush on the way to `v1`, two more on the way to `v2` and
one in each state's update, so a frame under flush-to-zero is the exact frame with something
added to each state: at most `7 t` to `ic1` and `(6 g + 5) t` to `ic2`. The kernel is linear, so
what the states can be held at is what those additions sum to through the filter:

```
total  = min( kappa / (1 - rho),  1 / (rho (1 - rho)) + sqrt(2) / (1 - rho)^2 )     # the sum of ||C^m||
level  = total sqrt(7^2 + (6 g + 5)^2)                                              # in units of t
state  = 2 level + total |b| feed                                                   # this section's states
v1     = (a1 + a2) state + a2 feed + 3;    v2 = state + g v1 + 2
feed   = |m0| feed + |m1| v1 + |m2| v2 + 5                                          # its output, the next one's input
```

from `feed = 0` at the first section. `1 - rho` is not formed by a subtraction: it is the margin
itself where the poles are real and `2 h / (1 + sqrt(1 - 2 h))` where they are complex. The
`total` is 7.1's bound on a power's norm, summed; the stall sweep below sums the true norms
against it.

**The exact tail** is 7.2's bound for `nepers = ln(largest finite / (level t))`, `level` the
least of the sections': the frames in which the states' own decay brings them from anything the
type holds down to the level. By then each section's states are within `state` (their decay has
reached `level`, and what flushing adds is at most `level` more, with what the sections before
feed it), and the output is within the last `feed`; the float low-pass at 0.01 above spans fewer
nepers and fewer frames than the type's whole range would.

**The residue** is the last `feed` times `t`, as a `float`. A `double` stage's is below anything
a `float` holds and is stated as float's smallest positive value, as the stage contract has it.
It is a bound and is loose where the filter is sharp or stacked. The C++'s, which a `float`
design evaluates in `float`, beside the model's in `double` over the same words: they differ by
float's rounding of the forms, most where the two poles are nearly one and `total`'s two forms are
ill-conditioned.

```{code-cell} ipython3
residue_rows = []
for f in (1e-4, 1e-3, 0.01, 0.25, 0.4999):
    one, four = made("float", "lowpass", f, 1, 0.7071), made("float", "lowpass", f, 4)
    residue_rows.append((f, one["flush_residue"] / TINY, max(stall_numbers(one["words"])[1]), four["flush_residue"] / TINY))
    print(f"float low-pass at {f}: the residue {one['flush_residue'] / TINY:.3g} smallest normal values, its states' "
          f"bound {max(stall_numbers(one['words'])[1]):.3g}; four sections, the residue {four['flush_residue'] / TINY:.3g}")
grid_float = list(tail_grid("float"))
largest_residue = max(m["flush_residue"] for _, m in grid_float)
residue_apart = sorted((abs(stall_numbers(m["words"])[2] * TINY - m["flush_residue"]) / m["flush_residue"], key)
                       for key, m in grid_float)
residue_median, residue_off = residue_apart[len(residue_apart) // 2][0], residue_apart[-1][0]
print(f"the largest residue over the {len(grid_float):,} float designs of tail_grid: {largest_residue:.2g} "
      f"({db(largest_residue):.0f} dB re 1); the model's against the C++'s, {residue_median:.1e} of it at the median and "
      f"at most {residue_off:.1e} ({' '.join(str(v) for v in residue_apart[-1][1])})")
print(f"a double stage's: {made('double', 'lowpass', 0.01)['flush_residue']:.3g}, float's smallest positive value")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03)
design.bounded("the model's residue against the C++'s at the median, relative", residue_median, 2.0 ** -20, "{:.1e}")
design.agrees("the model's residue against the C++'s at most, relative", residue_off, 2.2e-4, 0.1e-4, "{:.1e}")
design.bounded("the largest float residue", largest_residue, 1e-12, "{:.2g}")
assert made("double", "lowpass", 0.01)["flush_residue"] == float(np.nextafter(np.float32(0), np.float32(1)))
```

**Measured**, by the C++'s `float` stage with the thread's flush-to-zero on and again off: float
designs across nine corners from 1e-4 to 0.4999, Qs from 1/16 to 100, every response, bells and
shelves of 24 dB, each from a state 5,000 times its level, run until long after it stops. The
sweep prints, for each mode, the largest state after the tail's frames as a fraction of `state`
and the largest output as a fraction of the residue, the last frame above `state` as a fraction
of the tail, and where the states finally stop; then the sum of the transition's norms against
`total`, in the model.

```{code-cell} ipython3
def stall_sweep():
    found = {}
    # The model, in double: the sum of the norms of the transition's powers against `total`.
    worst, count = 0.0, 0
    for f in (1e-4, 0.01, 0.25, 0.45, 0.4999):
        for q in (1.0 / K_MAX, 0.3, 0.49, 0.5, 0.51, 0.7071, 5.0, 100.0):
            if q == 100.0 and f in (1e-4, 0.4999):
                continue
            w = made("double", "lowpass", f, 1, q)["words"][0]
            c = section_constants(w)
            stated = min(c["kappa"] / c["away"], 1.0 / (c["rho"] * c["away"]) + math.sqrt(2.0) / c["away"] ** 2)
            m = kernel_matrix([w])
            total, power = 0.0, np.eye(2)
            while True:
                norm = float(np.linalg.norm(power, 2))
                total += norm
                if norm < 1e-13 * total:
                    break
                power = power @ m
            worst, count = max(worst, total / stated), count + 1
    found["norms"] = [count, worst]
    # The C++ float stage from 5,000 times its level, zero input, flush-to-zero on and off.
    cases = []
    for f in (1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49, 0.499, 0.4999):
        for q in (1.0 / K_MAX, 0.3, 0.5, 0.7071, 2.0, 20.0, 100.0):
            if (q == 100.0 and not 0.01 <= f <= 0.49) or (q == 20.0 and not 1e-3 <= f <= 0.499):
                continue
            cases += [(r, f, q, 0.0) for r in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak")]
            if 0.5 <= q <= 20.0:
                cases += [(r, f, q, gain) for r in ("bell", "low_shelf", "high_shelf") for gain in (-24.0, 24.0)]
    cases = [(c, made("float", c[0], c[1], 1, c[2], gain_db=c[3])) for c in cases]
    cases = [(c, m) for c, m in cases if not isinstance(m, str)]
    rng = np.random.default_rng(9)
    angles = rng.uniform(0.0, 2.0 * math.pi, len(cases))
    numbers = [stall_numbers(m["words"]) for _, m in cases]
    bounds = [tail_bound(m["words"], math.log(1e4)) for _, m in cases]
    frames = max(bounds) + 40000
    found["designs"] = len(cases)
    for mode in ("on", "off"):
        top_state = top_out = last_frac = rest = 0.0
        for (c, m), angle, (own, states, feed), bound in zip(cases, angles, numbers, bounds):
            start = 0.5 * 1e4 * own * TINY * np.array([[math.cos(angle), math.sin(angle)]])
            run = lib.svf_trace("float", 1, [(0, spec(c[0], c[1], c[2], gain_db=c[3]))], np.zeros(frames),
                                ftz=(mode == "on"), start=start)
            big = np.max(np.abs(run["states"][:, 0, :]), axis=1)
            level, residue = states[0] * TINY, feed * TINY
            over = np.nonzero(big > level)[0]
            last_frac = max(last_frac, (int(over[-1]) + 1 if len(over) else 0) / bound)
            top_state = max(top_state, float(np.max(big[bound:])) / level)
            top_out = max(top_out, float(np.max(np.abs(run["y"][bound:]))) / residue)
            rest = max(rest, float(np.max(big[-2000:])) / level)
        found[mode] = [top_state, top_out, last_frac, rest]
    return found


stall_found = design.sweep("stall", stall_sweep)
print(f"the model: the sum of the transition's norms against the `total` stated for it, {stall_found['norms'][0]} "
      f"designs: at most {stall_found['norms'][1]:.3f} of it")
for mode in ("on", "off"):
    top_state, top_out, last_frac, rest = stall_found[mode]
    print(f"flush-to-zero {mode}, {stall_found['designs']} designs: after the tail's frames the states are at most "
          f"{top_state:.3f} of `state` and the output {top_out:.3f} of the residue; the last frame above `state` is at "
          f"most {last_frac:.2f} of the tail; where they stop, at most {rest:.3f} of `state`")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03, CAT-SVF-U01)
design.bounded("the sum of the norms, of `total`", stall_found["norms"][1], 1.0, "{:.3f}")
for mode in ("on", "off"):
    for label, value in zip(("the states after the tail, of `state`", "the output after the tail, of the residue",
                             "the last frame above `state`, of the tail", "where they stop, of `state`"), stall_found[mode]):
        design.bounded(f"flush-to-zero {mode}: {label}", value, 1.0, "{:.3f}")
```

Four cascades of four sections, flushed, from states of 1e-30 in every section, after their
exact tails' frames, as fractions of the states' bounds and of the residue:

```{code-cell} ipython3
cascades_flushed = []
for response, f, r in (("lowpass", 1e-3, 0.0), ("highpass", 0.01, 0.9), ("bandpass", 0.3, 1.0), ("peak", 0.49, 0.5)):
    m = made("float", response, f, 4, resonance=r)
    own, states, feed = stall_numbers(m["words"])
    frames = tail_bound(m["words"], math.log(1e-30 / (own * TINY)))
    start = np.array([[1e-30, -1e-30]] * 4)
    run = lib.svf_trace("float", 4, [(0, spec(response, f, resonance=r))], np.zeros(frames + 3000), ftz=True,
                        start=start)
    after = run["states"][frames:]
    top_s = max(float(np.max(np.abs(after[:, s, :]))) / (states[s] * TINY) for s in range(4))
    top_o = float(np.max(np.abs(run["y"][frames:]))) / (feed * TINY)
    cascades_flushed.append((top_s, top_o))
    print(f"{response} at {f}, resonance {r}: the states {top_s:.4f} of their bound and the output {top_o:.4f} of the "
          f"residue, after {frames:,} frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03)
design.bounded("the cascades' states, of their bound", max(c[0] for c in cascades_flushed), 1.0, "{:.4f}")
design.bounded("the cascades' outputs, of the residue", max(c[1] for c in cascades_flushed), 1.0, "{:.4f}")
```

The audit's own estimate of the level, the smallest normal value times `1 / a1 + 1 / a2`, is not
a bound: the C++'s float stage, flushed, stops above it for a low-pass of Q 1/16 at 0.01, and one
of Q 10 at 0.4999 is still above it long after its decay to that level should have taken it
there:

```{code-cell} ipython3
audit_estimate = {}
for f, q in ((0.01, 1.0 / K_MAX), (0.4999, 10.0)):
    m = made("float", "lowpass", f, 1, q)
    g, k, m0, m1, m2, a1, a2 = m["words"][0]
    guess = TINY * (1.0 / a1 + 1.0 / a2)
    frames = tail_bound(m["words"], math.log(1e-30 / guess))
    run = lib.svf_trace("float", 1, [(0, spec("lowpass", f, q))], np.zeros(4 * frames + 4000), ftz=True,
                        start=np.array([[1e-30, 1e-30]]))
    big = np.max(np.abs(run["states"][:, 0, :]), axis=1)
    over = np.nonzero(big > guess)[0]
    audit_estimate[(f, q)] = (float(big[-1]) / guess, (int(over[-1]) + 1) / frames if len(over) else 0.0)
    print(f"low-pass at {f}, Q {q:g}: the states stop at {audit_estimate[(f, q)][0]:.2f} of the estimate and were last "
          f"above it at {audit_estimate[(f, q)][1]:.2f} of the frames the decay to it takes")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U03)
assert audit_estimate[(0.01, 1.0 / K_MAX)][0] > 1.0 and audit_estimate[(0.4999, 10.0)][1] > 1.0
```

**With flush-to-zero off** the states go on down through the subnormals to that mode's own
level, and the frames between are subnormal arithmetic, which on some cores is slow. The card
says so beside `CATENAE_FLUSH_TO_ZERO`.

**While it ramps** the stage reports its design's tail, which is the design it is going to, and
reports it from the moment `set_design()` returns, before any frame has moved. A stage flushed
mid-ramp needs more than that, and by 2.2's identity not much more: with zero input nothing
grows while the ramp runs, so after the frames of ramp left the stage is at its design with
states no larger than they were, and its tail then holds. The frames of ramp left are at most
the design's `ramp_frames`, so `ramp_frames + tail_frames()` of zero input is enough from any
point of a ramp. The card states that as a limit (CAT-SVF-017) and the battery pins it with the
run the figure draws: a slow low-pass driven by a square wave, set to a fast one with a ramp, then
zero input.

```{code-cell} ipython3
:alt: The output's magnitude over frames of zero input after a stage is flushed part way through a ramp
slow, fast_ramp = spec("lowpass", 0.001, 10.0), 6000
fast = spec("lowpass", 0.25, 0.5, ramp_frames=fast_ramp)
fast_made = made("float", "lowpass", 0.25, 1, 0.5, ramp_frames=fast_ramp)
driven = np.where((np.arange(4096) // 256) % 2 == 0, 1.0, -1.0)
flushed = lib.svf_run("float", 1, [(0, slow), (4096, fast)], np.concatenate((driven, np.zeros(fast_ramp + 2000))),
                      ftz=True)[4096:]
residue = fast_made["flush_residue"]
above = np.nonzero(np.abs(flushed) > residue)[0]
mid_ramp = (fast_made["tail_frames"], int(above[-1]) + 1, fast_ramp + fast_made["tail_frames"])
print(f"the fast design's tail {mid_ramp[0]} frames; the output last above its residue {mid_ramp[1]:,} frames after "
      f"the flush began; the ramp's frames and the tail {mid_ramp[2]:,}")
fig, ax = plt.subplots(figsize=(6.4, 3.2))
ax.semilogy(np.arange(len(flushed)), np.maximum(np.abs(flushed), 1e-45))
figures.mark_x(ax, mid_ramp[0], "the tail it reports")
figures.mark_x(ax, mid_ramp[2], "its ramp's frames and the tail")
figures.mark_y(ax, residue, "the residue")
ax.set_xlabel("frames of zero input, from the new design's setting")
ax.set_ylabel("|output|")
ax.set_title("A stage flushed mid-ramp needs its ramp's frames more")
plt.show()
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05, CAT-SVF-DESIGN-U03)
assert mid_ramp[0] < mid_ramp[1] <= mid_ramp[2]
```

## 8. The ramp

### 8.1 The law

A call of `run()` with no frames does nothing. Otherwise it begins by comparing the state's
`goal` with the design's rows, bit for bit. Where they differ a ramp starts: with
`R = ramp_frames` of the *new* design,

- `R == 0`, or (floating point) a word of the state's row is not finite: the state's `goal` and
  `derived` become the design's and `remaining` 0. A jump.
- otherwise, for each of a section's five words, `now` is the word as the last frame applied it,
  by the same inline function of the old `goal`, `step`, `floor` and `remaining` that applied it;
  then `step = (new - now) / R`, `goal = new`, `remaining = R`, and for `g` and `k`
  `floor = min(now, new)`.

Then each frame while `remaining > 0`: `remaining -= 1`; where `remaining` is still above 0 each
word is `goal - step * remaining`, `g` and `k` not let below their `floor`, with
`a1 = 1 / (1 + g (g + k))` and `a2 = g a1` from the words just made; at 0 the words are the
goal's own and `a1` and `a2` the design's, copied and not computed (a goal of -0.0 is applied as
-0.0). The frame is filtered with those.

The compare is of the rows. A design that differs from the one being ramped to only in its
`ramp_frames` starts nothing and changes nothing of the ramp in progress: its `ramp_frames` is
read when a ramp next starts.

This is `gain`'s ramp over five words a section. A word is computed from the goal and the frames
left and never accumulated, so the ramp's `R`-th frame applies the new design exactly, and the
state at any frame does not depend on how the frames were split among calls. Because a ramp
starts only in a call that has a frame to filter, `now` is always a word some frame applied; a
design set and replaced before any frame ran is never ramped from.

The `floor` is what keeps a ramped `g` and `k` inside the two ends, and so inside the bounds of
5.2 that both ends met: `step * remaining` is rounded, and for a ramp of more than 2^23 frames
its rounding could carry a rising word a last bit below where it started. The C++'s `float` stage,
ramped across the whole frequency range over 2^16 and over 2^24 frames, applies no `g` below its
start in the first 4,096 frames of either, and its last frame applies the goal's bits; the floor
is two comparisons a section a frame for the case this did not find. `ramp_frames` is at most
2^24 so that `remaining` is exact in a `float`.

```{code-cell} ipython3
ramp_rows = {}
for frames in (1 << 16, 1 << 24):
    seen = 4096 if frames > 4096 else frames
    rec = lib.svf_trace("float", 1, [(0, spec("lowpass", 1e-4)), (1, spec("lowpass", 0.4999, ramp_frames=frames))],
                        np.zeros(seen + 1), words=True, states=False)["words"]
    start_g = rec[0, 0, 0]
    ramp_rows[frames] = (int(np.sum(rec[1:, 0, 0] < start_g)), float(rec[1, 0, 0]), start_g)
    print(f"float, g ramped from 1e-4 to 0.4999 of the rate over {frames:,} frames: of the first {seen:,} words, "
          f"{ramp_rows[frames][0]} below the start ({start_g:.9g}); the first frame's {ramp_rows[frames][1]:.9g}")
landing = lib.svf_trace("float", 1, [(0, spec("lowpass", 1e-3)), (1, spec("bandpass", 0.2, 4.0, ramp_frames=777))],
                        np.zeros(800), words=True, states=False)["words"]
goal = made("float", "bandpass", 0.2, 1, 4.0)
landed = np.array_equal(landing[777, 0, :5], goal["rows"][0]) and np.array_equal(landing[777, 0, 5:], goal["derived"][0])
print(f"a ramp of 777 frames: its last frame applies the goal's row and its a1 and a2, bit for bit: {landed}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05)
assert all(r[0] == 0 for r in ramp_rows.values())
assert landed
```

### 8.2 Exactly the new design

After the last ramp frame the state's `goal` is the design's rows and its `derived` the design's
`a1` and `a2`, the designer's own bits. Nothing in the stage's header computes a value that a
steady stage then uses, so a consumer's contraction flags cannot make a landed stage differ from
a fresh one. What the ramp frames themselves compute is under the consumer's flags, as every
header template's arithmetic is; the battery pins them with contraction off.

### 8.3 What a ramp is, on the card

- It is a smoother, not a sweep. A sweep is a series of designs its caller posts, each exact;
  between two of them the ramp is linear in `g`, in `k` and in the mixes.
- Linear in `g` is linear in frequency well below the rate, `g` being `pi f` to within 1 % up to
  the corner the cell below prints. Toward half the rate the frequency runs ahead of a straight
  line: the stage half way through a ramp from 0.01 to 0.45 of the rate is most of the way there.
- Linear in `k` is not linear in Q: half way from Q 1 to Q 10 is a Q under 2.
- A bell part way between two bells of one corner is a bell (its row is `m0 = 1`, `m2 = 0`, and
  any such row is one), though not the bell at a gain or a Q half way. A shelf part way between
  two shelves is not a shelf: a shelf's row ties its `g` and both mixes to one `A`, and a blend
  does not keep the tie. It is a filter within the bounds, with a response between the two.
- A change of response is a blend of mixes over the same ramp.
- `ramp_frames` is the new design's: each design says how it is arrived at.

```{code-cell} ipython3
one_percent = next(f for f in np.arange(0.001, 0.25, 0.0005) if math.tan(math.pi * f) > 1.01 * math.pi * f)
half_way = lib.svf_trace("float", 1, [(0, spec("lowpass", 0.01)), (1, spec("lowpass", 0.45, ramp_frames=1000))],
                         np.zeros(502), words=True, states=False)["words"][500, 0]
half_corner = math.atan(half_way[0]) / math.pi
q_way = lib.svf_trace("float", 1, [(0, spec("lowpass", 0.01, 1.0)), (1, spec("lowpass", 0.01, 10.0, ramp_frames=1000))],
                      np.zeros(502), words=True, states=False)["words"][500, 0]
print(f"g is pi f to within 1 % up to {one_percent:.4f} of the rate")
print(f"half way through a ramp from 0.01 to 0.45: the corner the stage applies is {half_corner:.3f}, "
      f"{(half_corner - 0.01) / 0.44:.2f} of the way")
print(f"half way through a ramp from Q 1 to Q 10: the stage applies Q {1.0 / q_way[1]:.2f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05)
design.agrees("g within 1 % of pi f, up to", one_percent, 0.055, 0.001, "{:.4f}")
assert (half_corner - 0.01) / 0.44 > 0.85
design.agrees("Q half way from 1 to 10", 1.0 / q_way[1], 2.0 / 1.1, 0.001, "{:.3f}")
```

### 8.4 What moving the design does to the states

**Proven:** with no input, nothing. `ic1^2 + ic2^2` does not grow, whatever the designs and
however fast they change (2.2's fourth property), to the rounding of `a1` and `a2`.

**Not proven:** any bound with an input. The steady filter's own worst case is the measure to
hold a moving one against: for an input within 1, a state can reach the sum of the magnitudes of
its impulse response, which for a sharp section is about `4 Q / pi`; the C++'s `double` stage at Q
100:

```{code-cell} ipython3
def steady_reach(response, f, q, frames=500000):
    """The sum of the magnitudes of each state's impulse response, of the C++'s double stage."""
    x = np.zeros(frames)
    x[0] = 1.0
    st = lib.svf_trace("double", 1, [(0, spec(response, f, q))], x)["states"][:, 0, :]
    return float(np.max(np.sum(np.abs(st), axis=0)))


reach_100 = steady_reach("lowpass", 0.01, 100.0)
print(f"a low-pass at 0.01 and Q 100: a state's reach {reach_100:.1f}; 4 Q / pi is {400.0 / math.pi:.1f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U01)
design.agrees("the reach at Q 100 against 4 Q / pi", reach_100, 400.0 / math.pi, 0.01 * reach_100, "{:.1f}")
```

**Measured** among four extremes (low-passes of Q 20 at 0.0005 and at 0.49 of the rate, a
band-pass of Q 50 at 0.2, a low-pass of Q 0.5 at 0.02), each change a jump: with noise within 1
as input and a new design every 7 frames, by the C++'s `double` stage; with the input's sign and
the design both chosen every frame to raise the states most, by the model in `double` (it tries
the eight choices a frame); and the largest that any of the four reaches alone on its own worst
input, by the C++. The hardest sequence made does not pass the hardest steady design, and nothing
shows that none can. The card states the three figures as a limit (CAT-SVF-015), with the test
that prints them, and that in fixed point the states saturate where a sequence does drive them
(10.3). The audited design's figure here measured a sequence of jumps on noise and called it a
sweep's bound; it was neither.

```{code-cell} ipython3
:alt: The largest state so far under a design changed every 7 frames, for noise and for an input and designs chosen to raise the states
FOUR = [("lowpass", 0.0005, 20.0), ("lowpass", 0.49, 20.0), ("bandpass", 0.2, 50.0), ("lowpass", 0.02, 0.5)]
moving_frames = 20000
noise_in = np.random.default_rng(1).uniform(-1.0, 1.0, moving_frames)
turned = lib.svf_trace("double", 1, [(n, spec(*FOUR[(n // 7) % 4])) for n in range(0, moving_frames, 7)],
                       noise_in)["states"][:, 0, :]
turned_top = np.maximum.accumulate(np.max(np.abs(turned), axis=1))

# The model, in double: the input's sign and the design chosen each frame to raise the states most.
four_words = [made("double", r, f, 1, q)["words"][0] for r, f, q in FOUR]
ic1 = ic2 = 0.0
greedy_top = np.empty(moving_frames)
top = 0.0
for n in range(moving_frames):
    best = None
    for g, k, m0, m1, m2, a1, a2 in four_words:
        for v0 in (-1.0, 1.0):
            v1 = a1 * ic1 + a2 * (v0 - ic2)
            v2 = ic2 + g * v1
            cand = (2.0 * v1 - ic1, 2.0 * v2 - ic2)
            if best is None or cand[0] ** 2 + cand[1] ** 2 > best[0] ** 2 + best[1] ** 2:
                best = cand
    ic1, ic2 = best
    top = max(top, abs(ic1), abs(ic2))
    greedy_top[n] = top
steady_four = max(steady_reach(*c) for c in FOUR)
print(f"four extreme designs, a jump at each change, {moving_frames:,} frames: on noise with a design in turn every 7 "
      f"frames the largest state is {turned_top[-1]:.1f}; with the input and the design chosen each frame, "
      f"{greedy_top[-1]:.1f}; the largest any of the four reaches alone on its own worst input, {steady_four:.1f}")
fig, ax = plt.subplots(figsize=(6.4, 3.2))
ax.semilogx(np.arange(1, moving_frames + 1), turned_top, label="noise, a design in turn every 7 frames")
ax.semilogx(np.arange(1, moving_frames + 1), greedy_top, label="input and design chosen to raise the states")
figures.mark_y(ax, steady_four, "the hardest steady design's reach")
ax.set_xlabel("frames")
ax.set_ylabel("largest state so far")
ax.set_title("States under a moving design: measured, not bounded")
ax.legend(loc="center right")
plt.show()
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05)
assert turned_top[-1] < greedy_top[-1] < steady_four
```

**A redesign has a transient**, which the ramp spreads (CAT-SVF-014, a
limit): a float low-pass of Q 4 under a DC and a tone, moved from 0.005 to 0.02 of the rate, as a
jump, over a ramp of one period of the new corner and over ten, beside `biquad`, which steps. The
largest step between two frames of output, before the change and after:

```{code-cell} ipython3
:alt: The step between two frames after a redesign, for a jump, a ramp of one period and a ramp of ten
change, total = 4000, 12000
tone_in = 0.4 + 0.4 * np.sin(2.0 * math.pi * 0.001 * np.arange(total))
period = int(1.0 / 0.02)
transients = {}
for label, frames in (("a jump", 0), ("a ramp of one period", period), ("a ramp of ten", 10 * period)):
    y = lib.svf_run("float", 1, [(0, spec("lowpass", 0.005, 4.0)), (change, spec("lowpass", 0.02, 4.0,
                                                                                  ramp_frames=frames))], tone_in)
    transients[label] = y
steps_before = float(np.max(np.abs(np.diff(transients["a jump"][change // 2:change]))))
biquad_y = lib.svf_biquad_redesign(0.005, 0.02, 4.0, change, tone_in)
transients["biquad, which steps"] = biquad_y
steps_after = {label: float(np.max(np.abs(np.diff(y[change - 1:])))) for label, y in transients.items()}
print(f"before the change: {steps_before:.4f}")
for label, step in steps_after.items():
    print(f"after {label}: {step:.4f}")
fig, ax = plt.subplots(figsize=(6.4, 3.2))
for label, y in transients.items():
    ax.plot(np.arange(change - 100, change + 900), np.abs(np.diff(y[change - 101:change + 900])), label=label, lw=1)
figures.mark_x(ax, change, "the new design")
ax.set_xlabel("frame")
ax.set_ylabel("|step between two frames|")
ax.set_title("A redesign's transient, and what a ramp does to it")
ax.legend()
plt.show()
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05)
jump, one, ten = (steps_after[k] for k in ("a jump", "a ramp of one period", "a ramp of ten"))
assert jump > 2.0 * steps_before and ten < one < jump and ten <= 1.5 * steps_before
assert steps_after["biquad, which steps"] > one
```

### 8.5 Its cost

A steady frame is 2.1's kernel. A ramp frame adds, once a section and not a channel, five
multiply-subtracts, two comparisons, one division and one multiplication in floating point;
fixed point's is section 10.4. The compare at the head of `run()` is five words a section a call.


## 9. Floating point

`float` accumulates in `float` and `double` in `double`; there is no wider intermediate. The
kernel is one inline function of `detail/svf_kernel.h`,

```cpp
template <typename T>
constexpr T svf_frame(const std::array<T, 5>& row, const std::array<T, 2>& derived, std::array<T, 2>& ic, T v0) noexcept;
```

written exactly as section 2.1 writes it, each line one statement, so that the order of
operations is the document's. `run()` has two loops:

- **steady** (`remaining == 0`): for each channel, the sections' rows in locals, the frames in
  order, each frame through the sections. Channel-outer, so a channel's states stay in registers.
- **ramping**: for each frame, the rows and derived values for the frame (section 8.1), then each
  channel through the sections; when `remaining` reaches 0 the rest of the call is the steady
  loop.

The two give the same bits for the same frame: a ramp frame and a steady frame call the one
kernel with the row in the same words.

What `float` does not hold is stated on the card with the test that prints it: the dead band
(2.2), the level its states stop at (7.3), and a corner right only to the last bits of `g` (5.1).

Subnormals are the host's flush-to-zero (`CATENAE_FLUSH_TO_ZERO`), checked at audit on each
call as `biquad` checks it; the stage flushes nothing a frame. A non-finite input stays in the
states until `reset()` (CAT-SVF-018, a limit); the card says so and says `sanitize` before the
filter is the remedy, and the battery pins the first. The figure is the battery's run: a
low-pass of two sections at 0.1 under a level of 0.25, one frame of it not finite, then the stage
reset and run again.

```{code-cell} ipython3
:alt: Whether each output is finite, before and after a NaN or an infinity enters a float or double stage, and after reset
level_in = np.full(200, 0.25)
stays = {}
fig, ax = plt.subplots(figsize=(6.4, 2.8))
for offset, (fmt, bad) in enumerate((f, b) for f in ("float", "double") for b in (float("nan"), float("inf"))):
    x = level_in.copy()
    x[20] = bad
    y = lib.svf_run(fmt, 2, [(0, spec("lowpass", 0.1))], x)
    again = lib.svf_run(fmt, 2, [(0, spec("lowpass", 0.1))], level_in)
    stays[(fmt, str(bad))] = (bool(np.isfinite(y[19])), bool(not np.any(np.isfinite(y[24:]))),
                              bool(np.all(np.isfinite(again))))
    ax.step(np.arange(400), np.concatenate((np.isfinite(y), np.isfinite(again))) + 0.03 * offset, where="post",
            label=f"{fmt}, a {bad} at frame 20")
figures.mark_x(ax, 200, "reset()")
ax.set_yticks([0, 1], ["not finite", "finite"])
ax.set_xlabel("frame")
ax.set_title("A non-finite input stays in the states until reset()")
ax.legend(loc="center left")
plt.show()
for (fmt, bad), (before, after, reset) in stays.items():
    print(f"{fmt}, a {bad} at frame 20: finite before it {before}; not finite from frame 24 on {after}; "
          f"finite after reset() {reset}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U06)
assert all(all(v) for v in stays.values())
```

The audio path calls no function of the maths library, and `svf.h` does not include `<cmath>`.
Two images hold that to the linker (choice B): pull request 1's, which links
`svf_design<float, 4>::make()` and a `float` stage with a ramp and nothing else, gated to no
software double; and pull request 3's probe of the stage alone, from a table.


## 10. Fixed point

Fixed point is new design, and `PLAN.md` asks that each choice be measured before it is made.
The audit found the first candidate's q15 column unable to keep its promises (states 9 bits below
the sample: steps that settled a bit off, shelves resting off zero, limit cycles at a high Q), its
headroom rule not a bound, a +24 dB shelf outside its words, its ramp a jump at low frequencies
and a wrapped state able to ring for good. This section is the design after choices F to I: one
kernel for q15, q31 and Q4.27 on 64-bit states, which pull request 2 measured (10.8, 10.9), and
then q15 on 32-bit states, measured for P1 (10.10) and built (10.11). The model's integer kernel,
`Fixed`, kept below as the prototype it was and widened to the 32-bit word, is the C++'s bit for
bit in all three formats as built.

### 10.1 Why not the biquad's ladder

`detail/iir_fixed.h` keeps a direct form's joints at the sample's precision with guard bits and
truncates once a section. This form multiplies its own states by `g`, which at the lowest corner
is the value the cell below prints: an integrator whose step `g v1` is below half the state's
last bit does not move, and a filter whose states are as coarse as its samples stalls short of
its input. So the states are wider than the sample by more than `g`'s smallest value takes away,
in every format.

```{code-cell} ipython3
print(f"g at 1e-4 of the rate: {math.tan(math.pi * 1e-4):.2e}, {-math.log2(math.tan(math.pi * 1e-4)):.1f} bits below 1")
```

### 10.2 The words

One kernel for all three formats (choice F), over a state word that is 64 bits for q31 and Q4.27
and, since P1, 32 bits for q15 (10.11). The words are the same in all three: `g`, `k`, `m0`, `m1`,
`m2` in Q5.26 and `a1`, `a2` in Q1.30, each an `int32_t`, and a product is a word times a state,
summed exactly (10.3). What the C++ holds, format by format, "full scale" being the format's own
range (1 in q15 and q31, 16 in Q4.27):

```{code-cell} ipython3
LAYOUT = {fmt: lib.svf_layout(fmt) for fmt in FIXED}
SAMPLE_BITS = {"q15": 16, "q31": 32, "q4_27": 32}
for fmt, lay in LAYOUT.items():
    lay["above"] = lay["state_bits"] - SAMPLE_BITS[fmt] - lay["below"]
    print(f"{fmt:6s} states in int{lay['state_bits']}_t, {lay['below']} bits below the sample's last and {lay['above']} above "
          f"its full scale ({2 ** lay['above']} full scales); a state saturates at {lay['state_limit']:g} full scales and a "
          f"joint at {lay['joint_limit']:g}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
assert [LAYOUT[f]["below"] for f in FIXED] == [10, 24, 24] and [LAYOUT[f]["above"] for f in FIXED] == [6, 8, 8]
assert all(LAYOUT[f]["state_limit"] == 180 / 256 * 2 ** LAYOUT[f]["above"] for f in FIXED)
assert all(LAYOUT[f]["joint_limit"] == 64 / 256 * 2 ** LAYOUT[f]["above"] for f in FIXED)
```

`g` below 32 is a corner up to the part of the rate the cell below prints, and a high shelf's own
`g`, which is `g sqrt(A)`, somewhat lower at +24 dB. The mixes below 32 (choice H) admit that
shelf, whose middle mix the audited Q4.27 words did not hold, from the Q the cell prints up, and
a bell from a lower one. `a1` is in (0, 1), and `a2 = g a1` is at most `1 / (2 + k)`, below 1/2,
so both fit Q1.30.

```{code-cell} ipython3
a24 = 10.0 ** (24.0 / 40.0)


def lowest_q(response, f=0.01):
    """The least Q at which the C++'s q31 make() takes a +24 dB `response` at `f`: by bisection."""
    lo, hi = 0.01, 2.0
    for _ in range(40):
        mid = math.sqrt(lo * hi)
        lo, hi = (lo, mid) if not isinstance(made("q31", response, f, 1, mid, gain_db=24.0), str) else (mid, hi)
    return hi


shelf = made("q31", "high_shelf", 0.1, 1, 0.7071, gain_db=24.0)
shelf_from, bell_from = lowest_q("high_shelf"), lowest_q("bell")
print(f"g below 32: a corner up to {math.atan(32.0) / math.pi:.4f} of the rate (tan(0.49 pi) is {math.tan(0.49 * math.pi):.1f}); "
      f"a high shelf of +24 dB, whose own g is g sqrt(A), up to {math.atan(32.0 / math.sqrt(a24)) / math.pi:.4f}")
print(f"the C++'s high shelf of +24 dB at Q 0.7071: its middle mix {shelf['words'][0][3]:.2f}")
print(f"the C++'s make() in q31 takes a high shelf of +24 dB from Q {shelf_from:.3f} and a bell from Q {bell_from:.3f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
assert 16.0 < abs(shelf["words"][0][3]) < 32.0 and bell_from < shelf_from < 0.7071
```

Q5.26 is what `g` costs at low corners: at 1e-4 of the rate its word is the one the cell prints,
so the corner is right only to the part of itself printed beside `float`'s. Against the ideal
design that is the larger error (10.3).

```{code-cell} ipython3
low_g = made("q31", "lowpass", 1e-4)["rows"][0][0]
low_f = math.atan(low_g / 2.0 ** 26) / math.pi
float_g = made("float", "lowpass", 1e-4)["rows"][0][0]
float_off = abs(float_g - math.tan(math.pi * 1e-4)) / math.tan(math.pi * 1e-4)
print(f"g at 1e-4 of the rate is the word {low_g:,.0f}: a word's rounding moves the corner by up to {0.5 / low_g:.1e} of "
      f"itself, this one by {abs(low_f - 1e-4) / 1e-4:.1e}; float's g is off by {float_off:.1e}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
assert abs(low_f - 1e-4) / 1e-4 <= 0.5 / low_g and float_off < 0.01 * 0.5 / low_g
```

### 10.3 The kernel

With `rnd(v, n)` a right shift by `n` rounded half up, `sat(v, L)` a clamp to `+-L`, `S` and `X`
the state's and the joint's limits (10.2) and `u` the bits below the sample:

```
v0  = sample << u                        # the first section; a later one takes the joint
v3  = v0 - ic2
v1  = rnd(a1 ic1 + a2 v3, 30)
v2  = clamp to the word (ic2 + rnd(g v1, 26))
ic1 = sat(2 v1 - ic1, S)
ic2 = sat(2 v2 - ic2, S)
acc = m0 v0 + m1 v1 + m2 v2              # exact, 26 fraction bits below the state's
joint = sat(rnd(acc, 26), X)             # between two sections
out   = saturate to the sample (rnd(acc, 26 + u))     # the last section
```

Two roundings a section a frame and one more at its output, each of a full-width sum, half up.
Every shift of a signed value is `shift_right` (DEV-007). The sums are exact with no 128-bit type.
`detail/iir_fixed.h`'s `wide_accumulator` was to be extended for them; pull request 2 found its
limbs the wrong shape, since every product over a 64-bit state is an int32 word times an int64,
and wrote the kernel's own, `svf_sum` in `detail/svf_kernel.h`: a sum `high 2^32 + low` of two
int64, each product formed from two of int32 x int32 (the state's high word, read from the
unsigned word so that a 32-bit target keeps each product 32 x 32, and its low word read as
signed, with the one correction that makes exact), `low` carried into `high` after two products,
rounded half up at any shift from 1 to 66. Over a 32-bit state every product is int32 x int32 and
every sum exact in an int64, `svf_sum64`. `wide_accumulator` and the biquad's kernel are
unchanged.

The prototype, and the C++ against it, from rest and from random states within the limit, under
full-scale noise and a full-scale square wave at the corner, cascades among them:

```{code-cell} ipython3
# The model, in Python's integers: the fixed-point kernel as the design measured it before pull
# request 2 built it, kept as that prototype and widened to the 32-bit word q15 runs on since P1.
# Not the library's: the library's is detail/svf_kernel.h's fixed svf_frame and svf.h's `through`.
def rnd(v, shift):
    """v / 2^shift, rounded half up."""
    return (v + (1 << (shift - 1))) >> shift


class Fixed:
    """Section 10.3's kernel over a state word of `width` bits whose format's full scale stands
    `headroom` bits under its top; the words are given, as a stage holds them."""

    def __init__(self, sample_bits, width=64, headroom=8):
        self.sample_bits = sample_bits
        self.up = width - headroom - sample_bits                  # bits below the sample's last
        self.full = 1 << (width - 1 - headroom)                   # the format's full scale, in a state
        self.word = 1 << (width - 1)
        self.state = 180 << (width - 9)
        self.joint = 64 << (width - 9)

    @staticmethod
    def sat(v, limit):
        return max(-limit, min(limit, v))

    def frame(self, w, ic, v0):
        """One section, one frame: the new states in place, the output in the states' format, exactly."""
        g, k, m0, m1, m2, a1, a2 = w
        v3 = v0 - ic[1]
        v1 = rnd(a1 * ic[0] + a2 * v3, 30)
        v2 = self.sat(ic[1] + rnd(g * v1, 26), self.word - 1)
        ic[0] = self.sat(2 * v1 - ic[0], self.state)
        ic[1] = self.sat(2 * v2 - ic[1], self.state)
        return m0 * v0 + m1 * v1 + m2 * v2

    def run(self, ws, x, ic=None):
        """The cascade of words `ws` over raw samples `x`, from states `ic`: (raw outputs, states)."""
        ic = [list(s) for s in ic] if ic is not None else [[0, 0] for _ in ws]
        hi, lo = (1 << (self.sample_bits - 1)) - 1, -(1 << (self.sample_bits - 1))
        y = []
        for s in x:
            v0 = int(s) << self.up
            for i, w in enumerate(ws):
                acc = self.frame(w, ic[i], v0)
                if i < len(ws) - 1:
                    v0 = self.sat(rnd(acc, 26), self.joint)
            y.append(max(lo, min(hi, rnd(acc, 26 + self.up))))
        return y, ic


FX = {"q15": Fixed(16, 32, 6), "q31": Fixed(32), "q4_27": Fixed(32)}


def int_words(m):
    """A fixed design's words as the integers the stage holds."""
    return [tuple(int(v) for v in m["rows"][s]) + tuple(int(v) for v in m["derived"][s]) for s in range(len(m["rows"]))]


rng_fixed = np.random.default_rng(2)
bit_cases = [("lowpass", 1e-3, 1, 0.7071, 0.0, 0.0), ("bandpass", 0.01, 1, 20.0, 0.0, 0.0),
             ("high_shelf", 0.1, 1, 0.7071, 0.0, 24.0), ("lowpass", 0.3, 4, 0.7071, 0.9, 0.0),
             ("peak", 0.05, 2, 0.7071, 0.5, 0.0), ("notch", 0.45, 1, 30.0, 0.0, 0.0)]
bit_runs = bit_differ = 0
for fmt, fx in FX.items():
    top = (1 << (fx.sample_bits - 1)) - 1
    for response, f, sections, q, r, gain in bit_cases:
        m = made(fmt, response, f, sections, q, r, gain)
        if isinstance(m, str):
            continue
        ws = int_words(m)
        s = spec(response, f, q, r, gain_db=gain)
        drives = (rng_fixed.integers(-top - 1, top + 1, 1000), np.where((np.arange(1000) * f) % 1.0 < 0.5, top, -top - 1))
        for x in drives:
            for ic in (None, [[int(v) for v in rng_fixed.integers(-fx.state, fx.state + 1, 2)] for _ in range(sections)]):
                y, end = fx.run(ws, x, ic)
                c = lib.svf_trace(fmt, sections, [(0, s)], x.astype(np.float64),
                                  start=None if ic is None else np.array(ic, dtype=np.int64), every=len(x) - 1)
                bit_runs += 1
                bit_differ += (not np.array_equal(np.array(y, dtype=np.float64), c["y"])
                               or not np.array_equal(np.array(end, dtype=np.int64), c["states"][-1]))
print(f"the prototype against the C++, {bit_runs} runs over the three formats: outputs or end states differ in {bit_differ}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
assert bit_runs >= 60 and bit_differ == 0
```

**The output's sum is exact only if it fits.** With the input within the joint's limit, `v1`
within the bound below and `v2` within the word, `m0 v0 + m1 v1 + m2 v2` fits its sum where
`64 |m0| + 242 |m1| + 256 |m2|` is below 2^40 in the words, `2^14` full scales of the 64-bit
kernel's limits; mixes each just under 32, which 10.5's bounds allow, pass it. So `make()` and
`from_table()` also refuse, with `out_of_range` and `check::table_rejected`, mixes whose weighted
sum is 2^40 or more in the words, and a mix of -32, whose magnitude no word holds. No response
within its bounds reaches it; the heaviest, a high shelf of +24 dB whose middle mix is near 32,
weighs what the cell prints. The refusal is for a table's words.

```{code-cell} ipython3
heaviest = 0.0
for q in (shelf_from, 0.5, 0.7071, 2.0, 10.0, 100.0):
    for f in (1e-3, 0.01, 0.1, 0.4):
        m = made("q31", "high_shelf", f, 1, q, gain_db=24.0)
        if not isinstance(m, str):
            g, k, m0, m1, m2, a1, a2 = m["words"][0]
            heaviest = max(heaviest, 64 * abs(m0) + 242 * abs(m1) + 256 * abs(m2))
print(f"the heaviest high shelf of +24 dB the C++ makes weighs {heaviest:,.0f} full scales, of {2.0 ** 14:,.0f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
assert heaviest < 2.0 ** 14
```

**The two states saturate** (choice G), at `S` full scales, and the joint at `X`. Those two
limits are what keep every node in its word with no further check:

- `|v3| <= X + S`;
- `|v1| <= a1 S + a2 (S + X) = (S + g (S + X)) / (1 + g (g + k))`, whose largest over `g` is at
  `k` 0;
- `v2` can pass the word, and is clamped to it: where it does, `2 v2 - ic2` is past `S` either
  way, so the state that results is the same;

all below the word's top, which the cell prints in full scales. The audit level checks it a
frame.

```{code-cell} ipython3
node_bounds = {}
gs = np.linspace(0.0, 32.0, 320001)
for fmt in ("q15", "q31"):
    big_s, big_x, word = LAYOUT[fmt]["state_limit"], LAYOUT[fmt]["joint_limit"], 2.0 ** LAYOUT[fmt]["above"]
    v1 = (big_s + gs * (big_s + big_x)) / (1.0 + gs * gs)
    node_bounds[fmt] = (big_s + big_x, float(v1.max()), word, big_s)
    print(f"{fmt}: |v3| within {big_s + big_x:g}, |v1| within {v1.max():.1f} at g {gs[v1.argmax()]:.3f}; the word "
          f"{word:g} full scales, and 2 x {word:g} - {big_s:g} past {big_s:g}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
assert all(v3 < word and v1 < word and 2 * word - s > s for v3, v1, word, s in node_bounds.values())
```

**A saturated filter comes back.** A state that wraps can lock a section into a full-scale
oscillation that never ends, which the audit showed of the first candidate. A state that
saturates cannot: with zero input the exact kernel never raises `ic1^2 + ic2^2` (2.2's fourth
property), and a clamp never raises the magnitude of what it clamps, so the sum does not grow
through saturation either, and falls as it does without. The C++, each format, from states
anywhere within the limit with zero input, and driven into its limit by full-scale noise and by a
full-scale square wave at the corner and then given zero input:

```{code-cell} ipython3
came_back = {}
for fmt, fx in FX.items():
    top = (1 << (fx.sample_bits - 1)) - 1
    stuck = runs = 0
    for _ in range(20):
        start = np.array([rng_fixed.integers(-fx.state, fx.state + 1, 2)], dtype=np.int64)
        st = lib.svf_trace(fmt, 1, [(0, spec("lowpass", 0.01, 30.0))], np.zeros(40000), start=start, every=39999)["states"]
        stuck += int(np.max(np.abs(st[-1]))) > fx.full >> 8
        runs += 1
    loud = driven = 0
    for response, f, q in (("lowpass", 0.01, 30.0), ("bandpass", 0.3, 20.0), ("lowpass", 0.45, 4.0), ("highpass", 0.49, 1.0)):
        m = made(fmt, response, f, 1, q)
        if isinstance(m, str):
            continue
        for drive in (rng_fixed.choice([top, -top - 1], 6000), np.where((np.arange(6000) * f) % 1.0 < 0.5, top, -top - 1)):
            x = np.concatenate((drive, np.zeros(m["tail_frames"] + 64))).astype(np.float64)
            loud += bool(np.any(lib.svf_run(fmt, 1, [(0, spec(response, f, q))], x)[-64:] != 0))
            driven += 1
    came_back[fmt] = (runs, stuck, driven, loud)
    print(f"{fmt}: {runs} runs from random states within the limit, not decayed in {stuck}; {driven} runs driven into the "
          f"limit then given zero input for the tail, not back at 0 in {loud}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
assert all(v[1] == 0 and v[3] == 0 and v[2] >= 6 for v in came_back.values())
```

The sweep the rest of this section reads runs the C++'s fixed stages over grids too long for the
default run (`fixed`, on the data path): the error against the model of the words and against the
ideal design, the steps, q15's lowest corners, the accepted set and its edge on its worst input,
what the frames past the practical tail hold of the count, the ramp's reciprocal and the residue.

```{code-cell} ipython3
def words_model(ws, x):
    """The model, in double: the kernel over a fixed design's words as numbers, unrounded."""
    words = [tuple(v / 2.0 ** 26 for v in w[:5]) + tuple(v / 2.0 ** 30 for v in w[5:]) for w in ws]
    ic = [[0.0, 0.0] for _ in words]
    y = np.empty(len(x))
    for n, v0 in enumerate(x.tolist()):
        for (g, k, m0, m1, m2, a1, a2), s in zip(words, ic):
            v1 = a1 * s[0] + a2 * (v0 - s[1])
            v2 = s[1] + g * v1
            s[0], s[1] = 2.0 * v1 - s[0], 2.0 * v2 - s[1]
            v0 = m0 * v0 + m1 * v1 + m2 * v2
        y[n] = v0
    return y


UNIT = {"q15": 2.0 ** 15, "q31": 2.0 ** 31, "q4_27": 2.0 ** 27}
TOP = {"q15": 32767, "q31": 2 ** 31 - 1, "q4_27": 2 ** 31 - 1}
ONE_CORNERS = (0.01, 0.1, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.48, 0.49)
FEW_CORNERS = (0.01, 0.1, 0.25, 0.4)
TABLE_QS = (1, 2, 4, 6, 8, 10, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100)
TABLE_RESONANCES = (0.0, 0.5, 0.7, 0.8, 0.85, 0.9, 0.92, 0.94, 0.95, 0.96, 0.97, 0.98, 1.0)
CASCADES = ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak")
Q15_CORNERS = (1e-4, 2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 0.01, 0.02, 0.05, 0.1, 0.2, 0.4)
Q15_KINDS = (("lowpass", 0.7071, 0.0), ("lowpass", 10.0, 0.0), ("highpass", 0.7071, 0.0), ("highpass", 10.0, 0.0),
             ("bandpass", 0.7071, 0.0), ("bandpass", 10.0, 0.0), ("peak", 0.7071, 0.0), ("peak", 10.0, 0.0),
             ("notch", 0.7071, 0.0), ("notch", 10.0, 0.0), ("allpass", 0.7071, 0.0), ("allpass", 10.0, 0.0),
             ("bell", 1.0, 24.0), ("low_shelf", 0.7071, 24.0), ("high_shelf", 0.7071, 24.0))


def error_cases(fmt):
    """The battery's cases for the error against the ideal design: q15's sharpest are at Q 20 and 30."""
    narrow = fmt == "q15"
    return [("lowpass", 1e-4, 0.7071, 0.0), ("lowpass", 1e-4, 20.0 if narrow else 50.0, 0.0),
            ("lowpass", 1e-4, 30.0 if narrow else 100.0, 0.0), ("lowpass", 1e-3, 30.0 if narrow else 100.0, 0.0),
            ("bandpass", 1e-3, 4.0, 0.0), ("peak", 0.01, 20.0, 0.0), ("highpass", 0.1, 0.5, 0.0),
            ("notch", 0.1, 10.0, 0.0), ("bell", 0.25, 2.0, 12.0), ("lowpass", 0.4, 0.7071, 0.0)]


def largest_accepted(fmt, response, f, values, sections=1, gain_db=0.0):
    """The largest of `values` (Qs at one section, resonances at more) that the C++'s make() takes, or -1."""
    for v in sorted(values, reverse=True):
        m = (made(fmt, response, f, 1, v, gain_db=gain_db) if sections == 1
             else made(fmt, response, f, sections, resonance=v))
        if not isinstance(m, str):
            return v
    return -1


def worst_reach(fmt, f, q):
    """The largest state, in full scales, of a one-section low-pass driven by the input that reaches
    each state most: full scale with the sign of that state's impulse response, reversed, over the
    practical tail; the impulse response the stage's own, as the battery's is."""
    m = made(fmt, "lowpass", f, 1, q)
    n = m["practical_tail_frames"]
    full = 2.0 ** (SAMPLE_BITS[fmt] - 1 + LAYOUT[fmt]["below"])
    impulse = np.zeros(n)
    impulse[0] = TOP[fmt]
    h = lib.svf_trace(fmt, 1, [(0, spec("lowpass", f, q))], impulse)["states"][:, 0, :]
    reach = 0.0
    for j in (0, 1):
        x = np.where(h[::-1, j] >= 0, float(TOP[fmt]), float(-TOP[fmt] - 1))
        st = lib.svf_trace(fmt, 1, [(0, spec("lowpass", f, q))], x)["states"][:, 0, :]
        reach = max(reach, float(np.max(np.abs(st))) / full)
    return reach


def fixed_sweep():
    out = {}
    rng = np.random.default_rng(4)
    # The error, in dB of 1, against the model of the words and against the ideal design (the C++'s double stage).
    errors = []
    for fmt in FIXED:
        for response, f, q, gain in error_cases(fmt):
            tone = 0.98713 * f
            ideal = made("double", response, f, 1, q, gain_db=gain)
            level = 0.5 / max(1.0, float(np.max(np.abs(response_of(ideal["words"], [tone])))))
            settle = int(5.0 * q / (math.pi * f))
            frames = settle + max(32768, int(8.0 / f))
            x = np.round(level * UNIT[fmt] * np.sin(2.0 * math.pi * tone * np.arange(frames)))
            s = spec(response, f, q, gain_db=gain)
            y = lib.svf_run(fmt, 1, [(0, s)], x) / UNIT[fmt]
            want_words = words_model(int_words(made(fmt, response, f, 1, q, gain_db=gain)), x / UNIT[fmt])
            want_ideal = lib.svf_run("double", 1, [(0, s)], x / UNIT[fmt])
            rms = lambda e: float(np.sqrt(np.mean(e[settle:] ** 2)))
            errors.append([fmt, response, f, q, db(rms(y - want_words)), db(rms(y - want_ideal))])
    out["errors"] = errors
    # Steps held for the tail, in q31 and Q4.27: settled on the input's own value, or not.
    steps = []
    for fmt in ("q31", "q4_27"):
        top = TOP[fmt]
        levels = [top, -top - 1, 1, -1, 327, -7345] + [int(v) for v in rng.integers(-top - 1, top + 1, 2)]
        wrong = runs = 0
        for f in (1e-4, 1e-3):
            for sections, q in ((1, 0.5), (1, 0.7071), (1, 1.0), (4, 0.7071)):
                m = made(fmt, "lowpass", f, sections, q)
                for level in levels:
                    y = lib.svf_run(fmt, sections, [(0, spec("lowpass", f, q))],
                                    np.full(m["tail_frames"] + 64, float(level)))
                    wrong += bool(np.any(y[-64:] != level))
                    runs += 1
        steps.append([fmt, runs, wrong])
    out["steps"] = steps
    # q15's lowest corners, as the battery finds them (CAT-SVF-030): each kind's step miss and rest
    # after noise, by corner, in the last bit; None where make() refuses.
    levels15 = (32767, -32768, 1, -1, 327, -7345, 12345, -23456)
    noise = rng.integers(-32768, 32768, 8192).astype(np.float64)
    table15 = []
    for response, q, gain in Q15_KINDS:
        row = []
        for f in Q15_CORNERS:
            m = made("q15", response, f, 1, q, gain_db=gain)
            if isinstance(m, str):
                row.append(None)
                continue
            s = spec(response, f, q, gain_db=gain)
            rest_sum = int(m["rows"][0][2]) + int(m["rows"][0][4])
            miss = 0
            for level in levels15:
                want = max(-32768, min(32767, rnd(rest_sum * level, 26)))
                y = lib.svf_run("q15", 1, [(0, s)], np.full(m["tail_frames"] + 256, float(level)))
                miss = max(miss, int(np.max(np.abs(y[m["tail_frames"]:] - want))))
            z = lib.svf_run("q15", 1, [(0, s)], np.concatenate((noise, np.zeros(2 * m["tail_frames"] + 1024))))
            row.append([miss, int(np.max(np.abs(z[len(noise) + m["tail_frames"]:])))])
        table15.append(row)
    out["q15_corners"] = table15
    # The accepted set, from the C++'s make(), and its edge at one section on its worst input.
    accepted, edge = {}, {}
    for fmt in ("q31", "q15"):
        acc = {"one": [largest_accepted(fmt, "lowpass", f, TABLE_QS) for f in ONE_CORNERS]}
        for response in ("bell", "low_shelf", "high_shelf"):
            acc[response] = [largest_accepted(fmt, response, f, TABLE_QS, gain_db=24.0) for f in FEW_CORNERS]
        for sections in (2, 4):
            acc[str(sections)] = [[largest_accepted(fmt, r, f, TABLE_RESONANCES, sections) for f in FEW_CORNERS]
                                  for r in CASCADES]
        accepted[fmt] = acc
        edge[fmt] = [[f, q, worst_reach(fmt, f, q)] for f, q in zip(ONE_CORNERS, acc["one"]) if f != 0.2 and f != 0.35]
    out["accepted"], out["edge"] = accepted, edge
    # The model, in double: what the frames past a q31 design's practical tail hold of each state's whole sum.
    past = []
    for response, f, sections, q, r in (("lowpass", 0.01, 1, 0.5, 0.0), ("lowpass", 0.01, 1, 20.0, 0.0),
                                        ("bandpass", 0.25, 1, 80.0, 0.0), ("lowpass", 0.01, 4, 0.7071, 0.9),
                                        ("peak", 0.1, 2, 0.7071, 0.5), ("allpass", 0.4, 4, 0.7071, 0.0)):
        frames = made("q31", response, f, sections, q, r)["practical_tail_frames"]
        impulse = np.zeros(8 * frames + 64)
        impulse[0] = 1.0
        st = lib.svf_trace("double", sections, [(0, spec(response, f, q, r))], impulse)["states"]
        whole = np.sum(np.abs(st), axis=0)
        counted = np.sum(np.abs(st[:frames]), axis=0)
        past.append(float(np.max((whole - counted) / whole)))
    out["past_tail"] = max(past)
    # The ramp's reciprocal, frame by frame, in q31, against the exact quotient.
    worst_ramp, seeded, divided = 0.0, 0, 0
    for _ in range(120):
        f0, f1 = 10.0 ** rng.uniform(-4.0, math.log10(0.45), 2)
        q0, q1 = 10.0 ** rng.uniform(math.log10(0.5), math.log10(20.0), 2)
        frames = int(2.0 ** rng.uniform(0.0, 14.0))
        w = lib.svf_trace("q31", 1, [(0, spec("lowpass", f0, q0)), (1, spec("lowpass", f1, q1, ramp_frames=frames))],
                          np.zeros(frames + 1), words=True, states=False)["words"][:, 0, :]
        d_before = (1 << 52) + int(w[0, 0]) * (int(w[0, 0]) + int(w[0, 1]))
        for g, k, a1 in zip(w[1:, 0].tolist(), w[1:, 1].tolist(), w[1:, 5].tolist()):
            d = (1 << 52) + int(g) * (int(g) + int(k))
            if abs(d - d_before) <= d_before >> 8:
                seeded += 1
            else:
                divided += 1
            worst_ramp = max(worst_ramp, abs(float(Fraction(int(a1)) - Fraction(1 << 82, d))))
            d_before = d
    out["ramp_reciprocal"] = [worst_ramp, seeded, divided]
    # The residue make() reports, over designs across the range.
    residues = {fmt: [] for fmt in FIXED}
    designs = [(r, f, 1, q, 0.0, 0.0) for r in ("lowpass", "highpass", "bandpass", "peak")
               for f in (1e-4, 1e-3, 0.01, 0.1, 0.4) for q in (0.5, 0.7071, 5.0, 30.0, 100.0)]
    designs += [("lowpass", f, 4, 0.7071, 0.9, 0.0) for f in (1e-4, 1e-3, 0.01, 0.1, 0.4)]
    designs += [("low_shelf", f, 1, 0.7071, 0.0, 24.0) for f in (2e-4, 1e-3, 0.01, 0.1, 0.4)]
    for response, f, sections, q, r, gain in designs:
        for fmt in FIXED:
            m = made(fmt, response, f, sections, q, r, gain)
            if not isinstance(m, str):
                residues[fmt].append([response, f, sections, q, m["flush_residue"]])
    out["residues"] = residues
    return out


fixed_found = design.sweep("fixed", fixed_sweep)
```

**Its error.** Against a double model of the design's own rounded words, the stage's error is
its output's rounding; against the *ideal* design, the card's row in `double`, it is the words'
(CAT-SVF-022, and CAT-SVF-023, a limit). The sweep runs the battery's cases, a tone at 0.98713 of
the corner whose ideal output is half of 1, from the lowest corner to 0.4 of the rate, q15's
sharpest at Q 20 and 30 where the others' are at 50 and 100.

```{code-cell} ipython3
:alt: Each fixed-point format's error against the ideal design, design by design, at the level of its words' rounding
by_format = {fmt: [e for e in fixed_found["errors"] if e[0] == fmt] for fmt in FIXED}
rounding = {fmt: db(1.0 / (UNIT[fmt] * math.sqrt(12.0))) for fmt in FIXED}
for fmt, rows in by_format.items():
    worst = max(rows, key=lambda r: r[5])
    print(f"{fmt}: against the model of its words {min(r[4] for r in rows):.1f} to {max(r[4] for r in rows):.1f} dB of 1, "
          f"rounding alone {rounding[fmt]:.1f}; against the ideal design at worst {worst[5]:.1f} ({worst[1]} at {worst[2]} "
          f"and Q {worst[3]:g})")
fig, ax = plt.subplots(figsize=(6.8, 3.4))
for offset, fmt in enumerate(FIXED):
    ax.plot(np.arange(len(by_format[fmt])) + 0.2 * (offset - 1), [r[5] for r in by_format[fmt]], "o", label=fmt)
ax.set_xticks(np.arange(len(by_format["q31"])), [f"{r[1]}\n{r[2]:g}, Q {r[3]:g}" for r in by_format["q31"]], fontsize=6)
ax.set_ylabel("error against the ideal design (dB of 1)")
ax.set_title("Against the ideal design the error is the words' (q15's sharpest Qs are 20 and 30)")
ax.legend()
plt.show()
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
for fmt, rows in by_format.items():
    # The battery's floor: half a dB over rounding where the states hold 24 bits below the sample, 1.5 in q15.
    design.bounded(f"{fmt}: against the model of its words, dB over rounding", max(r[4] for r in rows) - rounding[fmt],
                   1.5 if fmt == "q15" else 0.5, "{:.2f}")
    design.bounded(f"{fmt}: against the ideal design, dB of 1", max(r[5] for r in rows), -76.0, "{:.1f}")
```

**A step settles on its input, exactly**, in q31 and Q4.27: low-passes at 1e-4 and 1e-3 of the
rate, Q 0.5, 0.7071 and 1 and four sections, steps of full scale either way, of the last bit
either way, of 327 and -7345 (two the audit found a bit off in its q15) and two random levels,
each held for the design's tail. In q15 it does from each response's lowest corner (CAT-SVF-030,
a limit): for each kind the cell gives that corner and, below it, the most a step misses by and
the output rests at after noise, in the sample's last bit, held to the card's table as the
battery holds them; the figure draws each corner's.

```{code-cell} ipython3
:alt: A grid of q15's larger miss, a step's or the rest after noise, in last bits, by response and corner
for fmt, runs, wrong in fixed_found["steps"]:
    print(f"{fmt}: {runs} steps held for the tail, not settled exactly on the input in {wrong}")
lowest15, below15 = {}, {}
grid15 = np.full((len(Q15_KINDS), len(Q15_CORNERS)), np.nan)
for i, (kind, row) in enumerate(zip(Q15_KINDS, fixed_found["q15_corners"])):
    lowest, broken, miss, rest = 0.0, False, 0, 0
    for j in reversed(range(len(Q15_CORNERS))):        # from the top down, as the battery walks them
        cell = row[j]
        if cell is None:
            broken = True
            continue
        grid15[i, j] = max(cell)
        if cell != [0, 0]:
            broken, miss, rest = True, max(miss, cell[0]), max(rest, cell[1])
        elif not broken:
            lowest = Q15_CORNERS[j]
    lowest15[kind], below15[kind] = lowest, (miss, rest)
    print(f"q15 {kind[0]:10s} Q {kind[1]:<6g} {kind[2]:+3.0f} dB: from {lowest:<7g} below it a miss of {miss} and a rest of {rest}")
fig, ax = plt.subplots(figsize=(6.8, 4.2))
ax.imshow(np.log2(1.0 + grid15), aspect="auto", cmap="Blues")
for i in range(grid15.shape[0]):
    for j in range(grid15.shape[1]):
        if not np.isnan(grid15[i, j]):
            ax.text(j, i, f"{grid15[i, j]:.0f}", ha="center", va="center", fontsize=6)
ax.set_xticks(range(len(Q15_CORNERS)), [f"{c:g}" for c in Q15_CORNERS], fontsize=6)
ax.set_yticks(range(len(Q15_KINDS)), [f"{r} Q {q:g}" + (f" {g:+.0f} dB" if g else "") for r, q, g in Q15_KINDS], fontsize=6)
ax.set_xlabel("corner (of the rate)")
ax.set_title("q15: the larger of a step's miss and the rest after noise, in the last bit")
plt.show()
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03, CAT-SVF-DESIGN-U05)
assert all(wrong == 0 for _, _, wrong in fixed_found["steps"])
# CAT-SVF-030's table: each kind's lowest corner, and the most a step misses by and the output rests at below it.
CARD_030 = {("lowpass", 0.7071, 0.0): (1e-3, 2, 1), ("lowpass", 10.0, 0.0): (5e-4, 2, 1),
            ("highpass", 0.7071, 0.0): (5e-4, 2, 2), ("highpass", 10.0, 0.0): (5e-4, 2, 2),
            ("bandpass", 0.7071, 0.0): (5e-4, 2, 2), ("bandpass", 10.0, 0.0): (5e-4, 2, 1),
            ("peak", 0.7071, 0.0): (1e-3, 4, 3), ("peak", 10.0, 0.0): (1e-3, 3, 3),
            ("notch", 0.7071, 0.0): (5e-4, 2, 2), ("notch", 10.0, 0.0): (1e-4, 0, 0),
            ("allpass", 0.7071, 0.0): (1e-3, 4, 4), ("allpass", 10.0, 0.0): (1e-4, 0, 0),
            ("bell", 1.0, 24.0): (2e-3, 6, 2), ("low_shelf", 0.7071, 24.0): (0.01, 15, 19),
            ("high_shelf", 0.7071, 24.0): (5e-3, 12, 13)}
for kind, (corner, miss, rest) in CARD_030.items():
    assert 0.0 < lowest15[kind] <= corner, kind
    assert below15[kind][0] <= miss + 1 and below15[kind][1] <= rest + 2, (kind, below15[kind])
```

The battery's noise is its own generator's, so the rests below a corner here are the same kind
of number and may differ from the card's by a bit or two; the corners are the card's.

### 10.4 The reciprocal

`a1 = 1 / (1 + g (g + k))` is needed where the design is made and on each frame of a ramp.

**Made once** (the designer, `from_table`): `d = 2^52 + g (g + k)`, exact in 52 fraction bits since
both words are Q5.26, and below 2^63; a 32-bit quotient `r = 2^50 / (d >> 32)`; one Newton step in
exact products, `r <- (r (2^83 - d r)) >> 82`, which are up to 115 bits and are formed in the same
limbs, in a constant expression where `from_table()` asks. `a2 = rnd(g a1, 26)`. The C++'s, over
random words from 1e-4 of the rate to `g` of 32 and `k` from 1/100 to 16, against the exact
quotient, and the words' damping against an eighth of `2 k a2`:

```{code-cell} ipython3
g_lo, k_lo = math.log2(math.tan(math.pi * 1e-4) * 2 ** 26), math.log2(K_MIN * 2 ** 26)
gq = (2.0 ** rng_fixed.uniform(g_lo, 31.0, 20000)).astype(np.int64)
kq = (2.0 ** rng_fixed.uniform(k_lo, 30.0, 20000)).astype(np.int64)
dq = lib.svf_divisor(gq, kq)
rq = lib.svf_reciprocal(dq)
errors = [float(Fraction(int(r)) - Fraction(1 << 82, int(d))) for r, d in zip(rq, dq)]
bad_damping = 0
for g, k, r in zip(gq.tolist(), kq.tolist(), rq.tolist()):
    a2 = rnd(g * r, 26)
    x = 2 * (((1 << 30) - r) * (1 << 26) - g * a2)
    bad_damping += not (x > 0 and abs(x - 2 * k * a2) * 8 <= 2 * k * a2)
print(f"the reciprocal made once, {len(gq):,} random words: from {min(errors):+.4f} to {max(errors):+.4f} of Q1.30's last "
      f"bit off the exact quotient; the words' damping outside an eighth of 2 k a2 in {bad_damping}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U04)
assert -1.001 <= min(errors) and max(errors) <= 0.0 and bad_damping == 0      # the requirement's bound, 1.001
```

**Followed through a ramp** without a divide a frame, as D58 asks: where this frame's `d` is
within `d >> 8` of the frame before's, two Newton steps from the frame before's `a1`; otherwise
the first way. The test is made every frame, on the two `d`s, and costs a subtraction and a
comparison. Through random ramps of 1 to 16,384 frames between random ends, the C++'s q31 stage
read frame by frame:

```{code-cell} ipython3
worst_ramp, seeded, divided = fixed_found["ramp_reciprocal"]
print(f"the ramp's reciprocal through 120 random ramps in q31, {seeded + divided:,} frames: within {worst_ramp:.2f} of Q1.30's "
      f"last bit of the exact quotient; {seeded:,} frames by the two steps ({seeded / (seeded + divided):.0%}), "
      f"{divided:,} by the quotient")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U04)
design.bounded("the ramp's reciprocal, Q1.30's last bit", worst_ramp, 1.2, "{:.2f}")
assert seeded > 10 * divided
```

What each way costs on each core is 10.9's.

### 10.5 What `make()` accepts

For an input within full scale, the largest a state can reach is the sum of the magnitudes of the
impulse response from the stage's input to that state: the input that reaches it is the sign of
that response reversed. The audited design's rule (a sine's gain times a constant) was not a
bound, and its evidence, a square wave at the corner, was not the worst input. A closed form for
the sum that is tight for a cascade was looked for and not found: the product of each section's
own bound over-states a resonant cascade of four by two orders. So `make()` counts it (choice H):

- it runs the cascade's impulse response in the designer's `float`, from the words, over the
  frames of the design's practical tail, summing the magnitudes of each section's two states and
  of each joint, a block of 4,096 frames at a time into the totals; a state that falls below
  2^-100 is set to 0, which no sum can feel, so that a thread that does not flush to zero computes
  no subnormal through the long tails, which pull request 2 found many times slower on the host;
- it refuses, with `out_of_range`, a design in which a state's sum times `1 + 2^-10` passes the
  state's limit or a joint's passes the joint's.

The frames past the practical tail hold a negligible part of the sum over six designs, sharp and
stacked ones among them (the model, in `double`, below), which the `2^-10` covers a thousand
times. An accepted design therefore never saturates on an input within full scale, while it is
steady.

```{code-cell} ipython3
print(f"the model: the frames past the practical tail hold at most {fixed_found['past_tail']:.1e} of a state's whole sum; "
      f"2^-10 is {2.0 ** -10:.1e}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
design.bounded("the frames past the practical tail, of the sum, times 1000", 1000.0 * fixed_found["past_tail"], 2.0 ** -10,
               "{:.1e}")
```

**The cost** is the design's, not a constant: the frames of the practical tail times the
sections, `make()`'s count and the residue's responses (10.11) running over them. The C++'s
practical tails for the card's three examples, and the ratchet's count of each design's `make()`
(`bench/baselines.json`, 10.9 and 10.11), divided by them:

```{code-cell} ipython3
BASELINES = json.loads((design.ROOT / "bench" / "baselines.json").read_text())
CORES = {"m4-softfp": "M4, soft float", "m4f": "M4F", "m33": "M33", "m55": "M55", "hexagon": "Hexagon"}
count_frames = {name: made("q31", "lowpass", f, 1, q)["practical_tail_frames"]
                for name, f, q in (("short", 0.01, 0.7071), ("sharp", 0.01, 20.0), ("lowest", 1e-4, 100.0))}
print("the practical tails: " + ", ".join(f"{name} {n:,} frames" for name, n in count_frames.items()))
per_frame = {}
for key, core in CORES.items():
    counts = {name: BASELINES[key][f"callmax_design_svf_count_{name}"] for name in count_frames}
    per_frame[key] = (counts["lowest"] - counts["short"]) / (count_frames["lowest"] - count_frames["short"])
    print(f"  {core:15s} " + ", ".join(f"{name} {c:,}" for name, c in counts.items())
          + f"; a frame of the lowest {per_frame[key]:,.0f}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
assert count_frames["short"] < count_frames["sharp"] < count_frames["lowest"]
assert per_frame["m4-softfp"] > 10 * per_frame["m4f"]
```

At the lowest corners, and in software float, it is not something to do between two blocks. The
card states the count as a formula (the practical tail's frames times the sections), and a design
that must be made cheaply there is made ahead and kept as a table, which `from_table()` takes
without counting (4.2). This is the one place a design of this stage is not a few thousand
operations, and D58's sentence on the designer's cost says so.

**The accepted set** is the card's tables (CAT-SVF-DESIGN-028, a limit), from the C++'s own
`make()`: at one section, any response but a bell or a shelf (the states do not depend on the
mixes), the largest Q of the list the cell names that is accepted by corner; a bell's and two
shelves' at +24 dB; and at two and four sections the largest resonance of its list. A state's sum
is about `4 Q / pi` at low corners (8.4) and grows with `g` above a quarter of the rate, where
`ic2` carries `g` times the band-pass node; a bell's and a shelf's states are those of their own
`g` and `k`. q15's limits are a quarter of q31's and Q4.27's, whose words and count are one, and
its set smaller. Each one-section design at the set's edge, driven in the stage by its own worst
input, keeps its states within the limit (CAT-SVF-DESIGN-027).

```{code-cell} ipython3
:alt: The largest Q accepted at one section against the corner, for q31 and Q4.27 and for q15
acc = fixed_found["accepted"]
print(f"the Qs: {', '.join(str(q) for q in TABLE_QS)}; the resonances: {', '.join(f'{r:g}' for r in TABLE_RESONANCES)}")
for fmt in ("q31", "q15"):
    print(f"{fmt}: the largest Q at one section, by corner: "
          + ", ".join(f"{f:g} {q:g}" for f, q in zip(ONE_CORNERS, acc[fmt]["one"])))
    for response in ("bell", "low_shelf", "high_shelf"):
        print(f"  {response:10s} of +24 dB at {', '.join(f'{f:g}' for f in FEW_CORNERS)}: "
              f"{', '.join(f'{q:g}' for q in acc[fmt][response])}")
    for i, response in enumerate(CASCADES):
        print(f"  {response:9s} the largest resonance at two sections {', '.join(f'{r:g}' for r in acc[fmt]['2'][i])}; "
              f"at four {', '.join(f'{r:g}' for r in acc[fmt]['4'][i])}")
    top_edge = max(fixed_found["edge"][fmt], key=lambda e: e[2])
    print(f"  on its worst input an edge design's states reach at most {top_edge[2]:.1f} full scales of "
          f"{LAYOUT[fmt]['state_limit']:g}, {top_edge[2] / LAYOUT[fmt]['state_limit']:.3f} of it (a low-pass at {top_edge[0]} "
          f"and Q {top_edge[1]:g})")
fig, ax = plt.subplots(figsize=(6.4, 3.0))
for fmt in ("q31", "q15"):
    ax.semilogy(ONE_CORNERS, acc[fmt]["one"], "o-", label="q31 and Q4.27" if fmt == "q31" else fmt)
ax.set_xlabel("corner (of the rate)")
ax.set_ylabel("largest Q accepted")
ax.set_title("The accepted set at one section")
ax.legend()
plt.show()
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
# CAT-SVF-DESIGN-028's tables, as the battery holds them.
CARD_028 = {
    "q31": {"one": [100, 100, 100, 80, 80, 60, 40, 20, 8, 4],
            "bell": [25, 25, 20, 10], "low_shelf": [100, 100, 100, 70], "high_shelf": [100, 100, 60, 20],
            "2": [[1, 1, 1, 0.98]] * 3 + [[1, 1, 1, 1], [1, 1, 0.98, 0.96], [1, 1, 0.98, 0.96]],
            "4": [[1, 1, 1, 1]] * 4 + [[1, 1, 0.97, 0.92], [0.95, 0.95, 0.92, 0.85]]},
    "q15": {"one": [30, 30, 25, 20, 20, 15, 10, 4, 2, 1],
            "bell": [8, 8, 4, 2], "low_shelf": [30, 30, 30, 15], "high_shelf": [30, 25, 15, 4],
            "2": [[0.97, 0.97, 0.96, 0.92]] * 3 + [[1, 1, 1, 1], [0.96, 0.96, 0.94, 0.85], [0.95, 0.95, 0.92, 0.85]],
            "4": [[1, 1, 0.96, 0.92]] * 3 + [[1, 1, 1, 1], [0.92, 0.92, 0.85, 0.7], [0.8, 0.8, 0.7, 0]]}}
for fmt, card in CARD_028.items():
    for name, table in card.items():
        assert acc[fmt][name] == table, (fmt, name, acc[fmt][name])
    assert all(e[2] < LAYOUT[fmt]["state_limit"] for e in fixed_found["edge"][fmt])
```

**What acceptance does not cover.** A design is accepted at rest. While it ramps, and after a
jump, no bound on the states is proven (8.4), and an input past full scale, which Q4.27 can
carry, is past the premise. In each case the states saturate and the filter comes back (10.3):
that is the behaviour, and the card says so.

`make()` also refuses, with `out_of_range`, a `g` of 32 or more, a `k` or a mix of magnitude 32
or more, and a `g` or `k` that rounds to 0. `from_table()` checks the words' ranges and their
damping (4.2), by `check::table_rejected` or by not compiling.

### 10.6 The designer

A fixed-point design is made in `float` (O4): the row in `float` by section 5, rounded to the
words. The mixes that are exact in the formulas (0, 1, -1, -2) are exact in the words. `-k` in a
high-pass's or a notch's mix is the negation of the `k` word itself, not a second rounding, so
the numerator's zero is where the denominator's `k` puts it. A high shelf's `m2` word is `2^26`
less its `m0` word, so `m0 + m2` is 1 in the words and its gain at DC is 1 exactly; a low
shelf's `m0` is 1 exactly and so is its gain at half the rate.

```{code-cell} ipython3
exact_mixes = {}
for response in ("lowpass", "highpass", "notch", "high_shelf", "low_shelf"):
    exact_mixes[response] = [int(v) for v in made("q31", response, 0.05, 1, 0.7071, gain_db=9.0)["rows"][0]]
    print(f"{response:10s} the words g, k, m0, m1, m2: {exact_mixes[response]}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U04)
one = 1 << 26
assert exact_mixes["lowpass"][2:] == [0, 0, one]
assert exact_mixes["highpass"][2] == one and exact_mixes["highpass"][3] == -exact_mixes["highpass"][1]
assert exact_mixes["notch"][3] == -exact_mixes["notch"][1]
assert exact_mixes["high_shelf"][2] + exact_mixes["high_shelf"][4] == one and exact_mixes["low_shelf"][2] == one
```

The words' damping is computed from the three integers, exactly, and the forms of section 7 then
run in `float` from it.

**The tail and the residue** were first section 7.3's with the roundings in the flushes' place: a
frame has two roundings, each at most half the state's last bit, so the frame is the exact one
with at most 1 of those bits added to `ic1` and `g + 1` to `ic2`, and the same sums give a bound
on where the states rest and on what the output can then be. With 40 bits below the sample, as
q15 had on the 64-bit kernel, that bound was under half a bit for every design measured; with 24
it was not for a few. 10.11 replaced the bound and the exact tail in every fixed format by one of
the output from each rounding, under which the residue `make()` reports is 0 in q31 and Q4.27 at
every design the sweep makes, and in q15 from 0.1 of the rate up (CAT-SVF-DESIGN-030):

```{code-cell} ipython3
for fmt in FIXED:
    rs = fixed_found["residues"][fmt]
    nonzero = [r for r in rs if r[4] > 0]
    top = max(nonzero, key=lambda r: r[4]) if nonzero else None
    print(f"{fmt}: the residue over {len(rs)} designs is 0 in {len(rs) - len(nonzero)}"
          + (f"; the others at {', '.join(f'{f:g}' for f in sorted({r[1] for r in nonzero}))} of the rate, from "
             f"{min(r[4] for r in nonzero) * UNIT[fmt]:.0f} to {top[4] * UNIT[fmt]:.0f} of the sample's last bit, the largest "
             f"a {top[0]} at {top[1]:g} of {top[2]} section{'s' if top[2] > 1 else ''}" if nonzero else ""))
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U05)
assert all(r[4] == 0 for fmt in ("q31", "q4_27") for r in fixed_found["residues"][fmt])
assert all(r[4] == 0 for r in fixed_found["residues"]["q15"] if r[1] >= 0.1)
```

The alternative, an integer designer with a table for `tan`, would buy the last bits of `g`'s
precision at the cost of the table; the maintainer chose `float`.

### 10.7 The ramp's words

`step` is `std::int64_t` and holds 30 fraction bits (choice I):
`step = ((new - now) << 30) / R`, toward zero, and a word is
`goal - ((step * remaining) >> 30)`. The product is below 2^62 in magnitude, the word is between
the two ends without a clamp, and the last frame's is the goal. The audited step was the integer
quotient alone, which for `g` at low corners is 0: the whole of a ramp from 20 to 30 Hz at 48 kHz
happened on its last frame. With the fraction it moves a little every frame; the C++'s q31 stage:

```{code-cell} ipython3
ramp_words = lib.svf_trace("q31", 1, [(0, spec("lowpass", 20.0 / 48000.0)),
                                      (1, spec("lowpass", 30.0 / 48000.0, ramp_frames=48000))],
                           np.zeros(48001), words=True, states=False)["words"][:, 0, 0]
moved = int(np.sum(np.diff(ramp_words[1:]) != 0))
print(f"20 to 30 Hz at 48 kHz over 48,000 frames: g's words from {ramp_words[0]:,.0f} to {ramp_words[-1]:,.0f}; the first "
      f"frame's {ramp_words[1]:,.0f}, the one half way {ramp_words[24000]:,.0f}; the word moves on {moved:,} of the frames")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U05)
assert ramp_words[0] < ramp_words[1] < ramp_words[24000] < ramp_words[-1]
assert np.all(np.diff(ramp_words[1:]) >= 0)
```

### 10.8 What pull request 2 measures before it fixes anything

The plan, as it stood before pull request 2: the model had run this section's arithmetic and
could not run its cost.

1. The 64-bit kernel on the soft-float Cortex-M4, steady and ramping, at 1, 2 and 4 sections, in
   q15, q31 and Q4.27, beside `biquad`'s counts. This is choice F's condition: if q15's cost
   there is refused, q15 keeps 32-bit states, with a lowest frequency for each response and its
   promises stated as bounds, and that column is designed then.
2. The count of 10.5 in `make()`, on the same core and on one with a floating-point unit, for
   the three designs the card names.
3. The reciprocal's two ways, on the M4 and on Hexagon, and whether the two Newton steps are
   worth their code against the quotient on each.
4. The steps, the zero-input runs and the saturation runs of 10.3 and 10.6 again, in C++, over
   grids wider than the model's, and the lowest frequency each format holds by them.
5. The accepted set's tables from the stage's own `make()`, and for each accepted design of the
   grid the stage itself driven by its worst input, its states read against the limit.

Each result is a test that prints its table and a line on the card. Where one differed from the
model, the model was corrected first and this section with it; the cells above are the C++ since.

### 10.9 What pull request 2 measured

The counts are Bench run 47651622555's, at `9b0e08a`, copied from its `measured-<key>.json`
artifacts: the ratchet's own scenarios (`bench/icount/svf_main.cpp` and `design_main.cpp`),
counted on each key as `bench/README.md` says, `scripts/icount.py --key KEY --build-dir BUILD
--plugin PLUGIN --report-only` with `--prefix catenae_icount_svf_` or `--prefix
catenae_icount_callmax_design_svf`. They were baselined from Bench run 47727083376 at `c8da4c9`
(`bench/README.md`), whose stage counts were these to the instruction and whose design counts
were within a few dozen of them, the fixed-point designer having been split in two to keep its
frame within the core's 512 bytes. The tests are `catenae_tests_svf --gtest_filter='svf_fixed*'`,
whose tables these are; the emulated legs run a smaller grid of each. The record is kept as it
was measured, in the cell below; the cell after it computes the same figures from today's
baselines (`bench/baselines.json`) and says which still stand.

**1. The kernel** (choice F's condition). A steady scenario is 1,000 blocks of 64 stereo frames
through a Butterworth low-pass at 0.1 of the rate, its input half its format's full scale. The
figure is the count divided by 64,000 frames, two channels and the sections: instructions a
frame, a channel and a section. Beside it, `butterworth<S, 2, 4>`, whose two sections are
`recursive_q15` and `recursive_q31`, and the `float` stage. **Its ramp**: a ramp scenario sets the
design to the low-pass at 0.05 and at 0.1 by turns before each block, over a ramp of 128 frames,
so that every frame ramps; what a ramp adds, a frame and a section, its row and reciprocal made
once for both channels, is the ramp's count less the steady one's, divided by 64,000 frames and
the sections.

```{code-cell} ipython3
# The record: Bench run 47651622555 at 9b0e08a, copied from its measured-<key>.json artifacts when
# pull request 2 was written; q15 is the 64-bit kernel, measured before P1. Not measured here.
RECORD_KERNEL = {   # core: q15 1, 2, 4 | q31 and Q4.27 1, 2, 4 | biquad q15, q31 | float 1, 2, 4
    "m4-softfp": (210, 206, 228, 222, 215, 227, 34, 145, 685, 623, 593),
    "m4f": (214, 212, 240, 221, 218, 240, 35, 145, 29, 20, 17),
    "m33": (207, 217, 239, 230, 221, 245, 35, 148, 29, 20, 17),
    "m55": (215, 221, 254, 237, 225, 250, 37, 145, 27, 23, 17),
    "hexagon": (77, 79, 80, 78, 79, 80, 21, 35, 16, 14, 14),
    "host": (172, 175, 191, 181, 179, 191, 31, 74, 42, 31, 26)}
RECORD_RAMP = {     # what a ramp adds: q15 1, 2, 4 | q31 1, 2, 4 | float 1, 2, 4
    "m4-softfp": (162, 277, 188, 156, 260, 183, 728, 706, 718),
    "m4f": (148, 265, 184, 165, 252, 183, 31, 31, 52),
    "m33": (166, 269, 189, 147, 262, 176, 29, 32, 44),
    "m55": (165, 299, 218, 149, 263, 218, 33, 31, 56),
    "hexagon": (62, 56, 94, 62, 56, 94, 23, 11, 8),
    "host": (160, 201, 174, 155, 204, 175, 50, 41, 44)}
CORE_NAMES = {"m4-softfp": "M4, soft float", "m4f": "M4F", "m33": "M33", "m55": "M55", "hexagon": "Hexagon",
              "host": "x86-64 host"}
CORTEX = ("m4-softfp", "m4f", "m33", "m55")
print("the record, instructions a frame, a channel and a section: q15 1, 2, 4 | q31 1, 2, 4 | biquad q15, q31 | float 1, 2, 4")
for key, row in RECORD_KERNEL.items():
    print(f"  {CORE_NAMES[key]:15s} {row[0:3]} {row[3:6]} {row[6:8]} {row[8:11]}")
print("what a ramp added, a frame and a section: q15 1, 2, 4 | q31 1, 2, 4 | float 1, 2, 4")
for key, row in RECORD_RAMP.items():
    print(f"  {CORE_NAMES[key]:15s} {row[0:3]} {row[3:6]} {row[6:9]}")
fpu = [k for k in CORTEX if k != "m4-softfp"]
over_biquad15 = [RECORD_KERNEL[k][i] / RECORD_KERNEL[k][6] for k in CORTEX for i in (0, 1, 2)]
over_biquad31 = [RECORD_KERNEL[k][i] / RECORD_KERNEL[k][7] for k in CORTEX for i in (3, 4, 5)]
over_float_fpu = [RECORD_KERNEL[k][3 + i] / RECORD_KERNEL[k][8 + i] for k in fpu for i in (0, 1, 2)]
print(f"on the Cortex-M cores the fixed stage was {min(over_biquad15):.1f} to {max(over_biquad15):.1f} times biquad in q15 and "
      f"{min(over_biquad31):.1f} to {max(over_biquad31):.1f} times it in q31; in software float "
      f"{RECORD_KERNEL['m4-softfp'][3] / RECORD_KERNEL['m4-softfp'][8]:.2f} to "
      f"{RECORD_KERNEL['m4-softfp'][5] / RECORD_KERNEL['m4-softfp'][10]:.2f} of the float stage, and {min(over_float_fpu):.0f} to "
      f"{max(over_float_fpu):.0f} times it with a floating-point unit; on Hexagon {RECORD_KERNEL['hexagon'][3] / 35:.1f} to "
      f"{RECORD_KERNEL['hexagon'][5] / 35:.1f} times biquad in q31")
```

```{code-cell} ipython3
def per_frame(key, name, sections, channels=2):
    return BASELINES[key][name] / (64000 * channels * sections)


def today_kernel(key):
    return tuple(round(per_frame(key, f"svf_{fmt}{s}", s)) for fmt in ("q15_", "q31_") for s in (1, 2, 4)) + (
        round(per_frame(key, "recursive_q15", 2)), round(per_frame(key, "recursive_q31", 2))) + tuple(
        round(per_frame(key, f"svf_{s}", s)) for s in (1, 2, 4))


def today_ramp(key):
    return tuple(round((BASELINES[key][f"svf_ramp_{p}{s}"] - BASELINES[key][f"svf_{p}{s}"]) / (64000 * s))
                 for p in ("q15_", "q31_", "") for s in (1, 2, 4))


stands = {}
for key in RECORD_KERNEL:
    now_k, now_r = today_kernel(key), today_ramp(key)
    same_q31 = now_k[3:6] == RECORD_KERNEL[key][3:6] and now_r[3:6] == RECORD_RAMP[key][3:6]
    float_apart = max(abs(a - b) for a, b in zip(now_k[8:11] + now_r[6:9], RECORD_KERNEL[key][8:11] + RECORD_RAMP[key][6:9]))
    stands[key] = (same_q31, float_apart)
    print(f"today, {CORE_NAMES[key]:15s} kernel {now_k[0:3]} {now_k[3:6]} {now_k[6:8]} {now_k[8:11]}; ramp {now_r[0:3]} "
          f"{now_r[3:6]} {now_r[6:9]}; the record's q31 {'stands' if same_q31 else 'does not'}, its float "
          f"{'stands' if float_apart == 0 else f'is {float_apart} away at most'}")
q4_27_is_q31 = all(BASELINES[k][f"svf_q4_27_{s}"] == BASELINES[k][f"svf_q31_{s}"] and
                   BASELINES[k][f"svf_ramp_q4_27_{s}"] == BASELINES[k][f"svf_ramp_q31_{s}"]
                   for k in RECORD_KERNEL for s in (1, 2, 4))
print(f"Q4.27's counts are q31's on every key: {q4_27_is_q31}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
assert q4_27_is_q31
assert all(stands[k][0] and stands[k][1] <= 3 for k in CORTEX + ("host",))
```

Q4.27's counts and checksums are q31's at every section count, since the kernel is one and the two
formats' shifts are the same 24 bits. q15's in the record are the 64-bit kernel's, measured before
P1; 10.11 has its 32-bit kernel's. On the Cortex-M cores and the host the record's q31 figures
are today's to the instruction and its `float` figures within a few instructions a frame; Hexagon's
were counted again since, by a newer compiler (`bench/README.md`), and the cell prints both.

**2. The count.** Each `callmax_design_svf_count_` scenario is one q31 `make()`, the float design
included, of the card's three examples (10.5). Beside them, the largest call of
`callmax_design_svf_q31` (a low-pass of one section, a peak of two and a low-pass of four at
0.001, 0.05 and 0.2, and a bell and a morph) and of the same set in `float`. A frame of the count
is the lowest's count less the short one's, over the frames between them. That was the count
alone; 10.11 counts `make()` again with the residue's responses beside it, which is today's.

```{code-cell} ipython3
# The record: Bench run 47651622555 at 9b0e08a, the count alone (before the residue's responses). Not measured here.
RECORD_COUNT = {    # core: short, sharp, lowest, the q31 set's largest call, the float set's
    "m4-softfp": (609708, 9014441, 4351249328, 572173240, 856068),
    "m4f": (47697, 731262, 354308979, 47831251, 50158),
    "m33": (47993, 740248, 358822153, 48686083, 50002),
    "m55": (49862, 777216, 376874494, 49408219, 51065),
    "hexagon": (31843, 336351, 157987353, 18857683, 36069)}
for key, (short, sharp, lowest, q31_set, float_set) in RECORD_COUNT.items():
    frame = (lowest - short) / (count_frames["lowest"] - count_frames["short"])
    print(f"the record, {CORE_NAMES[key]:15s} short {short:,}, sharp {sharp:,}, lowest {lowest:,}, a frame {frame:,.0f}; "
          f"the q31 set's largest call {q31_set:,}, the float set's {float_set:,}")
```

A fixed design's `make()` is its count: the q31 set's largest call is many thousand times the
`float` set's on the Cortex-M cores with a floating-point unit. 10.5 had said a dozen operations a
frame and a millisecond's work for the sharp design; it now says what was counted.

**3. The reciprocal.** The `jump` scenarios ramp in q31 toward the low-pass at 0.02 and at 0.2 by
turns, each ramp redirected half way, so that `g` runs between two values and moves by a little a
frame. A section's divisor then moves by more than 2^-8 of itself a frame where its `k` is above
1, and takes the quotient, and by less where it is below, and takes the two steps: every section
at one, the first of two and the first three of four. What the quotient costs more than the two
steps, a frame of a section that takes it, is the jump's count less the ramp's, over 64,000
frames, the sections and that share:

```{code-cell} ipython3
SHARE = {1: 1.0, 2: 0.5, 4: 0.75}
RECORD_JUMP = {"m4-softfp": (30, 30, 30), "m4f": (29, 30, 30), "m33": (28, 30, 29), "m55": (29, 25, 22),
               "hexagon": (116, 116, 114), "host": (-33, -34, -34)}    # the record, Bench run 47651622555
quotient_more = {}
for key in RECORD_JUMP:
    now = tuple(round((BASELINES[key][f"svf_jump_q31_{s}"] - BASELINES[key][f"svf_ramp_q31_{s}"]) / (64000 * s * SHARE[s]))
                for s in (1, 2, 4))
    quotient_more[key] = now
    print(f"{CORE_NAMES[key]:15s} the record {RECORD_JUMP[key]}, today {now}")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U04)
assert all(quotient_more[k] == RECORD_JUMP[k] for k in CORTEX + ("host",))
assert all(min(quotient_more[k]) > 0 for k in CORTEX + ("hexagon",)) and max(quotient_more["host"]) < 0
```

On the Cortex-M cores the quotient is a call to the runtime's 64-bit division
(`__aeabi_uldivmod`), and Hexagon has no divide instruction; on x86-64 it is one instruction,
whose latency a count does not weigh. In 10.4's random ramps the two steps were taken on most
frames. The code they add is the test and a second call of `svf_newton`, which the quotient's
path calls once.

**4. The steps, the saturation and zero input**, in q15, q31 and Q4.27, over grids wider than the
model's: a step settles on its input exactly (`svf_fixed_formats/*.AStepSettlesOnItsInputExactly`,
CAT-SVF-024) at low-passes from 1e-4 to 0.45 of the rate at Qs to 20 and as the Butterworth of
order 8, so 1e-4, the fixed formats' lowest corner, is the lowest frequency q31 and Q4.27 hold by
their steps; a saturated stage comes back (`ASaturatedStageComesBackToRest`, CAT-SVF-027), each
design driven into the limit reaching an output of 0 that stays within the frames its poles take
to decay from the limit; after its tail the output from zero input is its residue
(`AfterItsTailTheOutputFromZeroInputIsItsResidue`, CAT-SVF-025). Each test prints its figures;
10.3 and 10.6 run the same kinds of grid here.

**5. The accepted set** is 10.5's tables from the stage's own `make()`, and no accepted design of
one section comes as near the limit on its worst input as the limit itself; 10.5 gives both.

**What the maintainer read.** Choice F's condition: q15 on the 64-bit kernel at the record's
cost against `biquad`'s q15 (section 16's fourth item). The count's cost in software float, a
frame of it many times a floating-point unit's, against which 10.5's answer is a design made
ahead and given to `from_table()`. Whether the two Newton steps are worth their code, at the
savings above (section 16's last item). And one refusal the model did not have: mixes whose
weighted sum the output's sum cannot hold exactly (10.3), which no response within its bounds
reaches. He read it on 2026-12-07; section 15 has his answers, P1 to P4.


### 10.10 q15 on 32-bit states (P1)

The maintainer asked, before he chose q15's states (P1, section 15), for a q15 kernel of 32-bit
states measured at 4 to 8 bits above full scale (H). `docs/sketches/svf/q15_32/` was that sketch,
throwaway evidence as the model is, removed once P1 was decided; it stands at commit 4bdf6f0
(`git worktree add DIR 4bdf6f0`), whose `README.md` has every command. It was 10.3's kernel with
the word 2^31 in place of 2^63, the states saturating at 180/256 of the word and the joint at
64/256 of it; a state holds 16 - H bits below the sample's last, so its limits are 180 2^H / 256
and 64 2^H / 256 full scales. Its C++ kernel was its model's, bit for bit. What it measured is
the record below; what was built of it is 10.11, whose cells measure the C++.

```{code-cell} ipython3
# The record: docs/sketches/svf/q15_32 at commit 4bdf6f0 (measure_q15_32.sh, q15_32.py and the battery
# `$B` its README builds). Not measured here: the sketch is gone, and 10.11 measures what was built.
RECORD_H_COST = {   # core: 32-bit steady 1, 2, 4 | 32-bit ramp 1, 2, 4 | 64-bit steady | 64-bit ramp | biquad q15
    "m4-softfp": ((91, 95, 96), (182, 200, 192), (203, 202, 226), (284, 341, 320), 30.5),
    "m4f": ((93, 98, 96), (180, 200, 193), (207, 209, 238), (281, 341, 330), 31.5),
    "m33": ((93, 98, 96), (180, 204, 198), (200, 214, 237), (283, 348, 331), 31.5),
    "m55": ((94, 98, 97), (183, 208, 203), (210, 218, 252), (292, 367, 361), 34.5)}
RECORD_H_LOWEST = {  # response: the lowest corner from which steps settle and the rest is 0, at H 4, 5, 6, 7, 8
    "low-pass, Q 0.7071": (2e-4, 5e-4, 1e-3, 2e-3, 5e-3), "high-pass and band-pass, Q 0.7071": (1e-4, 2e-4, 5e-4, 1e-3, 2e-3),
    "peak, Q 0.7071": (2e-4, 5e-4, 1e-3, 2e-3, 5e-3), "all-pass, Q 0.7071": (5e-4, 5e-4, 1e-3, 2e-3, 5e-3),
    "bell, Q 1": (5e-4, 1e-3, 2e-3, 5e-3, 5e-3), "low shelf, Q 0.7071": (5e-3, 0.01, 0.01, 0.02, 0.05),
    "high shelf, Q 0.7071": (1e-3, 2e-3, 5e-3, 5e-3, 0.01)}
RECORD_H_ACCEPTED = {4: (8, 8, 6, 4, 4, 2, 2, 1, 0, 0), 5: (15, 15, 10, 10, 10, 6, 4, 2, 1, 0),
                     6: (30, 30, 25, 20, 20, 15, 10, 4, 2, 1), 7: (70, 60, 50, 40, 40, 30, 20, 10, 4, 2),
                     8: (100, 100, 100, 80, 80, 60, 40, 20, 8, 4)}
RECORD_H_ERROR = {4: -100.1, 5: -100.1, 6: -100.1, 7: -97.0, 8: -95.7}   # at worst, dB of 1, against the words' model
RECORD_H_STUCK = {4: 1, 5: 8, 6: 10, 7: 14, 8: 33}   # of 52 designs driven into saturation, those not back at 0
print("the record: instructions a frame, a channel and a section")
for key, (s32, r32, s64, r64, bq) in RECORD_H_COST.items():
    print(f"  {CORE_NAMES[key]:15s} 32-bit steady {s32}, ramp {r32}; 64-bit steady {s64}, ramp {r64}; biquad q15 {bq}")
steady_part = [a / b for s32, _, s64, _, _ in RECORD_H_COST.values() for a, b in zip(s32, s64)]
ramp_part = [a / b for _, r32, _, r64, _ in RECORD_H_COST.values() for a, b in zip(r32, r64)]
print(f"  the 32-bit kernel {min(steady_part):.2f} to {max(steady_part):.2f} of the 64-bit one steady and "
      f"{min(ramp_part):.2f} to {max(ramp_part):.2f} ramping")
print("the record: per response, the lowest corner of the twelve, at H 4, 5, 6, 7 and 8")
for name, row in RECORD_H_LOWEST.items():
    print(f"  {name:34s} {', '.join(f'{v:g}' for v in row)}")
print("the record: the largest Q accepted at one section, by corner, at each H")
for h, row in RECORD_H_ACCEPTED.items():
    print(f"  H {h}: limits {180 * 2 ** h / 256:g} and {64 * 2 ** h / 256:g} full scales; Q {', '.join(str(q) for q in row)}")
print("the record: the error against the words' model at worst, and the designs of 52 not back at 0 after saturation: "
      + "; ".join(f"H {h} {RECORD_H_ERROR[h]} dB, {RECORD_H_STUCK[h]}" for h in RECORD_H_ERROR))
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03)
# H 6, as built: its limits are the C++'s, its accepted row the C++'s make()'s at one section (10.5).
assert LAYOUT["q15"]["above"] == 6 and LAYOUT["q15"]["state_limit"] == 180 * 2 ** 6 / 256
assert list(RECORD_H_ACCEPTED[6]) == fixed_found["accepted"]["q15"]["one"]
assert list(RECORD_H_ACCEPTED[8]) == fixed_found["accepted"]["q31"]["one"]
```

**Cost does not depend on H**: the code differs only in its shifts' amounts. The 32-bit kernel cost
about half the 64-bit one steady and somewhat more than half ramping, and three times `biquad`'s
q15. **What H buys and costs.** A larger H takes a larger accepted set and raises each response's
lowest corner; at H 7 and H 8 the error against the words' model grows at the lowest corner, and
at H 8 the sketch saw cycles at rest inside its own accepted set. The notch's, and each
response's at Q 10, were at or below the low-pass's.

**The split proposed: H 6**, 6 bits above full scale and 10 below the sample, if q15 takes 32-bit
states. Cost being the same at every H, H trades the accepted set against the low frequencies. At
H 6 the error is still the 64-bit kernel's, steps settle exactly from a low corner per response,
no cycle at rest appears in any grid, and the only cycles after saturation are at Q 100, which its
count refuses. H 7 loses a bit at the lowest corners and the error there, and is the 9 bits below
the sample at which the audit saw limit cycles; H 8 cycles inside its own accepted set. H 5 and
H 4 halve the accepted set again, each to bring the lowest corners down a step of the grid.

What it would change, against the 64-bit q15 that was built: about half the instructions; the
smaller accepted set; and four promises restated for q15, a step exact (CAT-SVF-024) and a residue
of 0 after noise (025) from a lowest corner per response, below which each is a stated number of
bits; the residue bound stated where it is not under half a bit; and the return from saturation
(027) for the designs its count accepts. A design needing a larger Q, or a corner below a
response's lowest, is a q31 stage's, at the 64-bit kernel's cost.


### 10.11 q15 on 32-bit states: what is built

The maintainer chose 10.10's proposal (P1, section 15): q15 runs on 32-bit states at H 6, and the
64-bit q15 goes. Below a response's lowest corner `make()` still accepts the design, and the card,
the requirements and `flush_residue()` say what it does there (P5). This section is what pull
request 2 built from those two answers.

**The kernel.** 10.3's frame over an int32 state, its word 2^31: a q15 sample is taken up 10 bits,
so a state's full scale is 2^25, 6 bits under the word's top, and the output is the sum rounded
36 bits down. The limits are the 64-bit kernel's as parts of the word, 180/256 for a state and
64/256 for a joint (10.2's cell); so 10.3's bounds on each node hold as they stand (10.3's cell
prints q15's). Every product is int32 x int32 and every sum is exact in an int64: `v1`'s by the
limits, the audit's check unchanged, and the output's below 2^63 by the same test of the mixes,
`64 |m0| + 242 |m1| + 256 |m2|` below 2^40 in the words. No limb sum is needed. q31 and Q4.27 keep
the 64-bit kernel; the words, the ramp and the reciprocal are the same in all three formats.

**The count** is 10.5's against each format's limits, and q15's accepted set is then 10.10's H 6
row (10.5's cell).

**The residue.** 10.6's bound is of where the states can rest in their own last bit, through the
sums of the norms of the transition's powers. Ten bits below the sample it is not under half the
sample's last bit for most designs (10.10). The bound built instead, in every fixed format, is of
the output, from each rounding the kernel makes. A frame rounds `v1` and `g v1` to a state's last
bit, and each joint rounds what it hands on; each is off by at most half that bit. Between its
roundings the kernel is linear, so the output from zero input is what the states held when the
input stopped, run through the exact filter, plus each rounding error run through the filter from
where it is made. Its rest is then at most

    B = sum over sections s:  1/2 |h(v1 of s -> y)|_1 + 1/2 |h(g v1 of s -> y)|_1
        + sum over joints j:   1/2 |h(input of section j + 1 -> y)|_1

in a state's last bit, with `h` the impulse response from that node to the output through the
sections after it. `make()` runs these responses in `float` from the words over the practical
tail, as the count runs the input's, and takes a part in 1,024 more, at a cost in section-frames a
frame the cell below counts beside the count's.

**The exact tail** becomes the frames in which every state falls from its limit to a 1,024th of the
sample's last bit, by 7.2's recurrence, over the nepers the cell prints. What the states then hold
gives the output at most L, through each section's `c` and `d` of 7.1. `flush_residue()` is the
most the output's integer can then be, `floor((B (1 + 2^-10) + L) / 2^below + 1/2)` of the
sample's last bit, in the format's units; 0 where that is 0.

```{code-cell} ipython3
for n in (1, 2, 4):
    residue_work = sum(2 * (n - s) for s in range(n)) + sum(n - j for j in range(1, n))
    print(f"{n} section{'s' if n > 1 else ''}: the residue's responses run {residue_work} section-frames a frame, the count {n}")
for fmt in FIXED:
    lay = LAYOUT[fmt]
    nepers = math.log(lay["state_limit"]) + (SAMPLE_BITS[fmt] - 1 + lay["below"]) * math.log(2.0) \
        - (lay["below"] - 10) * math.log(2.0)
    print(f"{fmt}: the exact tail spans {nepers:.1f} nepers, from {lay['state_limit']:g} full scales to a 1,024th of the "
          f"sample's last bit")
for response, f, sections, q, r in (("lowpass", 1e-4, 1, 0.7071, 0.0), ("lowpass", 1e-4, 1, 30.0, 0.0),
                                    ("peak", 1e-4, 1, 30.0, 0.0), ("lowpass", 1e-4, 4, 0.7071, 0.9),
                                    ("lowpass", 0.1, 1, 30.0, 0.0)):
    print(f"q15 {response} at {f}, {sections} section{'s' if sections > 1 else ''}, "
          + (f"resonance {r}" if sections > 1 else f"Q {q:g}")
          + f": flush_residue() {made('q15', response, f, sections, q, r)['flush_residue'] * UNIT['q15']:.0f} of the last bit")
```

The sketch measured `B` at H 6 against the rest after noise in every design it ran: the bound held,
scaled as the corner's reciprocal, and in q31 and Q4.27, 14 bits further down, it was under half
the sample's last bit at every design, so their residue is 0 (10.6's cell).

**What the battery and the requirements say of q15.** From each response's lowest corner to 0.45,
a step settles exactly (CAT-SVF-024) and zero input after noise comes to 0 (CAT-SVF-025). Below that
corner they state what was measured: 10.3's table and figure (CAT-SVF-030), the residue `make()`
reports (CAT-SVF-DESIGN-030, 10.6's cell), the error against a double model of the words
(CAT-SVF-022, 10.3's cell, its reason 10 bits below the sample), the states saturating at q15's
limits (026), the return from saturation (027) to 0 from a response's lowest corner and to within
the residue below it for the designs q15's count accepts, and the worst input of the largest Q
accepted at one section (CAT-SVF-DESIGN-027, 10.5's cell). The shape (021) says a q15 stage holds
two int32 states a section a channel.

**What it costs, as built.** Bench run 47764007144 at `5bc387b` counted the ratchet's q15 scenarios
on the 32-bit kernel as 10.9 says, its counts copied from the run's `measured-<key>.json` artifacts
and baselined (`bench/README.md`); `make()` runs the residue's responses beside the count, over the
same practical tail, counted as 10.9's count is. Today's baselines, the record's Hexagon row beside
them:

```{code-cell} ipython3
# The record: Bench run 47764007144 at 5bc387b, Hexagon's row (counted again since). Not measured here.
RECORD_Q15_HEXAGON = ((34, 33, 32), (58, 62, 94), (48516, 771008, 374606426, 137524556))
q15_now, count_now = {}, {}
for key in CORE_NAMES:
    k, r = today_kernel(key), today_ramp(key)
    q15_now[key] = (k[0:3], r[0:3])
    line = f"{CORE_NAMES[key]:15s} q15 {k[0:3]}, a ramp adds {r[0:3]}"
    if key in RECORD_COUNT:
        c = BASELINES[key]
        count_now[key] = tuple(c[f"callmax_design_svf_count_{n}"] for n in ("short", "sharp", "lowest")) + (
            c["callmax_design_svf_q31"],)
        frame = (count_now[key][2] - count_now[key][0]) / (count_frames["lowest"] - count_frames["short"])
        line += (f"; make(): short {count_now[key][0]:,}, sharp {count_now[key][1]:,}, lowest {count_now[key][2]:,}, a frame "
                 f"{frame:,.0f}, the q31 set's largest call {count_now[key][3]:,}")
    print(line)
print(f"the record, Hexagon: q15 {RECORD_Q15_HEXAGON[0]}, a ramp adds {RECORD_Q15_HEXAGON[1]}; make() {RECORD_Q15_HEXAGON[2]}")
cheaper = [q15_now[k][0][i] / RECORD_KERNEL[k][i] for k in CORTEX for i in range(3)]
over_bq = [q15_now[k][0][i] / RECORD_KERNEL[k][6] for k in CORTEX for i in range(3)]
grew = [(count_now[k][2] - count_now[k][0]) / (RECORD_COUNT[k][2] - RECORD_COUNT[k][0]) for k in CORTEX]
set_grew = [count_now[k][3] / RECORD_COUNT[k][3] for k in CORTEX]
print(f"on the Cortex-M cores q15 steady is {min(cheaper):.2f} to {max(cheaper):.2f} of the 64-bit q15 10.9 counted and "
      f"{min(over_bq):.1f} to {max(over_bq):.1f} times biquad's q15; a frame of the lowest design's make() {min(grew):.1f} to "
      f"{max(grew):.1f} times 10.9's, the q31 set's largest call {min(set_grew):.1f} to {max(set_grew):.1f} times")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U03, CAT-SVF-DESIGN-U05)
assert max(cheaper) < 0.6 and min(set_grew) > 1.0
assert all(q15_now[k][0][i] < today_kernel(k)[3 + i] for k in CORE_NAMES for i in range(3))
```

A frame of the lowest design's `make()` is the count's one response and the residue's two for its
one section, and the q31 set's largest call the responses of four sections beside the count's. In
q31 and Q4.27 the residue they bound is 0 at every design measured; the maintainer kept them there
(P7).

What this leaves the later pull requests: none of it. The C ABI's q15 rows and the pages are
pull request 3's, as they were.

## 11. Where it sits

The filter is two parts of the recursive filters' family, `Svf` and `SvfDesign`, as the
architecture model holds them. The cell reads the model's source text,
`models/families/recursive_filters.sysml`, through `design/where_it_sits.py`, and not through
OpenSysML: a notebook runs without the SysML tools and Java. The drawn view is the site's, at
`/architecture/families.svg`. The controlled design, `svf_controlled_design.h`, is not in the pilot's
slice of the model; the whole model is CA's later work.

```{code-cell} ipython3
:tags: [where-it-sits]
import where_it_sits as where

where.family("models/families/recursive_filters.sysml", "RecursiveFiltersFamily")
```

Their requirements are three StrictDoc documents, `requirements/svf_design.sdoc`,
`requirements/svf.sdoc` and, for the design whose corner a control sets (section 17),
`requirements/svf_controlled_design.sdoc`: each requirement one promise, one limit or one
constraint, a WHEN and a THEN with its reason, cited from the tests by `// @relation(CAT-...,
scope=function)`. A constraint is a requirement that fixes bits through a method this notebook
explains: the frame's order of operations, the fixed formats' states and limits, the ramp's words,
the reciprocal, the exact mixes, the count and the residue. The cell lists each with its kind and
the tests whose markers cite it, read by the trace's own readers (`scripts/check_requirements.py`).

```{code-cell} ipython3
:tags: [where-it-sits]
where.requirements("svf_design")
print()
where.requirements("svf")
print()
where.requirements("svf_controlled_design")
```

A limit's table is the requirement's own: a card is at most 72 lines, so it names each limit in a
line and links the requirement that holds the table and the test that prints it. The three cards:

```{code-cell} ipython3
:tags: [where-it-sits]
where.card("include/catenae/svf_design.h")
print()
where.card("include/catenae/svf.h")
print()
where.card("include/catenae/svf_controlled_design.h")
```


## 12. The battery

`tests/test_svf_design.cpp`, `tests/test_svf.cpp` and `tests/test_svf_fixed.cpp`, in an image of
their own, `catenae_tests_svf`, as the converters' and the analyzers' are (the M55's code and ITCM
bound each image), listed in `tests/CMakeLists.txt` and found by waf's glob; the filter whose
corner a control sets has its own, `tests/test_svf_control.cpp` in `catenae_tests_svf_control`
(section 17).
`CATENAE_TEST_EMULATED` thins the grids under QEMU as it does elsewhere. Also:

- `tests/test_designs.cpp`: `svf<float, 2>`, `svf<double, 1, 4>` and `svf<q31, 1>` in
  `all_have_the_surface<...>`, which is of stages; a `with_...` constant block for
  `svf_spec<float>` and for `svf_design<float, 2>`'s `with_ramp_frames`; and
  `make_is_the_designers<svf<float, 2, 1>>(good, bad)`.
- `tests/compile_fail/svf_table_undamped.cpp` (a table with `k` of 0; expects `check_failed`),
  with its control. Until pull request 2 `svf_fixed_run.cpp` stood beside it, a q31 stage's `run`
  expecting the `static_assert`'s words; it went with the `static_assert`.
- `tests/q31_traits.cpp`: the contract's shape of `svf<q31, 2>` and of four sections in q15.
- `scripts/build_site.sh` runs every image named in `CATENAE_TESTS`, and `docs.yml` builds and
  names `catenae_tests_svf` beside `catenae_tests`, so `svf`'s requirements show their tests'
  results on the site.
- The instruments are `tests/support/catenae_test/analysis.h`'s (`fit_sine`, `snr_db`). A
  reference kernel is written in the test file. The tails' oracle is the stage itself, run in
  `S`; beside it a count over the words' transition, in `double`, which is section 7's count
  again in C++.

The generic harness runs on the steady stage: its four checks assume a stage whose behaviour is
its configuration's, and a ramp is state. The ramp's chunk invariance is a test of its own
(CAT-SVF-012).

Which test pins which requirement is section 11's second cell, read from the markers; which pins
which unit is the `@design` marker above it, beside its `@relation`, and the trace
(`python3 scripts/check_requirements.py --trace`) lists both. Every number a card quotes is a line
one of these prints, with the command that runs it:

```sh
build/tests/catenae_tests_svf
build/tests/catenae_tests_svf_control
```


## 13. The units

Seventeen units: eight of the stage, `CAT-SVF-Unn` (`svf.h`, `detail/svf_kernel.h` and, for the
fit of a controlled stage's `g`, `svf_controlled_design.h`), six of the designer,
`CAT-SVF-DESIGN-Unn` (`svf_design.h` and `src/svf_design.cpp`), and three of the controlled design,
`CAT-SVF-CONTROLLED-DESIGN-Unn` (`svf_controlled_design.h` and `src/svf_design.cpp`), which section
17 describes. A frequency is in
cycles per sample and a length in frames; a fixed-point word is read in its Q format, and a
state's value in full scales of the sample. Each unit is cited by the battery's tests whose
design marker names it, beside their requirements' markers, and by the cells tagged `assert`
above that check it.

This section was the model's: `docs/sketches/svf/model.py`, numpy alone, whose eight parts are now
the cells of sections 2 to 10, each labelled as a model where it is one. The rest of that file is
in `docs/sketches/control/svf_model.py`, whose sketch of a cutoff at signal rate (15.1) imports
it. `docs/sketches/svf/model_as_audited.py` is the model the audit read, kept so that the lead's
checks of that audit, `audit_checks.py`, still run.

| The model's part | Now |
|---|---|
| `responses` | 2.1, 3 |
| `words` | 2.2, 5.2 |
| `tails`, `stall` | 7, the data path's `tails` and `stall` |
| `latency` | 6, the data path's `latency` |
| `ramp` | 8 |
| `float` | 2.2, 9 |
| `fixed` | 10, the data path's `fixed`, and the `Fixed` prototype |

<a id="CAT-SVF-U01"></a>
### 13.1 The frame (CAT-SVF-U01)

Where: `include/catenae/detail/svf_kernel.h` `svf_frame` `svf_derived` `svf_row` `svf_pair` `svf_real_t`

- **Interface.** `svf_derived(g, k)` gives `a1 = 1 / (1 + g (g + k))` and `a2 = g a1`;
  `svf_frame(row, derived, ic, v0)` moves one section's two states a frame on from the input `v0`
  and returns `m0 v0 + m1 v1 + m2 v2`. Both in the sample's own type, `float` or `double`.
- **Ranges.** `g` is `tan(pi f)` for a corner `f` from `svf_min_frequency<S>` to
  `svf_max_frequency<S>` cycles per sample; `k` from 1/100 to 16, a Q from 100 to 1/16; the mixes
  any finite values the designer makes (5.2).
- **What it keeps.** Nothing: the two states are the caller's, `svf::state::ic`.
- **Its arithmetic.** Simper's second listing in the order section 2.1 writes it, `a1` and `a2`
  held beside the row so that a steady frame divides nothing; with contraction off the bits are
  the listing's (CAT-SVF-002).

<a id="CAT-SVF-U02"></a>
### 13.2 The damping check (CAT-SVF-U02)

Where: `include/catenae/detail/svf_kernel.h` `svf_split` `svf_two_sum` `svf_half_damping` `svf_damped`

- **Interface.** `svf_damped(g, k, a1, a2)`: whether the words' `1 - a1 - g a2` is above 0 and
  within an eighth of `k a2`, the row's own. `make()` and `from_table()` refuse words for which it
  is false.
- **Ranges.** The words of 13.1 in `float` or `double`; in fixed point `g` and `k` positive Q5.26
  words and `a1`, `a2` Q1.30.
- **What it keeps.** Nothing.
- **Its arithmetic.** In a floating type, `g a2` from Veltkamp's halves (by 2^12 in `float`, 2^27
  in `double`), each partial product exact, and the six terms summed by Knuth's two-sum with what
  each addition rounded away (5.2). In fixed point, exactly in 56 fraction bits of an int64.

<a id="CAT-SVF-U03"></a>
### 13.3 The fixed-point frame (CAT-SVF-U03)

Where: `include/catenae/detail/svf_kernel.h` `svf_sum` `svf_sum64` `svf_twice_less` `k_svf_state_limit` `k_svf_joint_limit` `k_svf_headroom` `k_svf_below` `svf_sum_fits`

Where: `include/catenae/svf.h` `svf::through`

- **Interface.** The integer `svf_frame(row, derived, ic, v0)`, over int64 states for q31 and
  Q4.27 and int32 states for q15, returns the output's sum exactly; `svf::through` takes a sample
  up `k_svf_below<S>` bits into a state's format, runs the sections, rounds each joint to a
  state's grid saturated at the joint's limit, and the last output to the sample, saturated at
  its rail.
- **Ranges.** A row's words Q5.26, each of magnitude below 32, and `svf_sum_fits` of its mixes;
  `a1` and `a2` Q1.30; an input within the joint's limit and states within theirs. A state's full
  scale stands `k_svf_headroom` bits under its word's top (8 in an int64, 6 in an int32), so the
  states' limit, 180/256 of the word, is 180 full scales in q31 and Q4.27 and 45 in q15, and a
  joint's, 64/256, is 64 and 16; `k_svf_below<S>` is 24 bits below the sample's last in q31 and
  Q4.27 and 10 in q15 (10.2's cell prints the layout from the bridge).
- **What it keeps.** Nothing of its own; the states are the stage's.
- **Its arithmetic.** Every sum exact, in 96 bits (`svf_sum`, each int32 by int64 product formed
  from two of 32 by 32 bits) over an int64 state and in an int64 (`svf_sum64`) over an int32 one,
  rounded half up once at each node; `2 v - ic` saturated at the state's limit by comparisons that
  cannot overflow (10.3).

<a id="CAT-SVF-U04"></a>
### 13.4 The reciprocal (CAT-SVF-U04)

Where: `include/catenae/detail/svf_kernel.h` `svf_divisor` `svf_newton` `svf_reciprocal` `svf_a2` `svf_ramp_memo`

- **Interface.** `svf_reciprocal(svf_divisor(g, k))` is `a1` in Q1.30 for two positive Q5.26
  words: `d = 2^52 + g (g + k)`, a 32-bit quotient of 2^50 by `d`'s top word, and one Newton step;
  `svf_newton(r, d)` is one step toward 2^82 / d from `r`; `svf_a2(g, a1)` is `g a1` rounded half
  up to Q1.30.
- **Ranges.** `g` and `k` positive words below 32; a seed `r` within a part in 2^8 of the root.
- **What it keeps.** In a ramp, `svf_ramp_memo<S, true>::divisor`, the frame before's `d`, from
  whose `a1` two Newton steps seed the next frame's where `d` moved by at most 2^-8 of itself.
- **Its arithmetic.** Every product exact in 32-bit limbs; the result never above 2^82 / d and
  below it by at most 1.001 of Q1.30's last bit as `make()` makes it, 1.2 on a ramp frame
  (10.4's cells, CAT-SVF-DESIGN-029, CAT-SVF-029).

<a id="CAT-SVF-U05"></a>
### 13.5 The ramp (CAT-SVF-U05)

Where: `include/catenae/detail/svf_kernel.h` `svf_ramp_row` `svf_ramp_step` `k_svf_max_ramp_frames`

Where: `include/catenae/svf.h` `svf::start` `svf::ramp_row` `svf::derived_of`

- **Interface.** `svf::start`, in the first call of at least one frame whose design's rows are not
  the goal's: a ramp from the words the last frame applied, over the design's `ramp_frames`, or a
  jump where that is 0 or, in a floating type, a word of the state is not finite. On each ramp
  frame `svf::ramp_row` gives a section's row and `svf::derived_of` its `a1` and `a2`; the last
  frame copies the design's own.
- **Ranges.** `ramp_frames` from 0 to `k_svf_max_ramp_frames`, 2^24 frames.
- **What it keeps.** `svf::state`'s `goal`, `step` (the word's type where it floats, an int64 with
  30 fraction bits in fixed point), `memo` (where the words float, the lesser end of `g` and of
  `k`; in fixed point, 13.4's divisor) and `remaining`.
- **Its arithmetic.** A word is `goal - step * remaining`, computed from the goal and never
  accumulated (8.1). Floating: `step = (goal - now) / R`, `g` and `k` not below their lesser end.
  Fixed: `step = ((goal - now) << 30) / R` toward zero and a word `goal - ((step * remaining) >>
  30)`, between its two ends with no clamp (10.7).

<a id="CAT-SVF-U06"></a>
### 13.6 The stage (CAT-SVF-U06)

Where: `include/catenae/svf.h` `svf::state` `svf::reset` `svf::run` `svf::steady` `svf::set_design` `svf::from_spec`

- **Interface.** `reset(state&)` sets the state at the design, with no ramp running and nothing in
  the filter. `run(state&, workspace&, in, out)` takes interleaved frames of `Ch` channels, in
  place or not, and returns the frames: ramp frames one at a time across the channels, then
  `steady` a channel at a time over the rest. `set_design(design)` between calls;
  `make(spec)` the stage of the design its designer makes, or the designer's status.
- **Ranges.** `Ch` at least 1 and `Sections` 1, 2 or 4 (each a `static_assert`); any number of
  frames a call, a call of none changing nothing.
- **What it keeps.** `state`: 13.5's members, `derived` (each section's `a1` and `a2` now) and
  `ic`, two states a section a channel, in the sample's type where it floats, int64 in q31 and
  Q4.27 and int32 in q15.
- **Its arithmetic.** None of its own: a frame is 13.1's or 13.3's, section after section. A
  steady block holds the words and a channel's states in locals, which a store through the output
  cannot reach; the output does not depend on how the frames were cut into calls (CAT-SVF-012).

<a id="CAT-SVF-DESIGN-U01"></a>
### 13.7 The rows (CAT-SVF-DESIGN-U01)

Where: `src/svf_design.cpp` `g_of` `row_of` `section_of`

Where: `include/catenae/svf_design.h` `svf_spec` `svf_response`

- **Interface.** `g_of(f)` is `tan(pi f)`, through the reciprocal of `tan(pi (1/2 - f))` above a
  quarter of the rate; `row_of` is a response's row of section 3.1 at `g`, `k` and the gain's `A`,
  the morph a blend of two neighbouring stops; `section_of` is section `s` of a cascade, its `k`
  from the Butterworth Q of its order, sharpest last, the last's times `1 - resonance` and at least
  1/100 (3.2).
- **Ranges.** `frequency` from `svf_min_frequency<S>` to `svf_max_frequency<S>` cycles per sample
  (1e-5 and 1/2 less it in `double`, 1e-4 and 1/2 less it in `float`, 1e-4 to 0.49 in fixed
  point); `q` from 1/16 to 100 at one section; `resonance` from 0 to 1 at two or four; `position`
  from 0 to 1; `gain_db` from -24 to +24 dB.
- **What it keeps.** Nothing; the design holds the rows.
- **Its arithmetic.** In `svf_real_t<S>`: `double` for a `double` stage, `float` for every other,
  so a `float` design links no software double (CAT-SVF-DESIGN-014).

<a id="CAT-SVF-DESIGN-U02"></a>
### 13.8 The latency (CAT-SVF-DESIGN-U02)

Where: `src/svf_design.cpp` `numerator_of` `power_gain` `group_delay` `landmarks_of` `known_point` `grid_point` `reference_of` `largest_gain` `point_walk` `edge_of` `deviation_over_walk` `latency_of`

- **Interface.** `latency_of(request, rows)` is the design's `{nominal, deviation}` in frames: the
  group delay at the response's reference (DC; the corner for a band-pass and a morph up to its
  high-pass stop; Nyquist for a high-pass), and its largest departure over the points of section
  6 within the band, the band within 3.08 dB of the largest gain.
- **Ranges.** The rows of 13.7; the nominal may be below 0, a boost referred to DC
  (CAT-SVF-DESIGN-016).
- **What it keeps.** Nothing.
- **Its arithmetic.** A rational function of `x = tan(pi f) / g`, in `svf_real_t<S>`; the band's
  edges by bisection from the points the design knows.

<a id="CAT-SVF-DESIGN-U03"></a>
### 13.9 The tails in a floating type (CAT-SVF-DESIGN-U03)

Where: `src/svf_design.cpp` `section_numbers` `numbers_of` `growth` `tail_for` `section_held` `tails_of`

- **Interface.** `tails_of(rows, derived, numbers)` writes `tail_frames`, the frames for anything
  the type holds to fall to the least level a section's states can be held at under
  flush-to-zero; `practical_tail_frames`, 120 dB of decay; and `flush_residue`, what the last
  section's output can then be, as a `float`, and `float`'s smallest positive value where it is
  below what a `float` holds.
- **Ranges.** Words that pass 13.2; a tail that does not fit `size_t` is its largest value.
- **What it keeps.** Nothing.
- **Its arithmetic.** The decay from the stored words, by `log1p` and never through a pole radius
  (7.1, 7.2); the level a bound proven from the flushes (7.3); in the design's type.

<a id="CAT-SVF-DESIGN-U04"></a>
### 13.10 The fixed-point words and the count (CAT-SVF-DESIGN-U04)

Where: `src/svf_design.cpp` `nearest` `words_of` `fixed_section` `count_sums` `count_frame` `passes_limits` `within_limits` `words_of_float` `designed_fixed`

Where: `include/catenae/svf_design.h` `svf_fixed_format` `k_svf_format`

- **Interface.** The `float` design's rows rounded to Q5.26 words, a tie to the even integer, a
  high shelf's `m2` then 1 less its `m0`, and `a1` and `a2` by 13.4; `within_limits` runs the
  cascade's impulse responses from the words over the practical tail and refuses, with
  `out_of_range`, a design whose summed magnitudes, a part in 1,024 more, pass a state's limit or a
  joint's (10.5).
- **Ranges.** A word's magnitude below 32, `g` and `k` not 0 once rounded; the corners of 13.7 in
  fixed point.
- **What it keeps.** Nothing.
- **Its arithmetic.** In `float`, in blocks of 4,096 frames whose partial sums are carried into the
  totals; a state below 2^-100 counted as 0. The count's cost is 10.9's.

<a id="CAT-SVF-DESIGN-U05"></a>
### 13.11 The fixed-point tails and residue (CAT-SVF-DESIGN-U05)

Where: `src/svf_design.cpp` `as_numbers` `response_sum` `fixed_tails_of` `fixed_residue_of`

- **Interface.** The exact tail is the frames in which every state falls from its limit to a
  1,024th of the sample's last bit; the practical tail is 120 dB; `flush_residue` is
  `floor((B (1 + 2^-10) + L) / 2^below + 1/2)` of the sample's last bit, in the format's units,
  `B` the roundings' bound and `L` what the states then hold, through each section's `c` and `d`
  (10.11).
- **Ranges.** Words that 13.10 accepts.
- **What it keeps.** Nothing.
- **Its arithmetic.** In `float`, the words' damping taken from the integers exactly, in 56
  fraction bits rounded once; the responses run over the practical tail, as the count runs.

<a id="CAT-SVF-DESIGN-U06"></a>
### 13.12 The refusals and the table (CAT-SVF-DESIGN-U06)

Where: `src/svf_design.cpp` `any_not_finite` `any_out_of_range` `designed`

Where: `include/catenae/svf_design.h` `svf_design::from_spec` `svf_design::from_table` `svf_design::accepted` `svf_finite_number`

- **Interface.** `make(spec)` returns the design, or `invalid_argument`, `out_of_range` or
  `unsupported` as the card lists (5.2). `from_table(rows, numbers, ramp_frames)` derives `a1` and
  `a2` and checks the words as `make()` does; a table that fails does not initialise a constant,
  and at run time reaches the handler, `check::table_rejected`.
- **Ranges.** The members of 13.7, each read only where its response reads it; the numbers finite;
  `ramp_frames` at most 2^24 frames.
- **What it keeps.** The design: each section's row and `a1` and `a2`, its numbers and its ramp.
- **Its arithmetic.** None of its own.

<a id="CAT-SVF-U07"></a>
### 13.13 The fit (CAT-SVF-U07)

Where: `include/catenae/svf_controlled_design.h` `svf_fit_g` `svf_fit_g_q26` `svf_times_factor` `svf_fit_table` `k_svf_least_control`

Where: `include/catenae/detail/control_tables.h` `k_tan_quotient_f32` `k_tan_quotient_q30` `k_tan_quotient_f64`

- **Interface.** `svf_fit_g(c)` is `g` = tan(πc/2) of a control c, a fraction of Nyquist, as
  `c R(c^2) / ((1 - c)(1 + c))` in `float` or `double`; `svf_fit_g_q26(c)` the same of a q31 word,
  `g` a Q5.26 word; `svf_times_factor(g, factor)` a Q5.26 `g` times a Q2.30 shelf's factor, rounded
  half up.
- **Ranges.** c inside a clamp: from 2e-4 to 0.9998 in `float`, 2e-5 to 0.99998 in `double`, and
  from the word `k_svf_least_control`, 2^15, to 2,104,534,016 in fixed point, the largest a
  `from_spec()` gives.
- **What it keeps.** Nothing.
- **Its arithmetic.** R by Horner over the generator's quotients, degree 5 in `float` and Q2.30
  and 10 in `double`, and one division. In integers u = c^2 floored to Q0.32, each product of
  Horner's floored in Q2.30, c R floored by three bits and divided by 2^32 - u, the quotient
  rounded to the nearest; it never falls from one word to the next (17.2).

<a id="CAT-SVF-U08"></a>
### 13.14 The controlled stage (CAT-SVF-U08)

Where: `include/catenae/svf.h` `svf::clamped` `svf::g_of` `svf::narrow` `svf::ramp_factor` `svf::changed` `svf::frames_of` `svf::run_held`

- **Interface.** `svf<S, Ch, Sections, svf_control::frequency>`: `run(state&, workspace&, in, out,
  frequency)` with a control's value a frame, `run_held` with the last frame's repeated, the rest
  corner's before any; `reset`, `set_design` and `from_spec(spec, range)` as 13.6's over an
  `svf_controlled_design`.
- **Ranges.** Any control value, a NaN included: `clamped` takes it into the clamp, by its bits
  where the format floats. `Ch` at least 1 and `Sections` 1, 2 or 4.
- **What it keeps.** 13.6's state, and beside it the factor and its step, the clamp now and the
  design's (`low`, `high`, `goal_low`, `goal_high`), the held control, and in fixed point each
  section's divisor of the frame before.
- **Its arithmetic.** A frame is 17.7's: the ramp's words and factor (13.5), the control clamped,
  `g` by 13.13, `a1` and `a2` by `svf_derived` or by 13.4's three cases, and the sections as 13.1
  or 13.3 run them. `narrow` makes the clamp the intersection of the ranges set since a ramp
  landed, or the new range's end nearest the old where they do not meet (17.3).

<a id="CAT-SVF-CONTROLLED-DESIGN-U01"></a>
### 13.15 The range and its words (CAT-SVF-CONTROLLED-DESIGN-U01)

Where: `include/catenae/svf_controlled_design.h` `svf_control_range` `svf_controlled_design::from_spec` `svf_controlled_design::from_table`

Where: `src/svf_design.cpp` `shelf_factor` `svf_control_words_of` `word_of_corner` `corner_of_word`

- **Interface.** `from_spec(spec, range)` returns the design `svf_design::from_spec(spec)` makes,
  with the clamp's two values, the rest's, a shelf's factor and the numbers over the range (13.16,
  13.17), or `invalid_argument` or `out_of_range` (17.3); `from_table()` checks the values as
  `from_spec()` would hold them, and a table that fails reaches the handler,
  `check::table_rejected`.
- **Ranges.** The range's corners within the designer's bounds of 13.7, holding the spec's
  `frequency`; a shelf's narrower by its factor (17.4).
- **What it keeps.** The design at rest, the clamp's lowest and highest control values, the
  rest's, the factor and the numbers.
- **Its arithmetic.** In `float` and `double` the values twice the corners, exactly. In fixed
  point a corner's q31 word is the `float` corner times 2^32, exact, rounded up for the lowest,
  down for the highest and to the nearest for a range of one point and for the rest, which is then
  clamped into them; the factor the root of the gain's A, or its reciprocal, as the designer
  makes it, in Q2.30 rounded half up.

<a id="CAT-SVF-CONTROLLED-DESIGN-U02"></a>
### 13.16 The count over a range (CAT-SVF-CONTROLLED-DESIGN-U02)

Where: `src/svf_design.cpp` `for_each_count_point` `words_at` `counted_at` `controlled_fixed`

- **Interface.** In fixed point, `controlled_fixed` counts the sums of magnitudes of the states
  and joints at each of `for_each_count_point`'s words, 17.5's points, and refuses with
  `out_of_range` a range at one of whose words they pass a limit, raised by a part in 1,024 and,
  for a range wider than one word, by 1/16 more.
- **Ranges.** The words of 13.15; the design's rows at rest.
- **What it keeps.** Nothing.
- **Its arithmetic.** At each word the rows with the fit's `g` times the factor and their `a1`
  and `a2` (`words_at`), refused where they are not damped as the row asks or `g` leaves the
  makers' bounds; the sums as 13.10 counts them, in `float`.

<a id="CAT-SVF-CONTROLLED-DESIGN-U03"></a>
### 13.17 The numbers over a range (CAT-SVF-CONTROLLED-DESIGN-U03)

Where: `src/svf_design.cpp` `unit_g_corner` `for_each_octave_point` `for_each_report_point` `widen` `controlled_numbers` `fixed_numbers_at`

- **Interface.** `controlled_numbers` in `float` and `double`, and `controlled_fixed` after its
  count, give the numbers over the range: the latency nominal at the rest corner, its deviation
  widened to cover each report point's band about it, and the tails and the residue the largest
  at the report points (17.6); `out_of_range` where an end's `g` times the factor leaves the
  makers' bounds.
- **Ranges.** The range of 13.15.
- **What it keeps.** Nothing.
- **Its arithmetic.** Each point's numbers are a design's, 13.8's and 13.9's at that corner; in
  fixed point the latency is the `float` designer's at the corner of the point's word and the
  tails and the residue the words' at the fit's `g`, 13.11's.


## 14. The four pull requests

This section is the record of the plan the work was built from, kept as it was written; what was
built is sections 2 to 13. Each ends with its battery green on every leg, both levels, and its
numbers on its cards from the run that measured them. The scripts of `CLAUDE.md`'s list are run
before each push: `check_layout.py`, `check_guards.py`, `check_umbrella.py`, `check_detail.py`,
`check_requirements.py`, `check_budgets.py`, `check_suppressions.py`, `scripts/tidy.sh`,
`check_naming.py` and `check_shifts.py`.

### 14.1 The design and the stage, in `float` and `double`

In this order, each step compiling and tested before the next:

1. `include/catenae/detail/svf_kernel.h`: `svf_frame`; the row and word aliases for every
   format; the ramp's word as one inline function.
2. `include/catenae/svf_design.h`: `svf_response`, `svf_spec<S>` with its setters, `svf_numbers`,
   `svf_design<S, Sections>` with its aliases, `from_table()` and the declaration of the compiled
   designer; `svf_min_frequency`, `svf_max_frequency`; a fixed-point `make()` returning
   `unsupported`. Its card in the moved form. `expected.h`'s comment on `unsupported` (4.4).
3. `src/svf_design.cpp`: the designer for `float` and `double` (rows, the damping, latency, tails,
   the residue), found by CMake's, waf's and the amalgamation's globs.
4. **The gated image, before anything is built on a `float` designer** (choice B):
   `bench/probe/svf_float_designer_probe.cpp`, which links `svf_design<float, 4>::make()` and a
   `float` stage's ramp and nothing else; `link_gate.SvfFloatDesignerHasNoSoftwareDouble`;
   `scripts/link_gate.py`'s rule, which today puts any image that links a designer outside the
   gate, extended to admit a designer in `float`; its entries in `scripts/ceilings.py`'s `PROBES`
   and `bench/ceilings.json`. If newlib's `tanf`, `expf`, `logf`, `log1pf` or `sqrtf` brings
   software double on a core without a double-precision unit, this is where it shows, and the
   work stops for section 16's third case before fixed point is built on that designer.
5. `tests/test_svf_design.cpp`, the image `catenae_tests_svf` in `tests/CMakeLists.txt`,
   `tests/compile_fail/svf_table_undamped.cpp`.
6. `include/catenae/svf.h`: the stage, steady first, then the ramp; a fixed-point `run()` a
   `static_assert`. Its card in the moved form.
7. `tests/test_svf.cpp`; `tests/test_designs.cpp`'s three additions;
   `tests/compile_fail/svf_fixed_run.cpp`; `tests/q31_traits.cpp`'s line.
8. `requirements/svf_design.sdoc`, `requirements/svf.sdoc`; the tests' `@relation` lines;
   `scripts/build_site.sh` and `docs.yml` taking the second image (section 12).
9. `include/catenae/catenae.h` (two includes, in order); `docs/contracts/glossary.md` rows for
   *row* (a section's five numbers, never the seven), *mix* (told apart from the stage `mix`),
   *stop*, *damping* and *morph* where the pages use them in a fixed sense, and the guide's
   Glossary page with them. *Corner* is a frequency throughout; the morph's five are stops.
10. `bench/icount/design_main.cpp` gains `svf`'s `make()` in `float` and `double` and the
    designers' probe its stack; `bench/icount/svf_main.cpp` and its `catenae_add_icount` lines,
    steady and ramping at 1, 2 and 4 sections in `float`, two channels, beside `biquad`'s
    scenarios. The designer's scenario checks its design against a tolerance and not a checksum,
    a `float` design's last bits being the target's `libm`'s. The scenarios land reporting only;
    their baselines are copied from the Bench run of that commit in a second one, named in
    `bench/README.md`, with the cards' cost rows from the same run.
11. `NOTICE.md`: the trial's "Throwaway" rows for `svf` replaced by what is carried (3.2's
    spread, 3.3's morph, as ideas, with `a2b2260`); Dekker's product named in the designer's
    comment, which is a published method and not carried code.
12. The trial's `svf`, all of it: `trial/taptools/svf.h`; its tests in `test_taptools.cpp`, the
    `host` class and its test among them (T13), which are built on it; its
    scenarios in `compare_with_taptools.cpp` (the 96 `svf` rows) and its part of
    `taptools_kernels.h`; the lines in `trial/CMakeLists.txt`; in `trial/README.md` the table's
    row, the comparison's two rows, the sizes and the text of T2, T12 and T13 where they speak of
    `svf_design` and `svf_params`, with T4, T8, T11 and T14 kept and a line on where each went;
    and "three kernels" made two wherever it is written (`trial/README.md`, `CLAUDE.md`,
    `PLAN.md`). `ramp.h` stays: the trial's `delay` uses it.
13. `PLAN.md`: section 13's question on low-frequency gain answered with the measured tables;
    the CS row's first part marked done; `CLAUDE.md`'s CS paragraph and "Where things are".

Exit: 11.1's 001 to 025 and 11.2's 001 to 021 each cited by a passing test in `float` and
`double`; the gated image green on the four bare-metal legs; the measured
`svf_min_frequency<float>`; `make()`'s instruction count and stack on the design's card, from
the run that measured them.

**As built.** The figures the battery prints are the library's own, and its requirements quote
them; where one differs from the model's quoted above, the model's stays this document's evidence
and the library's is what the card states. The words' damping is within 1.73 % of the row's over
the battery's 8,982 `float` designs (the model's 1.6 %, over its own set); the deviation is under
a dense search by at most 1.92 % and over it by at most 0.47 %, over 597 designs (the model's
1.42 % over); a band-pass of Q 10 at 1e-3 of the rate deviates by 1,692.1 frames (the model's
1,665); and with noise as input and a design in turn every 7 frames the largest state is 15.6
(the model's 16.9). The damping is checked as `1 - a1 - g a2` against `k a2`, the factor 2 of
both sides dropped. On the hosted Linux leg:

```sh
build/tests/catenae_tests_svf
```

The figures of that paragraph are the battery's, quoted as its run printed them; its requirements
(section 11) quote them too. `make()`'s cost is the ratchet's, which `bench/baselines.json` and
`bench/ceilings.json` hold for every key (Bench run 47618714793 first recorded them, and
`bench/README.md` tabulates them): its worst call of the design scenario's fifteen on the
Cortex-M33, a low-pass of four sections at 0.2, against `biquad_design`'s cookbook section, and
the static worst path of four sections' stack.

```{code-cell} ipython3
CEILINGS = json.loads((design.ROOT / "bench" / "ceilings.json").read_text())
made_cost = {fmt: BASELINES["m33"][name] for fmt, name in (("float", "callmax_design_svf"),
                                                            ("double", "callmax_design_svf_double"))}
cookbook = BASELINES["m33"]["callmax_design_cookbook"]
stack = {fmt: CEILINGS["m33"]["designers"][f"stack.{name}.static"]["recorded"]
         for fmt, name in (("float", "svf"), ("double", "svf_double"))}
for fmt in ("float", "double"):
    print(f"M33, make() in {fmt:6s}: {made_cost[fmt]:>9,} instructions, {cookbook / made_cost[fmt]:.0f} times fewer than "
          f"biquad_design's cookbook section ({cookbook:,}); four sections' stack {stack[fmt]:,} B")
```

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-DESIGN-U01, CAT-SVF-DESIGN-U03)
assert made_cost["float"] * 100 < cookbook and made_cost["float"] < made_cost["double"]
assert stack["float"] < stack["double"] <= 2048
```

### 14.2 Fixed point

1. 10.8's measurements, each a test or a bench scenario that prints its table, and this
   document's section 10 corrected where one differs, the maintainer reading it before the rest
   (it is where D47's "new design" is spent, and where choice F's condition is met or not).
2. `detail/svf_kernel.h`: the integer kernel and the reciprocal, over `detail/shift.h`, its sums
   in an accumulator of its own (10.3: `wide_accumulator`'s limbs are not the shape its products
   take).
3. `svf_design.h` and `src/svf_design.cpp`: the words, the rounding, the count, the refusals,
   the fixed tails and residue. `svf.h`: the integer ramp. `svf_fixed_run.cpp` removed and
   `make()`'s `unsupported` with it.
4. The tests of 11.1's 026 to 029 and 11.2's 022 to 029, the harness in q15, q31 and Q4.27.
5. `bench/icount/svf_main.cpp` and `design_main.cpp` gain the scenarios of q15, q31 and Q4.27,
   reported and then baselined as the first pull request's were.
6. The requirements' documents, the cards' fixed-point rows with their floors and tables,
   `PLAN.md` and `CLAUDE.md`.

Exit: every requirement cited in every format; the floors and the accepted set on the card from
the tests that print them; the counts on the soft-float M4 recorded by the leg that ran them.

### 14.3 The harness and the pages

One name for the example, the C ABI section, the notebook and the page: `filter_sweep`.

1. `bench/probe/`: a size probe and the link gate's `svf` set from a table
   (`link_gate.SvfImageHasNoSoftwareDouble`), with their entries in `scripts/ceilings.py`'s
   `PROBES` and in `bench/ceilings.json`, from the Bench run that measured them.
2. `examples/filter_sweep.cpp`: a filter whose cutoff a control thread sweeps by posting designs
   through a mailbox, the audio thread ramping to each; `catenae_add_example` inside the
   examples' threads gate, as `threads_and_clocks` is, and waf's table; it prints
   `CATENAE_EXAMPLE_DONE ok=1`, and keeps to the public surface and the shortest forms.
3. `capi/filter_sweep.cpp`, its section in `capi/catenae_manifest.h`, `capi/exports.txt`, the
   battery's and the C11 consumer's rows; `docs/contracts/c_abi.md`.
4. `notebooks/filter_sweep.ipynb`, executed: the ten responses against scipy's `freqz` of 2.1's
   biquad, a sweep's spectrogram with a ramp and without, the low-frequency gain and dead-band
   tables in `float`.
5. `guide/src/filter_sweep.md`, titled "A filter that moves", and its line in `SUMMARY.md`,
   written by a spawned agent on the Fable model (D53) from the example, the cards and the
   contract pages, within 1,700 words, its last line linking the notebook.

Exit: the ratchet and the ceilings green on their six keys; the site built with the page, the
notebook and the requirements' results.

## 15. What was decided, and what is open

**Decided by the maintainer, 2026-12-05**, five choices (O1, O3, O4, O6, O7) and one wording
(O5), and D58's words:

| | Question | Decided |
|---|---|---|
| O1 | The responses' names: Simper's, or `biquad_response`'s where the response is the same. | Simper's (`bandpass`, `bell`, `peak`), ten responses; the card's table says which cookbook response each is. |
| O3 | A bell or a shelf at two or four sections. | `make()` returns `unsupported`. |
| O4 | The type a fixed-point design is made in. | `float` (10.6). |
| O5 | D58's "closed forms". | Reworded then, and again after the audit: the nominal latency a closed form, the deviation at the points of section 6, the tails a recurrence from the stored words. |
| O6 | `svf_spec<S>` a template in the designer's type, where `biquad_spec` is one type in `double`. | A template (4.1). |
| O7 | Whether the design holds `a1` and `a2` beside the five. | It holds seven; `from_table()` takes five and derives two (4.2). |

**Decided by the maintainer, 2026-12-06**, the ten choices of the audit's record, each as that
record recommended it, and where this document carries it:

| | Choice | Here |
|---|---|---|
| A | The tails' oracle is the stage's own kernel run in `S`, not `biquad_design`'s search. | 7, 12; D58 and the CS row reworded |
| B | A gated image that links the `float` designer, in the first pull request; D36 extended to a designer in `float`. | 9, 14.1 step 4 |
| C | `k` at least 1/100 at every section count; `make()` and `from_table()` refuse words whose damping is not the row's within a stated fraction. | 2.2, 5.2, 7.1: an eighth |
| D | The decay from the stored words, by `log1p` and never through a pole radius; the exact tail counted to the level the design implies; the residue that level through the mixes. | 7.1 to 7.3 |
| E | The deviation over the grid and the points the design knows; a threshold away from the tie; the reference by response, a morph's at the corner then at DC. | 6 |
| F | q15 runs the 64-bit kernel q31 and Q4.27 share, its cost on the soft-float M4 measured before it is fixed. | 10.2, 10.8 item 1 |
| G | The two states saturate. | 10.3 |
| H | Fixed point accepts by the true worst case, the sum of magnitudes, counted in `make()`; the accepted set stated per response; mixes in Q5.26. | 10.2, 10.5 |
| I | 30 fraction bits in the fixed ramp's step. | 10.7 |
| J | A cascade's sharpest section last, the noise it costs stated. | 3.2 |

**Three things the revision found that the record did not have**, each done as the choice it
falls under intends. The maintainer read them on 2026-12-06 and kept each as it is here:

1. *The level of choice D.* The record's estimate of where the states stop, the smallest normal
   value times `1 / a1 + 1 / a2`, is exceeded tenfold at Q 1/16 and for a time near half the
   rate. 7.3's level is a bound with a proof instead; it is larger (by 30 at a low corner), so
   the exact tail is a few per cent shorter and the residue larger, 1e-33 where it was to be
   1e-35. *Kept: the proven bound.*
2. *The cost of choice H.* The record put the count at about `45 Q / (pi f)` frames a section and
   it is that: 4.5 million frames at the lowest corner and Q 100. 10.5 says what it means for a
   design made on a core without a floating-point unit, and 10.8 measures it. A closed form that
   would avoid it was tried and is too loose for a cascade to be the rule. *Kept: `make()`
   counts, and pull request 2 measures the cost before anything is fixed.*
3. *What the limits leave near half the rate.* The accepted Q falls above a quarter of the rate,
   to 20 at 0.45 and 4 at 0.49 (10.5's table). That is the filter: `ic2` there carries `g` times
   the band-pass node. More bits above the format's range would widen the table at the cost of
   bits below the sample, of which q31 has 24. *Kept: 8 bits above, the table a limit on the
   card.*

**Decided by the maintainer, 2026-12-06**, the three questions that were still open:

| | Question | Decided |
|---|---|---|
| O2 | `q` and `resonance` in one spec, each read at the section counts it applies to. | Both, as written (4.1, 3.2): `q` at one section, `resonance` at two and four. |
| O8 | The model when CS is done: kept as a sketch or removed. | Kept until pull request 2 has used it; his choice then. |
| O9 | The control input (`PLAN.md` section 13), which pull request 4 waits on. | Worked after pull request 3. The first three do not depend on it. |

**Decided by the maintainer, 2026-12-07**, on reading 10.9:

| | Question | Decided |
|---|---|---|
| P1 | Choice F's condition: q15 on the 64-bit kernel, at q31's cost. | Not yet. A q15 kernel of 32-bit states is measured first, at 4 to 8 bits above full scale, for its cost on the Cortex-M cores, its failures (steps, cycles at rest, the lowest frequency of each response) and its accepted set, in `docs/sketches/svf/` and thrown away after; this document then proposes a split and he chooses. The 64-bit q15 stays in the branch until then. |
| P2 | The count in `make()`, at the cost 10.9 measures. | Kept (10.5). A design needed cheaply on a core without a floating-point unit is made ahead and given to `from_table()`. |
| P3 | The two Newton steps of a ramp frame, against the quotient. | Kept (10.4). |
| P4 | Mixes whose weighted sum the output's sum cannot hold exactly. | Refused, by `make()` and `from_table()` (10.3). |

Pull request 2 goes on for q31 and Q4.27 meanwhile, q15's rows open on the cards and in the
requirements until P1 is decided.

**Decided by the maintainer, 2026-12-07**, on reading 10.10:

| | Question | Decided |
|---|---|---|
| P1 | q15's states: the 64-bit kernel, or 32-bit states at a headroom 10.10 measures. | 32-bit states at 6 bits above full scale and 10 below the sample (10.10's proposal); the 64-bit q15 goes. |
| P5 | What q15's `make()` does below a response's lowest corner, 10.10's table. | It accepts the design, its lowest frequency staying 1e-4 as q31's; the card and the requirements state, per response, how many bits a step misses and what it rests at below that corner, and `flush_residue()` reports the rest. |
| P6 | How pull request 2 goes up. | One pull request, q15 built on its branch beside q31 and Q4.27. |

**Decided by the maintainer, 2026-12-07**, on reading 10.11's costs:

| | Question | Decided |
|---|---|---|
| P7 | Whether `make()` in q31 and Q4.27 runs the residue's responses, at 6.2 to 7.3 times the q31 set's largest call, where the residue they bound is 0 at every design measured, or states that residue as 0. | Kept, as built: the bound is computed in every fixed format. A design needed cheaply is made ahead and given to `from_table()`, which runs neither the count nor the responses. |

Open now: nothing of this design. A cutoff at signal rate, which was open, is built (15.1). 10.11 is what pull request 2 builds of P1 and P5: q15's kernel, its count, and a residue
bound from the kernel's roundings that reports a few of the sample's last bits where 10.6's gave
up to four full scales at 1e-4 with 10 bits below the sample, used in all three fixed formats.

### 15.1 A cutoff at signal rate

When this document was written it was not designed here, and waited on a control input. That
input is D61's, designed in `docs/design/control.md`, whose S1 to S82 are the maintainer's
answers to it; its first act was the measurement the CS row named, by the ratchet, of what the
control carries: a frequency through a fit that a generator writes, kept over `tan` in the
sample's type and over `g` itself (`control.md` 6.3, Bench run 48633116468). The kernel of 2.1
was the form it needed, `g` a frame and `a1` and `a2` derived a frame. It is built, and section 17
is its design.


## 16. What would stop the work

Each is a place to stop and report, not to redesign in passing.

- **`float` does not hold in C++ what it holds in the model**: a design inside the bounds whose
  words fail the damping check, a settled gain off by more than the table's, a dead band wider
  than 2.2's. Then `svf_min_frequency<float>` is where it does hold, section 13's answer is
  that, and D58's premise for a float designer is weaker than stated.
- **A tail is shorter than the stage's own decay** for some design the model's grid missed, in
  either type. A tail shorter than the truth breaks a chain's flush. The battery's grid is wider
  than the model's; a failure there is fixed in the bound's derivation, not by a margin. The
  same for an output above `flush_residue()` after the tail.
- **A `float` designer cannot be kept from software double** on a core without a
  double-precision unit (a `libm` single-precision routine that calls a double one). Step 4 of
  14.1 will say, before anything rests on it; the remedy is the designer's own `tan`, `exp` and
  `log` in `float`, which is a larger change and the maintainer's to weigh.
- **The 64-bit kernel's cost in q15 on the soft-float M4 is refused** (choice F's condition).
  Then q15's column is designed again with 32-bit states and bounds for promises, before any
  fixed-point code. *10.9 measured it; P1 chose the 32-bit column 10.10 measured (10.11).*
- **The count in `make()` is refused** at the cost 10.8 measures. Then acceptance is a table
  shipped with the library or a looser closed form with a smaller accepted set, his choice of
  the two, and 10.5 is rewritten. *Kept at 10.9's cost (P2).*
- **A fixed-point state or output cycles at rest** in C++ where the model's did not, or a
  saturated stage does not come back. Either changes 10.3, and section 10 is rewritten before
  the code goes on.
- **The seeded reciprocal is taken on too few frames to be worth its code.** Then a ramp frame
  divides, D58's "without a divide a frame" holds only where 10.8 says, and its sentence says so.
  *Taken on 97 % of ramp frames, and kept (10.9, P3).*


## 17. A cutoff at signal rate

`svf<S, Ch, Sections, svf_control::frequency>` is the filter whose corner a control sets every
frame, and `svf_controlled_design<S, Sections>` its design: CS's fourth pull request, which is
CC's third (D61). Its design was written in `docs/design/control.md`, section 6, over a sketch
whose measurements chose it, and the maintainer's answers to it are that document's S1 to S82;
this section is what was built of it, as sections 2 to 10 are of the designed filter, and its
numbers are the C++'s, through the bridge. It was added after this document became a notebook,
and is numbered after section 16 so that the numbers other documents cite do not move. Its
requirements are `requirements/svf_controlled_design.sdoc` and CAT-SVF-031 to 040 in
`requirements/svf.sdoc`; its battery is `tests/test_svf_control.cpp`, in an image of its own,
`catenae_tests_svf_control`; its units are 13.13 to 13.17.

### 17.1 What the control replaces

A control is a fraction of Nyquist, `unit::frequency`: a value of `S` in `float` and `double`
and a q31 word in fixed point, whatever the audio's format. Every channel takes the one control,
a value a frame, and `run_held` holds the last one. The control replaces `g`, and with it `a1`
and `a2`, every frame; `k`, the mixes and a shelf's factor are the design's, and a new design is
ramped to as section 8 says. The design at rest's own `g` is not read: `reset` computes `g` from
the rest corner by the fit, as it would from a control resting there, so `run_held` is `run`
with a repeated value in every bit (CAT-SVF-032).

A controlled design is a type of its own, so that the designed filter's design, its tables in
ROM and its mailboxes' slots did not grow by what the control needs (`control.md` 6.1). It
holds:

| Member | What it is |
|---|---|
| `design()` | an `svf_design<S, Sections>` at the rest corner: `k`, the mixes and the ramp the stage runs |
| `lowest()`, `highest()` | the clamp's two control values (17.3) |
| `rest()` | where a held control rests before any frame |
| `factor()` | a shelf's: what the fit's `g` is multiplied by, 1 for every other response (17.4) |
| `numbers()` | the latency, the tails and the residue over the range (17.6) |

It is made by `from_spec(spec, range)` from an `svf_spec<S>`, which gains nothing, and an
`svf_control_range<S>`, or by `from_table(design, lowest, highest, rest, factor, numbers)`, which
checks the values as `from_spec()` would hold them and counts nothing (CAT-SVF-CONTROLLED-DESIGN-008).

### 17.2 How `g` follows the control: the fit

`g` = tan(πc/2) for a control c. The stage takes it by a fit, with no call into the maths
library:

```
g = c R(c^2) / ((1 - c)(1 + c)),    R(u) = tan(π sqrt(u) / 2)(1 - u) / sqrt(u)
```

R has no pole on [0, 1], so a polynomial in u of low degree holds it: degree 5 in `float` and in
Q2.30, degree 10 in `double`, written by `tools/reference/make_control_tables.py` over mpmath
into `detail/control_tables.h` (CAT-CONTROL-TABLES-002). A frame's `g` is Horner's rule, one
division, and for a shelf one multiply, once a frame and not once a section or a channel. In
fixed point c in q31 gives `g` in Q5.26 in integers: u = c^2 floored to Q0.32, R by Horner in
Q2.30 with each product floored, c R floored by three bits, and one division of 64 bits by
2^32 - u, its quotient rounded to the nearest. The function is defined inside the clamp: below
the word 2^15 the divisor's 32-bit word is 0, and the clamp's lowest word is far above it.

`tan` in the stage's type was measured beside it and set aside: it costs more on every key, 2.6
times the fit's `g` on the M4F and 8.8 on Hexagon (Bench run 48633116468, `control.md` 6.3), it
is a call into the maths library on the audio path, and fixed point cannot use it. The cell runs
the fit through the bridge, in `float` over 200,001 controls from 2e-4 to 0.9998 and in fixed
point over every 1,021st word of the widest clamp, against the tangent in `double`:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U07)
c_float = np.linspace(2e-4, 0.9998, 200001).astype(np.float32).astype(np.float64)
fit_float = lib.svf_fit("float", c_float)
float_error = float(np.max(np.abs(fit_float / np.tan(np.pi * c_float / 2.0) - 1.0))) * 2.0 ** 24
words = np.arange(32768, 2104534016 + 1, 1021, dtype=np.int64)
fit_words = lib.svf_fit("q31", words)
tangent_words = np.tan(np.pi * words / 2.0 ** 32) * 2.0 ** 26
off = np.abs(fit_words - tangent_words)
low = words <= 2 ** 30
print(f"float: the fit within {float_error:.3f} of 2^-24 of the tangent")
print(f"q31: within {off[low].max():.3f} of Q5.26's last bit to a quarter of the rate, {off[~low].max():.2f} above "
      f"it, {np.max(off[~low] / tangent_words[~low]):.3g} of g; it falls from one word to the next "
      f"{int(np.sum(np.diff(fit_words) < 0))} times")
design.bounded("float, the fit against the tangent, of 2^-24", float_error, 4.62, "{:.3f}")
design.bounded("q31 to a quarter of the rate, of Q5.26's last bit", float(off[low].max()), 0.59, "{:.3f}")
design.bounded("q31 above a quarter, of g", float(np.max(off[~low] / tangent_words[~low])), 9.2e-9, "{:.3g}")
assert np.all(np.diff(fit_words) >= 0), "the fit fell from one word to the next"
```

The battery's test measures every `float` from 2e-4 to 0.9998, and `double` against `long double`
where it holds 64 bits (CAT-SVF-CONTROLLED-DESIGN-009). The designer takes `g` as `tan` in its
own type, so the fit's word and the designer's are the same at some corners and not at others;
`control.md` 6.3 tables how often, and 17.7 what that does to the output.

### 17.3 The range, and the clamp

A range is two corners in cycles per sample, the spec's unit, in the designer's type
(`svf_control_range<S>`); a member left at 0 is the spec's own `frequency`, so a range left as
an aggregate leaves it is one point, and a stage made so does not move. `from_spec()` refuses
with `out_of_range` a range outside the designer's bounds, one whose lowest is above its highest
or that does not hold the spec's `frequency`, a shelf's past its factor (17.4) and, in fixed
point, one its count refuses (17.5); a corner that is not a number is `invalid_argument`.

**The clamp's words.** In `float` and `double` the two words are twice the range's ends, which
is exact. In fixed point a range of one point is one word, the nearest q31 word to twice its
corner, and so is its rest; a wider range has its lowest end rounded up to a word and its highest
down, so the clamp never leaves the range asked for, and its rest is rounded to the nearest and
then clamped into them (CAT-SVF-CONTROLLED-DESIGN-003). The cell makes three q31 ranges and holds
each word to that rule:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-CONTROLLED-DESIGN-U01)
def q31_word(corner):
    """Twice a float corner, of 2^31: exact, since a float times a power of two is."""
    return 2.0 * float(np.float32(corner)) * 2.0 ** 31


for lowest, highest, rest in ((0.0001, 0.49, 0.01), (0.001234567, 0.2345678, 0.0123456789), (0.1, 0.1000001, 0.10000005)):
    d = lib.svf_controlled_make("q31", 1, spec("lowpass", rest), lowest, highest)
    want = (math.ceil(q31_word(lowest)), math.floor(q31_word(highest)))
    want_rest = min(max(round(q31_word(rest)), want[0]), want[1])
    print(f"{lowest} to {highest}, at rest at {rest}: the words {int(d['lowest']):,} to {int(d['highest']):,}, "
          f"at rest {int(d['rest']):,}")
    assert (d["lowest"], d["highest"], d["rest"]) == (*want, want_rest), (lowest, highest, rest)
one = lib.svf_controlled_make("q31", 1, spec("lowpass", 0.0123456789))
assert one["lowest"] == one["highest"] == one["rest"] == round(q31_word(0.0123456789))
print(f"a range of one point at 0.0123456789: the one word {int(one['rest']):,}")
```

**The clamp.** A frame's control is clamped before anything is computed from it: one below the
range takes its lowest, one above its highest, and one that is not a number its lowest. The test
for a NaN reads the control's bits, an exponent of all ones and a fraction that is not zero, so
that it holds under a consumer's `-ffinite-math-only`, under which a comparison alone lets a NaN
through. A negative frequency is below the range, so a filter has no through-zero, and the 1
`octaves_to_frequency` gives at or above Nyquist is the highest (CAT-SVF-033). The cell runs a
`float` band-pass over 0.02 to 0.15 of the rate under a control that is not a number, below and
above the range at one frame in seven each, and again under those values clamped by hand: the two
outputs are the same bits.

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U08)
clamp_spec = spec("bandpass", 0.05, 4.0)
clamp_design = lib.svf_controlled_make("float", 1, clamp_spec, 0.02, 0.15)
rng = np.random.default_rng(20261212)
x = rng.uniform(-0.5, 0.5, 7000)
wild = 0.1 + 0.15 * np.sin(0.0137 * np.arange(7000))
wild[0::7], wild[3::7], wild[5::7] = np.nan, 5.0, -1.0
tame = np.where(np.isnan(wild), clamp_design["lowest"],
                np.clip(wild, clamp_design["lowest"], clamp_design["highest"]))
y_wild, _ = lib.svf_controlled_run("float", 1, [(0, clamp_spec, 0.02, 0.15)], x, wild)
y_tame, _ = lib.svf_controlled_run("float", 1, [(0, clamp_spec, 0.02, 0.15)], x, tame)
print(f"the clamp's words {clamp_design['lowest']:.8g} and {clamp_design['highest']:.8g}; "
      f"the two outputs the same bits: {np.array_equal(y_wild, y_tame)}")
assert np.array_equal(y_wild, y_tame)
```

**During a ramp.** Each design was accepted over its own range with its own `k`, and a ramp's
frames have a `k` between. So while a ramp runs the clamp is the intersection of every range set
since a ramp last landed, which the stage holds as two words of its state, and from the ramp's
last frame it is the new design's (CAT-SVF-034). Where the ranges do not meet there is no
intersection, and the stage holds the control at the new range's end nearest the old one from the
ramp's first frame until it lands, so nothing steps when it does; `g` steps where it starts, to a
corner the old `k` was never counted at (17.8).

### 17.4 A shelf

A shelf's row holds `g` times the root of its gain's A for a high shelf and over it for a low
one (3.1), so the stage multiplies each frame's `g` by a factor the design holds: one multiply a
frame, a shelf having one section. The factor ramps with the mixes, since a factor that stepped
while they ramped would step the corner under a change of gain. It takes `g` out of the makers'
bounds near the ends of the range, so `from_spec()` refuses a range either of whose ends, times
the factor, leaves them, and a shelf's widest range is narrower than another response's by it
(CAT-SVF-CONTROLLED-DESIGN-005). At +24 dB, against the requirement's ends:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-CONTROLLED-DESIGN-U01)
shelf_edges = [("float", "high_shelf", 0.01, 0.4998, 0.01, 0.4999), ("q31", "high_shelf", 0.1, 0.4801, 0.1, 0.4802),
               ("float", "low_shelf", 0.0001996, 0.2, 0.0001995, 0.2)]
for fmt, response, lo_in, hi_in, lo_out, hi_out in shelf_edges:
    inside = lib.svf_controlled_make(fmt, 1, spec(response, 0.2, gain_db=24.0), lo_in, hi_in)
    outside = lib.svf_controlled_make(fmt, 1, spec(response, 0.2, gain_db=24.0), lo_out, hi_out)
    factor = inside["factor"] / (2.0 ** 30 if fmt in FIXED else 1.0)
    print(f"{fmt} {response}, factor {factor:.7f}: {lo_in} to {hi_in} made, {lo_out} to {hi_out} {outside}")
    assert isinstance(inside, dict) and outside == "out_of_range"
```

Where a shelf's poles stand is where its row's `g` is, not at the control's corner: with +24 dB
a high shelf's are at a quarter of the rate when its corner is 0.147886 of it. What fixed point
counts and where a design's numbers are taken (17.5, 17.6) are placed by the row's `g` for that
reason.

### 17.5 What fixed point counts over a range

A fixed-point `svf_design` counts the sums of magnitudes of its states and joints at its one
corner and refuses a design that could pass their limits (10.5). A control moves the corner, and
the sums rise with it, with narrow peaks where the row's `g` is the tangent of π p/q for a small
fraction p/q of the rate: at a quarter of the rate one section's larger sum is 2Q exactly, 10 %
above its sides a 64th of an octave away at Q 100 (`control.md` 6.6). So `from_spec()` counts a
range at:

- its two ends;
- two points to the octave, counted down from the upper end;
- each corner inside the range at which the row's `g` is the tangent of π p/q, q up to 24, of
  which there are 89 below a half, and a point a 64th of an octave either side of each, a side
  point inside the range counted whether or not its fraction is.

Each point is a control's word, and its sums are of the fit's `g` at that word times the factor,
which is what the stage will run. For a range of one point that is `svf_design`'s count at the
fit's word, compared with the limits as it is there. For a wider range the largest sum is raised
by 1/16 first, the margin for what lies between the points: the design's search found the count
short by at most 5.43 % over 252 designs, past the 1/32 it had first and under 1/16 (S75). So a
range of two words is refused where the one point beside it is accepted, which is the margin's
own step. The battery's search through `from_spec()` at 1,920 corners to the octave finds no
accepted range holding a corner that `from_spec()` refuses alone (CAT-SVF-CONTROLLED-DESIGN-004).
The witness that moved the margin is a q15 morph of two sections at a resonance of 0.977515 and a
position of 0.08, which 1/32 accepted over 0.053785 to 0.254925 of the rate with a steady corner
past its limit:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-CONTROLLED-DESIGN-U02)
witness_spec = spec("morph", 0.1, 0.7071, resonance=0.977515, position=0.08)
witness_over = lib.svf_controlled_make("q15", 2, witness_spec, 0.053785, 0.254925)
witness_at = lib.svf_controlled_make("q15", 2, witness_spec)
print(f"the q15 morph over 0.053785 to 0.254925 of the rate: {witness_over}; at its rest corner 0.1 alone: "
      f"{'made' if isinstance(witness_at, dict) else witness_at}")
assert witness_over == "out_of_range" and isinstance(witness_at, dict)
```

The count is most of what a ranged `from_spec()` costs, and it is the design's, not a constant:
each point runs the cascade's responses over its practical tail (10.5). The ratchet brackets the
worst call of a set of designs and three q31 low-passes alone (`bench/icount/design_main.cpp`):

```{code-cell} ipython3
# A record: the ratchet's baselines, Bench run 48650692988 (bench/README.md), on the Cortex-M33.
RANGED_ROWS = {
    "callmax_design_svf_ranged": "float: the worst of six designs over a range",
    "callmax_design_svf_ranged_double": "double: the same, in software on this core",
    "callmax_design_svf_ranged_q31": "q31: the same, the count among it",
    "callmax_design_svf_ranged_count_short": "q31 low-pass over 0.01 to 0.4, Q 0.7071",
    "callmax_design_svf_ranged_count_sharp": "q31 low-pass over 0.01 to 0.4, Q 20",
    "callmax_design_svf_ranged_count_lowest": "q31 low-pass over 1e-4 to 0.01, Q 100",
}
for row, what in RANGED_ROWS.items():
    print(f"{BASELINES['m33'][row]:>15,}  {what}")
```

A design needed cheaply is made ahead, at build time or on another thread, and given to
`from_table()`, as the designed filter's are (P7).

### 17.6 What a controlled design reports

A design reports a latency, its deviation, two tails and a residue. A controlled design reports
each over its range, at its report points: the range's two ends, two points to the octave counted
down from the upper end, and the corner at which the row's `g` is 1 where the range holds it, a
quarter of the rate for every response but a shelf. Its latency is nominal at the rest corner and
its deviation the least that covers the latency band of the design at each point; its tails and
its residue are the largest there, in fixed point those of the words at each point's control
(CAT-SVF-CONTROLLED-DESIGN-006). A flush holds the control, so the stage is steady through its
tail somewhere in the range. The point where `g` is 1 is there because a band-pass's delay is
least near a quarter of the rate, so the two ends alone do not cover it, and because the residue
at a deadbeat row is the largest. The cell makes the requirement's two examples:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-CONTROLLED-DESIGN-U03)
for rest in (0.05, 0.45):
    bp = lib.svf_controlled_make("float", 1, spec("bandpass", rest, 10.0), 0.05, 0.45)
    print(f"band-pass, Q 10, over 0.05 to 0.45, at rest at {rest}: {bp['latency_deviation']:.3f} frames of deviation")
    assert abs(bp["latency_deviation"] - 54.852) < 5e-3
lp = lib.svf_controlled_make("float", 1, spec("lowpass", 0.001, 10.0), 0.001, 0.1)
print(f"low-pass, Q 10, over 0.001 to 0.1, at rest at 0.001: {lp['latency_deviation']:.3f}")
assert abs(lp["latency_deviation"] - 3167.204) < 5e-3
```

Each number is the largest over the points, not over the range (CAT-SVF-CONTROLLED-DESIGN-007).
The worst the battery found is a band-pass of Q 0.5 over 0.2119 to 0.42379 of the rate at rest at
its upper end, whose corner 0.37623 needs 7 % more deviation than the points report; four points
to the octave would leave 1.93 %, sixteen 0.14 %, each a design's worth of work, and sixteen would
still leave a cascade's residue short (S60, S65). The cell measures it:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-CONTROLLED-DESIGN-U03)
miss = lib.svf_controlled_make("float", 1, spec("bandpass", 0.42379, 0.5), 0.2119, 0.42379)
there = lib.svf_make("float", 1, spec("bandpass", 0.37623, 0.5))
needs = abs(there["nominal_latency"] - miss["nominal_latency"]) + there["latency_deviation"]
print(f"reported {miss['latency_deviation']:.4f} frames of deviation; the corner 0.37623 needs {needs:.4f}, "
      f"{100.0 * (needs / miss['latency_deviation'] - 1.0):.2f} % more")
assert abs(miss["latency_deviation"] - 1.3727) < 1e-4 and abs(needs - 1.4688) < 1e-4
```

### 17.7 A frame

A frame of the controlled stage, in `frames_of`, in this order:

1. Where a ramp runs, its frames left step down and each section's row and the factor are 8.1's
   words at that count; on the ramp's last frame the clamp becomes the new design's range.
2. The frame's control is read and kept as the held value, then clamped (17.3).
3. `g` is the fit of the clamped control times the factor (17.2), and replaces each section's
   row's `g`.
4. Each section's `a1` and `a2` are derived from `g` and the row's `k`. In `float` and `double`
   by 13.1's `svf_derived`. In fixed point by 10.4's reciprocal, by three cases: where the
   divisor is the frame before's, the frame before's `a1` is kept; where it moved by at most
   1/256 of itself, two Newton steps from it; else the quotient and one step. The first case is
   what makes a control at rest the same filter every frame (CAT-SVF-036).
5. Each channel goes through the sections as the designed stage's frame does, 13.1's or 13.3's.

So a control that has not moved since the reset is the designed stage of the fit's `g`, and
where the fit and the designer's `tan` give one word, as in q31 at 1e-4, 0.01 and 0.1 of the
rate, it is the designed stage bit for bit; where they do not, the two outputs differ by the
corner's error times the design's slope there (CAT-SVF-037). The cell holds a q31 low-pass of
Q 10 at each of those corners against the designed stage, on a sine at its corner:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U07, CAT-SVF-U08)
for corner in (1e-4, 0.01, 0.1):
    s = spec("lowpass", corner, 10.0)
    held = lib.svf_controlled_make("q31", 1, s)
    x = np.round(0.09 * np.sin(2.0 * np.pi * corner * np.arange(20000)) * 2.0 ** 31)
    y_held, _ = lib.svf_controlled_run("q31", 1, [(0, s, 0.0, 0.0)], x, np.full(len(x), held["rest"]))
    y_designed = lib.svf_run("q31", 1, [(0, s)], x)
    same_word = lib.svf_fit("q31", [held["rest"]])[0] == made("q31", "lowpass", corner, q=10.0)["rows"][0][0]
    print(f"{corner}: the fit's word and the designer's the same: {same_word}; the outputs the same bits: "
          f"{np.array_equal(y_held, y_designed)}")
    assert same_word and np.array_equal(y_held, y_designed)
```

**Its cost.** The ratchet runs 12,800 frames of a Butterworth low-pass of two sections under a
control at rest, a slow sweep and a fast one, and the designed filter inside one ramp
(`bench/icount/svf_control_main.cpp`, `bench/README.md`, "A cutoff at signal rate"):

```{code-cell} ipython3
# A record: the ratchet's baselines, Bench run 48659255941 (bench/README.md), instructions a frame
# (Hexagon's in packets) at one channel, over 12,800 frames.
CONTROL_ROWS = ("svf_ctl_rest_f32_1", "svf_ctl_fast_f32_1", "svf_long_ramp_f32_1", "svf_ctl_rest_q31_1",
                "svf_ctl_slow_q31_1", "svf_ctl_fast_q31_1", "svf_long_ramp_q31_1", "svf_ctl_rest_q15_1",
                "svf_ctl_fast_q15_1")
print(f"{'':22}" + "".join(f"{key:>11}" for key in KEYS))
for row in CONTROL_ROWS:
    print(f"{row:22}" + "".join(f"{BASELINES[key][row] / 12800:>11.1f}" for key in KEYS))
```

In `float` a frame costs the same wherever the control is, the fit and a frame's division being
the same work at any corner, and less than the designed filter's inside a ramp, which steps five
words a section. In fixed point a moving control costs more than one at rest: a section's
reciprocal is kept while its divisor holds, two Newton steps follow it while it moves by at most a
256th, and the quotient is taken again past that, so a control at audio rate costs a division a
section a frame, and near Nyquist any moving control does.

### 17.8 A moving control

The count of 17.5 is of a filter at rest at each `g`. Under a moving control with an input no
bound is known, as none is for a moving design (8.4): a state can pass the largest steady sum the
count saw and reach its limit, where the kernel saturates, and with the control then held and no
input it comes back (CAT-SVF-038). The hardest control the design's search found over 0.0002 to
0.498 of Nyquist repeats every 44 frames: a frame at the upper end, twenty at the lower and a
frame at the upper end again, the input at full scale of one sign and then of the other. The cell
drives q31 low-passes over that range with it for 60,000 frames, then holds the control at the
upper end with zero input; beside each, the largest steady sum of either state at the corners of
the top two octaves, where the sums rise toward the upper end, from the model:

```{code-cell} ipython3
:tags: [assert]

# @design(CAT-SVF-U08)
def largest_steady_sum(q, corners=120, frames=40000):
    """The model: the largest sum of magnitudes of either state of a low-pass of Q `q` at rest,
    over an impulse's response, at corners of the two octaves below 0.249 of the rate."""
    g = np.tan(np.pi * 0.249 * 0.25 ** (np.arange(corners + 1) / corners))
    a1 = 1.0 / (1.0 + g * (g + 1.0 / q))
    a2 = g * a1
    ic1, ic2, s1, s2 = (np.zeros_like(g) for _ in range(4))
    for n in range(frames):
        v1 = a1 * ic1 + a2 * ((1.0 if n == 0 else 0.0) - ic2)
        v2 = ic2 + g * v1
        ic1, ic2 = 2.0 * v1 - ic1, 2.0 * v2 - ic2
        s1 += np.abs(ic1)
        s2 += np.abs(ic2)
    return float(max(s1.max(), s2.max()))


phase = np.arange(60000) % 44
upper = np.isin(phase, (0, 21, 22, 43))
drive = np.where(phase < 22, -2.0 ** 31, 2.0 ** 31 - 1.0)
for q in (93.0, 90.0, 85.0):
    s = spec("lowpass", 0.1, q)
    d = lib.svf_controlled_make("q31", 1, s, 0.0001, 0.249)
    control = np.concatenate([np.where(upper, d["highest"], d["lowest"]), np.full(400000, d["highest"])])
    y, top = lib.svf_controlled_run("q31", 1, [(0, s, 0.0001, 0.249)], np.concatenate([drive, np.zeros(400000)]),
                                    control)
    steady = largest_steady_sum(q)
    still = np.nonzero(y[60000:])[0]
    print(f"Q {q:g}: the states reach {top:.2f} full scales where the largest steady sum is {steady:.2f} "
          f"({100.0 * (top / steady - 1.0):+.1f} %); held with no input, the output is 0 from frame "
          f"{int(still[-1]) + 1 if len(still) else 0:,}")
    assert top <= LAYOUT["q31"]["state_limit"] and (top == LAYOUT["q31"]["state_limit"] if q > 92.0
                                                    else top > 1.05 * steady)
    assert len(still) == 0 or still[-1] < 300000
```

A ramp's words are no design's either: a design set whose range does not meet the clamp steps `g`
at the ramp's first frame to the new range's nearest end while `k` is still the old design's, and
the battery's ramp of 1,048,576 frames in q31, from a low-pass of Q 60 over 0.01 to 0.1 of the
rate to one of Q 2 over 0.45 to 0.49, takes the states to their limit for 13,594 frames, which they
never pass (CAT-SVF-039). In `float` a `g` no design holds, up to 3,183 at the top of the range,
leaves the damping of a frame's words within 3.743 % of `k a2` at a `k` of 0.01, and the kernel's
own test refuses none (CAT-SVF-040).

A control at audio rate makes the filter a filter of no one response: its output has components
at sums and differences of the input's frequencies and the control's, which nothing band-limits.
That has no value a test could pin, so it is said here and on the card, and not required.
