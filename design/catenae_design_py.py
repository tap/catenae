# Copyright 2026 Timothy Place
"""The design notebooks' bridge to the shipping C++: catenae_design (design/bridge/), loaded with
ctypes, and what every design notebook shares.

The guide's notebooks reach the library through its C ABI (notebooks/catenae_py.py); a design
notebook reaches its software units through this bridge, a shared library built only with
-DCATENAE_BUILD_DESIGN=ON, which may call catenae's detail and promises no ABI. Both load their
library through catenae_py.shared_target(). Nothing here re-implements catenae.

    import catenae_design_py as design
    lib = design.load()                          # build-design/design/libcatenae_design.so
    made = lib.svf_make("float", 1, design.svf_spec("lowpass", 0.01, q=0.7071))
    y = lib.svf_run("float", 1, [(0, spec)], x)

    rows = design.sweep("tails", compute)        # a long sweep's results, read from design/data/svf/

CATENAE_DESIGN_LIBRARY names another build of the bridge. scripts/notebooks.py sets
CATENAE_DESIGN_DATA (where a sweep's data file is read and written) and CATENAE_DESIGN_FULL (1 when
the sweeps run, `--full`).
"""
from __future__ import annotations

import ctypes
import json
import os
import pathlib
import sys
from fractions import Fraction

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "notebooks"))
import catenae_py  # noqa: E402  (the C ABI's bridge, for its loader and its assertions)

agrees = catenae_py.agrees
bounded = catenae_py.bounded

FORMATS = {"float": 0, "double": 1, "q15": 2, "q31": 3, "q4_27": 4}
STATUS = {0: "ok", 1: "invalid_argument", 2: "out_of_range", 3: "unsupported", 4: "size_mismatch"}
SVF_RESPONSES = ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak", "bell", "low_shelf", "high_shelf",
                 "morph")


class _SvfSpec(ctypes.Structure):
    _fields_ = [("response", ctypes.c_int), ("frequency", ctypes.c_double), ("q", ctypes.c_double),
                ("resonance", ctypes.c_double), ("position", ctypes.c_double), ("gain_db", ctypes.c_double),
                ("ramp_frames", ctypes.c_uint)]


class _SvfMade(ctypes.Structure):
    _fields_ = [("rows", (ctypes.c_double * 5) * 4), ("derived", (ctypes.c_double * 2) * 4),
                ("nominal_latency", ctypes.c_double), ("latency_deviation", ctypes.c_double),
                ("tail_frames", ctypes.c_double), ("practical_tail_frames", ctypes.c_double),
                ("flush_residue", ctypes.c_double)]


class _SvfControlled(ctypes.Structure):
    _fields_ = [("inner", _SvfMade), ("lowest", ctypes.c_double), ("highest", ctypes.c_double),
                ("rest", ctypes.c_double), ("factor", ctypes.c_double), ("nominal_latency", ctypes.c_double),
                ("latency_deviation", ctypes.c_double), ("tail_frames", ctypes.c_double),
                ("practical_tail_frames", ctypes.c_double), ("flush_residue", ctypes.c_double)]


def svf_spec(response: str, frequency: float, q: float = 0.70710678118654752, resonance: float = 0.0,
             position: float = 0.0, gain_db: float = 0.0, ramp_frames: int = 0) -> _SvfSpec:
    """An svf_spec: its response by name, its members by theirs."""
    return _SvfSpec(SVF_RESPONSES.index(response), frequency, q, resonance, position, gain_db, ramp_frames)


HANDOFF_CONFIGS = {0: "64-frame pushes and pulls at a target of 128", 1: "480-frame pushes beside 64-frame pulls",
                   2: "a ring no larger than its high water", 3: "64-frame pushes and pulls at a target of 64",
                   4: "the Two clocks ring: 48-frame pushes beside 64-frame pulls",
                   5: "480-frame pushes at a target of 480",
                   6: "64-frame pushes and pulls at a target of 64 in 1024 frames"}
HANDOFF_ROW = np.dtype([("event", np.int64), ("returned", np.int64), ("running", np.int64), ("fill", np.int64),
                        ("underruns", np.int64), ("overruns", np.int64), ("resyncs", np.int64), ("first", np.int64),
                        ("last", np.int64), ("contiguous", np.int64)])
CHAINS = {0: "up by 2", 1: "down by 2", 2: "by 3/2", 3: "a segmented stage of 128 frames", 4: "down by 4, two decimators by 2"}
FED_BY_ROW = np.dtype([("kind", "U7"), ("n", np.int64), ("returned", np.int64), ("pull", np.int64),
                       ("pulls", np.int64), ("starved", np.int64), ("held", np.int64), ("flushed", bool)])


