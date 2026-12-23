# Copyright 2026 Timothy Place
"""The notebooks' bridge to the shipping C++: its C ABI (capi/catenae_c.h), loaded with ctypes.

Nothing here re-implements catenae. Each entry of capi/catenae_manifest.h is bound by the
description the library gives of itself (catenae_c_manifest()), its storage held in numpy
buffers aligned as the entry's layout says, and every call checked: a status that says the C ABI
was misused raises CatenaeError, and a design's refusal comes back by name.

    import catenae_py as catenae
    lib = catenae.load()                 # build/capi/libcatenae_c.so, built here if it is missing
    lowpass = lib.chain("lowpass")       # its shipped configuration, reset
    y = lowpass.process(x, block=64)     # x: frames x channels, in calls of 64 frames
    lowpass.make(0.02)                   # "ok", or the design's reason ("out_of_range")
    swept = lib.chain("lfo_sweep")       # a chain with controls: each a value a frame
    y = swept.process(x, block=64, cutoff=c)
    ringed = lib.chain("modulated")      # a chain whose stage takes a key: frames x its values
    y = ringed.process(x, block=64, key=k)
    voice = lib.play("midi_voice", 1000, 1, 64)  # a chain played from a MIDI queue, by play() alone
    voice.feed(b"\x90\x45\x70", ticks)  # the producer's bytes, stamped at a counter's reading
    y = voice.call_once(x, ticks, handle, frequency=f, cutoff=c)  # handle(words, frame) at each packet;
                                         # what handle raises is raised here, after the call
    entry.send("clear")                  # an event, between calls, of an entry that has one

CATENAE_C_LIBRARY names another build of the shared target. A library of another tree whose
C ABI is made by catenae's definitions under a prefix of its own is loaded by its path and that
prefix, load(path, prefix="outside_c_"), and bound the same way.
"""
from __future__ import annotations

import ctypes
import operator
import os
import pathlib
import platform
import re
import subprocess
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[1]

# The C types the manifest names, as ctypes and numpy types.
TYPES = {
    "float": (ctypes.c_float, np.float32),
    "double": (ctypes.c_double, np.float64),
    "int16_t": (ctypes.c_int16, np.int16),
    "int32_t": (ctypes.c_int32, np.int32),
    "int64_t": (ctypes.c_int64, np.int64),
    "uint8_t": (ctypes.c_uint8, np.uint8),
    "uint32_t": (ctypes.c_uint32, np.uint32),
    "uint64_t": (ctypes.c_uint64, np.uint64),
    "int": (ctypes.c_int, np.intc),
    "unsigned": (ctypes.c_uint, np.uintc),
    "size_t": (ctypes.c_size_t, np.uintp),
}

# catenae_c_status, by name (capi/catenae_c.h).
STATUS = {
    0: "ok",
    1: "invalid_argument",
    2: "out_of_range",
    3: "unsupported",
    4: "wrong_size",
    5: "misaligned",
    6: "not_whole_frames",
    7: "output_too_small",
    8: "null",
    9: "too_long",
    10: "control_length",
    11: "key_length",
    12: "backing_length",
    13: "call_above_latency",
}
DESIGN_REASONS = {"invalid_argument", "out_of_range", "unsupported"}


class CatenaeError(RuntimeError):
    """A call the C ABI refused: storage, sizes or pointers that are not the entry's."""

    def __init__(self, call: str, status: int):
        super().__init__(f"{call}: {STATUS.get(status, status)}")
        self.status = STATUS.get(status, status)


class _Layout(ctypes.Structure):
    _fields_ = [
        (n, ctypes.c_size_t)
        for n in (
            "configuration_size",
            "configuration_align",
            "state_size",
            "state_align",
            "workspace_size",
            "workspace_align",
            "report_size",
            "report_align",
        )
    ]


class _DesignLayout(ctypes.Structure):
    _fields_ = [(n, ctypes.c_size_t) for n in ("table_size", "table_align", "scratch_size", "scratch_align")]


def _aligned(size: int, alignment: int) -> np.ndarray:
    """Zeroed bytes of `size`, starting on a multiple of `alignment`."""
    raw = np.zeros(size + alignment, dtype=np.uint8)
    offset = (-raw.ctypes.data) % alignment
    return raw[offset : offset + size]


def _pointer(buffer: np.ndarray | None) -> ctypes.c_void_p:
    return ctypes.c_void_p(None if buffer is None or buffer.size == 0 else buffer.ctypes.data)


