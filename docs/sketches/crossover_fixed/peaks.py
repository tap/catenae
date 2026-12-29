# Copyright 2026 Timothy Place
#
# How large a node of the crossover gets as its design moves, under any input: throwaway evidence for the
# crossover's fixed point (docs/design/multiband.md section 11), beside rest.cpp's for a design that stands.
#
#   python3 peaks.py MODE ORDER
#     step     a design set in one step, from corners crowded at the highest, at every count of bands
#     caps     the same from corners no higher than each of several, so what a corner's height costs
#     ramp     over 64 and 480 frames, and 4,800 at two bands
#     turn     two designs set by turns, every so many frames
#     play     the inputs that make the largest joints and states, through model.py's integers: what they
#              reach there, what saturates, and when the outputs are the unlimited tree's again
#
# A tree moved while an input runs is linear, so the most a node reaches at a frame is the sum of the magnitudes
# of the weights every input before it has in that node: they are worked in double over the words the kernel
# runs (lin.py). Peaks are of an input of peak 1.0. A move met is no bound over others: `step` climbs from the
# largest of a list of goals. Needs numpy.

import math
import random
import sys

import lin
import model

LIMITS = "a state's limit is 2880 and a joint's 1024 for a signal within 1.0, 180 and 64 for one that fills Q4.27, 16.0"
TOP = model.f32(0.49)
FLOOR = 1.0e-4
COUNTS = {4: range(2, 17), 8: range(2, 17), 12: (2, 3, 4, 6, 8, 10, 13, 16), 16: (2, 3, 4, 6, 8, 10, 13, 16)}


def crowded(bands, top, gap=1.0e-6):
    return [top - gap * (bands - 2 - i) for i in range(bands - 1)]


def spread(bands, low, high):
    return [low * (high / low) ** (i / max(1, bands - 2)) for i in range(bands - 1)]


def words(corners):
    """The corners' words, or None where two of them are one."""
    g = [model.g_word(min(max(f, FLOOR), TOP)) for f in corners]
    return g if all(a < b for a, b in zip(g, g[1:])) else None


def goals(bands):
    out = [("crowded at 1e-4", spread(bands, 1.0e-4, 1.0e-4 * 1.0001 ** (bands - 2)))]
    for low, high in ((1.0e-4, 1.0e-3), (1.0e-4, 0.01), (1.0e-4, 0.1), (1.0e-4, TOP), (1.0e-3, TOP), (0.01, 0.1),
                      (0.01, TOP), (0.05, 0.2), (0.1, TOP), (0.3, TOP)):
        out.append((f"{low:g} to {high:.2g}", spread(bands, low, high)))
    return out


def text(corners):
    return " ".join(f"{f:.6g}" for f in corners)


def climb(shape, held, start, kind, steps, draw, ramp=0):
    """From the corners `start`, which it returns moved, to a larger `kind`."""
    at, size = list(start), 0.4
    best = lin.move(shape, held[1], words(at), ramp, held[0], 48, False)[0].peak[kind]
    for _ in range(steps):
        first = draw.randrange(len(at))
        last = len(at) if draw.random() < 0.3 else first + 1
        by = draw.gauss(0.0, size)
        to = list(at)
        for s in range(first, last):
            x = math.log(to[s] / (0.4901 - to[s])) + by
            to[s] = min(TOP, max(FLOOR, 0.4901 / (1.0 + math.exp(-x))))
        to.sort()
        g = words(to)
        if g is None:
            continue
        now = lin.move(shape, held[1], g, ramp, held[0], 48, False)[0].peak[kind]
        if now > best:
            at, best, size = to, now, min(1.0, size * 1.4)
        else:
            size = max(0.01, size * 0.93)
    return at


def largest(shape, start, ramp, climbs, draw, long=True):
    """The largest of each kind from `start`, over goals() and a climb: {kind: (peak, frame, goal, best)}."""
    held = (lin.memory(shape, start), start)
    found = {k: (0.0, 0, None, None) for k in lin.KINDS}

    def take(corners, whole):
        g = words(corners)
        if g is None:
            return
        best, _ = lin.move(shape, start, g, ramp, held[0], 48, whole)
        for k in lin.KINDS:
            if best.peak[k] > found[k][0]:
                found[k] = (best.peak[k], best.frame[k], corners, best)

    for _, corners in goals(shape.bands):
        take(corners, long)
    for k in ("state", "joint", "sum") if climbs else ():
        take(climb(shape, held, found[k][2], k, climbs, draw, ramp), long)
    return found, held[0]


def starts(bands, top):
    return [("crowded at", crowded(bands, top)), ("a tenth down", spread(bands, 0.9 * top, top))] if bands > 2 else [
        ("at", [top])]


