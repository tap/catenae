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


def svf_spec(response: str, frequency: float, q: float = 0.70710678118654752, resonance: float = 0.0,
             position: float = 0.0, gain_db: float = 0.0, ramp_frames: int = 0) -> _SvfSpec:
    """An svf_spec: its response by name, its members by theirs."""
    return _SvfSpec(SVF_RESPONSES.index(response), frequency, q, resonance, position, gain_db, ramp_frames)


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

    # --- threads (design/threads.md) -------------------------------------------------------------

    def _declare_threads(self) -> None:
        pass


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