def _parameters(declarations: str) -> list[tuple[str, str]]:
    """'(double cutoff, float q)' as [('double', 'cutoff'), ('float', 'q')]."""
    inner = declarations.strip()[1:-1].strip()
    if not inner:
        return []
    return [tuple(p.strip().rsplit(" ", 1)) for p in inner.split(",")]


def _controls(declarations: str) -> list[tuple[str, str]]:
    """'(const float* cutoff, size_t cutoff_values)' as [('cutoff', 'float')]: each control a
    pointer and its count, in order."""
    declared = _parameters(declarations)
    controls = []
    for (pointer, name), (count, _) in zip(declared[0::2], declared[1::2], strict=True):
        if not (pointer.startswith("const ") and pointer.endswith("*") and count == "size_t"):
            raise CatenaeError(f"the manifest: a control declared as {pointer} {name}, {count}", -1)
        controls.append((name, pointer[len("const ") : -1].strip()))
    return controls


def _backings(declarations: str) -> list[tuple[str, str]]:
    """'(float* line, size_t line_values)' as [('line', 'float')]: each backing a pointer to values
    the caller supplies and their count, in order."""
    declared = _parameters(declarations)
    backings = []
    for (pointer, name), (count, _) in zip(declared[0::2], declared[1::2], strict=True):
        if not (pointer.endswith("*") and not pointer.startswith("const ") and count == "size_t"):
            raise CatenaeError(f"the manifest: a backing declared as {pointer} {name}, {count}", -1)
        backings.append((name, pointer[:-1].strip()))
    return backings


def library_path() -> pathlib.Path:
    """The shared target: CATENAE_C_LIBRARY, or this tree's build/capi, built here if missing."""
    named = os.environ.get("CATENAE_C_LIBRARY")
    if named:
        return pathlib.Path(named)
    suffix = {"Darwin": ".dylib", "Windows": ".dll"}.get(platform.system(), ".so")
    path = ROOT / "build" / "capi" / f"libcatenae_c{suffix}"
    if not path.exists():
        subprocess.run(
            ["cmake", "-S", str(ROOT), "-B", str(ROOT / "build"), "-DCMAKE_BUILD_TYPE=Release"],
            check=True,
            stdout=subprocess.DEVNULL,
        )
        subprocess.run(["cmake", "--build", str(ROOT / "build"), "--target", "catenae_c", "-j"], check=True)
    return path


