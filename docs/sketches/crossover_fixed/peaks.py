# Copyright 2026 Timothy Place
#
# How large a node of the crossover gets as its design moves, under any input: throwaway evidence for the
# crossover's fixed point (docs/design/multiband.md section 11), beside rest.cpp's for a design that stands.
#
#   python3 peaks.py MODE ORDER [BANDS...]
#     step     a design set in one step, from corners crowded at the highest, at every count of bands
#     first    what no step can pass in the frame it is set, whatever the goal, from the same corners
#     caps     the same from corners no higher than each of several, so what a corner's height costs
#     ramp     over 64 and 480 frames, and 4,800 at two bands
#     turn     designs set by turns, no closer than so many frames, as steps and over ramps, until they settle; the
#              counts of bands after ORDER, or all
#     play     the inputs that make the largest joints and states, through model.py's integers: what they
#              reach there, what saturates, and when the outputs are the unlimited tree's again
#
# A tree moved while an input runs is linear, so the most a node reaches at a frame is the sum of the magnitudes
# of the weights every input before it has in that node: they are worked in double over the words the kernel
# runs (lin.py), so for one move the figure is the most over every input. Peaks are of an input of peak 1.0. The
# moves are goals()' and the ones climb.cpp found in its long climbs, read from out/climb-*.txt and worked again
# here: what is printed is the largest met and no bound over others. Needs numpy.

import pathlib
import re
import sys

import numpy as np

import lin
import model

LIMITS = "a state's limit is 2880 and a joint's 1024 for a signal within 1.0, 180 and 64 for one that fills Q4.27, 16.0"
TOP = model.f32(0.49)
FLOOR = 1.0e-4
OUT = pathlib.Path(__file__).resolve().parent / "out"


def crowded(bands, top):
    """The corners one float step apart up to `top`, a step more where two have one word."""
    out = [top]
    while len(out) < bands - 1:
        below = float(np.nextafter(np.float32(out[0]), np.float32(0.0)))
        while model.g_word(below) >= model.g_word(out[0]):
            below = float(np.nextafter(np.float32(below), np.float32(0.0)))
        out.insert(0, below)
    return out


def spread(bands, low, high):
    return [low * (high / low) ** (i / max(1, bands - 2)) for i in range(bands - 1)]


def words(corners):
    """The corners' words, or None where two of them are one."""
    g = [model.g_word(min(max(f, FLOOR), TOP)) for f in corners]
    return g if all(a < b for a, b in zip(g, g[1:])) else None


def goals(bands):
    """Each goal's words: spreads, and the low corners at consecutive words with none, one or two kept high."""
    out = []
    for low, high in ((1.0e-4, 1.0e-3), (1.0e-4, 0.01), (1.0e-4, 0.1), (1.0e-4, TOP), (1.0e-3, TOP), (0.01, 0.1),
                      (0.01, TOP), (0.05, 0.2), (0.1, TOP), (0.3, TOP)):
        out.append(words(spread(bands, low, high)))
    lowest, n = model.g_word(FLOOR), bands - 1
    out.append([lowest + i for i in range(n)])
    for at in (0.2, 0.3, 0.38, 0.45, TOP):
        for high in range(1, min(n, 2) + 1):
            out.append([lowest + i for i in range(n - high)] + words(crowded(high + 1, model.f32(at))))
    return [g for g in out if g is not None]


def lists(line):
    """The word or frame lists of a line of climb.cpp's, "from ... to ... [to ...] [held ...]": the designs and how long
    each is held, none for a move made once."""
    parts = re.findall(r"(from|to|held) ([\d ]+)", line)
    numbers = [(name, [int(x) for x in part.split()]) for name, part in parts]
    return [n for name, n in numbers if name != "held"], next((n for name, n in numbers if name == "held"), None)


def climbed(name, order, bands):
    """What climb.cpp ended on in out/climb-NAME, none where the file is not written: (height, ramp, spacing, designs,
    held) each, the spacing 0 for a move made once."""
    path = OUT / f"climb-{name}-lr{order}.txt"
    if not path.exists():
        return []
    lines, out = path.read_text().splitlines(), []
    for line, after in zip(lines, lines[1:]):
        found = re.match(rf"{bands} bands \w+ ramp (\d+) (?:every (\d+) |cycle \d+ of (\d+) or more )?from ([\d.]+):", line)
        if found:
            every = int(found[2] or found[3] or 0)
            designs, held = lists(after)
            out.append((float(found[4]), int(found[1]), every, designs, held or [every] * len(designs)))
    return out


