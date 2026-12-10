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