class Library:
    """The shared target, its entries bound from its own description of them."""

    def __init__(self, path: os.PathLike | str | None = None, prefix: str = "catenae_c_"):
        self.path = pathlib.Path(path) if path else library_path()
        self.prefix = prefix
        self.c = ctypes.CDLL(str(self.path))
        self.function(f"{prefix}manifest", ctypes.c_char_p, [])
        self.function(f"{prefix}build", ctypes.c_char_p, [])
        self.function(f"{prefix}entries", ctypes.c_size_t, [])
        self.function(f"{prefix}functions", ctypes.c_size_t, [])
        self.function(f"{prefix}set_flush_to_zero", ctypes.c_int, [ctypes.c_int])
        self.build = getattr(self.c, f"{prefix}build")().decode()
        self.rows = [line.split(" ", 2) for line in getattr(self.c, f"{prefix}manifest")().decode().splitlines() if line]
        self.chains = {}
        self.controls = {}  # a chain with controls or a key: their names and value types, in order
        self.keys = {}  # a chain whose stage takes a key: the key's value type and values a frame
        self.backings = {}  # a chain that holds a backing, with controls or not: each backing's name and value type
        self.played = {}  # a chain played from a MIDI queue: its queue's capacity
        self.junctions = {}
        self.makers = {}
        self.designs = {}
        self.setters = {}
        self.readers = {}
        self.events = {}  # an entry's events, by name, in order
        for kind, name, rest in self.rows:
            if kind == "chain":
                it, iv, ot, ov = rest.split()
                self.chains[name] = (it, int(iv), ot, int(ov))
            elif kind == "junction":
                vt, vv = rest.split()
                self.junctions[name] = (vt, int(vv))
            elif kind in ("maker", "design"):
                maker, declarations = rest.split(" ", 1)
                (self.makers if kind == "maker" else self.designs).setdefault(name, {})[maker] = _parameters(
                    declarations
                )
            elif kind == "setter":
                parameter, vt = rest.split()
                self.setters.setdefault(name, {})[parameter] = vt
            elif kind == "reader":
                reader, vt, count = rest.split()
                self.readers.setdefault(name, {})[reader] = (vt, int(count))
            elif kind == "controlled":
                it, iv, ot, ov, declarations = rest.split(" ", 4)
                self.chains[name] = (it, int(iv), ot, int(ov))
                self.controls[name] = _controls(declarations)
            elif kind == "keyed":
                it, iv, ot, ov, kt, kv, declarations = rest.split(" ", 6)
                self.chains[name] = (it, int(iv), ot, int(ov))
                self.keys[name] = (kt, int(kv))
                self.controls[name] = _controls(declarations)  # the key first, as `key`
            elif kind == "backed":
                it, iv, ot, ov, declarations = rest.split(" ", 4)
                self.chains[name] = (it, int(iv), ot, int(ov))
                self.backings[name] = _backings(declarations)
            elif kind == "backed_controlled":
                it, iv, ot, ov, declarations = rest.split(" ", 4)
                backings, controls = declarations.split(") (", 1)
                self.chains[name] = (it, int(iv), ot, int(ov))
                self.backings[name] = _backings(backings + ")")
                self.controls[name] = _controls("(" + controls)
            elif kind == "played":
                it, iv, ot, ov, capacity, declarations = rest.split(" ", 5)
                self.chains[name] = (it, int(iv), ot, int(ov))
                self.played[name] = int(capacity)
                self.controls[name] = _controls(declarations)
            elif kind == "event":
                self.events.setdefault(name, []).append(rest)
            else:
                raise CatenaeError(f"{prefix}manifest: a line of kind {kind!r}", -1)
        # The battery's host setting: subnormal results flushed where the build says so.
        getattr(self.c, f"{prefix}set_flush_to_zero")(1 if self.build.endswith("ftz=1") else 0)

    def function(self, name: str, restype, argtypes):
        f = getattr(self.c, name)
        f.restype = restype
        f.argtypes = argtypes
        return f

    def chain(self, name: str) -> "Chain":
        if name in self.played:
            raise TypeError(
                f"{name} is a chain played from a MIDI queue, which takes a frame clock's spec: "
                f"use lib.play({name!r}, ticks_numerator, ticks_denominator, latency_frames)"
            )
        return Chain(self, name)

    def junction(self, name: str) -> "Junction":
        return Junction(self, name)

    def play(self, name: str, ticks_numerator: int, ticks_denominator: int, latency_frames: int) -> "Played":
        if name not in self.played:
            raise TypeError(f"{name} is not a chain played from a MIDI queue: use lib.chain({name!r})")
        return Played(self, name, ticks_numerator, ticks_denominator, latency_frames)

    def __repr__(self) -> str:
        return f"<{self.build}: {len(self.chains)} chains, {len(self.junctions)} junctions, {self.path.name}>"