def one_move(order, bands, top, ramp):
    """The largest state and joint that `step`, `caps` or `ramp` wrote in out/ for one move from a rest at this height."""
    name = "ramp" if ramp else "step" if top == 0.49 else "caps"
    path = OUT / f"{name}-lr{order}.txt"
    for line in path.read_text().splitlines() if path.exists() else []:
        row = [float(x) for x in re.findall(r"[\d.]+", re.sub(r"\( *\d+\)", "", line))] if line[:5].strip() == str(bands) else []
        if name == "step" and row:
            return row[1], row[2]
        if name == "caps" and row:
            pairs = list(zip(row[1::2], row[2::2]))
            return pairs[CAPS.index(top) if len(pairs) == len(CAPS) else (0.4167, 0.4535).index(top)]
        if name == "ramp" and row and row[1] == top and row[2] == ramp:
            return row[3], row[4]
    return None


def met(name, order, bands, ramp=0, top=None):
    """The moves climb.cpp ended on, made once, (from, to) in words, from any height or the one given."""
    return [tuple(designs) for height, by, _, designs, _ in climbed(name, order, bands)
            if by == ramp and top in (None, height)]


def text(gs):
    return " ".join(str(g) for g in gs)


def largest(shape, start, ramp, moves=(), long=True):
    """The largest of each kind from the words `start` to each of goals(), and over `moves`:
    {kind: (peak, frame, (from, to), best)}."""
    found = {k: (0.0, 0, None, None) for k in lin.KINDS}
    memories = {}
    for before, after in [(list(start), g) for g in goals(shape.bands)] + list(moves):
        key = tuple(before)
        if key not in memories:
            memories[key] = lin.memory(shape, before)
        best, _ = lin.move(shape, before, after, ramp, memories[key], 48, long)
        for k in lin.KINDS:
            if best.peak[k] > found[k][0]:
                found[k] = (best.peak[k], best.frame[k], (before, after), best)
    return found, memories


def starts(bands, top):
    return [("crowded at", crowded(bands, top)), ("a tenth down", spread(bands, 0.9 * top, top))] if bands > 2 else [
        ("at", [top])]


def step(order):
    print(f"LR{order}: a design set in one step from corners crowded at 0.49, the largest met over goals() and the climbs of "
          f"out/climb-step-lr{order}.txt, for an input of peak 1.0;\n{LIMITS}")
    print("bands    state (frame)    joint (frame)     band      sum   the input's peak at which a state, a joint saturates")
    lines = []
    for bands in range(2, 17):
        shape = lin.Shape(bands, order)
        found, _ = largest(shape, words(crowded(bands, TOP)), 0, met("step", order, bands))
        s, j, b, w = (found[k] for k in lin.KINDS)
        print(f"{bands:5d} {s[0]:8.1f} ({s[1]:5d}) {j[0]:8.1f} ({j[1]:5d}) {b[0]:8.1f} {w[0]:8.1f} "
              f"{2880 / s[0]:12.3f} {1024 / j[0]:7.3f}{'   PAST at 1.0' if s[0] > 2880 or j[0] > 1024 else ''}", flush=True)
        lines += [f"  {bands} bands, {k}: from {text(found[k][2][0])} to {text(found[k][2][1])}" for k in ("state", "joint")]
    print("the words of each largest")
    print("\n".join(lines))


def first(order):
    print(f"LR{order}: the most a joint can come to in the frame a design is set, over every goal, from corners crowded at a")
    print("height: the triangle inequality over what that start leaves in each memory, each section's weights at their")
    print("largest over every g; it says nothing of the frames after, nor of another start")
    print("bands  " + "".join(f"{f:9.4f}" for f in CAPS))
    for bands in range(2, 17):
        shape, cells = lin.Shape(bands, order), []
        for top in CAPS:
            memory = np.abs(lin.memory(shape, words(crowded(bands, model.f32(top))))).sum(axis=1)
            value, most = {0: 1.0}, 0.0
            for kind, _, i, at, src, dst, dst_high in shape.ops:
                k, x, one, two = shape.ks[i] / 2.0**26, value[src], memory[2 * at], memory[2 * at + 1]
                # v2 = (1 - g a2) ic2 + g a2 v0 + a2 ic1, and a2 is at most 1 / (2 + k).
                low = max(two, x) + one / (2.0 + k)
                # a1 (v0 - ic2 - (g + k) ic1), a1 (g + k) at most 1 / (2 - k) under k = 1 and k above.
                high = x + two + (1.0 / (2.0 - k) if k < 1.0 else k) * one
                # (1 - 2 k a2) v0 - 2 k a1 ic1 + 2 k a2 ic2.
                through = x + 2.0 * k * one + 2.0 * k / (2.0 + k) * two
                value[dst] = {"pass": through, "high": high}.get(kind, low)
                if kind == "split":
                    value[dst_high] = high
                most = max(most, value[dst], high if kind == "split" else 0.0)
            cells.append(most)
        print(f"{bands:5d}  " + "".join(f"{c:9.1f}" for c in cells), flush=True)


