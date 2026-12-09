#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's checks of the audit of the models-and-design plan, over the repository alone.

    python3 docs/sketches/models-and-design/audit_checks.py [SECTION ...]

Sections: trace, rule3, bits, graph, documents, depth. With none, all six run. Each prints what
docs/audits/2026-12-07-models-and-design-plan.md quotes from it. Throwaway evidence, as the plan
is: nothing is built from it and no check reads it.
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[3]

# The plan's draft of the families (section 5.2), public headers by stem.
FAMILIES = {
    "contracts": "stage stage_traits junction_traits analyzer_traits generator_traits port ratio span "
                 "expected check compiler namespace fwd sample_format sample_traits narrow table_view "
                 "one_to_one named profile version catenae",
    "composition": "chain parallel steady planar_section oversample emit inject tap",
    "simple": "map gain delay interleave convert mix dither sanitize wire pack unpack",
    "recursive": "biquad biquad_design ramped_biquad svf svf_design",
    "fir_transforms": "fir fir_design fft fft_fir fft_fir_design stft window",
    "dynamics": "compressor limiter expander dynamics_design agc agc_design",
    "analyzers": "peak_meter rms_meter ppm_meter ppm_design true_peak_meter loudness_meter "
                 "loudness_design autocorrelation cross_correlation",
    "generators": "tone noise pink_noise impulse_train",
    "rate": "resample nyquist_tables rational_chain iir_halfband iir_thirdband iir_cascade iir_phase "
            "iir_tables guard_band bridge bridge_chain bridge_tables",
    "threads": "handoff mailbox feeding fed_by async async_bank async_servo",
}
FAMILY_OF = {stem: fam for fam, stems in FAMILIES.items() for stem in stems.split()}
INCLUDE = re.compile(r'^\s*#\s*include\s*"catenae/([^"]+)"', re.M)


def section(name):
    print(f"\n== {name}")


def trace():
    section("trace: a library requirement no test cites")
    with tempfile.TemporaryDirectory() as tmp:
        copy = pathlib.Path(tmp) / "repo"
        shutil.copytree(ROOT, copy, ignore=shutil.ignore_patterns(".git", "build*"))
        (copy / "requirements" / "library.sdoc").write_text(
            "[DOCUMENT]\nTITLE: library\n\n[GRAMMAR]\nIMPORT_FROM_FILE: catenae.sgra\n\n"
            "[REQUIREMENT]\nUID: CAT-LIB-001\nTITLE: No heap\nKIND: Promise\n"
            "WHEN: Always.\nTHEN: Nothing allocates.\n")
        run = subprocess.run([sys.executable, "scripts/check_requirements.py"], cwd=copy,
                             capture_output=True, text=True)
        print(run.stdout.strip().splitlines()[-2:], "exit", run.returncode)


def rule3():
    section("rule3: which way a decision and a requirement name each other")
    for line in (ROOT / "PLAN.md").read_text().splitlines():
        if "not the other way round" in line:
            print(" ", line.strip())
    sdocs = sorted((ROOT / "requirements").glob("*.sdoc"))
    hits = [s.name for s in sdocs if re.search(r"\bD\d+\b", s.read_text())]
    plan_ids = re.findall(r"CAT-[A-Z-]+-\d{3}", (ROOT / "PLAN.md").read_text())
    print(f"  requirement documents naming a decision: {len(hits)}; requirement ids in PLAN.md: {len(plan_ids)}")


def bits():
    section("bits: what D24 and D36 say")
    for line in (ROOT / "PLAN.md").read_text().splitlines():
        if line.startswith(("| D24 ", "| D36 ")):
            print(" ", line[:330], "...")


def owner(path: str) -> str | None:
    if path.startswith("detail/") or "/" in path:
        return None
    return FAMILY_OF.get(path.removesuffix(".h"))


def graph():
    section("graph: the draft families against the include graph")
    pub = sorted((ROOT / "include" / "catenae").glob("*.h"))
    fam_edges, detail_users = {}, {}
    for h in pub:
        src = owner(h.name)
        for inc in INCLUDE.findall(h.read_text()):
            if inc.startswith("detail/"):
                detail_users.setdefault(inc, set()).add(src)
                continue
            dst = owner(inc)
            if src and dst and src != dst:
                fam_edges.setdefault((src, dst), []).append(f"{h.name}->{inc}")
    both = sorted({tuple(sorted(e)) for e in fam_edges if (e[1], e[0]) in fam_edges})
    print(f"  family pairs that include each other: {len(both)}")
    for a, b in both:
        ex = (fam_edges[(a, b)][:2], fam_edges[(b, a)][:2])
        print(f"    {a} <-> {b}: {ex[0]} / {ex[1]}")
    no_umbrella = {e: v for e, v in fam_edges.items()
                   if any(not x.startswith("catenae.h->") for x in v)}
    both2 = sorted({tuple(sorted(e)) for e in no_umbrella if (e[1], e[0]) in no_umbrella})
    print(f"  without the umbrella: {len(both2)}: {both2}")
    shared = sorted((k, sorted(v)) for k, v in detail_users.items() if len(v) > 2)
    print("  detail headers included by public headers of more than two families:")
    for k, v in shared:
        print(f"    {k}: {len(v)} {v}")
    stage = INCLUDE.findall((ROOT / "include" / "catenae" / "stage.h").read_text())
    print(f"  stage.h includes: {[s for s in stage if owner(s) != 'contracts']} outside the contracts draft")
    prof = INCLUDE.findall((ROOT / "include" / "catenae" / "profile.h").read_text())
    print(f"  profile.h includes: {prof}")


def documents():
    section("documents: headers without a requirement link or a document of their own")
    pub = sorted((ROOT / "include" / "catenae").glob("*.h"))
    docs = {p.stem for p in (ROOT / "requirements").glob("*.sdoc")}
    no_ref = [h.name for h in pub if "@reqref{" not in h.read_text()]
    no_doc = [h.stem for h in pub if h.stem not in docs]
    print(f"  no @reqref: {no_ref}")
    print(f"  no document of their own stem: {no_doc}")


def depth():
    section("depth: what the cards say about rounding (criterion b)")
    for stem, pat in (("gain", r"truncated|rounded once"), ("mix", r"truncated|rounded once"),
                      ("rms_meter", r"floor\(log2"), ("window", r"Harris|Kaiser")):
        text = (ROOT / "include" / "catenae" / f"{stem}.h").read_text().splitlines()
        hits = [f"{i + 1}: {t.strip()[:110]}" for i, t in enumerate(text[:60]) if re.search(pat, t)]
        print(f"  {stem}.h: {hits[:2]}")


SECTIONS = {f.__name__: f for f in (trace, rule3, bits, graph, documents, depth)}

if __name__ == "__main__":
    for name in sys.argv[1:] or SECTIONS:
        SECTIONS[name]()