class _Entry:
    """What a chain and a junction share: their storage, makers, setters, readers and events."""

    def __init__(self, lib: Library, name: str):
        self.lib = lib
        self.name = name
        layout = _Layout()
        lib.function(f"{self.lib.prefix}{name}_layout", None, [ctypes.POINTER(_Layout)])(ctypes.byref(layout))
        self.layout = {f: getattr(layout, f) for f, _ in _Layout._fields_}
        self.configuration = _aligned(layout.configuration_size, layout.configuration_align)
        self.state = _aligned(layout.state_size, layout.state_align)
        self.tables = []  # the tables configurations view, kept alive as long as the entry
        self.lines = {}  # the backings the state views, by name, kept alive until the next reset
        self._check("configuration_copy", self.call("configuration_copy", *self._storage(self.configuration)))
        self.reset()

    def call(self, suffix: str, *args):
        f = getattr(self.lib.c, f"{self.lib.prefix}{self.name}_{suffix}")
        f.restype = ctypes.c_int
        return f(*args)

    @staticmethod
    def _storage(buffer: np.ndarray):
        return (_pointer(buffer), ctypes.c_size_t(buffer.size))

    def _check(self, call: str, status: int) -> None:
        if status != 0:
            raise CatenaeError(f"{self.lib.prefix}{self.name}_{call}", status)

    def _cs(self):
        return (*self._storage(self.configuration), *self._storage(self.state))

    def backing_sizes(self) -> list[int]:
        """Each backing's values for this configuration, in order."""
        declared = self.lib.backings.get(self.name, [])
        sizes = (ctypes.c_size_t * max(len(declared), 1))()
        self._check(
            "backing_sizes",
            self.call("backing_sizes", *self._storage(self.configuration), sizes, ctypes.c_size_t(len(declared))),
        )
        return [sizes[i] for i in range(len(declared))]

    def reset(self, **given: np.ndarray) -> None:
        """init: the configuration resets the state (D49); a chain that holds a backing over the
        caller's array for each backing it names, of the backing's value type, and new storage of
        each backing's size for the rest, which this entry keeps until the next reset."""
        declared = self.lib.backings.get(self.name)
        if declared is None:
            if given:
                raise TypeError(f"{self.name} holds no backing")
            self._check("init", self.call("init", *self._cs()))
            return
        unknown = set(given) - {name for name, _ in declared}
        if unknown:
            raise TypeError(f"{self.name} has no backing {', '.join(sorted(unknown))}")
        lines = {}
        for (name, vt), size in zip(declared, self.backing_sizes(), strict=True):
            line = given.get(name)
            if line is None:
                line = np.zeros(size, dtype=TYPES[vt][1])
            elif line.dtype != TYPES[vt][1] or not line.flags.c_contiguous:
                raise TypeError(f"{self.name}'s {name} takes a contiguous array of {np.dtype(TYPES[vt][1])}")
            lines[name] = line
        extra = [a for name, _ in declared for a in (_pointer(lines[name]), ctypes.c_size_t(lines[name].size))]
        self._check("init", self.call("init", *self._cs(), *extra))
        self.lines = lines

    def make(self, *args, maker: str = "make") -> str:
        """A configuration made from numbers in place of this one: "ok", or the design's reason."""
        declared = self.lib.makers[self.name][maker]
        values = [TYPES[t][0](a) for (t, _), a in zip(declared, args, strict=True)]
        status = self.call(maker, *self._storage(self.configuration), *values)
        if STATUS.get(status) in DESIGN_REASONS:
            return STATUS[status]
        self._check(maker, status)
        return "ok"

    def design(self, maker: str, *args) -> str:
        """A table design made into storage this entry keeps: "ok", or the design's reason."""
        declared = self.lib.designs[self.name][maker]
        layout = _DesignLayout()
        self.lib.function(f"{self.lib.prefix}{self.name}_{maker}_layout", None, [ctypes.POINTER(_DesignLayout)])(
            ctypes.byref(layout)
        )
        table = _aligned(layout.table_size, layout.table_align)
        scratch = _aligned(layout.scratch_size, max(layout.scratch_align, 1))
        values = [TYPES[t][0](a) for (t, _), a in zip(declared, args, strict=True)]
        status = self.call(
            maker, *self._storage(table), *self._storage(scratch), *self._storage(self.configuration), *values
        )
        if STATUS.get(status) in DESIGN_REASONS:
            return STATUS[status]
        self._check(maker, status)
        self.tables.append(table)
        return "ok"

    def set(self, parameter: str, value) -> None:
        """A parameter, between calls."""
        vt = self.lib.setters[self.name][parameter]
        self._check(f"set_{parameter}", self.call(f"set_{parameter}", *self._storage(self.configuration), TYPES[vt][0](value)))

    def send(self, event: str) -> None:
        """An event, between calls: it acts on the state from the next frame its stage runs."""
        events = self.lib.events.get(self.name, [])
        if event not in events:
            raise TypeError(f"{self.name} takes the events {events}, given {event!r}")
        self._check(event, self.call(event, *self._cs()))

    def read(self, reader: str) -> np.ndarray:
        """`count` values of the entry's state, as its reader gives them."""
        vt, count = self.lib.readers[self.name][reader]
        out = np.zeros(count, dtype=TYPES[vt][1])
        self._check(reader, self.call(reader, *self._cs(), _pointer(out), ctypes.c_size_t(count)))
        return out


