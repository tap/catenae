#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 5: the band-pass bank.

    model/run.sh q5_bank

A band is a Butterworth band-pass of order 2, 4 or 6 on one, two or three state-variable sections
(bank.py). A fractional-octave band's edges are its centre times 10^(-3/(20 b)) and 10^(+3/(20 b)).
No class of IEC 61260-1 is claimed and no mask is quoted: the standard's mask was not read.
Responses are the sections' own in double; scipy's band-pass is the witness.
"""

import math

import numpy as np
from scipy import optimize, signal

import bands
import bank
import common as c

K_LOW, K_HIGH = 0.01, 16.0        # the least and greatest k catenae/detail/svf_kernel.h's rows hold
ORDERS = (1, 2, 3)                # sections a band
HELD = 0.49                       # of the rate: where the bank holds an edge that is past it


def design(centre, b, rate, n):
    low, high = bands.edges(centre, b)
    made = bank.from_edges(low / rate, high / rate)
    return None if made is None else bank.sections(*made, n)


def at(secs, hertz, rate):
    return float(c.db(bank.response(secs, np.array([hertz / rate])))[0])


def section_design():
    print("A. The design. Two numbers a band whatever its order: g0 = sqrt(tan(pi f1) tan(pi f2)) and")
    print("   d = (tan(pi f2) - tan(pi f1)) / g0 from its edges, or g0 = tan(pi fc) and d = 1 / Q from a centre and a")
    print("   Q. The sections (g, k, m1) follow from the Butterworth prototype's poles. At 1 kHz and 48 kHz:")
    print()
    rate = 48000.0
    for b in (1, 3):
        low, high = bands.edges(1000.0, b)
        g0, d = bank.from_edges(low / rate, high / rate)
        print(f"   {bands.SERIES[b]} band, edges {low:.3f} and {high:.3f} Hz: g0 = {g0:.8f}, d = {d:.8f} (Q {1.0 / d:.4f});"
              f" tan(pi 1000 / 48000) = {math.tan(math.pi * 1000.0 / rate):.8f}")
        rows = []
        for n in ORDERS:
            for i, (g, k, m1) in enumerate(bank.sections(g0, d, n)):
                rows.append([2 * n if i == 0 else "", i, f"{g:.8f}", f"{k:.8f}", f"{1.0 / k:.4f}", f"{m1:.8f}",
                             f"{rate * math.atan(g) / math.pi:.3f}"])
        print(c.table(rows, ["order", "section", "g", "k", "Q = 1 / k", "m1", "its own centre, Hz"]))
        print()
    print("   Against scipy.signal.butter(n, [2 f1, 2 f2], 'bandpass'), the largest distance of |H| over 3,000")
    print("   frequencies from 5 Hz to Nyquist, worst over every band of each series at 48 kHz; and the range of k")
    print(f"   over those bands (a row of the kernel holds {K_LOW} to {K_HIGH:g}):")
    f = c.log_grid(5.0 / rate, 0.4999, 3000)
    rows = []
    for b, first, last in ((1, -5, 4), (3, -17, 13)):
        for n in ORDERS:
            worst = 0.0
            ks = []
            for i in range(first, last + 1):
                centre = bands.exact(b, i)
                low, high = bands.edges(centre, b)
                secs = design(centre, b, rate, n)
                ks += [k for _, k, _ in secs]
                sos = signal.butter(n, [2.0 * low / rate, 2.0 * high / rate], "bandpass", output="sos")
                _, h = signal.sosfreqz(sos, worN=2.0 * math.pi * f)
                worst = max(worst, float(np.max(np.abs(np.abs(h) - np.abs(bank.response(secs, f))))))
            rows.append([bands.SERIES[b], 2 * n, f"{worst:.1e}", f"{min(ks):.4f}", f"{max(ks):.4f}"])
    print(c.table(rows, ["series", "order", "against scipy", "least k", "greatest k"]))
    print()


def section_shape():
    print("B. The response at the band's edges and at its neighbours' centres, dB, the 1 kHz band at 48 kHz, beside")
    print("   the analogue Butterworth band-pass of the same edges (no warping). '-1' is the next band below.")
    print()
    rate = 48000.0
    for b in (1, 3):
        rows = []
        low, high = bands.edges(1000.0, b)
        for n in ORDERS:
            secs = design(1000.0, b, rate, n)
            cells = [2 * n, f"{at(secs, low, rate):.4f}", f"{at(secs, high, rate):.4f}", f"{at(secs, 1000.0, rate):.1e}"]
            for step in (-2, -1, 1, 2):
                hertz = bands.exact(b, step)
                cells.append(f"{at(secs, hertz, rate):.2f} ({c.db(bank.analogue(hertz, low, high, n)):.2f})")
            rows.append(cells)
        print(f"   {bands.SERIES[b]}:")
        print(c.table(rows, ["order", "lower edge", "upper edge", "centre", "-2 (analogue)", "-1 (analogue)",
                             "+1 (analogue)", "+2 (analogue)"]))
        print()


def section_top():
    print("C. The top bands. A band has a design from its edges while its upper edge is below Nyquist. The bilinear")
    print("   map squeezes what lies between a high band and Nyquist, so its skirts are not the analogue filter's:")
    print("   the lower skirt is short of it (less attenuation) and the upper one past it. 'short' is the digital")
    print("   response less the analogue one at the centre of the next band below, dB, positive where the skirt is")
    print("   short; 'above' the same at the centre of the next band above, where that is under Nyquist.")
    print()
    for b, indices in ((3, range(8, 14)), (1, range(2, 5))):
        rows = []
        for rate in (44100.0, 48000.0, 96000.0):
            for i in indices:
                centre = bands.exact(b, i)
                low, high = bands.edges(centre, b)
                cells = [f"{rate:.0f}", f"{bands.label(b, i):g}", f"{high:.0f}"]
                if high >= rate / 2.0:
                    rows.append(cells + ["none: the upper edge is past Nyquist"] + [""] * 6)
                    continue
                below, above = bands.exact(b, i - 1), bands.exact(b, i + 1)
                for n in ORDERS:
                    secs = design(centre, b, rate, n)
                    short = at(secs, below, rate) - float(c.db(bank.analogue(below, low, high, n)))
                    cells.append(f"{at(secs, below, rate):.2f} ({short:+.2f})")
                for n in ORDERS:
                    if above >= rate / 2.0:
                        cells.append("-")
                    else:
                        secs = design(centre, b, rate, n)
                        cells.append(f"{at(secs, above, rate) - float(c.db(bank.analogue(above, low, high, n))):+.2f}")
                cells.insert(3, "yes")
                rows.append(cells)
        print(f"   {bands.SERIES[b]} bands:")
        print(c.table(rows, ["rate", "band", "upper edge, Hz", "design", "order 2: below (short)", "order 4", "order 6",
                             "above: order 2", "order 4", "order 6"]))
        print()
    rate = 44100.0
    centre = bands.exact(3, 13)
    low, high = bands.edges(centre, 3)
    print("   The 20 kHz third-octave band at 44.1 kHz from its centre and a Q in place of its edges,")
    q = centre / (high - low)
    g0, d = bank.from_q(centre / rate, q)
    e1, e2 = bank.edges_of(g0, d)
    secs = bank.sections(g0, d, 3)
    print(f"   g0 = tan(pi fc), d = 1 / Q with Q = fc / (f2 - f1) = {q:.4f}: its edges fall at {rate * e1:.1f} and {rate * e2:.1f} Hz"
          f" where the band's are {low:.1f} and {high:.1f},")
    print(f"   and at the 16 kHz centre it reads {at(secs, bands.exact(3, 12), rate):.2f} dB against the analogue"
          f" {c.db(bank.analogue(bands.exact(3, 12), low, high, 3)):.2f} dB.")
    print("   So a centre and a Q do not stand in for edges near Nyquist: the width is a width of tan(pi f).")
    print("   As a band's upper edge goes to Nyquist the band becomes a Butterworth high-pass at its lower edge.")
    print("   That high-pass, of the band's order in the prototype (n), at the 20 kHz band's lower edge and 44.1 kHz,")
    print("   reads at the 16 kHz and 12.5 kHz centres, against the analogue band-pass there:")
    for n in ORDERS:
        cells = []
        for i in (12, 11):
            w = math.tan(math.pi * bands.exact(3, i) / rate) / math.tan(math.pi * low / rate)
            got = 20.0 * math.log10(w ** n / math.sqrt(1.0 + w ** (2 * n)))
            cells.append(f"{got:.2f} ({c.db(bank.analogue(bands.exact(3, i), low, high, n)):.2f})")
        print(f"     n = {n}: {cells[0]} and {cells[1]} dB")
    print()


def powers(spectrum, f, weights, secs):
    """The band's output power for an input of that spectrum: the integral of S |H|^2."""
    return float(np.sum(weights * spectrum * np.abs(bank.response(secs, f)) ** 2))


