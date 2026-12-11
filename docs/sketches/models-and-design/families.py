#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The revised plan's families (section 5.2), checked against the include graph.

    python3 docs/sketches/models-and-design/families.py

Reads every `#include "..."` of the public headers, the detail headers and the sources of `src/`,
resolves each to a file, and prints: the files no family owns or two own; the dependencies between
families; and any cycle between families, which the plan refuses. The umbrella, `catenae.h`,
stands above every family and is not counted. Throwaway evidence, as the plan is: nothing is
built from it and no check reads it.
"""
import collections
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)

# Public headers by stem, detail headers as detail/<name>, sources as src/<name>.
FAMILIES = {
    "contracts": """namespace compiler version check fwd span expected ratio port sample_format
        sample_traits narrow table_view named one_to_one unit stage stage_traits junction_traits
        analyzer_traits generator_traits chain with made
        detail/shift detail/bits detail/residue detail/views
        detail/arrival detail/detect
        src/version.cpp src/handler/trap.cpp""",
    "composition": "parallel steady planar_section emit overlay tap",
    "simple": """map gain delay interleave convert mix dither sanitize wire pack unpack
        offset octaves_to_frequency
        detail/log_domain detail/log_domain_tables detail/control_tables src/wire.cpp""",
    "recursive": """biquad biquad_design ramped_biquad svf svf_design svf_controlled_design
        detail/biquad_kernel detail/iir_fixed detail/recursive_tail detail/svf_kernel
        src/biquad_design.cpp src/svf_design.cpp""",
    "dynamics": """compressor limiter expander dynamics_design agc agc_design
        detail/dynamics_kernel src/dynamics_design.cpp""",
    "fir_transforms": """fir fir_design fft fft_fir fft_fir_design stft window
        detail/fir_kernel detail/fft_fir_kernel
        src/fft.cpp src/fft_backends.h src/fft_cmsis.cpp src/fft_fir.cpp src/fft_fixed.cpp
        src/fft_fixed.h src/fft_mixed.cpp src/fft_mixed.h src/fft_plan.h src/fft_srdif.h src/fft_trig.h src/fft_vdsp.cpp
        src/fir_design.cpp src/window.cpp src/bessel_i0.h""",
    "analyzers": """peak_meter rms_meter ppm_meter ppm_design true_peak_meter loudness_meter
        loudness_design autocorrelation cross_correlation
        detail/meter src/meter.cpp src/loudness_design.cpp src/ppm_design.cpp""",
    "generators": """tone noise pink_noise impulse_train oscillator phasor
        detail/xorshift detail/oscillator_kernel src/pink_noise_design.cpp""",
    "rate": """resample oversample profile nyquist_tables rational_chain iir_halfband iir_thirdband
        iir_cascade iir_phase iir_tables guard_band bridge bridge_chain bridge_tables
        detail/rational_pins detail/bridge_pins detail/iir_allpass""",
    "threads": """handoff mailbox feeding fed_by async async_bank async_servo
        detail/async_resampler src/async_bank_balanced.cpp src/async_bank_design.cpp
        src/async_bank_fast.cpp src/async_bank_program.cpp src/async_bank_transparent.cpp
        src/async_servo.cpp""",
}
UMBRELLA = "include/catenae/catenae.h"


def path_of(name: str) -> str:
    if name.startswith("src/"):
        return name
    return f"include/catenae/{name}.h"


def main() -> int:
    owner, twice = {}, []
    for family, names in FAMILIES.items():
        for name in names.split():
            p = path_of(name)
            if p in owner:
                twice.append(p)
            owner[p] = family
    files = sorted(str(p.relative_to(ROOT)) for p in [
        *ROOT.glob("include/catenae/*.h"), *ROOT.glob("include/catenae/detail/*.h"),
        *ROOT.glob("src/*.cpp"), *ROOT.glob("src/*.h"), *ROOT.glob("src/handler/*.cpp")])
    files = [f for f in files if f != UMBRELLA]
    unowned = [f for f in files if f not in owner]
    missing = [p for p in owner if not (ROOT / p).exists()]
    print(f"files: {len(files)} (the umbrella aside); owned twice: {twice}; unowned: {unowned}; "
          f"named but missing: {missing}")

    edges = collections.defaultdict(list)
    unresolved = []
    for f in files:
        for inc in INCLUDE.findall((ROOT / f).read_text()):
            if inc.startswith("catenae/"):
                target = "include/" + inc
            else:  # a source's local include, as src/ writes them
                target = str((pathlib.Path(f).parent / inc))
            if target == "include/catenae/config.h":
                continue  # generated from tools/config/config.h.in, owned with `compiler`
            if target not in owner:
                unresolved.append(f"{f} -> {inc}")
                continue
            a, b = owner.get(f), owner[target]
            if a and a != b:
                edges[(a, b)].append(f"{f.split('/')[-1]}->{inc.split('/')[-1]}")
    print(f"includes that resolve to no owned file: {unresolved}")

    graph = collections.defaultdict(set)
    for a, b in edges:
        graph[a].add(b)
    print("dependencies between families:")
    for a in FAMILIES:
        print(f"  {a} -> {sorted(graph[a])}")

    # Tarjan's strongly connected components over the families.
    index, low, stack, on, sccs = {}, {}, [], set(), []

    def visit(v):
        index[v] = low[v] = len(index)
        stack.append(v)
        on.add(v)
        for w in graph[v]:
            if w not in index:
                visit(w)
                low[v] = min(low[v], low[w])
            elif w in on:
                low[v] = min(low[v], index[w])
        if low[v] == index[v]:
            comp = []
            while True:
                w = stack.pop()
                on.discard(w)
                comp.append(w)
                if w == v:
                    break
            sccs.append(comp)

    for v in FAMILIES:
        if v not in index:
            visit(v)
    cycles = [c for c in sccs if len(c) > 1]
    for c in cycles:
        print(f"  cycle: {c}")
        for a in c:
            for b in c:
                if (a, b) in edges:
                    print(f"    {a} -> {b}: {edges[(a, b)][:3]}")
    order = [c[0] for c in sccs]  # Tarjan emits sinks first
    print(f"cycles between families: {len(cycles)}; layers, lowest first: {order}")
    return 1 if cycles or twice or unowned or missing else 0


if __name__ == "__main__":
    sys.exit(main())