def step(order):
    climbs = 30 if order <= 8 else 0
    print(f"LR{order}: a design set in one step from corners crowded at 0.49, the largest over eleven goals and climbs of "
          f"{climbs} steps, for an input of peak 1.0;\n{LIMITS}")
    print("bands    state (frame)    joint (frame)     band      sum   the input's peak at which a state, a joint saturates")
    lines = []
    for bands in COUNTS[order]:
        shape, draw = lin.Shape(bands, order), random.Random(bands)
        found, _ = largest(shape, words(crowded(bands, TOP)), 0, climbs, draw)
        s, j, b, w = (found[k] for k in lin.KINDS)
        print(f"{bands:5d} {s[0]:8.1f} ({s[1]:5d}) {j[0]:8.1f} ({j[1]:5d}) {b[0]:8.1f} {w[0]:8.1f} "
              f"{2880 / s[0]:12.3f} {1024 / j[0]:7.3f}{'   PAST at 1.0' if s[0] > 2880 or j[0] > 1024 else ''}", flush=True)
        lines += [f"  {bands} bands, {k}: to {text(found[k][2])}" for k in ("state", "joint") if bands in (4, 10, 16)]
    print("the goals of some")
    print("\n".join(lines))


def caps(order):
    print(f"LR{order}: the same step from corners crowded at a height, and from corners over the tenth under it; the larger")
    print(f"{LIMITS}\nthe highest corner, of the rate; and at 48 kHz")
    print("bands  " + "".join(f"{f:.4f} ({48 * f:5.2f} kHz)   " for f in CAPS))
    for bands in (2, 4, 6, 10, 16) if order <= 8 else (2, 4, 10, 16):
        shape = lin.Shape(bands, order)
        cells = []
        for top in CAPS:
            state = joint = 0.0
            for _, corners in starts(bands, model.f32(top)):
                g = words(corners)
                found, _ = largest(shape, g, 0, 0, None, False)
                state, joint = max(state, found["state"][0]), max(joint, found["joint"][0])
            cells.append(f"{state:7.1f}, {joint:7.1f}{'*' if state > 2880 or joint > 1024 else ('+' if state > 180 or joint > 64 else ' ')}  ")
        print(f"{bands:5d}  " + "  ".join(cells), flush=True)
    print("each a state, a joint; + past a limit for an input that fills Q4.27, * for one within 1.0")


CAPS = (0.1, 0.2083, 0.3, 0.375, 0.4167, 0.4535, 0.48, 0.49)


def ramp(order):
    print(f"LR{order}: a ramp from corners crowded at a height, the largest over eleven goals; {LIMITS}")
    print("bands  from      frames     state     joint      band       sum")
    for bands in (2, 4, 10, 16) if order <= 8 else (2, 4, 10):
        shape = lin.Shape(bands, order)
        for top in (0.4167, 0.49):
            for frames in (0, 64, 480) + ((4800,) if bands == 2 else ()):
                found, _ = largest(shape, words(crowded(bands, model.f32(top))), frames, 0, None, frames == 0)
                print(f"{bands:5d}  {top:.4f} {frames:7d} " + " ".join(f"{found[k][0]:9.1f}" for k in lin.KINDS), flush=True)


def turn(order):
    print(f"LR{order}: two designs set by turns with no ramp, crowded at 0.49 and a goal, for 24 turns, the input running")
    print("throughout; the largest over eleven goals")
    print("bands  every     state     joint      band       sum   (once)")
    for bands in (2, 4, 10):
        shape = lin.Shape(bands, order)
        start = words(crowded(bands, TOP))
        held = lin.memory(shape, start)
        once = [0.0, 0.0]
        for every in (0, 1, 2, 4, 16, 64):
            most = dict.fromkeys(lin.KINDS, 0.0)
            for _, corners in goals(bands):
                g = words(corners)
                if g is None:
                    continue
                best = lin.Best()
                lin.run_through(shape, held, [g] * 48 if every == 0 else ([g] * every + [start] * every) * 12, best)
                for k in lin.KINDS:
                    most[k] = max(most[k], best.peak[k])
            if every == 0:
                once = [most["state"], most["joint"]]
                continue
            print(f"{bands:5d} {every:6d} " + " ".join(f"{most[k]:9.1f}" for k in lin.KINDS)
                  + f"   ({once[0]:.1f}, {once[1]:.1f})", flush=True)


def play(order):
    print(f"LR{order}: the worst input of a step played through the integers, at a peak of 1.0 and of 16.0 (Q4.27's own), then")
    print("silence, beside the same tree in 160 fraction bits with no limit but the sample's")
    print("'late' is the last frame after the move at which a band's sample differs from the unlimited tree's by more than")
    print("2 of its last bit, and 'zero' the last at which one of its own is not 0. The largest are in the input's peaks")
    print("bands  for    peak    state    joint   frames a limit held    late    zero    the design's practical tail of 120 dB")
    for bands in ((2, 4, 8, 13, 16) if order == 4 else (2, 4, 8, 16)) if order <= 8 else (2, 4):
        shape, draw = lin.Shape(bands, order), random.Random(bands)
        start = words(crowded(bands, TOP))
        found, held = largest(shape, start, 0, 0, draw, False)
        for kind in ("joint", "state"):
            _, frame, goal, best = found[kind]
            g = words(goal)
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
    MODES = {"step": step, "caps": caps, "ramp": ramp, "turn": turn, "play": play}
    if len(sys.argv) != 3 or sys.argv[1] not in MODES or int(sys.argv[2]) not in model.ORDERS:
        sys.exit("usage: python3 peaks.py " + "|".join(MODES) + " 4|8|12|16")
    MODES[sys.argv[1]](int(sys.argv[2]))