def caps(order):
    print(f"LR{order}: the same step from corners crowded at a height, and from corners over the tenth under it; the largest")
    print(f"met, at 0.4167 and 0.4535 with the climbs of out/climb-caps-lr{order}.txt and at every count\n{LIMITS}")
    print("the highest corner, of the rate; and at 48 kHz")
    print("bands  " + "".join(f"{f:.4f} ({48 * f:5.2f} kHz)   " for f in CAPS))
    some = (2, 4, 6, 8, 10, 13, 16) if order <= 8 else (2, 4, 10, 16)
    for bands in range(2, 17) if order <= 8 else some:
        shape = lin.Shape(bands, order)
        cells = []
        for top in CAPS:
            if bands not in some and top not in (0.4167, 0.4535):
                cells.append(" " * 20)
                continue
            state = joint = 0.0
            for i, (_, corners) in enumerate(starts(bands, model.f32(top))):
                more = met("caps", order, bands, top=top) if i == 0 else ()
                found, _ = largest(shape, words(corners), 0, more, False)
                state, joint = max(state, found["state"][0]), max(joint, found["joint"][0])
            cells.append(f"{state:7.1f}, {joint:7.1f}{'*' if state > 2880 or joint > 1024 else ('+' if state > 180 or joint > 64 else ' ')}  ")
        print(f"{bands:5d}  " + "  ".join(cells), flush=True)
    print("each a state, a joint; + past a limit for an input that fills Q4.27, * for one within 1.0")


CAPS = (0.1, 0.2083, 0.3, 0.375, 0.4167, 0.4535, 0.48, 0.49)


def ramp(order):
    print(f"LR{order}: a ramp from corners crowded at a height, the largest met over goals() and, from 0.49 where they were")
    print(f"run, the climbs of out/climb-ramp-lr{order}.txt; {LIMITS}")
    print("bands  from      frames     state     joint      band       sum   climbed")
    for bands in range(2, 17) if order <= 8 else (2, 4, 10):
        shape = lin.Shape(bands, order)
        for top in (0.4167, 0.49):
            for frames in (64, 480) + ((4800,) if bands == 2 else ()):
                more = met("ramp", order, bands, frames) if top == 0.49 else []
                found, _ = largest(shape, words(crowded(bands, model.f32(top))), frames, more, False)
                past = found["state"][0] > 2880 or found["joint"][0] > 1024
                print(f"{bands:5d}  {top:.4f} {frames:7d} " + " ".join(f"{found[k][0]:9.1f}" for k in lin.KINDS)
                      + ("   yes" if more else "   no") + ("   PAST at 1.0" if past else ""), flush=True)


