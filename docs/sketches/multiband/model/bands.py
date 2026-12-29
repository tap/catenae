# Copyright 2026 Timothy Place
"""Band centres: the two makers, the nominal labels and the crossovers between centres.

The centres are IEC 61260-1:2014's base-10 ones as recalled, not read: with G = 10^(3/10) and a
reference of 1000 Hz, an octave band's centre is 1000 G^n and a third-octave band's 1000 G^(n/3),
that is 1000 * 10^(3n/10) and 1000 * 10^(n/10). A band's edges are its centre times G^(-1/(2b)) and
G^(+1/(2b)) for 1/b octave. The nominal labels are the preferred numbers the standard prints beside
them (ISO 266's R10 series: 1, 1.25, 1.6, 2, 2.5, 3.15, 4, 5, 6.3, 8 in each decade), also recalled.

The makers work in hertz and know no rate: a list they return carries neither the series it came
from (the width of its bands) nor a sample rate, and may hold a centre past a rate's Nyquist.
`past_nyquist` says which of a list's centres, crossovers and edges a rate cannot hold.

The nominal maker is modelled in two forms, for the design to choose between:

  nominal            a tolerance: an end matches the nearest exact centre of a series when it is
                     within TOLERANCE of it, whatever was written. It accepts 31.9 for 31.5.
  nominal_by_label   a table: an end matches when it is one of the series' labels exactly, the
                     table running from LABEL_RANGE's first band to its last.
"""

import math

G = 10.0 ** 0.3
REFERENCE = 1000.0
R10 = (1.0, 1.25, 1.6, 2.0, 2.5, 3.15, 4.0, 5.0, 6.3, 8.0)
TOLERANCE = 0.01          # the tolerance form: an end within 1 % of a centre matches it
SERIES = {1: "octave", 3: "third-octave"}
# The table form's labels, by band index: 16 Hz to 16 kHz and 10 Hz to 20 kHz. The range is a
# choice of this model's (the audio range and the three bands below 20 Hz), not the standard's.
LABEL_RANGE = {1: (-6, 4), 3: (-20, 13)}


def exact(b, n):
    """Band n's centre in the 1/b octave series, b odd: 1000 * G^(n / b) Hz."""
    return REFERENCE * 10.0 ** (3.0 * n / (10.0 * b))


def label(b, n):
    """The nominal label of band n. A third-octave band's is the R10 number of its place in the
    decade; an octave band's is that of the third-octave band it coincides with."""
    m = n * 3 // b
    decade, place = divmod(m, 10)
    return R10[place] * 1000.0 * 10.0 ** decade


def labels(b):
    """The table form's labels of the 1/b octave series, by band index."""
    first, last = LABEL_RANGE[b]
    return {n: label(b, n) for n in range(first, last + 1)}


def match(b, hertz, tolerance=TOLERANCE):
    """The index of the centre of the 1/b octave series nearest `hertz`, or None where that
    centre is further than the tolerance from it."""
    if not (hertz > 0.0 and math.isfinite(hertz)):
        return None
    n = round(b * 10.0 * math.log10(hertz / REFERENCE) / 3.0)
    return n if abs(hertz / exact(b, n) - 1.0) <= tolerance else None


def match_label(b, hertz):
    """The index of the band of the 1/b octave series whose label is exactly `hertz`, or None."""
    for n, lab in labels(b).items():
        if lab == hertz:
            return n
    return None


def _refuse_ends(count, low, high):
    """What both forms refuse before a series is tried, or None."""
    if count != int(count):
        return "the count is no whole number"
    if count < 1:
        return "the count is less than 1"
    for name, end in (("low", low), ("high", high)):
        if not (math.isfinite(end) and end > 0.0):
            return f"the {name} end is no finite frequency above 0"
    if low > high:
        return "the ends are out of order"
    return None


def _series(count, low, high, find, miss):
    """The first series in which both ends are found and are `count` bands apart, ends included."""
    seen = []
    for b in (1, 3):
        first, last = find(b, low), find(b, high)
        if first is None or last is None:
            seen.append(f"the {'low' if first is None else 'high'} end {miss}")
            continue
        if last - first + 1 != count:
            seen.append(f"the ends are {last - first + 1} bands apart")
            continue
        return [exact(b, n) for n in range(first, last + 1)], b
    if seen[0] == seen[1]:
        return None, f"{seen[0]} in either series"
    return None, f"{SERIES[1]}: {seen[0]}; {SERIES[3]}: {seen[1]}"


def nominal(count, low, high, tolerance=TOLERANCE):
    """`count` centres from the nominal ends, the tolerance form: the exact centres of the octave or
    the third-octave series whose band at `low` and band at `high` are `count` bands apart, ends
    included, an end standing for the centre it is within `tolerance` of. A count of 1 with both
    ends at one centre is that centre, of the octave series where it is an octave centre.
    Returns (centres, b) or (None, reason)."""
    why = _refuse_ends(count, low, high)
    if why:
        return None, why
    return _series(count, low, high, lambda b, hertz: match(b, hertz, tolerance),
                   f"is within {100.0 * tolerance:g} % of no centre")


def nominal_by_label(count, low, high):
    """The same from a table: an end must be one of the series' labels exactly."""
    why = _refuse_ends(count, low, high)
    if why:
        return None, why
    return _series(count, low, high, match_label, "is no label")


def log_even(count, low, high):
    """`count` centres evenly in the logarithm, the first exactly `low` and the last exactly `high`:
    the two ends are copied and only the centres between them are computed.
    Returns (centres, None) or (None, reason)."""
    if count != int(count):
        return None, "the count is no whole number"
    if count < 2:
        return None, "the count is less than 2"
    for name, end in (("low", low), ("high", high)):
        if not (math.isfinite(end) and end > 0.0):
            return None, f"the {name} end is no finite frequency above 0"
    if not low < high:
        return None, "the ends are not ascending"
    if not math.isfinite(high / low):
        return None, "the ends' ratio is not finite"
    step = math.log(high / low) / (count - 1)
    inner = [low * math.exp(step * i) for i in range(1, count - 1)]
    return [low] + inner + [high], None


def crossovers(centres):
    """The count - 1 crossovers: the geometric mean of each pair of neighbouring centres."""
    return [math.sqrt(a * b) for a, b in zip(centres[:-1], centres[1:])]


def edges(centre, b):
    """A 1/b octave band's lower and upper edges."""
    half = G ** (1.0 / (2.0 * b))
    return centre / half, centre * half


def past_nyquist(centres, b, rate):
    """What of a list a rate cannot hold: how many centres, crossovers and (where the list is a
    1/b octave series, b not None) upper edges are at or past rate / 2."""
    nyquist = rate / 2.0
    over_edges = None if b is None else sum(1 for x in centres if edges(x, b)[1] >= nyquist)
    return (sum(1 for x in centres if x >= nyquist), sum(1 for x in crossovers(centres) if x >= nyquist), over_edges)
