# Copyright 2026 Timothy Place
"""What docs/design/yin.md quotes of accuracy: `python3 measure.py [SECTION ...]`, every section when
none is named. It calls the sketch's chains through `chains.cpp`'s library (YIN_LIBRARY, which run.sh
builds, for `quiet` YIN_LIBRARY_BARE and YIN_LIBRARY_LOW, with no floor under a dip's running sum and
with a sixteenth of it, and for `sinc` YIN_LIBRARY_SINC, with every dip's depth read by the sinc) and the paper's model in model.py. Every signal is made here, from sums of
sines whose frequency is known at every frame, and every seed is fixed. Unless a section says "in
phase", each partial has a phase of its own, drawn, so a `saw` or a `pulse` has that wave's spectrum
and not its shape. A gross error is over 316 cents either way, 20 % above; "none" is a window with no
pitch. A cell "none/gross/n worst(rms)" counts the first two among n results and gives the rest's error
in cents.
"""
import ctypes
import os
import sys

import numpy as np

import model

LIBRARY = ctypes.CDLL(os.environ["YIN_LIBRARY"])
BARE, LOW, SINC = [ctypes.CDLL(os.environ[name]) if name in os.environ else None
                   for name in ("YIN_LIBRARY_BARE", "YIN_LIBRARY_LOW", "YIN_LIBRARY_SINC")]
WAYS = [(2, 24000), (3, 32000), (4, 48000), (8, 96000), (16, 192000)]
FACTORS = {22050: 2, 24000: 2, 32000: 3, 44100: 4, 48000: 4, 88200: 8, 96000: 8, 176400: 16, 192000: 16}
LONGEST, HOP, WINDOW = 300, 120, 360
CUTOFF, HIGHEST = 0.2, 0.175  # cycles per frame of the detector's input: 2400 and 2100 Hz at 12 kHz
BANDS = [(41, 200), (200, 800), (800, 2000)]
KINDS = ["sine", "saw", "pulse", "weak"]


class Request(ctypes.Structure):
    _fields_ = [("lowest", ctypes.c_double), ("highest", ctypes.c_double), ("threshold", ctypes.c_double),
                ("cutoff", ctypes.c_double), ("call", ctypes.c_uint32), ("nominal", ctypes.c_double),
                ("deviation", ctypes.c_double), ("memory", ctypes.c_uint64)]


def pointer(a, kind):
    return a.ctypes.data_as(ctypes.POINTER(kind))