def turn(order, counts):
    print(f"LR{order}: designs set by turns from corners crowded at a height, none sooner than `least` frames after the one before,")
    print("by a step or over a ramp, until what they reach settles: the largest met over the moves of out/climb-turn*.txt, two at")
    print(f"one spacing, and out/climb-cycle*.txt, up to five, worked again, for an input of peak 1.0;\n{LIMITS}")
    print("'once' is the largest state and joint of one move from a rest there; 'radius' the largest eigenvalue of a cycle")
    print("with no input, under 1 where turns settle; 'held' how long each design of the largest joint's cycle stands")
    print("bands  from     ramp  least     state     joint      band       sum       once          radius  held")
    for bands in counts:
        shape, worked, asked = lin.Shape(bands, order), {}, {}
        for name in ("turn", "turn-caps", "turn-ramp", "cycle", "cycle-caps", "cycle-ramp"):
            for top, ramp, every, designs, held in climbed(name, order, bands):
                row = worked.setdefault((-top, ramp), {})
                asked.setdefault((-top, ramp), set()).add(every)
                if str((designs, held)) not in row:
                    best, settled = lin.by_turns(shape, designs, held, ramp)
                    radius = lin.turns_radius(shape, designs, held) if ramp == 0 else 0.0
                    row[str((designs, held))] = (min(held), best, settled, radius, held)
        for (top, ramp), row in sorted(worked.items()):
            once = one_move(order, bands, -top, ramp) or (0.0, 0.0)
            for least in sorted(asked[top, ramp]):
                these = [r for r in row.values() if r[0] >= least]
                most = {k: max(r[1].peak[k] for r in these) for k in lin.KINDS}
                held = max(these, key=lambda r: r[1].peak["joint"])[4]
                print(f"{bands:5d}  {-top:.4f} {ramp:6d} {least:6d} " + " ".join(f"{most[k]:9.1f}" for k in lin.KINDS)
                      + f" {once[0]:9.1f}, {once[1]:7.1f}" + (f"{max(r[3] for r in these):8.4f}" if ramp == 0 else "       -")
                      + f"  {text(held)}" + ("" if all(r[2] for r in these) else "   some not settled")
                      + ("   PAST at 1.0" if most["state"] > 2880 or most["joint"] > 1024 else ""), flush=True)


def play(order):
    print(f"LR{order}: the worst input of a step played through the integers, at a peak of 1.0 and of 16.0 (Q4.27's own), then")
    print("silence, beside the same tree in 160 fraction bits with no limit but the sample's")
    print("'late' is the last frame after the move at which a band's sample differs from the unlimited tree's by more than")
    print("2 of its last bit, and 'zero' the last at which one of its own is not 0. The largest are in the input's peaks")
    print("bands  for    peak    state    joint   frames a limit held    late    zero    the design's practical tail of 120 dB")
    for bands in {4: (2, 4, 8, 11, 13, 16), 8: (2, 4, 7, 11, 16)}.get(order, (2, 4)):
        shape = lin.Shape(bands, order)
        found, memories = largest(shape, words(crowded(bands, TOP)), 0, met("step", order, bands), False)
        for kind in ("joint", "state"):
            _, frame, (start, g), best = found[kind]
            held = memories[tuple(start)]
            tail = 13.8155 / (min(model.ks_of(order)) / 2.0**26 * g[0] / 2.0**26)
            after = min(6000, int(1.5 * tail))
            xs = lin.signs(best.weights[kind], held.shape[1], frame + 1) + [0] * after
            for full in (1 << 27, model.INT32):
                stage = model.Stage(bands, order, start)
                stage.peaks = model.Peaks()
                ic = [0] * len(stage.ic)
                late = zero = limited = 0
                for n, x in enumerate(xs):
                    if n == held.shape[1]:
                        stage.set_design(g, 0)
                    was = stage.peaks.saturated
                    y = stage.run([x * full])[0]
                    limited += stage.peaks.saturated > was
                    own = model.hp_frame(stage.ops, stage.outs, stage.count, model.hp_words(stage.words), ic,
                                         (x * full) << (model.F - model.SAMPLE))
                    if n >= held.shape[1]:
                        exact = [model.sat32(model.rnd(v, model.F - model.SAMPLE)) for v in own]
                        if any(abs(a - b) > 2 for a, b in zip(y, exact)):
                            late = n - held.shape[1]
                        if any(y):
                            zero = n - held.shape[1]
                unit = full << model.BELOW
                print(f"{bands:5d}  {kind:5s} {full / 2**27:5.1f} {stage.peaks.state / unit:8.1f} {stage.peaks.joint / unit:8.1f} "
                      f"{limited:12d} {late:15d}{'+' if late >= frame + after - 1 else ' '} {zero:6d}{'+' if zero >= frame + after - 1 else ' '}"
                      f" {tail:12.0f}", flush=True)


if __name__ == "__main__":
    MODES = {"step": step, "first": first, "caps": caps, "ramp": ramp, "turn": turn, "play": play}
    if len(sys.argv) < 3 or sys.argv[1] not in MODES or int(sys.argv[2]) not in model.ORDERS:
        sys.exit("usage: python3 peaks.py " + "|".join(MODES) + " 4|8|12|16 [BANDS...]")
    if sys.argv[1] == "turn":
        turn(int(sys.argv[2]), [int(b) for b in sys.argv[3:]] or range(2, 17))
    else:
        MODES[sys.argv[1]](int(sys.argv[2]))