class Chain(_Entry):
    """A chain entry: process over interleaved frames."""

    def __init__(self, lib: Library, name: str):
        self.in_type, self.in_values, self.out_type, self.out_values = lib.chains[name]
        super().__init__(lib, name)
        self.workspace = _aligned(self.layout["workspace_size"], max(self.layout["workspace_align"], 1))

    def outputs_for(self, frames: int) -> int:
        """Exactly the frames the next call of `frames` frames writes."""
        n = ctypes.c_size_t()
        self._check("outputs_for", self.call("outputs_for", *self._cs(), ctypes.c_size_t(frames), ctypes.byref(n)))
        return n.value

    def call_once(self, frames: np.ndarray, **controls) -> np.ndarray:
        """One call of process: `frames` (frames x in values) in, each control's values for those
        frames by its name, what it writes out."""
        return self._process(frames, [], **controls)

    def _process(self, frames: np.ndarray, before: list, **controls) -> np.ndarray:
        """process with `before` between `written` and the controls."""
        x = np.ascontiguousarray(frames, dtype=TYPES[self.in_type][1]).reshape(-1)
        n = x.size // self.in_values
        out = np.zeros(self.outputs_for(n) * self.out_values, dtype=TYPES[self.out_type][1])
        written = ctypes.c_size_t()
        declared = self.lib.controls.get(self.name, [])
        if sorted(controls) != sorted(name for name, _ in declared):
            raise TypeError(f"{self.name} takes the controls {[name for name, _ in declared]}, given {sorted(controls)}")
        held = [np.ascontiguousarray(controls[name], dtype=TYPES[vt][1]).reshape(-1) for name, vt in declared]
        extra = [a for c in held for a in (_pointer(c), ctypes.c_size_t(c.size))]
        self._check(
            "process",
            self.call(
                "process",
                *self._cs(),
                *self._storage(self.workspace),
                _pointer(x),
                ctypes.c_size_t(x.size),
                _pointer(out),
                ctypes.c_size_t(out.size),
                ctypes.byref(written),
                *before,
                *extra,
            ),
        )
        return out[: written.value].reshape(-1, self.out_values)

    def process(self, frames, block: int | None = None, **controls) -> np.ndarray:
        """The chain over `frames` (frames x in values, or one value a frame), in calls of
        `block` frames (one call when None), its output as frames x out values. A chain with
        controls is given each by its name, one value a frame; a chain whose stage takes a key
        is given it as `key`, frames x its values a frame."""
        x = np.asarray(frames, dtype=TYPES[self.in_type][1]).reshape(-1, self.in_values)
        if block is None:
            return self.call_once(x, **controls)
        parts = [
            self.call_once(x[i : i + block], **{k: np.asarray(v)[i : i + block] for k, v in controls.items()})
            for i in range(0, len(x), block)
        ]
        return np.concatenate(parts) if parts else np.zeros((0, self.out_values), dtype=TYPES[self.out_type][1])


# What a played chain's process calls at each packet due: its user pointer, the packet's four
# words, and the frame of the call it is applied at.
_HANDLER = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32), ctypes.c_size_t)


def _word(what: str, value) -> int:
    """`value` as a 32-bit unsigned word, or the reason it is not one: ctypes would keep its low
    32 bits and say nothing."""
    try:
        word = operator.index(value)
    except TypeError:
        raise TypeError(f"{what} is {value!r}, not an integer") from None
    if not 0 <= word <= 0xFFFFFFFF:
        raise ValueError(f"{what} is {word}, outside a 32-bit unsigned word (0 to 4294967295)")
    return word