def chain(x, factor, order=2, sanitized=1, cutoff=CUTOFF, lowest=0.0, highest=HIGHEST, threshold=0.1, call=None,
          library=None):
    """The chain's results, (n, 2), what it gave the detector, and the request filled in."""
    m = 4 if factor == 104 else factor
    r = Request(lowest, highest, threshold, cutoff, call or 40 * m)
    x = np.ascontiguousarray(x, np.float32)
    y, out = np.zeros(len(x) // m + 64, np.float32), np.zeros(2 * (len(x) // m // 32 + 8), np.float32)
    n = (library or LIBRARY).yin_chain(factor, order, sanitized, ctypes.byref(r), pointer(x, ctypes.c_float),
                          ctypes.c_size_t(len(x)), pointer(y, ctypes.c_float), pointer(out, ctypes.c_float))
    assert n >= 0, n
    return out[:2 * n].reshape(-1, 2).astype(float), y, r


def alone(x, kind=np.float64, lowest=0.0, highest=HIGHEST, threshold=0.1, call=40):
    """The detector alone, in float or double."""
    r = Request(lowest, highest, threshold, 0.0, call)
    x = np.ascontiguousarray(x, kind)
    out = np.zeros(2 * (len(x) // HOP + 1), kind)
    f, c = (LIBRARY.yin_alone_f64, ctypes.c_double) if kind == np.float64 else (LIBRARY.yin_alone_f32, ctypes.c_float)
    n = f(ctypes.byref(r), pointer(x, c), ctypes.c_size_t(len(x)), pointer(out, c))
    assert n >= 0, n
    return out[:2 * n].reshape(-1, 2).astype(float)


def amplitudes(kind, count, f):
    h = np.arange(1, count + 1)
    if kind == "vowel":  # 1 / h through resonances at Peterson and Barney's (1952) mean formants of a man's /a/
        s = 1j * h * f
        a = 1.0 / h
        for centre, width in ((730, 60), (1090, 90), (2440, 150)):
            a = a * np.abs(centre ** 2 / (s ** 2 + s * width + centre ** 2))
        return a
    if kind == "sine":
        return np.where(h == 1, 1.0, 0.0)
    if kind == "pulse":
        return np.ones(count)
    a = 1.0 / h
    if kind == "weak":
        a[0] = 0.01  # the fundamental 40 dB under its natural level
    return a


def voice(kind, f, fs, rng, top=20000.0, level=0.1):
    """Partials of the frequency track `f`, hertz at each frame, to the lower of `top` and 0.45 fs: each at
    a phase drawn from `rng`, or with no `rng` in phase, the wave itself (a pulse's partials cosines)."""
    f = np.asarray(f, float)
    turns = np.concatenate([[0.0], np.cumsum((f[1:] + f[:-1]) / 2)]) / fs
    count = max(1, int(min(top, 0.45 * fs) / np.max(f)))
    first = np.exp(2j * np.pi * np.mod(turns, 1.0))
    x, partial = np.zeros(len(f)), np.ones(len(f), complex)
    for a in amplitudes(kind, count, np.mean(f)):
        partial *= first
        if a:
            at = 2 * np.pi * (rng.random() if rng is not None else (0.25 if kind == "pulse" else 0.0))
            x += a * (np.cos(at) * partial.imag + np.sin(at) * partial.real)
    return level * x


def pitches(band, n=24):
    lo, hi = BANDS[band]
    return lo * (hi / lo) ** ((np.arange(n) + 0.5) / n)


def cents(period, truth):
    return 1200 * np.log2(truth / period)


class Tally:
    """none/gross/n worst(rms)."""

    def __init__(self):
        self.none = self.gross = self.n = 0
        self.errors = []

    def add(self, period, truth, over=316.0):
        self.n += 1
        if period == 0:
            self.none += 1
            return
        e = cents(period, truth)
        if abs(e) > over:
            self.gross += 1
        else:
            self.errors.append(e)

    def take(self, other):
        self.none, self.gross, self.n = self.none + other.none, self.gross + other.gross, self.n + other.n
        self.errors += other.errors

    def __str__(self):
        e = np.abs(self.errors) if self.errors else np.zeros(1)
        return f"{self.none}/{self.gross}/{self.n} {np.max(e):.2f}({np.sqrt(np.mean(e ** 2)):.2f})"


def noisy(x, db, rng):
    return x + rng.standard_normal(len(x)) * np.sqrt(np.mean(x ** 2) / 10 ** (db / 10))


def low_rate_set():
    """Windows at 12 kHz to compare a detector and the model on: tones behind the by-4 chain, with
    noise and without, a glide and noise alone. Yields (name, what the detector is given)."""
    rng = np.random.default_rng(1)
    for kind in KINDS:
        for band in range(3):
            for f in pitches(band, 12):
                x = voice(kind, np.full(4800, f), 48000, rng)
                yield "clean", chain(x, 4)[1][:1200]
                yield "20 dB", chain(noisy(x, 20, rng), 4)[1][:1200]
                yield "10 dB", chain(noisy(x, 10, rng), 4)[1][:1200]
    for kind in KINDS:
        x = voice(kind, 100 * 2.0 ** np.linspace(0, 3, 48000), 48000, rng)
        yield "glide", chain(x, 4)[1][:12000]
    yield "noise", 0.1 * rng.standard_normal(12000)
    for _ in range(400):  # periods by a whole lag, where the read has a corner
        f = 12000 / (rng.integers(6, 299) + rng.uniform(-0.02, 0.02))
        for kind in ("sine", "pulse"):
            x = voice(kind, np.full(4800, f), 48000, rng)
            yield "near", chain(x, 4)[1][:1200]
            yield "near20", chain(noisy(x, 20, rng), 4)[1][:1200]
    for _ in range(400):  # the detector alone, noise over its whole band
        yield "alone", noisy(voice("sine", np.full(1200, 12000 / rng.uniform(5, 299)), 12000, rng), 20, rng)


def agree():
    """The C++ in double against the model on the same frames, and in float against double."""
    shortest = int(1 / HIGHEST)
    rows = {}
    for name, y in low_rate_set():
        y = np.asarray(y, float)
        dbl, flt = alone(y), alone(y, np.float32)
        for h, (period, aper) in enumerate(dbl):
            d = model.difference(y, (h + 1) * HOP, WINDOW, LONGEST + 9)
            mp, ma = model.estimate(d, shortest, LONGEST)
            r = rows.setdefault(name, {"n": 0, "voiced": 0, "split": 0, "cents": 0.0, "aper": 0.0,
                                       "all": [], "fsplit": 0, "fcents": 0.0, "faper": 0.0})
            r["n"] += 1
            r["voiced"] += mp > 0
            r["aper"] = max(r["aper"], abs(aper - ma))
            if (period > 0) != (mp > 0):
                r["split"] += 1
            elif mp > 0:
                r["all"].append(abs(period - mp))
                r["cents"] = max(r["cents"], abs(cents(period, mp)))
            fp, fa = flt[h]
            r["faper"] = max(r["faper"], abs(fa - aper))
            if (fp > 0) != (period > 0) or (fp > 0 and abs(cents(fp, period)) > 50):
                r["fsplit"] += 1
            elif fp > 0:
                r["fcents"] = max(r["fcents"], abs(cents(fp, period)))
    print("agree: every result from rest on, the first windows only partly full. `near`, periods within 0.02 of a whole lag, clean")
    print("       and at 20 dB; `alone`, a sine and noise over the detector's whole band, given to the detector itself")
    print("       the worst difference over every result; `parted`, results where one has a pitch and the other none,")
    print("       or, float from double, another one")
    print(f"  {'':6s} {'results':>7s} {'pitched':>7s} | double from the model: parted, frames (median, 99th in 100, worst), over 1e-2, cents, aperiodicity |"
          " float from double: parted, cents, aperiodicity")
    for name, r in rows.items():
        print(f"  {name:6s} {r['n']:7d} {r['voiced']:7d} | {r['split']} {' '.join(f'{v:.1e}' for v in np.percentile(r['all'] or [0], [50, 99, 100]))} {sum(v > 1e-2 for v in r['all'])} {r['cents']:.2e} {r['aper']:.1e} |"
              f" {r['fsplit']} {r['fcents']:.2e} {r['faper']:.1e}")


def last_curve(x, factor=4, **how):
    """The difference function at the chain's last whole hop, by the model."""
    y = np.asarray(chain(x, factor, **how)[1][:len(x) // factor], float)
    return model.difference(y, len(y) // HOP * HOP, WINDOW, LONGEST + 13)


def read():
    """How the period is read from the difference function, on the model."""
    forms = [("parabola on d", dict(place="parabola")), ("sinc, 8 lags", dict(side=4)),
             ("sinc, 16 lags", dict()),
             ("sinc, 16, undivided", dict(divided=False)), ("sinc, 24 lags", dict(side=12))]
    print("read: the period's read, by the model over the by-4 chain at 48 kHz; none/gross/n worst(rms) cents")
    for db in (None, 20):
        for kind in ("sine", "saw", "pulse"):
            rng = np.random.default_rng(2)
            cells = [[Tally() for _ in BANDS] for _ in forms]
            for band in range(3):
                for f in pitches(band):
                    x = voice(kind, np.full(7680, f), 48000, rng)
                    d = last_curve(x if db is None else noisy(x, db, rng))
                    for form, row in zip(forms, cells):
                        row[band].add(model.estimate(d, int(1 / HIGHEST), LONGEST, **form[1])[0], 12000 / f)
            for form, row in zip(forms, cells):
                print(f"  {kind:5s} {'clean' if db is None else f'{db} dB'} {form[0]:20s} " +
                      " | ".join(f"{str(c):>22s}" for c in row))
    print("  periods from 40 to 41 frames by 1/64, a saw: how far the reads lie from the period, worst, frames")
    for name, how in forms:
        worst = 0.0
        for i in range(65):
            period = 40 + i / 64
            x = voice("saw", np.full(7680, 12000 / period), 48000, np.random.default_rng(2))
            worst = max(worst, abs(model.estimate(last_curve(noisy(x, 20, np.random.default_rng(i))), 5, LONGEST, **how)[0] - period))
        print(f"    {name:20s} {worst:.4f}")


def depth():
    """Which depth is held to the threshold, and which threshold, on the model."""
    print("depth: a dip's depth and the threshold, by the model over the by-4 chain at 48 kHz: 72 pitches a cell, none/gross")
    signals = [("saw", None), ("pulse", None), ("weak", None), ("saw", 20), ("saw", 12), ("saw", 8), ("pulse", 12)]
    curves = {}
    for kind, db in signals:
        rng = np.random.default_rng(3)
        curves[kind, db] = []
        for band in range(3):
            for f in pitches(band):
                x = voice(kind, np.full(7680, f), 48000, rng)
                curves[kind, db].append((f, last_curve(x if db is None else noisy(x, db, rng))))
    print("  " + " " * 15 + "".join(f"{k + ('' if db is None else f' {db} dB'):>12s}" for k, db in signals) + "   deepest a clean pulse, a clean saw reads")
    for form in ("whole", "parabola", "sinc"):
        for threshold in (0.05, 0.1, 0.15, 0.2, 0.3):
            cells, most = [], {}
            for signal in signals:
                t = Tally()
                for f, d in curves[signal]:
                    period, y = model.estimate(d, int(1 / HIGHEST), LONGEST, threshold, "parabola", form)
                    t.add(period, 12000 / f)
                    if period:
                        most[signal] = max(most.get(signal, 0), y)
                cells.append(f"{t.none}/{t.gross}")
            print(f"  {form:9s} {threshold:4.2f} " + "".join(f"{c:>12s}" for c in cells) +
                  f"   {most[('pulse', None)]:.3f} {most[('saw', None)]:.3f}")


def spans(right, step):
    """The runs of a scan that were read right, as from-to."""
    out, start = [], None
    for f in sorted(right):
        if right[f] and start is None:
            start = f
        if not right[f] and start is not None:
            out.append((start, f - step))
            start = None
    if start is not None:
        out.append((start, max(right)))
    return "  ".join(f"{a:.3f}-{b:.3f}" for a, b in out)


def above():
    """A sine above the pitches asked for: where it is read as itself, and as what where it is not."""
    print("above: a clean sine given to the detector itself, in double, at four phases, 0.16 to 0.499 cycles a frame by 0.001:")
    print("       where every phase reads it right; elsewhere a fraction of it is read, or nothing")
    step, scan = 0.001, np.arange(160, 500) / 1000
    for highest in (HIGHEST, 0.0):
        right, none = {}, 0
        for f in scan:
            got = [alone(0.1 * np.sin(2 * np.pi * (f * np.arange(1200) + p)), highest=highest)[-1][0] for p in (0.1, 0.3, 0.6, 0.85)]
            right[f] = all(v and abs(cents(v, 1 / f)) < 50 for v in got)
            none += sum(v == 0 for v in got)
        print(f"  highest {highest:5.3f}: right over {spans(right, step)}; no pitch {none} times")
    print("  the same by the model, highest 0, 0.16 to 0.495 by 0.005, by how a dip's depth is read:")
    for form in ("whole", "parabola", "sinc"):
        right = {}
        for f in np.arange(32, 100) / 200:
            got = [model.estimate(model.difference(0.1 * np.sin(2 * np.pi * (f * np.arange(1200) + p)), 1200, WINDOW, LONGEST + 9),
                                  2, LONGEST, 0.1, "sinc", form)[0] for p in (0.1, 0.6)]
            right[f] = all(v and abs(cents(v, 1 / f)) < 50 for v in got)
        print(f"    {form:9s} right over {spans(right, 0.005)}")
    print("  through the whole chain by 4 at 48 kHz, Hz read and the aperiodicity:")
    hertz = (2200, 2500, 2600, 2800, 3000, 3200, 3400, 3600, 3800, 4000, 4400, 4800, 5000, 5400)
    print("    " + " " * 13 + "".join(f"{f:>13d}" for f in hertz))
    for highest in (HIGHEST, 0.0):
        cells = []
        for f in hertz:
            period, aper = chain(voice("sine", np.full(9600, float(f)), 48000, np.random.default_rng(35)), 4, highest=highest)[0][-1]
            cells.append(f"{12000 / period:.0f} ({aper:.3f})" if period else f"none ({aper:.3f})")
        print(f"    highest {highest:5.3f}" + "".join(f"{c:>13s}" for c in cells))


def steady(kinds, fs, db=None, seed=4, results=1, over=316.0, drawn=False, phased=False, **how):
    """Cells of steady tones through the chain of `fs`: 24 pitches a band, evenly spread or `drawn`, the
    last `results` of each; `phased`, the partials in phase."""
    out, factor = [], how.pop("factor", FACTORS[fs])
    low = fs / (4 if factor == 104 else factor)
    for kind in kinds:
        rng = np.random.default_rng(seed)
        for band in range(3):
            t = Tally()
            lo, hi = BANDS[band]
            for f in lo * (hi / lo) ** rng.random(24) if drawn else pitches(band):
                x = voice(kind, np.full(1920 * (4 if factor == 104 else factor), f), fs, None if phased else rng)
                got = chain(x if db is None else noisy(x, db, rng), factor, **how)[0]
                for period, _ in got[-results:]:
                    t.add(period, low / f, over)
            out.append(t)
    return out


def many(kind, fs, db=None, **how):
    """`steady`'s cells over 96 pitches a band and the last ten results of each: 24 evenly spread and 48
    drawn, at drawn phases, and 24 drawn, in phase."""
    cells = [Tally() for _ in BANDS]
    for seed, given in ((4, {}), (5, dict(drawn=True)), (6, dict(drawn=True)), (7, dict(drawn=True, phased=True))):
        for cell, more in zip(cells, steady([kind], fs, db, seed=seed, results=10, **given, **how)):
            cell.take(more)
    return cells


def row(cells, wide=21):
    return " | ".join(f"{str(c):>{wide}s}" for c in cells)


def rates():
    """Every rate through its own whole chain: sanitize, the decimator, the low-pass, the detector."""
    print("rates: sanitize | iir_down_by | butterworth, order 2 at 0.2 | the detector (300, 120, 360, highest 0.175),")
    print("       steady tones, 96 a band, a quarter of them in phase, the last ten results of each;")
    print("       none/gross/n worst(rms) cents over 41-200 | 200-800 | 800-2000 Hz")
    for db in (None, 20):
        worst = [Tally() for _ in BANDS]
        for kind in ("sine", "saw", "pulse", "weak"):
            for fs, factor in FACTORS.items():
                cells = many(kind, fs, db)
                print(f"  {fs:6d} by {factor:2d} {kind:5s} {'clean' if db is None else '20 dB'} {row(cells, 24)}")
                sys.stdout.flush()
                if kind != "weak":
                    for whole, cell in zip(worst, cells):
                        whole.take(cell)
        print(f"  sine, saw and pulse, all nine rates, {'clean' if db is None else '20 dB'}: {row(worst, 24)}")
    print("  without the low-pass, saw and pulse, 24 pitches a band and one result of each:")
    for fs in (24000, 32000, 48000, 96000, 192000):
        for kind in ("saw", "pulse"):
            print(f"  {fs:6d} by {FACTORS[fs]:2d} {kind:5s} clean {row(steady([kind], fs, order=0))}")
    print("  ahead of the detector, in frames of its input, and the chain's bytes:")
    for fs in (24000, 32000, 48000, 96000, 192000):
        r = chain(np.zeros(1920), FACTORS[fs])[2]
        print(f"  by {FACTORS[fs]:2d}: {r.nominal:.2f} within {r.deviation:.2f}; {r.memory} bytes")


def cutoff():
    """The low-pass: where, and how steep."""
    print("cutoff: the low-pass's cutoff (at 12 kHz) and order, by 4 at 48 kHz; gross/none of the 72 tones and worst cents")
    print(f"  {'':17s}" + "".join(f"{k:>16s}" for k in ("saw", "pulse", "weak", "saw 20 dB", "pulse 20 dB", "saw 12 dB", "pulse 12 dB")))
    for order in (0, 2, 4):
        for hertz in ((0,) if order == 0 else (500, 700, 1000, 1500, 2000, 3000, 4500)):
            cells = []
            for kind, db in (("saw", None), ("pulse", None), ("weak", None), ("saw", 20), ("pulse", 20), ("saw", 12),
                             ("pulse", 12)):
                c = steady([kind], 48000, db, order=order, cutoff=(hertz or 1500) / 12000)
                e = [abs(v) for t in c for v in t.errors]
                cells.append(f"{sum(t.gross for t in c)}/{sum(t.none for t in c)} {max(e or [0]):.1f}")
            print(f"  order {order} {hertz:5d} Hz " + "".join(f"{c:>16s}" for c in cells))
    print("  three seeds, 41 to 2000 Hz (the vowel to 800), clean and at 20 and 12 dB: gross/none of all, and the rms in cents at 20 dB")
    print(f"  {'':20s}" + "".join(f"{k:>18s}" for k in ("saw", "pulse", "weak", "vowel")) + f"{'all':>14s}")
    for fs, order in ((44100, 2), (48000, 2), (192000, 2), (48000, 4)):
        for part in (0.125, 0.15, 0.175, 0.2, 0.225, 0.25, 0.275, 0.3):
            cells, gross, none = [], 0, 0
            for kind in ("saw", "pulse", "weak", "vowel"):
                g, m, e = 0, 0, []
                for seed in range(3):
                    for db in (None, 20, 12):
                        c = steady([kind], fs, db, seed=10 + seed, cutoff=part, order=order)[:2 if kind == "vowel" else 3]
                        g, m = g + sum(t.gross for t in c), m + sum(t.none for t in c)
                        e += [v for t in c for v in t.errors] if db == 20 else []
                cells.append(f"{g}/{m} {np.sqrt(np.mean(np.square(e))):.2f}")
                gross, none = gross + g, none + m
            print(f"  {fs:6d} order {order} {part:5.3f}" + "".join(f"{c:>18s}" for c in cells) + f"{f'{gross}/{none}':>14s}")
            sys.stdout.flush()


def instants(n, f, factor, nominal, period):
    """The input frame each of the `n` results describes: (Window + period) / 2 frames of the detector's
    input before its last, less what the chain ahead delays."""
    ends = (np.arange(n) + 1) * HOP - 1
    return factor * (ends - (WINDOW - 1) / 2 - period / 2 - nominal)


def tracked(x, f, fs, factor, skip=6, **how):
    """Results after the first `skip`: the tally against the pitch at the instant each describes, and the
    rms of its cents from the pitch now, at its call's end."""
    got, _, r = chain(x, factor, **how)
    t, now = Tally(), []
    for h in range(skip, len(got)):
        period = got[h][0]
        guess = period or 12000 / f[min(len(f) - 1, h * HOP * factor)]
        at = instants(h + 1, f, factor, r.nominal, guess)[h]
        t.add(period, fs / factor / np.interp(at, np.arange(len(f)), f))
        if period:
            now.append(cents(period, fs / factor / f[(h + 1) * HOP * factor - 1]))
    return t, np.sqrt(np.mean(np.square(now))) if now else 0.0


def moving():
    """Vibrato and glides through the whole chain."""
    print("moving: through the whole chain, each row four draws of the partials' phases; against the pitch at the instant a")
    print("        result describes, none/gross/n worst(rms) cents, and in brackets the rms from the pitch at its call's end")
    seconds, seeds = 4, range(4)

    def cell(kind, f, fs, factor):
        whole, now = Tally(), []
        for seed in seeds:
            t, rms = tracked(voice(kind, f, fs, np.random.default_rng(5 + seed)), f, fs, factor)
            whole.take(t)
            now.append(rms)
        return f"{whole} [{np.mean(now):.0f}]"

    for fs in (44100, 48000, 192000):
        factor = FACTORS[fs]
        n = seconds * fs // (HOP * factor) * HOP * factor
        when = np.arange(n) / fs
        for kind in ("sine", "saw", "pulse") if fs == 48000 else ("saw",):
            for wide in (20, 50, 100) if fs == 48000 else (50,):
                cells = [cell(kind, centre * 2 ** (wide / 1200 * np.sin(2 * np.pi * 5.5 * when)), fs, factor)
                         for centre in (82.4, 110, 220, 440, 880, 1760)]
                print(f"  {fs:6d} {kind:5s} vibrato +-{wide:3d} cents at 5.5 Hz, about 82, 110, 220, 440, 880, 1760 Hz: " + " | ".join(cells))
                sys.stdout.flush()
            for speed in (1, 3, 6, 12) if fs == 48000 else (3,):
                span = min(4.0, speed * seconds / 1)
                up = 80 * 2 ** np.clip(speed * when, 0, span)
                keep = int(span / speed * fs) // (HOP * factor) * HOP * factor
                cells = [cell(kind, f, fs, factor) for f in (up[:keep], up[::-1][-keep:])]
                print(f"  {fs:6d} {kind:5s} glide {speed:2d} octaves a second, 80 to 1280 Hz and back: " + " | ".join(cells))


def change():
    """A change of note: what is reported while the window holds both."""
    print("change: a saw jumps from one note to another and back, 48 kHz by 4, 240 changes a row, their instants spread over")
    print("        two hops. Of the changes, those with a wrong pitch (over 50 cents from both notes), those with one within")
    print("        50 cents of the notes' common fundamental, those with one between the two notes, and those with one of")
    print("        neither kind; the last wrong result's age, and the last of neither kind's; the least aperiodicity a wrong one")
    print("        had. A row with no change read wrong is only counted.")
    ratios = [("semitone", 2 ** (1 / 12), 0), ("whole tone", 2 ** (2 / 12), 0), ("minor third", 6 / 5, 6),
              ("major third", 5 / 4, 5), ("fourth", 4 / 3, 4), ("equal fourth", 2 ** (5 / 12), 4), ("fifth", 3 / 2, 3),
              ("equal fifth", 2 ** (7 / 12), 3), ("major sixth", 5 / 3, 5), ("octave", 2, 2)]
    rng = np.random.default_rng(7)
    quiet, medians, longest = 0, [], 0.0
    for upper in (330.0, 660.0, 1000.0, 1320.0, 1760.0):
        for name, ratio, parts in ratios:
            common = upper / parts if parts else 0.0
            wrong = shared = between = other = 0
            last, late, settled, depths = 0.0, 0.0, [], []
            for i in range(240):
                old, new = (upper, upper / ratio) if i % 2 else (upper / ratio, upper)
                on = 14400 + 4 * i
                f = np.where(np.arange(28800) < on, old, new)
                got, _, _ = chain(voice("saw", f, 48000, rng), 4)
                period, aper = got[:, 0], got[:, 1]
                end = (np.arange(len(period)) + 1) * HOP * 4
                pitch = 12000 / np.where(period > 0, period, 1e9)
                off = {v: np.abs(1200 * np.log2(pitch / v)) if v else np.full(len(pitch), 9999.0) for v in (old, new, common)}
                bad = (end > on) & (period > 0) & (off[old] > 50) & (off[new] > 50)
                if bad.any():
                    wrong += 1
                    shared += (bad & (off[common] <= 50)).any()
                    inside = (pitch < upper) & (pitch > upper / ratio)
                    between += (bad & inside).any()
                    neither = bad & ~inside & (off[common] > 50)
                    if neither.any():
                        other += 1
                        late = max(late, (end[neither][-1] - on) / 48)
                    last = max(last, (end[bad][-1] - on) / 48)
                    depths.append(aper[bad].min())
                settled.append((end[np.flatnonzero(~((period > 0) & (off[new] < 5)))[-1] + 1] - on) / 48)
            medians.append(np.median(settled))
            longest = max(longest, max(settled))
            if not wrong:
                quiet += 1
                continue
            print(f"  {upper:5.0f} Hz, {name:12s} below: wrong {wrong:3d}, common fundamental "
                  + (f"{shared:3d} ({12000 / common:5.1f} frames)" if parts else "  -               ")
                  + f", between {between:3d}, neither {other:2d}, last {last:4.1f} ms, neither's {late:3.1f}, least {min(depths):.3f}")
            sys.stdout.flush()
    print(f"  the other {quiet} of {len(medians)} rows: no wrong pitch")
    print(f"  every result the new note within 5 cents from: medians {min(medians):.1f} to {max(medians):.1f} ms, worst {longest:.1f} ms")
    print("  fifths, 1200 changes each: those with the common fundamental, and those with any other wrong pitch")
    for upper in (330.0, 440.0, 660.0):
        shared = other = 0
        for i in range(1200):
            old, new = (upper, upper / 1.5) if i % 2 else (upper / 1.5, upper)
            on = 14400 + int(rng.integers(480))
            period = chain(voice("saw", np.where(np.arange(19200) < on, old, new), 48000, rng), 4)[0][:, 0]
            after = [p for h, p in enumerate(period) if (h + 1) * HOP * 4 > on and p > 0
                     and min(abs(cents(p, 12000 / old)), abs(cents(p, 12000 / new))) > 50]
            low = [abs(cents(p, 36000 / upper)) <= 50 for p in after]
            shared += any(low)
            other += not all(low)
        print(f"    {upper / 1.5:3.0f} and {upper:3.0f} Hz ({36000 / upper:5.1f} frames): {shared}, {other}")


def room(reverberation, distance, fs=48000, size=(6.0, 4.5, 3.0), speed=343.0):
    """A room's response by Allen and Berkley's image method (J. Acoust. Soc. Am. 65(4), 943-950, 1979, eq.
    10, each image at its nearest frame, and the 100 Hz high-pass of its Appendix B), its six walls of one
    reflection coefficient, which Eyring's formula gives for the reverberation time asked; the source 1.6
    m from two walls and the receiver `distance` m from it. Returns it and its measured time, the slope from
    -5 to -35 dB of its energy integrated backward (Schroeder's; the paper's eq. 12)."""
    size = np.array(size)
    volume, surface = np.prod(size), 2 * (size[0] * size[1] + size[0] * size[2] + size[1] * size[2])
    beta = np.exp(-12 * np.log(10) * volume / (speed * surface * reverberation))
    source = np.array([1.6, 1.6, 1.5])
    receiver = source + distance * np.array([0.8, 0.6, 0.0])
    n = int(1.3 * reverberation * fs)
    reach = speed * n / fs
    along = []  # each axis: the images' offsets and how many reflections each has made
    for a in range(3):
        k = np.arange(-int(reach / (2 * size[a])) - 1, int(reach / (2 * size[a])) + 2)
        along.append((np.concatenate([2 * k * size[a] + source[a] - receiver[a], 2 * k * size[a] - source[a] - receiver[a]]),
                      np.concatenate([np.abs(k) * 2, np.abs(k) + np.abs(k - 1)])))
    h = np.zeros(n + 1)
    yy = along[1][0][:, None] ** 2 + along[2][0][None, :] ** 2
    mm = along[1][1][:, None] + along[2][1][None, :]
    for x, m in zip(*along[0]):
        r = np.sqrt(x * x + yy)
        near = r < reach
        np.add.at(h, np.rint(r[near] * fs / speed).astype(int), beta ** (m + mm[near]) / (4 * np.pi * r[near]))
    w = 2 * np.pi * 100 / fs
    r1 = np.exp(-w)
    out, y1, y2 = np.zeros(len(h)), 0.0, 0.0
    for i, x in enumerate(h):
        y0 = 2 * r1 * np.cos(w) * y1 - r1 * r1 * y2 + x
        out[i] = y0 - (1 + r1) * y1 + r1 * y2
        y1, y2 = y0, y1
    left = 10 * np.log10(np.cumsum(out[::-1] ** 2)[::-1] / np.sum(out ** 2) + 1e-30)
    a, b = np.argmax(left < -5), np.argmax(left < -35)
    return out, 60 / 30 * (b - a) / fs, beta


def convolved(x, h):
    n = 1 << int(np.ceil(np.log2(len(x) + len(h))))
    return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(h, n), n)[:len(x)]


def tune(rng, fs, seconds, low=110.0, octaves=3.0):
    """A line of notes, 150 to 400 ms each, in semitones: the frequency at each frame, and each frame's note."""
    f, which = [], []
    while sum(map(len, f)) < seconds * fs:
        n = int(rng.uniform(0.15, 0.4) * fs)
        f.append(np.full(n, low * 2 ** (rng.integers(0, int(12 * octaves) + 1) / 12)))
        which.append(np.full(n, len(f)))
    n = seconds * fs // 480 * 480
    return np.concatenate(f)[:n], np.concatenate(which)[:n]


def rooms(places=None, threshold=0.1):
    """A line of notes and a sung line in a synthetic room."""
    fs, factor, seconds = 48000, 4, 12
    print("rooms: Allen and Berkley's image method, a room of 6.0 x 4.5 x 3.0 m, 48 kHz by 4, three lines of 12 s a cell.")
    print("       `line`: notes of 150 to 400 ms from 110 to 880 Hz; the results whose window and period lie in one note.")
    print("       `sung`: a line that wanders over an octave and a half about 220 Hz with a vibrato of 30 cents, every result.")
    print("       none, and of the pitched those over 316 cents high and low, %; the rms of the rest, cents")
    print(f"  {'':42s}{'line, saw':>26s}{'line, vowel':>26s}{'sung, saw':>26s}{'sung, vowel':>26s}")
    for asked, distance in places or [(0, 1.0)] + [(t, d) for d in (1.0, 2.5) for t in (0.1, 0.2, 0.3, 0.5, 0.8)]:
        if asked:
            h, measured, beta = room(asked, distance)
            late = int(round(distance / 343.0 * fs))
            text = f"asked {asked:.1f} s, measured {measured:.2f}, wall {beta:.2f}, {distance:.1f} m"
        else:
            h, late, text = np.ones(1), 0, "no room"
        cells = []
        for style in ("line", "sung"):
            for kind in ("saw", "vowel"):
                n = none = high = low = 0
                fine = []
                for seed in range(3):
                    rng = np.random.default_rng(20 + seed)
                    if style == "line":
                        f, which = tune(rng, fs, seconds)
                        x = np.zeros(len(f))
                        for w in range(which[0], which[-1] + 1):
                            at = which == w
                            if at.sum() > 1:
                                x[at] = voice(kind, f[at], fs, rng)
                    else:
                        when = np.arange(seconds * fs) / fs
                        f = 220 * 2 ** (0.75 * np.sin(2 * np.pi * 0.4 * when + seed) + 0.025 * np.sin(2 * np.pi * 5.5 * when))
                        which = np.zeros(len(f), int)
                        x = voice(kind, f, fs, rng)
                    got, _, r = chain(convolved(x, h), factor, threshold=threshold)
                    for i in range(8, len(got)):
                        period, end = got[i, 0], (i + 1) * HOP * factor - 1 - late - r.nominal * factor
                        guess = fs / factor / f[int(end)]
                        first = end - (WINDOW + guess + 4) * factor
                        if first < 0 or which[int(first)] != which[int(end)]:
                            continue
                        n += 1
                        if period == 0:
                            none += 1
                            continue
                        truth = np.interp(end - ((WINDOW - 1) + guess) / 2 * factor, np.arange(len(f)), f)
                        e = cents(period, fs / factor / truth)
                        high += e > 316
                        low += e < -316
                        if abs(e) <= 316:
                            fine.append(e)
                cells.append(f"{100 * none / n:4.1f} {100 * high / max(1, n - none):5.1f} {100 * low / max(1, n - none):5.1f} {np.sqrt(np.mean(np.square(fine))):5.1f}")
        print(f"  {text:42s}" + "".join(f"{c:>26s}" for c in cells))
        sys.stdout.flush()


def thresholds():
    """One room at a higher threshold."""
    for threshold in (0.1, 0.15, 0.2, 0.3):
        print(f"thresholds: `rooms`, one room, at a threshold of {threshold}")
        rooms([(0.3, 1.0)], threshold)


def unbounded():
    """`highest` left at 0, as far as the type goes, against the 0.175 every other section has."""
    print("unbounded: steady tones as in `rates`, clean, at 20 and at 12 dB, with `highest` 0.175 and with 0; a row the same in")
    print("           both is only counted; none/gross/n worst(rms) cents over 41-200 | 200-800 | 800-2000 Hz")
    same = 0
    for fs in (44100, 48000, 192000):
        for db in (None, 20, 12):
            for kind in KINDS + ["vowel"]:
                a, b = row(steady([kind], fs, db)), row(steady([kind], fs, db, highest=0.0))
                if a == b:
                    same += 1
                    continue
                for highest, cells in ((HIGHEST, a), (0.0, b)):
                    print(f"  {fs:6d} {kind:5s} {'clean' if db is None else f'{db} dB'} highest {highest:5.3f} {cells}")
    print(f"  the other {same} of 45 rows: the same")


def agreeing():
    """Whether successive wrong results at a change of note agree with each other, as a caller that waits
    for two alike would ask."""
    print("agreeing: `change`'s jumps, 80 a row: the longest run of successive wrong results within 50 cents of each other;")
    print("          the changes whose longest is 0, 1, 2 and 3 results")
    rng = np.random.default_rng(7)
    for upper, name, ratio in ((1000, "fifth", 3 / 2), (1320, "fifth", 3 / 2), (1760, "fourth", 4 / 3), (1760, "major third", 5 / 4),
                               (1320, "whole tone", 2 ** (2 / 12)), (1760, "whole tone", 2 ** (2 / 12))):
        longest = np.zeros(4, int)
        for i in range(80):
            old, new = (upper, upper / ratio) if i % 2 else (upper / ratio, upper)
            on = 14400 + 12 * i
            period = chain(voice("saw", np.where(np.arange(28800) < on, old, new), 48000, rng), 4)[0][:, 0]
            best, run, before = 0, 0, 0.0
            for h, p in enumerate(period):
                wrong = (h + 1) * HOP * 4 > on and p > 0 and min(abs(cents(p, 12000 / old)), abs(cents(p, 12000 / new))) > 50
                run = (run + 1 if before and abs(cents(p, before)) <= 50 else 1) if wrong else 0
                before = p if wrong else 0.0
                best = max(best, run)
            longest[best] += 1
        print(f"  {upper:5d} Hz, {name:12s} below: " + " ".join(f"{v:3d}" for v in longest))


def limits():
    """What the card would say it does wrong, each through the whole chain, 48 kHz by 4."""
    fs, factor = 48000, 4
    print("limits: through the whole chain, 48 kHz by 4")

    def share(make, n=200, seed=30, **how):
        """Of `n` signals of 9600 frames, the shares with no pitch, and of the rest within 316 cents."""
        rng, none, right = np.random.default_rng(seed), 0, 0
        for _ in range(n):
            x, f = make(rng)
            period = chain(x, factor, **how)[0][-1][0]
            none += period == 0
            right += period > 0 and abs(cents(period, 12000 / f)) <= 316
        return none, right, n - none - right

    print("  white noise to 24 kHz under a tone, by the tone's level over it, 110 to 880 Hz: none, right, wrong of 200")
    for kind in ("sine", "saw"):
        cells = []
        for db in (-3, 0, 2, 4, 6, 8, 10, 12, 15):
            def make(rng, kind=kind, db=db):
                f = 110 * 8 ** rng.random()
                return noisy(voice(kind, np.full(9600, f), fs, rng), db, rng), f
            cells.append(f"{db} dB {'/'.join(map(str, share(make)))}")
        print(f"    {kind:5s} " + "  ".join(cells))

    print("  noise alone, 20 s: results with a pitch, of 2000, and with a threshold of 0.15 and 0.2")
    rng = np.random.default_rng(31)
    n = 20 * fs
    white = 0.1 * rng.standard_normal(n)
    spectrum = np.fft.rfft(white)
    hz = np.fft.rfftfreq(n, 1 / fs)
    noises = {"white": white, "pink": np.fft.irfft(spectrum / np.sqrt(np.maximum(hz, 20)), n),
              "brown": np.fft.irfft(spectrum / np.maximum(hz, 20), n)}
    for centre, q in ((500, 5), (500, 20), (1000, 20), (200, 20)):
        noises[f"{centre} Hz, Q {q}"] = np.fft.irfft(spectrum / (1 + 1j * q * (hz / centre - centre / np.maximum(hz, 1e-9))), n)
    for name, x in noises.items():
        counts = [int(np.sum(chain(x, factor, threshold=t)[0][:, 0] > 0)) for t in (0.1, 0.15, 0.2)]
        print(f"    {name:14s} {counts[0]:5d} {counts[1]:5d} {counts[2]:5d}")

    print("  a second partial over the first and third (three partials, the second at 0 dB): the least dB under it that reads an octave high")
    for f in (110.0, 220.0, 440.0, 880.0):
        cells = []
        for threshold in (0.1, 0.15, 0.2):
            under = next((db for db in np.arange(0, 40, 0.5) if any(
                abs(cents(chain(sum(a * np.sin(2 * np.pi * (h * f / fs * np.arange(9600) + p)) for h, a, p in
                                    zip((1, 2, 3), (0.1 * 10 ** (-db / 20), 0.1, 0.1 * 10 ** (-db / 20)), phases)), factor,
                                threshold=threshold)[0][-1][0] or 1e-9, 12000 / (2 * f))) < 50
                for phases in np.random.default_rng(32).random((8, 3)))), None)
            cells.append(f"{under} dB at threshold {threshold}")
        print(f"    {f:5.0f} Hz: " + ", ".join(cells))

    print("  a weak first partial (1 / h, the first lowered): gross of 48 pitches a band, 200-800 and 800-2000 Hz, at 1, 10, 20, 30, 40 dB")
    for band in (1, 2):
        cells = []
        for db in (1, 10, 20, 30, 40):
            rng, t = np.random.default_rng(33), Tally()
            for f in pitches(band, 48):
                x = voice("saw", np.full(7680, f), fs, rng)
                n = np.arange(7680)
                basis = np.stack([np.sin(2 * np.pi * f / fs * n), np.cos(2 * np.pi * f / fs * n)], 1)
                x -= basis @ np.linalg.lstsq(basis, x, rcond=None)[0] * (1 - 10 ** (-db / 20))
                t.add(chain(x, factor)[0][-1][0], 12000 / f)
            cells.append(f"{t.gross}+{t.none}")
        print(f"    {BANDS[band][0]:4d}-{BANDS[band][1]:4d} Hz, gross+none: " + "  ".join(cells))

    print("  stretched partials, f h sqrt(1 + B h^2), 1 / h: cents from the first partial, and the aperiodicity")
    for f in (110.0, 220.0, 440.0):
        cells = []
        for b in (1e-4, 4e-4, 1e-3):
            rng = np.random.default_rng(34)
            n = np.arange(9600)
            x = sum(0.1 / h * np.sin(2 * np.pi * (h * f * np.sqrt(1 + b * h * h) / fs * n + rng.random()))
                    for h in range(1, int(20000 / f)) if h * f * np.sqrt(1 + b * h * h) < 20000)
            period, aper = chain(x, factor)[0][-1]
            cells.append(f"B {b:g}: " + (f"{cents(period, 12000 / (f * np.sqrt(1 + b))):5.1f} ({aper:.3f})" if period else f"none ({aper:.3f})"))
        print(f"    {f:5.0f} Hz  " + "  ".join(cells))

    print("  below the range: a sine and a saw at 39, 36, 30 and 20 Hz, the type's 40")
    for kind in ("sine", "saw"):
        cells = []
        for f in (39.0, 36.0, 30.0, 20.0):
            period, aper = chain(voice(kind, np.full(14400, f), fs, np.random.default_rng(36)), factor)[0][-1]
            cells.append(f"{12000 / period:.1f} Hz ({aper:.3f})" if period else f"none ({aper:.3f})")
        print(f"    {kind:5s} " + "  ".join(cells))


def bad():
    """One bad sample ahead of the whole chain, and with no `sanitize`."""
    print("bad: a saw at 150 Hz, 3 s at 48 kHz by 4, one sample replaced at 0.5 s; results that are not within 5 cents after")
    print("     it, whether any was a wrong pitch, and how long after the last came")
    for name, value in (("NaN", np.nan), ("infinity", np.inf), ("1e25", 1e25), ("1e10", 1e10), ("100", 100.0)):
        cells = []
        for sanitized in (1, 0):
            x = voice("saw", np.full(144000, 150.0), 48000, np.random.default_rng(40)).astype(np.float32)
            x[24000] = value
            got = chain(x, 4, sanitized=sanitized)[0]
            end = (np.arange(len(got)) + 1) * 480
            off = np.array([p == 0 or abs(cents(p, 80.0)) > 5 for p in got[:, 0]]) & (end > 24000)
            cells.append(f"{off.sum():3d} of {np.sum(end > 24000)}, {'a wrong pitch' if (got[off, 0] > 0).any() else 'none wrong':13s}, "
                         f"last {(end[off][-1] - 24000) / 48 if off.any() else 0:6.1f} ms")
        print(f"  {name:8s} with sanitize: {cells[0]}; without: {cells[1]}")


    print("  a run of n samples of one value near the largest a float has, with `sanitize`: of the 250 results after it, those with no pitch")
    values = (1e36, 1e37, 3e37, 1e38, 2e38, 3e38, 3.4e38)
    print("    n" + "".join(f"{v:>10.1e}" for v in values))
    for run in (1, 2, 4, 16, 64):
        cells = []
        for value in values:
            x = voice("saw", np.full(144000, 150.0), 48000, np.random.default_rng(40)).astype(np.float32)
            x[24000:24000 + run] = value
            cells.append(int(np.sum(chain(x, 4)[0][50:, 0] == 0)))
        print(f"  {run:3d}" + "".join(f"{c:>10d}" for c in cells))


def quiet():
    """What is left when a sound stops: a constant, whose last bits the recursive filters keep moving, and
    digital silence, into which they decay. With the floor under a dip's running sum and with none."""
    print("quiet: the whole chain, 1 s of a constant after rest and 1 s of one after a 150 Hz sine, 200 constants from 1e-6 to")
    print("       1 either way, by 2, 3, 4, 8 and 16: those given a pitch in every one of the last 20 results | those given one after")
    print("       the sine's last frame has left the window")
    rng = np.random.default_rng(3)
    constants = np.concatenate([np.arange(1, 11) / 10, 10 ** rng.uniform(-6, 0, 190) * rng.choice([-1, 1], 190)])
    for name, how in (("no floor", dict(library=BARE)), ("a sixteenth of the floor", dict(library=LOW)), ("the floor", {}), ("no floor, a dc_blocker", dict(library=BARE, sanitized=2))):
        cells = []
        for factor, fs in WAYS:
            t = np.arange(2 * fs) / fs
            held = sum((chain(np.full(fs, c), factor, **how)[0][-20:, 0] > 0).all() for c in constants)
            after = sum((chain(np.where(t < 1, 0.1 * np.sin(2 * np.pi * 150 * t), c), factor, **how)[0][106:, 0] > 0).any()
                        for c in constants)
            cells.append(f"{held:3d} | {after:3d}")
        print(f"  {name:26s}" + "  ".join(f"{c:>12s}" for c in cells))
    got, given, _ = chain(np.full(48000, 0.1), 4, library=BARE)
    print(f"  0.1 by 4, no floor: a period of {got[-1][0]:.1f} frames, aperiodicity {got[-1][1]:.1f}; the detector's input spread over {np.ptp(given[11000:12000]):.1e}")
    print("  1000 Hz under a constant of 0.3, from 80 dB under it down by 60 dB a second for a second: results of its own pitch, of")
    print("  another and of none, by 2, 3, 4, 8 and 16")
    cells = []
    for factor, fs in WAYS:
        t = np.arange(fs + fs // 2) / fs
        x = 0.3 + 0.3 * 10 ** (-(80 + 60 * np.maximum(t - 0.5, 0)) / 20) * np.sin(2 * np.pi * 1000 * t)
        period = chain(x, factor)[0][-(len(x) - fs // 2) // (HOP * factor):, 0]
        near = np.abs(cents(np.where(period > 0, period, 1.0), fs / factor / 1000)) <= 50
        cells.append(f"{np.sum((period > 0) & near)}, {np.sum((period > 0) & ~near)}, {np.sum(period == 0)}")
    print("    " + " | ".join(cells))
    print("  a + b, -a + b, a + b and so on, `a` from 0.01 to 1 and `b` 80 to 200 dB under it, 200 draws: those with a pitch in every one of")
    print("  the last 20 results after a second, though the decimator takes `a` away")
    cells = []
    for factor, fs in WAYS:
        rng, held = np.random.default_rng(5), 0
        for _ in range(200):
            a = 10 ** (-2 * rng.random())
            b = a * 10 ** (-4 - 6 * rng.random())
            held += (chain(np.where(np.arange(fs) % 2 == 0, a, -a) + b, factor)[0][-20:, 0] > 0).all()
        cells.append(str(held))
    print("    " + " | ".join(cells))
    print("  notes ended by zeros, 41 to 2000 Hz by 6 %, at 48 places in a hop: those with a pitch over 50 cents from the note's while")
    print("  the window holds it, how many of them an octave low, and the last one's age; and those with any pitch from a window")
    print("  wholly after the end, the last one's age, in ms and in frames of the detector's input, and its period and aperiodicity")
    for kind in ("saw", "sine"):
        for factor, fs in WAYS:
            low = fs / factor
            starts = []
            for i in range(67):
                f = 41 * 1.06 ** i
                starts.append((f, voice(kind, np.full(100 * HOP * factor // 4, f), fs, None, level=0.3)))
            for name, how in (("no floor", dict(library=BARE)), ("no floor, a dc_blocker", dict(library=BARE, sanitized=2)), ("the floor", {})):
                if name != "the floor" and factor != 4:
                    continue
                notes = early = octave = late = 0
                first, last, deep, periods = 0.0, 0, 1.0, []
                for f, note in starts:
                    for place in range(48):
                        on = 20 * HOP * factor + place * HOP * factor // 48
                        x = np.zeros(35 * HOP * factor)
                        x[:on] = note[:on]
                        got = chain(x, factor, **how)[0]
                        age = (np.arange(len(got)) + 1) * HOP - on / factor
                        pitched = got[:, 0] > 0
                        off = np.where(pitched, cents(np.where(pitched, got[:, 0], 1), low / f), 0.0)
                        notes += 1
                        held = age < WINDOW + 12  # and what the chain ahead delays
                        wrong = (age > 0) & held & (np.abs(off) > 50)
                        if wrong.any():
                            early += 1
                            octave += (np.abs(off[wrong] + 1200) < 50).any()
                            first = max(first, age[wrong][-1] / low * 1000)
                        beyond = ~held & pitched
                        if beyond.any():
                            late += 1
                            last, deep = max(last, age[beyond][-1]), min(deep, got[beyond, 1].min())
                            periods += list(got[beyond, 0])
                print(f"    {kind:4s} by {factor:2d}, {name:22s} of {notes}: {early} ({octave} an octave low, to {first:.1f} ms); {late}"
                      + (f" (to {last / low * 1000:.1f} ms, {last:.0f} frames; {min(periods):.2f} to {max(periods):.2f} frames, from {deep:.3f})" if late else ""))
                sys.stdout.flush()


def sinc():
    """The design's first question, answered the other way: every dip's depth by the sinc too."""
    global LIBRARY
    print("sinc: a dip's depth by the sinc, against `change`, `limits`, `above` and `rates`' weak tones by the parabola")
    kept = LIBRARY
    for name, library in (("parabola", kept), ("sinc", SINC)):
        LIBRARY = library
        gross = [sum(c.gross for c in cells[2:]) for cells in (many("weak", fs) for fs in FACTORS)]
        print(f"  weak first partials as in `rates`, clean, 800 to 2000 Hz, gross of 960 by rate, depth by the {name}: " + " ".join(map(str, gross)))
    LIBRARY = SINC
    for section in (change, limits, above):
        section()
        sys.stdout.flush()
    LIBRARY = kept


def taptools():
    """The geometry TapTools' corrector uses at 48 kHz: 55 Hz to 2 kHz, a result every 256 frames."""
    print("taptools: the detector (219, 64, 256) by 4 at 48 kHz, 55 Hz to 2 kHz, a result every 256 frames; steady tones,")
    print("          96 a band as in `rates`, none/gross/n worst(rms) cents over 55-200 | 200-800 | 800-2000 Hz, the last ten results")
    how = dict(factor=104, lowest=55 / 12000, highest=2000 / 12000)
    kept, BANDS[0] = BANDS[0], (55, 200)
    for db in (None, 20):
        for kind in ("sine", "saw", "pulse", "vowel"):
            print(f"  {kind:5s} {'clean' if db is None else '20 dB'} {row(many(kind, 48000, db, **how), 24)}")
    BANDS[0] = kept
    r = chain(np.zeros(1920), 104)[2]
    settled = []
    rng = np.random.default_rng(50)
    for i in range(80):
        on = 14400 + 13 * i
        f = np.where(np.arange(28800) < on, 220.0, 330.0) if i % 2 else np.where(np.arange(28800) < on, 330.0, 220.0)
        got = chain(voice("saw", f, 48000, rng), 104, lowest=how["lowest"], highest=how["highest"])[0][:, 0]
        end = (np.arange(len(got)) + 1) * 256
        settled.append((end[np.flatnonzero(~((got > 0) & (np.abs(1200 * np.log2(np.maximum(12000 / np.where(got > 0, got, 1e9), 1) / f[-1])) < 5)))[-1] + 1] - on) / 48)
    print(f"  220 to 330 Hz and back, 80 changes: the new note within 5 cents from {np.median(settled):.1f}, worst {max(settled):.1f} ms; the chain {r.memory} bytes")


SECTIONS = [agree, read, depth, above, rates, cutoff, moving, change, rooms, limits, bad, quiet, sinc, taptools, unbounded, agreeing, thresholds]

if __name__ == "__main__":
    wanted = sys.argv[1:]
    for section in SECTIONS:
        if not wanted or section.__name__ in wanted:
            section()
            sys.stdout.flush()