class DesignError(RuntimeError):
    """A call the bridge refused for a reason that is not a design's: a misuse."""


class Design:
    """catenae_design, its functions declared: each family's in a section of its own, the svf
    notebook's and then the threads notebook's."""

    def __init__(self, path: os.PathLike | str | None = None):
        self.path = pathlib.Path(path) if path else library_path()
        self._lib = ctypes.CDLL(str(self.path))
        self._declare_svf()
        self._declare_threads()

    # --- svf (design/svf.md) ---------------------------------------------------------------------

    def _declare_svf(self) -> None:
        f = self._lib.catenae_design_svf_make
        f.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(_SvfSpec), ctypes.POINTER(_SvfMade)]
        f.restype = ctypes.c_int
        f = self._lib.catenae_design_svf_run
        f.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(_SvfSpec), ctypes.POINTER(ctypes.c_size_t),
                      ctypes.c_size_t, ctypes.c_int, ctypes.POINTER(ctypes.c_double), ctypes.c_size_t,
                      ctypes.POINTER(ctypes.c_double)]
        f.restype = ctypes.c_int
        double_p, int64_p = ctypes.POINTER(ctypes.c_double), ctypes.POINTER(ctypes.c_int64)
        f = self._lib.catenae_design_svf_trace
        f.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(_SvfSpec), ctypes.POINTER(ctypes.c_size_t),
                      ctypes.c_size_t, ctypes.c_int, double_p, int64_p, double_p, ctypes.c_size_t, double_p,
                      ctypes.c_size_t, double_p, int64_p, double_p]
        f.restype = ctypes.c_int
        f = self._lib.catenae_design_svf_derive
        f.argtypes = [ctypes.c_int, ctypes.c_size_t, double_p, double_p, double_p, double_p, double_p,
                      ctypes.POINTER(ctypes.c_int)]
        f.restype = ctypes.c_int
        u64_p, u32_p, i32_p = (ctypes.POINTER(t) for t in (ctypes.c_uint64, ctypes.c_uint32, ctypes.c_int32))
        self._lib.catenae_design_svf_divisor.argtypes = [ctypes.c_size_t, i32_p, i32_p, u64_p]
        self._lib.catenae_design_svf_divisor.restype = None
        self._lib.catenae_design_svf_reciprocal.argtypes = [ctypes.c_size_t, u64_p, u32_p]
        self._lib.catenae_design_svf_reciprocal.restype = None
        self._lib.catenae_design_svf_newton.argtypes = [ctypes.c_size_t, u32_p, u64_p, u32_p]
        self._lib.catenae_design_svf_newton.restype = None
        size_p = ctypes.POINTER(ctypes.c_size_t)
        self._lib.catenae_design_svf_sizes.argtypes = [ctypes.c_int, ctypes.c_int, size_p, size_p, size_p]
        self._lib.catenae_design_svf_sizes.restype = ctypes.c_int
        int_p = ctypes.POINTER(ctypes.c_int)
        self._lib.catenae_design_svf_layout.argtypes = [ctypes.c_int, int_p, int_p, double_p, double_p]
        self._lib.catenae_design_svf_layout.restype = ctypes.c_int
        self._lib.catenae_design_svf_tan_float.argtypes = [ctypes.c_size_t, double_p, double_p]
        self._lib.catenae_design_svf_tan_float.restype = None
        self._lib.catenae_design_svf_direct_form.argtypes = [double_p, double_p, ctypes.c_size_t, double_p]
        self._lib.catenae_design_svf_direct_form.restype = None
        self._lib.catenae_design_svf_biquad_redesign.argtypes = [ctypes.c_double, ctypes.c_double, ctypes.c_double,
                                                                 ctypes.c_size_t, double_p, ctypes.c_size_t, double_p]
        self._lib.catenae_design_svf_biquad_redesign.restype = ctypes.c_int
        f = self._lib.catenae_design_svf_controlled_make
        f.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(_SvfSpec), ctypes.c_double, ctypes.c_double,
                      ctypes.POINTER(_SvfControlled)]
        f.restype = ctypes.c_int
        f = self._lib.catenae_design_svf_controlled_run
        f.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(_SvfSpec), double_p, double_p,
                      ctypes.POINTER(ctypes.c_size_t), ctypes.c_size_t, double_p, double_p, ctypes.c_size_t,
                      double_p, double_p]
        f.restype = ctypes.c_int
        self._lib.catenae_design_svf_fit.argtypes = [ctypes.c_int, ctypes.c_size_t, double_p, double_p]
        self._lib.catenae_design_svf_fit.restype = ctypes.c_int

    def svf_make(self, fmt: str, sections: int, spec: _SvfSpec) -> dict | str:
        """`svf_design<S, sections>::make(spec)`: its rows, derived pairs and numbers, or the
        status's name where it refuses."""
        made = _SvfMade()
        status = self._lib.catenae_design_svf_make(FORMATS[fmt], sections, ctypes.byref(spec), ctypes.byref(made))
        if status:
            return STATUS[status]
        return {
            "rows": np.array([list(made.rows[s]) for s in range(sections)]),
            "derived": np.array([list(made.derived[s]) for s in range(sections)]),
            "nominal_latency": made.nominal_latency,
            "latency_deviation": made.latency_deviation,
            "tail_frames": int(made.tail_frames),
            "practical_tail_frames": int(made.practical_tail_frames),
            "flush_residue": made.flush_residue,
        }

    def svf_run(self, fmt: str, sections: int, designs: list[tuple[int, _SvfSpec]], x, ftz: bool = False) -> np.ndarray:
        """A mono `svf<S, 1, sections>` over `x`: each design from its frame, set between calls as
        a caller would, the thread flushing subnormals to zero where `ftz` asks. A fixed-point
        format's samples are its raw words."""
        x = np.ascontiguousarray(x, dtype=np.float64)
        y = np.empty_like(x)
        specs = (_SvfSpec * len(designs))(*[s for _, s in designs])
        at = (ctypes.c_size_t * len(designs))(*[a for a, _ in designs])
        status = self._lib.catenae_design_svf_run(
            FORMATS[fmt], sections, specs, at, len(designs), int(ftz),
            x.ctypes.data_as(ctypes.POINTER(ctypes.c_double)), len(x), y.ctypes.data_as(ctypes.POINTER(ctypes.c_double)))
        if status:
            raise DesignError(f"svf_run({fmt}, {sections}): {STATUS.get(status, status)}")
        return y

    def svf_trace(self, fmt: str, sections: int, designs: list[tuple[int, _SvfSpec]], x, ftz: bool = False,
                  start=None, every: int = 1, states: bool = True, words: bool = False) -> dict:
        """svf_run from the states `start` (each section's ic1 and ic2; zero where None), a frame at
        a time, recording what the stage holds after frames 0, `every`, 2 `every` and so on: each
        section's two states (`states`, records x sections x 2; a fixed state's raw int64) and the
        seven words its frame applied (`words`, records x sections x 7: the row, then a1 and a2)."""
        fixed = fmt in ("q15", "q31", "q4_27")
        x = np.ascontiguousarray(x, dtype=np.float64)
        y = np.empty_like(x)
        records = (len(x) + every - 1) // every
        specs = (_SvfSpec * len(designs))(*[s for _, s in designs])
        at = (ctypes.c_size_t * len(designs))(*[a for a, _ in designs])
        double_p, int64_p = ctypes.POINTER(ctypes.c_double), ctypes.POINTER(ctypes.c_int64)
        st = np.zeros((records, sections, 2), dtype=np.int64 if fixed else np.float64) if states else None
        wd = np.zeros((records, sections, 7)) if words else None
        begin = None if start is None else np.ascontiguousarray(start, dtype=np.int64 if fixed else np.float64)
        status = self._lib.catenae_design_svf_trace(
            FORMATS[fmt], sections, specs, at, len(designs), int(ftz),
            begin.ctypes.data_as(double_p) if begin is not None and not fixed else None,
            begin.ctypes.data_as(int64_p) if begin is not None and fixed else None,
            x.ctypes.data_as(double_p), len(x), y.ctypes.data_as(double_p), every,
            st.ctypes.data_as(double_p) if st is not None and not fixed else None,
            st.ctypes.data_as(int64_p) if st is not None and fixed else None,
            wd.ctypes.data_as(double_p) if wd is not None else None)
        if status:
            raise DesignError(f"svf_trace({fmt}, {sections}): {STATUS.get(status, status)}")
        return {"y": y, "states": st, "words": wd}

    def svf_derive(self, fmt: str, g, k) -> dict:
        """The kernel's `svf_derived` of rows' `g` and `k` in a format's words (a fixed format's raw
        Q5.26 words in, Q1.30 out), `svf_half_damping` where the words float, and `svf_damped`."""
        g = np.ascontiguousarray(g, dtype=np.float64)
        k = np.ascontiguousarray(k, dtype=np.float64)
        a1, a2, half = np.empty_like(g), np.empty_like(g), np.empty_like(g)
        damped = np.empty(len(g), dtype=np.intc)
        double_p = ctypes.POINTER(ctypes.c_double)
        status = self._lib.catenae_design_svf_derive(
            FORMATS[fmt], len(g), g.ctypes.data_as(double_p), k.ctypes.data_as(double_p), a1.ctypes.data_as(double_p),
            a2.ctypes.data_as(double_p), half.ctypes.data_as(double_p), damped.ctypes.data_as(ctypes.POINTER(ctypes.c_int)))
        if status:
            raise DesignError(f"svf_derive({fmt}): {STATUS.get(status, status)}")
        return {"a1": a1, "a2": a2, "half": half, "damped": damped.astype(bool)}

    def svf_divisor(self, g, k) -> np.ndarray:
        """The kernel's `svf_divisor` of Q5.26 words: 2^52 + g (g + k), as uint64."""
        g = np.ascontiguousarray(g, dtype=np.int32)
        k = np.ascontiguousarray(k, dtype=np.int32)
        d = np.empty(len(g), dtype=np.uint64)
        self._lib.catenae_design_svf_divisor(len(g), g.ctypes.data_as(ctypes.POINTER(ctypes.c_int32)),
                                             k.ctypes.data_as(ctypes.POINTER(ctypes.c_int32)),
                                             d.ctypes.data_as(ctypes.POINTER(ctypes.c_uint64)))
        return d

    def svf_reciprocal(self, d) -> np.ndarray:
        """The kernel's `svf_reciprocal` of divisors: `a1` in Q1.30, as uint32."""
        d = np.ascontiguousarray(d, dtype=np.uint64)
        a1 = np.empty(len(d), dtype=np.uint32)
        self._lib.catenae_design_svf_reciprocal(len(d), d.ctypes.data_as(ctypes.POINTER(ctypes.c_uint64)),
                                                a1.ctypes.data_as(ctypes.POINTER(ctypes.c_uint32)))
        return a1

    def svf_newton(self, r, d) -> np.ndarray:
        """The kernel's `svf_newton`: one step toward 2^82 / d from each `r`."""
        r = np.ascontiguousarray(r, dtype=np.uint32)
        d = np.ascontiguousarray(d, dtype=np.uint64)
        out = np.empty(len(r), dtype=np.uint32)
        self._lib.catenae_design_svf_newton(len(r), r.ctypes.data_as(ctypes.POINTER(ctypes.c_uint32)),
                                            d.ctypes.data_as(ctypes.POINTER(ctypes.c_uint64)),
                                            out.ctypes.data_as(ctypes.POINTER(ctypes.c_uint32)))
        return out

    def svf_sizes(self, fmt: str, sections: int) -> dict:
        """The sizes in bytes on this host of `svf_design<S, sections>`, a mono `svf<S, 1, sections>`
        and its state."""
        design, stage, state = ctypes.c_size_t(), ctypes.c_size_t(), ctypes.c_size_t()
        status = self._lib.catenae_design_svf_sizes(FORMATS[fmt], sections, ctypes.byref(design), ctypes.byref(stage),
                                                    ctypes.byref(state))
        if status:
            raise DesignError(f"svf_sizes({fmt}, {sections}): {STATUS.get(status, status)}")
        return {"design": design.value, "stage": stage.value, "state": state.value}

    def svf_layout(self, fmt: str) -> dict:
        """A fixed format's states: the bits of their word, the bits below the sample's last, and
        the limits of a state and of a joint in the format's full scales."""
        bits, below = ctypes.c_int(), ctypes.c_int()
        state, joint = ctypes.c_double(), ctypes.c_double()
        status = self._lib.catenae_design_svf_layout(FORMATS[fmt], ctypes.byref(bits), ctypes.byref(below),
                                                     ctypes.byref(state), ctypes.byref(joint))
        if status:
            raise DesignError(f"svf_layout({fmt}): {STATUS.get(status, status)}")
        return {"state_bits": bits.value, "below": below.value, "state_limit": state.value, "joint_limit": joint.value}

    def svf_tan_float(self, f) -> np.ndarray:
        """An alternative set aside, in C++: `tan(pi f)` by one form in float."""
        f = np.ascontiguousarray(f, dtype=np.float64)
        g = np.empty_like(f)
        self._lib.catenae_design_svf_tan_float(len(f), f.ctypes.data_as(ctypes.POINTER(ctypes.c_double)),
                                               g.ctypes.data_as(ctypes.POINTER(ctypes.c_double)))
        return g

    def svf_direct_form(self, b, x) -> np.ndarray:
        """An alternative set aside, in C++: a float transposed direct form II over `b` (b0, b1,
        b2, a1, a2) run over `x`."""
        b = np.ascontiguousarray(b, dtype=np.float64)
        x = np.ascontiguousarray(x, dtype=np.float64)
        y = np.empty_like(x)
        double_p = ctypes.POINTER(ctypes.c_double)
        self._lib.catenae_design_svf_direct_form(b.ctypes.data_as(double_p), x.ctypes.data_as(double_p), len(x),
                                                 y.ctypes.data_as(double_p))
        return y

    def svf_biquad_redesign(self, from_f: float, to_f: float, q: float, change: int, x) -> np.ndarray:
        """The stage a redesign is measured beside, in C++: a float `biquad` low-pass at `from_f`
        and Q `q`, its design set to the low-pass at `to_f` before frame `change`, over `x`."""
        x = np.ascontiguousarray(x, dtype=np.float64)
        y = np.empty_like(x)
        double_p = ctypes.POINTER(ctypes.c_double)
        status = self._lib.catenae_design_svf_biquad_redesign(from_f, to_f, q, change, x.ctypes.data_as(double_p),
                                                              len(x), y.ctypes.data_as(double_p))
        if status:
            raise DesignError(f"svf_biquad_redesign: {STATUS.get(status, status)}")
        return y

    def svf_controlled_make(self, fmt: str, sections: int, spec: _SvfSpec, lowest: float = 0.0,
                            highest: float = 0.0) -> dict | str:
        """`svf_controlled_design<S, sections>::from_spec(spec, range)`, the range's corners in cycles
        per sample (0: the spec's own): the clamp's two control values, the rest's and the factor
        (a fixed format's q31 words and Q2.30 factor, raw), the numbers over the range, and the
        design at rest as `svf_make` gives one; or the status's name where it refuses."""
        made = _SvfControlled()
        status = self._lib.catenae_design_svf_controlled_make(FORMATS[fmt], sections, ctypes.byref(spec), lowest,
                                                              highest, ctypes.byref(made))
        if status:
            return STATUS[status]
        inner = made.inner
        return {
            "lowest": made.lowest, "highest": made.highest, "rest": made.rest, "factor": made.factor,
            "nominal_latency": made.nominal_latency, "latency_deviation": made.latency_deviation,
            "tail_frames": int(made.tail_frames), "practical_tail_frames": int(made.practical_tail_frames),
            "flush_residue": made.flush_residue,
            "rows": np.array([list(inner.rows[s]) for s in range(sections)]),
            "derived": np.array([list(inner.derived[s]) for s in range(sections)]),
        }

    def svf_controlled_run(self, fmt: str, sections: int, designs: list[tuple[int, _SvfSpec, float, float]], x,
                           control) -> tuple[np.ndarray, float]:
        """A mono `svf<S, 1, sections, svf_control::frequency>` over `x`, a frame at a time, `control`
        its control's values (fractions of Nyquist, or q31 words in fixed point): each design (its
        frame, spec, lowest and highest corner) from its frame. The output, and the largest
        magnitude its states reached, in full scales of the sample where the format is fixed."""
        x = np.ascontiguousarray(x, dtype=np.float64)
        c = np.ascontiguousarray(control, dtype=np.float64)
        if len(c) < len(x):
            raise DesignError("a control value for every frame")
        y = np.empty_like(x)
        n = len(designs)
        specs = (_SvfSpec * n)(*[d[1] for d in designs])
        at = (ctypes.c_size_t * n)(*[d[0] for d in designs])
        low = (ctypes.c_double * n)(*[d[2] for d in designs])
        high = (ctypes.c_double * n)(*[d[3] for d in designs])
        largest = ctypes.c_double()
        double_p = ctypes.POINTER(ctypes.c_double)
        status = self._lib.catenae_design_svf_controlled_run(
            FORMATS[fmt], sections, specs, low, high, at, n, x.ctypes.data_as(double_p), c.ctypes.data_as(double_p),
            len(x), y.ctypes.data_as(double_p), ctypes.byref(largest))
        self._check(status, "svf_controlled_run")
        return y, largest.value

    def svf_fit(self, fmt: str, control) -> np.ndarray:
        """The fit's `g` of each control: in `float` or `double` of the value in that type; in fixed
        point of a q31 word, the Q5.26 word it gives."""
        c = np.ascontiguousarray(control, dtype=np.float64)
        g = np.empty_like(c)
        double_p = ctypes.POINTER(ctypes.c_double)
        self._check(self._lib.catenae_design_svf_fit(FORMATS[fmt], len(c), c.ctypes.data_as(double_p),
                                                     g.ctypes.data_as(double_p)), "svf_fit")
        return g

    # --- threads (design/threads.md) -------------------------------------------------------------

    def _declare_threads(self) -> None:
        u64, i32, u32, size = ctypes.c_uint64, ctypes.c_int32, ctypes.c_uint32, ctypes.c_size_t
        P = ctypes.POINTER
        for name, args, res in (
                ("handoff_shape", [ctypes.c_int, P(u64)], ctypes.c_int),
                ("handoff_serves", [ctypes.c_int, size, size], ctypes.c_int),
                ("handoff_run", [ctypes.c_int, u32, P(i32), size, P(u32)], ctypes.c_int),
                ("mailbox_run", [P(i32), size, P(i32)], ctypes.c_int),
                ("mailbox_constructor", [P(ctypes.c_int), P(ctypes.c_int)], ctypes.c_int),
                ("mailbox_reference", [ctypes.c_float, ctypes.c_float], ctypes.c_float),
                ("chain_numbers", [ctypes.c_int, P(u64)], ctypes.c_int),
                ("chain_outputs_from_rest", [ctypes.c_int, u64], u64),
                ("chain_reachable_pull", [ctypes.c_int, u64], u64),
                ("chain_bound_pull", [ctypes.c_int, u64], u64),
                ("chain_alone", [ctypes.c_int, P(ctypes.c_float), size, P(ctypes.c_float), size], u64),
                ("feeding_run", [ctypes.c_int, P(ctypes.c_float), P(size), size, P(u64), size, P(ctypes.c_float),
                                 P(u64)], ctypes.c_int),
                ("fed_by_run", [ctypes.c_int, P(ctypes.c_float), size, P(i32), size, P(u64), P(ctypes.c_float), size],
                 ctypes.c_int)):
            f = getattr(self._lib, f"catenae_design_{name}")
            f.argtypes, f.restype = args, res

    def _check(self, status: int, what: str) -> None:
        if status:
            raise DesignError(f"{what}: {STATUS.get(status, status)}")

    def handoff_shape(self, config: int) -> dict:
        """A ring's numbers by its number (HANDOFF_CONFIGS): its capacity, target, largest push and
        high water, and the latency it reports."""
        out = (ctypes.c_uint64 * 6)()
        self._check(self._lib.catenae_design_handoff_shape(config, out), f"handoff_shape({config})")
        return dict(zip(("capacity", "target", "push", "high_water", "nominal", "range"), map(int, out)))

    def handoff_serves(self, config: int, largest_pull: int, quantum: int) -> bool:
        """`serves(largest_pull, quantum)` of the ring `config` names."""
        served = self._lib.catenae_design_handoff_serves(config, largest_pull, quantum)
        if served < 0:
            raise DesignError(f"handoff_serves({config}): no such ring")
        return bool(served)

    def handoff_run(self, config: int, events, start: int = 0) -> np.ndarray:
        """One schedule on a ring from rest, on one thread, its two indices both `start`: an event
        n > 0 pushes n frames numbered on from the last frame offered, n < 0 pulls -n, 0 restarts. A
        structured row an event: what the call returned, the report after it, and the first and last
        real frames it moved (-1 where none), and for a pull whether the frames it delivered are
        consecutive frames of the producer's and then silence, every slot of the caller's written."""
        ev = np.ascontiguousarray(events, dtype=np.int32)
        out = np.zeros((len(ev), 9), dtype=np.uint32)
        self._check(self._lib.catenae_design_handoff_run(
            config, start, ev.ctypes.data_as(ctypes.POINTER(ctypes.c_int32)), len(ev),
            out.ctypes.data_as(ctypes.POINTER(ctypes.c_uint32))), f"handoff_run({config})")
        rows = np.zeros(len(ev), dtype=HANDOFF_ROW)
        for i, name in enumerate(HANDOFF_ROW.names[1:]):
            column = out[:, i].astype(np.int64)
            rows[name] = np.where(column == 0xFFFFFFFF, -1, column) if name in ("first", "last") else column
        rows["event"] = ev
        return rows

    def mailbox_run(self, events) -> np.ndarray:
        """One schedule on a mailbox of a number, on one thread: v > 0 posts v, 0 takes, v < 0
        resets. A row an event: the value a take read and the slot it read it from, -1 where none."""
        ev = np.ascontiguousarray(events, dtype=np.int32)
        out = np.zeros((len(ev), 2), dtype=np.int32)
        self._check(self._lib.catenae_design_mailbox_run(
            ev.ctypes.data_as(ctypes.POINTER(ctypes.c_int32)), len(ev),
            out.ctypes.data_as(ctypes.POINTER(ctypes.c_int32))), "mailbox_run")
        return out

    def mailbox_constructor(self) -> dict:
        """What a mailbox's constructor writes: made default-initialised over storage of all zeros
        and of all ones, its size, the bytes the constructor wrote and how many of those are not zero."""
        written, nonzero = ctypes.c_int(), ctypes.c_int()
        size = self._lib.catenae_design_mailbox_constructor(ctypes.byref(written), ctypes.byref(nonzero))
        return {"size": int(size), "written": written.value, "nonzero": nonzero.value}

    def mailbox_reference(self, before: float, after: float) -> float:
        """A mailbox of a pointer: posted while the storage holds `before`, the storage then written
        `after`, and taken: the value the take read through the pointer."""
        return float(self._lib.catenae_design_mailbox_reference(before, after))

    def chain_numbers(self, chain: int) -> dict:
        """A chain's numbers by its number (CHAINS): its ratio, input group, shortfall and lead,
        chunk, largest bursts, fed_by's holdover and largest pull at requests of up to 256."""
        out = (ctypes.c_uint64 * 13)()
        self._check(self._lib.catenae_design_chain_numbers(chain, out), f"chain_numbers({chain})")
        v = list(map(int, out))
        return {"up": v[0], "down": v[1], "input_group": v[2], "max_shortfall": Fraction(v[3], v[4]),
                "max_lead": Fraction(v[5], v[6]), "chunk": v[7], "burst": v[8], "chunk_burst": v[9],
                "holdover_frames": v[10], "largest_pull": v[11], "largest_request": v[12]}

    def chain_outputs_from_rest(self, chain: int, frames: int) -> int:
        """`outputs_from_rest(frames)`: the frames the chain writes from rest for `frames` in."""
        return int(self._lib.catenae_design_chain_outputs_from_rest(chain, frames))

    def chain_reachable_pull(self, chain: int, request: int) -> int:
        """`detail::reachable_pull<Chain>(request)`: fed_by's largest pull at that request."""
        return int(self._lib.catenae_design_chain_reachable_pull(chain, request))

    def chain_bound_pull(self, chain: int, request: int) -> int:
        """`detail::most_frames_in(...)`: the bound on a pull from any state, from the chain's
        ratio, shortfall and lead alone."""
        return int(self._lib.catenae_design_chain_bound_pull(chain, request))

    def chain_alone(self, chain: int, x) -> np.ndarray:
        """The chain alone over `x`, in one call from rest."""
        x = np.ascontiguousarray(x, dtype=np.float32)
        room = 4 * len(x) + 64
        y = np.zeros(room, dtype=np.float32)
        made = self._lib.catenae_design_chain_alone(chain, x.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), len(x),
                                                    y.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), room)
        return y[:made]

    def feeding_run(self, chain: int, x, calls) -> dict:
        """`feeding` over `x` in calls of the given sizes, into a junction that logs each push: the
        frames each call kept, each push's size and what was pushed, in order."""
        x = np.ascontiguousarray(x, dtype=np.float32)
        calls = np.ascontiguousarray(calls, dtype=np.uintp)
        if int(calls.sum()) != len(x):
            raise DesignError("feeding_run: the calls are not the input")
        room = 4 * len(x) + 64
        pushes = np.zeros(room, dtype=np.uint64)
        pushed = np.zeros(room, dtype=np.float32)
        counts = np.zeros(len(calls) + 2, dtype=np.uint64)
        self._check(self._lib.catenae_design_feeding_run(
            chain, x.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), calls.ctypes.data_as(ctypes.POINTER(ctypes.c_size_t)),
            len(calls), pushes.ctypes.data_as(ctypes.POINTER(ctypes.c_uint64)), room,
            pushed.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), counts.ctypes.data_as(ctypes.POINTER(ctypes.c_uint64))),
            f"feeding_run({chain})")
        n_pushes, n_frames = int(counts[-2]), int(counts[-1])
        return {"kept": counts[:-2].astype(int), "pushes": pushes[:n_pushes].astype(int), "pushed": pushed[:n_frames]}

    def fed_by_run(self, chain: int, x, events) -> tuple[np.ndarray, np.ndarray]:
        """`fed_by` behind a ring that logs its pulls, the producer pushing `x` in order: events
        ("push", n), ("request", n) or ("flush", n). A structured row an event and what the
        requests and flushes delivered, in order."""
        x = np.ascontiguousarray(x, dtype=np.float32)
        kinds = {"push": 0, "request": 1, "flush": 2}
        ev = np.ascontiguousarray([[kinds[k], n] for k, n in events], dtype=np.int32)
        out = np.zeros((len(ev), 4), dtype=np.uint64)
        room = sum(n for k, n in events if k != "push")
        delivered = np.zeros(room, dtype=np.float32)
        self._check(self._lib.catenae_design_fed_by_run(
            chain, x.ctypes.data_as(ctypes.POINTER(ctypes.c_float)), len(x),
            ev.ctypes.data_as(ctypes.POINTER(ctypes.c_int32)), len(ev),
            out.ctypes.data_as(ctypes.POINTER(ctypes.c_uint64)), delivered.ctypes.data_as(ctypes.POINTER(ctypes.c_float)),
            room), f"fed_by_run({chain})")
        rows = np.zeros(len(ev), dtype=FED_BY_ROW)
        rows["kind"] = [k for k, _ in events]
        rows["n"] = ev[:, 1]
        rows["returned"] = out[:, 0]
        rows["pull"] = out[:, 1]
        rows["pulls"] = out[:, 2] >> np.uint64(32)
        rows["starved"] = out[:, 2] & np.uint64(0xFFFFFFFF)
        rows["held"] = out[:, 3] >> np.uint64(1)
        rows["flushed"] = (out[:, 3] & np.uint64(1)).astype(bool)
        return rows, delivered[:int(out[:, 0][ev[:, 0] != 0].sum())]