class Played(Chain):
    """A chain played from a MIDI queue: a producer feeds bytes or pushes packets, each stamped at a
    counter's reading, and each call of process runs the chain up to each due packet's frame and
    calls the handler there, which may set the configuration's parameters for what follows.

    A counter's reading is its 32 bits, which wrap as the counter does: a reading below 0 or past
    them is refused, not wrapped here."""

    def __init__(self, lib: Library, name: str, ticks_numerator: int, ticks_denominator: int, latency_frames: int):
        self.clock = (
            _word(f"{name}: the clock's ticks_numerator", ticks_numerator),
            _word(f"{name}: the clock's ticks_denominator", ticks_denominator),
            _word(f"{name}: the clock's latency_frames", latency_frames),
        )
        self.capacity = lib.played[name]
        super().__init__(lib, name)

    def reset(self, **given: np.ndarray) -> None:
        """init: the chain reset, the queue emptied and the frame clock made from its spec."""
        if given:
            raise TypeError(f"{self.name} holds no backing")
        self._check("init", self.call("init", *self._cs(), *(ctypes.c_uint32(v) for v in self.clock)))

    def feed(self, data: bytes, ticks: int) -> None:
        """MIDI 1.0's bytes, parsed and translated, each packet stamped at `ticks` and pushed."""
        held = np.frombuffer(bytes(data), dtype=np.uint8)
        reading = ctypes.c_uint32(_word(f"{self.name}: the counter's reading", ticks))
        self._check("feed", self.call("feed", *self._cs(), _pointer(held), ctypes.c_size_t(held.size), reading))

    def push(self, words, ticks: int) -> None:
        """A packet of four words, translated where it is MIDI 1.0's, stamped at `ticks` and pushed."""
        held = (ctypes.c_uint32 * 4)(*(_word(f"{self.name}: a packet's word", w) for w in words))
        reading = ctypes.c_uint32(_word(f"{self.name}: the counter's reading", ticks))
        self._check("push", self.call("push", *self._cs(), held, reading))

    def _count(self, which: str) -> int:
        n = ctypes.c_uint32()
        self._check(which, self.call(which, *self._storage(self.state), ctypes.byref(n)))
        return n.value

    def dropped(self) -> int:
        """The packets the queue had no room for."""
        return self._count("dropped")

    def late(self) -> int:
        """The packets applied after their frame had passed."""
        return self._count("late")

    def call_once(self, frames: np.ndarray, ticks: int, handle=None, **controls) -> np.ndarray:
        """One call of process at the counter's reading `ticks`, which every call names:
        `handle(words, frame)` at each packet due, then the controls as a chain's. An exception
        `handle` raises does not cross the C call: the first is kept, the call's later packets
        are not handed to `handle`, and it is raised here when the call has returned."""
        reading = ctypes.c_uint32(_word(f"{self.name}: the counter's reading", ticks))
        raised = []

        def called(_user, words, frame):
            if handle is not None and not raised:
                try:
                    handle(tuple(words[i] for i in range(4)), frame)
                except BaseException as error:  # kept, and raised below, a KeyboardInterrupt too
                    raised.append(error)

        handler = _HANDLER(called)
        out = self._process(frames, [reading, handler, ctypes.c_void_p(None)], **controls)
        if raised:
            raise raised[0]
        return out

    def process(self, frames, block: int | None = None, **controls) -> np.ndarray:
        """Refused: a played chain is called a buffer at a time, each with its counter's reading."""
        raise TypeError(
            f"{self.name} is played from a MIDI queue, each call at its counter's reading: "
            "use call_once(frames, ticks, handle, ...)"
        )


class Junction(_Entry):
    """A junction entry: pushed on one side, pulled on the other."""

    def __init__(self, lib: Library, name: str):
        self.value_type, self.values = lib.junctions[name]
        super().__init__(lib, name)

    def push(self, frames) -> int:
        """Frames pushed; how many it accepted."""
        x = np.ascontiguousarray(frames, dtype=TYPES[self.value_type][1]).reshape(-1)
        accepted = ctypes.c_size_t()
        self._check("push", self.call("push", *self._cs(), _pointer(x), ctypes.c_size_t(x.size), ctypes.byref(accepted)))
        return accepted.value // self.values

    def pull(self, frames: int) -> np.ndarray:
        """A request of `frames` frames; what it gave."""
        out = np.zeros(frames * self.values, dtype=TYPES[self.value_type][1])
        real = ctypes.c_size_t()
        self._check("pull", self.call("pull", *self._cs(), _pointer(out), ctypes.c_size_t(out.size), ctypes.byref(real)))
        return out.reshape(-1, self.values)


def agrees(label: str, measured: float, page: float, within: float, fmt: str = "{:.2f}") -> None:
    """Prints a measurement beside the number its guide page quotes, and asserts that they agree
    within `within`: a re-execution that no longer measures the page's number fails here."""
    print(f"{label}: {fmt.format(measured)} (the page: {fmt.format(page)})")
    assert abs(measured - page) <= within, f"{label}: {measured!r} is not the page's {page!r} within {within!r}"



def bounded(label: str, measured: float, page: float, fmt: str = "{:.2f}") -> None:
    """Prints a measurement beside the bound its guide page quotes ("at most"), and asserts that the
    measurement is within it."""
    print(f"{label}: {fmt.format(measured)} (the page: at most {fmt.format(page)})")
    assert measured <= page, f"{label}: {measured!r} is past the page's bound {page!r}"

_loaded: Library | None = None


def load(path: os.PathLike | str | None = None, prefix: str = "catenae_c_") -> Library:
    """The shared target, loaded once; another library's by its path and the prefix of its names."""
    global _loaded
    if _loaded is None or path is not None:
        _loaded = Library(path, prefix)
    return _loaded


if __name__ == "__main__":
    lib = load(sys.argv[1] if len(sys.argv) > 1 else None, *sys.argv[2:3])
    print(lib)
    for kind, name, rest in lib.rows:
        print(f"  {kind:9} {name:24} {rest}")