def section_power():
    print("D. What an RTA reads: each band's output power for white and for pink noise against the input's power")
    print("   between the band's own edges ('reads', dB: the highest and the lowest band), and the sum of the bands'")
    print("   powers against the input's power between the lowest edge and the highest ('sum', dB). Integrals over")
    print("   400,000 frequencies from 0.01 Hz to Nyquist. An analogue Butterworth of order n passes white noise in")
    print("   (pi / 2n) / sin(pi / 2n) of its band:", ", ".join(
        f"{10.0 * math.log10((math.pi / (2 * n)) / math.sin(math.pi / (2 * n))):+.3f} dB at order {2 * n}" for n in ORDERS) + ".")
    print()
    rows = []
    for rate in (44100.0, 48000.0, 96000.0):
        f = c.log_grid(0.01 / rate, 0.5 - 1e-9, 400000)
        weights = np.gradient(f)
        for b, first, last in ((1, -5, 4), (3, -17, 13)):
            centres = [bands.exact(b, i) for i in range(first, last + 1)]
            centres = [x for x in centres if bands.edges(x, b)[1] < rate / 2.0]
            for n in ORDERS:
                cells = [f"{rate:.0f}", bands.SERIES[b], len(centres), 2 * n]
                for name, spectrum in (("white", np.ones_like(f)), ("pink", 1.0 / f)):
                    reads = []
                    total = 0.0
                    ideal_total = 0.0
                    for centre in centres:
                        low, high = bands.edges(centre, b)
                        got = powers(spectrum, f, weights, design(centre, b, rate, n))
                        ideal = (high - low) / rate if name == "white" else math.log(high / low)
                        reads.append(10.0 * math.log10(got / ideal))
                        total += got
                        ideal_total += ideal
                    cells += [f"{max(reads):+.3f}", f"{min(reads):+.3f}", f"{10.0 * math.log10(total / ideal_total):+.3f}"]
                rows.append(cells)
    print(c.table(rows, ["rate", "series", "bands", "order", "white: reads, highest", "lowest", "sum",
                         "pink: reads, highest", "lowest", "sum"]))
    print()
    print("   (At 44.1 kHz a band whose upper edge is past Nyquist is left out here, the 20 kHz third-octave band and the")
    print("   16 kHz octave band; D3 has them as the bank designs them, the edge held.)")
    print()