def library_path() -> pathlib.Path:
    """The bridge: CATENAE_DESIGN_LIBRARY, or this tree's build-design/design, built here if missing."""
    return catenae_py.shared_target("catenae_design", "CATENAE_DESIGN_LIBRARY", "build-design", "design",
                                    ("-DCATENAE_BUILD_DESIGN=ON", "-DCATENAE_BUILD_TESTS=OFF",
                                     "-DCATENAE_BUILD_EXAMPLES=OFF", "-DCATENAE_BUILD_CAPI=OFF"))


_loaded: Design | None = None


def load(path: os.PathLike | str | None = None) -> Design:
    """The bridge, loaded once."""
    global _loaded
    if _loaded is None or path is not None:
        _loaded = Design(path)
    return _loaded


# --- The data path ---------------------------------------------------------------------------------


def dispatch() -> dict:
    """numpy's version and the CPU features its loops dispatch to on this host: what a data file
    records beside its results, since a float32 result can move with them."""
    from numpy._core import _multiarray_umath as umath

    return {
        "numpy": np.__version__,
        "baseline": list(umath.__cpu_baseline__),
        "dispatched": [k for k in umath.__cpu_dispatch__ if umath.__cpu_features__.get(k)],
    }


def full() -> bool:
    """Whether this run is `--full`: its sweeps run and write their data files."""
    return os.environ.get("CATENAE_DESIGN_FULL") == "1"


def data_directory() -> pathlib.Path:
    """Where this notebook's data files are, as scripts/notebooks.py says: design/data/<notebook>/,
    or a scratch directory on `check --full`. A notebook run another way sets CATENAE_DESIGN_DATA
    itself."""
    named = os.environ.get("CATENAE_DESIGN_DATA")
    if named:
        return pathlib.Path(named)
    raise RuntimeError("CATENAE_DESIGN_DATA is not set: run the notebook with scripts/notebooks.py")


def sweep(name: str, compute):
    """A long sweep's results: `compute()` run and written to design/data/<notebook>/<name>.json
    on a full run, the file read otherwise. The results are what json writes (lists, numbers, strings);
    the file also records numpy's dispatch on the host that wrote it."""
    path = data_directory() / f"{name}.json"
    if full():
        results = compute()
        path.parent.mkdir(parents=True, exist_ok=True)
        text = json.dumps({"results": results, "written_with": dispatch()}, indent=1, sort_keys=True)
        path.write_text(text + "\n")
        return json.loads(text)["results"]
    if not path.exists():
        raise FileNotFoundError(f"{path} is not written: scripts/notebooks.py execute --full design/<notebook>")
    return json.loads(path.read_text())["results"]
