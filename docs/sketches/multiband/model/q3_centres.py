#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 3: band centres, from a count and two ends.

    model/run.sh q3_centres

Two makers that return the same kind of list (bands.py): `nominal`, which takes a count and the
nominal labels of the first and last band and gives the exact base-10 centres of the octave or the
third-octave series, or refuses, modelled as a tolerance and as a table of labels; and `log_even`,
which spaces any count evenly in the logarithm through exactly the two numbers given. The
crossovers of a list are the geometric means of neighbouring centres. The makers know no rate.
"""

import math

import numpy as np

import bands
import common as c


def text(hertz):
    return f"{hertz:g}"


def section_labels():
    print("A. The centres and their labels. RECALLED, NOT READ: the formulas (IEC 61260-1:2014, base 10, G = 10^(3/10),")
    print("   reference 1000 Hz) and the labels (the preferred numbers 1, 1.25, 1.6, 2, 2.5, 3.15, 4, 5, 6.3, 8 in")
    print("   each decade) are written here from memory of the standard; no copy of it was open. 'off' is the")
    print("   label against the exact centre.")
    print()
    for b, lo, hi in ((1, -6, 4), (3, -20, 13)):
        rows = []
        for n in range(lo, hi + 1):
            centre = bands.exact(b, n)
            lab = bands.label(b, n)
            low, high = bands.edges(centre, b)
            rows.append([n, text(lab), f"{centre:.4f}", f"{100.0 * (lab / centre - 1.0):+.3f} %", f"{low:.3f}", f"{high:.3f}"])
        form = "1000 * 10^(3n/10)" if b == 1 else "1000 * 10^(n/10)"
        print(f"   The {bands.SERIES[b]} series, {form}, n = {lo} to {hi}:")
        print(c.table(rows, ["n", "label", "exact centre, Hz", "off", "lower edge", "upper edge"]))
        worst = max(abs(bands.label(b, n) / bands.exact(b, n) - 1.0) for n in range(-40, 21))
        print(f"   the label furthest from its centre, n = -40 to 20: {100.0 * worst:.3f} %")
        print()
    print("   The same centres made in float32 (np.float32's power), the furthest from the double, third-octaves")
    worst = max(abs(float(np.float32(1000.0) * np.float32(10.0) ** (np.float32(n) / np.float32(10.0))) / bands.exact(3, n) - 1.0)
                for n in range(-20, 14))
    print(f"   n = -20 to 13: {worst:.1e} of the centre; float32's own spacing is 6.0e-08.")
    print()


def gives(made):
    centres, why = made
    if centres is None:
        return "refused: " + why
    return f"{bands.SERIES[why]}, {centres[0]:.3f} to {centres[-1]:.3f} Hz"


def section_rule():
    print("B. The rule, in two forms for the design to choose between. In both, the octave series is tried and")
    print("   then the third-octave series, and a series is taken when both ends are found in it and the bands")
    print("   from one to the other, ends included, are the count; else the call is refused.")
    print(f"   'tolerance': an end is found when it is within {100.0 * bands.TOLERANCE:g} % of an exact centre of the series, whatever")
    print("   number was written; so 31.9 stands for the 31.5 Hz band, and a centre in any decade is found.")
    print("   'label': an end is found when it is exactly one of the series' labels, a table: the octave labels")
    first, last = bands.LABEL_RANGE[1]
    print(f"   {text(bands.label(1, first))} to {text(bands.label(1, last))} Hz ({last - first + 1} of them) and the third-octave labels", end=" ")
    first, last = bands.LABEL_RANGE[3]
    print(f"{text(bands.label(3, first))} to {text(bands.label(3, last))} Hz ({last - first + 1}).")
    print("   The table's range is this model's choice. Before either: a count that is no whole number or is below")
    print("   1, an end that is not a finite frequency above 0, and ends out of order are refused, each by name.")
    print("   (An octave centre is a third-octave centre too, but the two counts agree only at one band; a count")
    print("   of 1 with both ends at one centre gives that centre, of the octave series where it is in it.)")
    print()
    nan, inf = float("nan"), float("inf")
    cases = [(10, 31.5, 16000.0), (31, 20.0, 20000.0), (11, 16.0, 16000.0), (9, 63.0, 16000.0), (3, 250.0, 1000.0),
             (30, 25.0, 20000.0), (4, 100.0, 200.0), (1, 1000.0, 1000.0), (1, 1250.0, 1250.0), (10, 31.623, 15849.0),
             (10, 31.9, 16000.0), (10, 31.31, 16000.0), (10, 31.5, 15700.0), (10, 31.5, 16007.0),
             (10, 31.25, 16000.0), (10, 32.0, 16000.0), (10, 30.0, 16000.0), (10, 31.5, 15000.0),
             (10, 31.5, 8000.0), (31, 20.0, 16000.0), (6, 100.0, 1000.0), (24, 80.0, 12000.0),
             (11, 31.5, 31500.0), (43, 1.25, 20000.0),
             (10, 16000.0, 31.5), (0, 31.5, 16000.0), (10.5, 31.5, 16000.0), (10, nan, 16000.0), (10, 31.5, inf),
             (10, -31.5, 16000.0), (10, 0.0, 16000.0)]
    rows = []
    for count, low, high in cases:
        rows.append([f"({text(count)}, {text(low)}, {text(high)})", gives(bands.nominal(count, low, high)),
                     gives(bands.nominal_by_label(count, low, high))])
    print(c.table(rows, ["(count, low, high)", "tolerance", "label"]))
    print()
    for count, low, high in ((10, 31.5, 16000.0), (31, 20.0, 20000.0)):
        centres, b = bands.nominal(count, low, high)
        print(f"   nominal({count}, {text(low)}, {text(high)}): the {count} {bands.SERIES[b]} centres, Hz")
        line = "    "
        for centre in centres:
            line += f" {centre:.3f}"
            if len(line) > 100:
                print(line)
                line = "    "
        if line.strip():
            print(line)
        n0 = bands.match(b, low)
        want = [bands.exact(b, n0 + i) for i in range(count)]
        print(f"   equal to 1000 * 10^({'3n' if b == 1 else 'n'}/10) for n = {n0} to {n0 + count - 1}: {centres == want};"
              f" the label form gives the same list: {bands.nominal_by_label(count, low, high)[0] == centres}")
    print()
    print("   Every label of the table is found by both forms at its own band:",
          all(bands.match(b, lab) == n and bands.match_label(b, lab) == n for b in (1, 3) for n, lab in bands.labels(b).items()))
    print()
    print("   How wide the tolerance may be. What a caller might write for the 31.5 Hz and 63 Hz octave bands and")
    print("   the 16 Hz one, against the exact centre:")
    rows = []
    for written, n in ((31.5, -5), (31.623, -5), (31.25, -5), (31.31, -5), (31.9, -5), (32.0, -5), (30.0, -5), (63.0, -4),
                       (62.5, -4), (64.0, -4), (60.0, -4), (16.0, -6), (15.625, -6), (16000.0, 4), (16007.0, 4), (16384.0, 4)):
        off = written / bands.exact(1, n) - 1.0
        rows.append([text(written), f"{bands.exact(1, n):.3f}", f"{100.0 * off:+.3f} %",
                     "found" if abs(off) <= bands.TOLERANCE else "refused",
                     "found" if abs(off) <= 0.02 else "refused",
                     "found" if bands.match_label(1, written) is not None else "refused"])
    print(c.table(rows, ["written", "centre", "off", "at 1 %", "at 2 %", "label"]))
    print("   Half a third-octave step is", f"{100.0 * (bands.G ** (1.0 / 6.0) - 1.0):.1f} %, so no tolerance below that is ambiguous.")
    print("   The label furthest from its centre is 0.953 % off (section A), so a tolerance of 1 % clears it by",
          f"{100.0 * (bands.TOLERANCE - abs(16000.0 / bands.exact(1, 4) - 1.0)):.3f} % of the centre.")
    print()
    f32 = np.float32

    def found32(b, hertz):
        n = int(np.rint(f32(b) * f32(10.0) * np.log10(f32(hertz) / f32(1000.0)) / f32(3.0)))
        centre = f32(1000.0) * f32(10.0) ** (f32(3.0) * f32(n) / (f32(10.0) * f32(b)))
        return n if abs(f32(hertz) / centre - f32(1.0)) <= f32(bands.TOLERANCE) else None

    labels_found = all(found32(b, lab) == n for b in (1, 3) for n, lab in bands.labels(b).items())
    others = [found32(1, x) for x in (31.25, 32.0, 64.0, 15.625)]
    print(f"   The tolerance's test with every operation in float32 finds each label of the table at its band: {labels_found};")
    print(f"   and refuses 31.25, 32, 64 and 15.625 as the double does: {all(x is None for x in others)}.")
    print()


def section_log_even():
    print("C. The log-even maker: the first centre is the low number and the last the high one, each copied, and")
    print("   the centres between are low * exp(i * ln(high / low) / (count - 1)).")
    print()
    for count, low, high in ((10, 31.5, 16000.0), (24, 80.0, 12000.0), (4, 100.0, 8000.0), (2, 200.0, 2000.0)):
        centres, _ = bands.log_even(count, low, high)
        ratio = (high / low) ** (1.0 / (count - 1))
        print(f"   log_even({count}, {text(low)}, {text(high)}): ends exact: {centres[0] == low and centres[-1] == high};"
              f" a step is a ratio of {ratio:.6f}, {math.log2(ratio):.4f} octaves")
        print("     " + " ".join(f"{x:.3f}" for x in centres[:12]) + (" ..." if count > 12 else ""))
    print()
    even, _ = bands.log_even(10, 31.5, 16000.0)
    iec, _ = bands.nominal(10, 31.5, 16000.0)
    rows = [[i, f"{a:.3f}", f"{b:.3f}", f"{100.0 * (b / a - 1.0):+.3f} %"] for i, (a, b) in enumerate(zip(iec, even))]
    print("   The two makers on the same call, (10, 31.5, 16000):")
    print(c.table(rows, ["band", "nominal", "log_even", "log_even against nominal"]))
    print("   Why the ends are copied and not computed: the formula at i = count - 1, every operation in the type,")
    rows = []
    for count, low, high in ((10, 31.5, 16000.0), (24, 80.0, 12000.0), (31, 20.0, 20000.0)):
        cells = [f"({count}, {text(low)}, {text(high)})"]
        for t in (np.float32, np.float64):
            step = np.log(t(high) / t(low)) / t(count - 1)
            last = t(low) * np.exp(step * t(count - 1))
            cells.append(f"{float(last):.{9 if t is np.float32 else 17}g}" + (" (the end)" if float(last) == high else ""))
        rows.append(cells)
    print(c.table(rows, ["(count, low, high)", "last centre by the formula, float32", "double"]))
    print()
    print("   What it refuses, each by name:")
    nan, inf = float("nan"), float("inf")
    rows = []
    for count, low, high in ((1, 100.0, 200.0), (1, 100.0, 100.0), (0, 100.0, 200.0), (2.5, 100.0, 200.0),
                             (3, 100.0, 100.0), (4, 200.0, 100.0), (4, 0.0, 100.0), (4, -100.0, 100.0),
                             (3, nan, 100.0), (3, 100.0, inf), (3, 1e-300, 1e300)):
        centres, why = bands.log_even(count, low, high)
        rows.append([f"({text(count)}, {text(low)}, {text(high)})", "made" if centres else "refused: " + why])
    print(c.table(rows, ["(count, low, high)", ""]))
    print()


def section_crossovers():
    print("D. The crossovers of a list: the geometric mean of each pair of neighbouring centres. For a series")
    print("   of 1/b octave bands these are the bands' shared edges.")
    print()
    centres, _ = bands.nominal(10, 31.5, 16000.0)
    xs = bands.crossovers(centres)
    rows = []
    for i, x in enumerate(xs):
        upper = bands.edges(centres[i], 1)[1]
        rows.append([f"x{i + 1}", f"{centres[i]:.3f}", f"{centres[i + 1]:.3f}", f"{x:.3f}", f"{x / upper - 1.0:+.1e}",
                     f"{x / 44100.0:.7f}", f"{x / 48000.0:.7f}", f"{x / 96000.0:.7f}"])
    print("   The octave list of nominal(10, 31.5, 16000), its 9 crossovers:")
    print(c.table(rows, ["", "below, Hz", "above, Hz", "crossover, Hz", "against the edge",
                         "cycles per sample at 44.1 kHz", "at 48 kHz", "at 96 kHz"]))
    print(f"   each is 1000 * 10^(3 (2n + 1) / 20), n = -5 to 3: "
          f"{max(abs(x / (1000.0 * 10.0 ** (3.0 * (2 * n + 1) / 20.0)) - 1.0) for n, x in zip(range(-5, 4), xs)):.1e} at worst")
    thirds, _ = bands.nominal(31, 20.0, 20000.0)
    xt = bands.crossovers(thirds)
    print(f"   The third-octave list of nominal(31, 20, 20000) has {len(xt)} crossovers, {xt[0]:.3f} Hz to {xt[-1]:.3f} Hz;")
    print(f"   the top band's upper edge is {bands.edges(thirds[-1], 3)[1]:.1f} Hz, above Nyquist at 44.1 kHz (22050 Hz).")
    print()


def section_rate():
    print("E. The rate. The makers work in hertz and know no rate, and the list they return carries neither its")
    print("   series (so no band's width) nor a rate. A design takes cycles per sample, so the rate enters where a")
    print("   design is made, and there a list may hold what the rate cannot: how many of its centres, of its")
    print("   crossovers and, for a fractional-octave bank, of its bands' upper edges are at or past Nyquist.")
    print()
    lists = [("nominal(10, 31.5, 16000)",) + bands.nominal(10, 31.5, 16000.0),
             ("nominal(31, 20, 20000)",) + bands.nominal(31, 20.0, 20000.0),
             ("nominal(11, 31.5, 31500), tolerance form",) + bands.nominal(11, 31.5, 31500.0),
             ("log_even(24, 80, 12000)", bands.log_even(24, 80.0, 12000.0)[0], None)]
    rows = []
    for name, centres, b in lists:
        for rate in (16000.0, 32000.0, 44100.0, 48000.0, 96000.0):
            over_centres, over_crossovers, over_edges = bands.past_nyquist(centres, b, rate)
            top = bands.crossovers(centres)[-1]
            rows.append([name, f"{rate:.0f}", len(centres), over_centres, over_crossovers,
                         "-" if over_edges is None else over_edges, f"{centres[-1]:.1f}", f"{top:.1f}",
                         "-" if b is None else f"{bands.edges(centres[-1], b)[1]:.1f}"])
    print(c.table(rows, ["list", "rate", "centres", "centres past", "crossovers past", "upper edges past",
                         "top centre, Hz", "top crossover, Hz", "top upper edge, Hz"]))
    print("   A crossover needs its crossovers under Nyquist, a bank each band's upper edge (question 5): at 44.1 kHz")
    print("   the crossovers of both standard lists fit, and one band of each list has no design from its edges.")
    print()


def main():
    print("Question 3: band centres")
    print()
    section_labels()
    section_rule()
    section_log_even()
    section_crossovers()
    section_rate()


if __name__ == "__main__":
    main()