def section_centres():
    print("D2. The top third-octave bands of an analyzer read by their centres and Qs, and with the last edge held.")
    print("   One type has one count of bands, and at 44.1 kHz the 31st has an edge past Nyquist. 'by centre': every")
    print(f"   band g0 = tan(pi fc), d = 1 / Q, Q = {bands.exact(3, 0) / (bands.edges(1000.0, 3)[1] - bands.edges(1000.0, 3)[0]):.4f}."
          f" 'held': by edges, an edge past {HELD} of the rate put there. 'wide' is what")
    print("   lies between the band's two -3 dB points and 'asked' its edges' difference, Hz; 'pink' and 'white' the")
    print("   band's output power against the input's between the edges asked, below Nyquist or not, dB; 'at fc' the")
    print("   gain at the band's exact centre, dB.")
    print()
    rows = []
    for rate in (44100.0, 48000.0):
        f = c.log_grid(0.01 / rate, 0.5 - 1e-9, 400000)
        weights = np.gradient(f)
        for how in ("by centre", "held"):
            for n in (1, 3):
                for i in range(9, 14):
                    centre = bands.exact(3, i)
                    low, high = bands.edges(centre, 3)
                    if how == "by centre":
                        g0, d = bank.from_q(centre / rate, centre / (high - low))
                    else:
                        g0, d = bank.from_edges(low / rate, min(high / rate, HELD))
                    secs = bank.sections(g0, d, n)
                    e1, e2 = bank.edges_of(g0, d)
                    pink = powers(1.0 / f, f, weights, secs) / math.log(high / low)
                    white = powers(np.ones_like(f), f, weights, secs) / ((high - low) / rate)
                    rows.append([f"{rate:.0f}", how, 2 * n, f"{bands.label(3, i):g}", f"{rate * (e2 - e1):.0f}",
                                 f"{high - low:.0f}", f"{10.0 * math.log10(pink):+.2f}", f"{10.0 * math.log10(white):+.2f}",
                                 f"{at(secs, centre, rate):+.2f}"])
    print(c.table(rows, ["rate", "read", "order", "band", "wide", "asked", "pink", "white", "at fc"]))
    print()
    print(f"D3. The held band of each list at 44.1 kHz, as the bank designs it: by its edges, the upper one at {HELD} of")
    print("   the rate. 'asked' and 'wide' its two edges' difference as the list has it and as it stands, Hz; 'Q asked'")
    print("   the list's and 'Q' the centre of the band as it stands, its edges' geometric mean, over its width; 'peak'")
    print("   where its gain is 1, Hz; 'at fc' the gain at the list's centre; 'pink' its power against the width asked's,")
    print("   'low' how far that is under the same list's band at 1 kHz.")
    print()
    rate = 44100.0
    f = c.log_grid(0.01 / rate, 0.5 - 1e-9, 400000)
    weights = np.gradient(f)
    rows = []
    for b, last in ((3, 13), (1, 4)):
        centre = bands.exact(b, last)
        low, high = bands.edges(centre, b)
        for n in ORDERS:
            g0, d = bank.from_edges(low / rate, min(high / rate, HELD))
            secs = bank.sections(g0, d, n)
            e1, e2 = bank.edges_of(g0, d)
            read = 10.0 * math.log10(powers(1.0 / f, f, weights, secs) / math.log(high / low))
            middle = 10.0 * math.log10(powers(1.0 / f, f, weights, design(1000.0, b, rate, n)) / math.log(high / low))
            rows.append([bands.SERIES[b], f"{bands.label(b, last):g}", 2 * n, f"{high - low:.0f}", f"{rate * (e2 - e1):.0f}",
                         f"{centre / (high - low):.4f}", f"{math.sqrt(e1 * e2) / (e2 - e1):.4f}",
                         f"{rate * math.atan(g0) / math.pi:.0f}", f"{at(secs, centre, rate):+.2f}", f"{read:+.2f}",
                         f"{middle - read:.2f}"])
    print(c.table(rows, ["series", "band", "order", "asked", "wide", "Q asked", "Q", "peak", "at fc", "pink", "low"]))
    print()
    print("   The 20 kHz third-octave band at rates about that one: how far under the 1 kHz band's reading the held band")
    print(f"   is on pink noise, dB, by the order. As its centre nears {HELD} of the rate what is left of it is half the band")
    print("   and it reads some 3 dB low; at a rate that puts the centre there it is refused.")
    print()
    rows = []
    centre = bands.exact(3, 13)
    low, high = bands.edges(centre, 3)
    for rate in (40750.0, 41000.0, 42000.0, 43000.0, 44100.0, 45000.0, 45500.0):
        f = c.log_grid(0.01 / rate, 0.5 - 1e-9, 400000)
        weights = np.gradient(f)
        cells = [f"{rate:.0f}", f"{centre / rate:.4f}"]
        for n in ORDERS:
            secs = bank.sections(*bank.from_edges(low / rate, min(high / rate, HELD)), n)
            read = 10.0 * math.log10(powers(1.0 / f, f, weights, secs) / math.log(high / low))
            middle = 10.0 * math.log10(powers(1.0 / f, f, weights, design(1000.0, 3, rate, n)) / math.log(high / low))
            cells.append(f"{middle - read:.2f}")
        rows.append(cells)
    print(c.table(rows, ["rate", "centre, of the rate", "order 2", "order 4", "order 6"]))
    print()


def section_vocoder():
    print("E. A vocoder's bank: 24 bands at Q 20, their centres log-even from 80 Hz to 12 kHz, one section a band,")
    print("   at 48 kHz. The same two numbers say it: g0 = tan(pi fc), d = 1 / Q = 0.05; the section is g = g0,")
    print("   k = m1 = d.")
    print()
    rate = 48000.0
    centres, _ = bands.log_even(24, 80.0, 12000.0)
    rows = []
    f = c.log_grid(5.0 / rate, 0.4999, 6000)
    worst_row = 0.0
    total = np.zeros(f.size, dtype=complex)
    for i, centre in enumerate(centres):
        g0, d = bank.from_q(centre / rate, 20.0)
        secs = bank.sections(g0, d, 1)
        e1, e2 = bank.edges_of(g0, d)
        row = c.cookbook("bandpass_peak", centre / rate, 20.0)
        _, h = signal.freqz(row[:3], [1.0] + row[3:], worN=2.0 * math.pi * f)
        worst_row = max(worst_row, float(np.max(np.abs(h - bank.response(secs, f)))))
        total += bank.response(secs, f)
        if i in (0, 1, 11, 12, 22, 23):
            g, k, m1 = secs[0]
            nearest = centres[i + 1] if i + 1 < len(centres) else centres[i - 1]
            rows.append([i, f"{centre:.2f}", f"{g:.6f}", f"{k:.3f}", f"{m1:.3f}", f"{at(secs, centre, rate):.1e}",
                         f"{rate * e1:.2f}", f"{rate * e2:.2f}", f"{centre / (rate * (e2 - e1)):.3f}",
                         f"{at(secs, rate * e1, rate):.4f}", f"{at(secs, nearest, rate):.2f}"])
    print(c.table(rows, ["band", "centre, Hz", "g", "k", "m1", "at centre, dB", "-3 dB edges, Hz", "", "fc / width",
                         "at an edge, dB", "at a neighbour's centre, dB"]))
    print()
    print(f"   Against the cookbook's band-pass of 0 dB peak at the same centre and Q (src/biquad_design.cpp's row, by")
    print(f"   scipy.signal.freqz), the largest distance over 6,000 frequencies and the 24 bands: {worst_row:.1e}")
    span = (f * rate >= 80.0) & (f * rate <= 12000.0)
    print(f"   The bands do not sum to their input: |sum| from 80 Hz to 12 kHz runs from {np.min(c.db(total[span])):.2f} to"
          f" {np.max(c.db(total[span])):.2f} dB.")
    print()
    print("   The same design at other Qs and section counts, band 12 (its centre", f"{centres[12]:.2f} Hz): the -3 dB width")
    print("   found by root-finding on the response, as fc / width, and the gain at the next band's centre.")
    rows = []
    for q in (0.5, 5.0, 20.0, 100.0, 200.0):
        for n in ORDERS:
            g0, d = bank.from_q(centres[12] / rate, q)
            secs = bank.sections(g0, d, n)
            fn = lambda x: at(secs, x, rate) + 10.0 * math.log10(2.0)         # noqa: E731
            lo = optimize.brentq(fn, 1.0, centres[12])
            hi = optimize.brentq(fn, centres[12], rate / 2.0 - 1.0)
            ks = [k for _, k, _ in secs]
            rows.append([f"{q:g}", 2 * n, f"{centres[12] / (hi - lo):.4f}", f"{at(secs, centres[13], rate):.2f}",
                         f"{min(ks):.5f}", f"{max(ks):.5f}", "yes" if K_LOW <= min(ks) and max(ks) <= K_HIGH else "no"])
    print(c.table(rows, ["Q", "order", "fc / width", "at the next centre, dB", "least k", "greatest k",
                         f"k within {K_LOW} to {K_HIGH:g}"]))
    print()
    print("   The narrowest band whose sections the kernel's least k holds, by order (the least k of a band of d = 0.001")
    print("   against its d):")
    for n in ORDERS:
        least = min(k for _, k, _ in bank.sections(math.tan(math.pi * centres[12] / rate), 0.001, n)) / 0.001
        print(f"     order {2 * n}: the least k is {least:.4f} d, so Q up to {least / K_LOW:.1f}")
    print("   CatTools' tap.vocoder~ (include/cattools/vocoder.h) spaces its 24 centres from 50 Hz to 12 kHz and takes a")
    print("   Q of 0.5 to 200; its own bank is one section a band.")
    print()


def main():
    print("Question 5: the band-pass bank")
    print()
    section_design()
    section_shape()
    section_top()
    section_power()
    section_centres()
    section_vocoder()


if __name__ == "__main__":
    main()
