#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/exchange4): one line weakened or moved at a time.

    mutants.py PATCHED GENERATED OUT [NAME ...]

PATCHED is include/ with mailbox.patch applied, GENERATED the include directory that holds
catenae/config.h, OUT a directory for the copies and the programs. Each mutant is one replacement in
a copy of triple_buffer.h or exchange4.h; facts4, model4's sections 1 and 2 and threads4 under the
thread sanitizer (10,000 designs a row, the first report the end) are built over it and run, two
mutants at a time. The first line is the library's text unchanged. A mutant marked alive is one that
changes no promise, and says why.
"""
import concurrent.futures
import contextlib
import pathlib
import shutil
import subprocess
import sys
import threading

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[3]
BUFFER, EXCHANGE = "triple_buffer.h", "exchange4.h"

POST = "m_middle.exchange(to_middle(m_poster) | k_fresh, std::memory_order_acq_rel)"
TAKE = "m_middle.exchange(to_middle(taker_of(m_taker)), std::memory_order_acq_rel)"
WORD = "sizeof(T) == sizeof(std::uint64_t) ? std::memory_order_{} : std::memory_order_acq_rel"
ASK = "m_taken != m_said && (stage.settled(states) && ...)"
BEFORE = """retire_if_settled(stage, states...);
                    const bool set = set_newest(stage);"""


ALONE = threading.Lock()  # the two threads want a core each: one threads4 at a time


def order(text, new):
    return text.replace("std::memory_order_acq_rel", new)


HAD = ("a notice is sent only after a design was taken, which has ordered every read of the slot "
       "it is written to; a mailbox alone needs it")

MUTANTS = [
    ("unchanged", BUFFER, POST, POST, ""),
    ("post's exchange relaxed", BUFFER, POST, order(POST, "std::memory_order_relaxed"), None),
    ("post's exchange release", BUFFER, POST, order(POST, "std::memory_order_release"), None),
    ("post's exchange acquire", BUFFER, POST, order(POST, "std::memory_order_acquire"), None),
    ("take's exchange relaxed", BUFFER, TAKE, order(TAKE, "std::memory_order_relaxed"), None),
    ("take's exchange release", BUFFER, TAKE, order(TAKE, "std::memory_order_release"), None),
    ("take's exchange acquire", BUFFER, TAKE, order(TAKE, "std::memory_order_acquire"), None),
    ("the notice's post acquire", BUFFER, POST, order(POST, WORD.format("acquire")), None),
    ("the notice's post release", BUFFER, POST, order(POST, WORD.format("release")), HAD),
    ("the notice's take acquire", BUFFER, TAKE, order(TAKE, WORD.format("acquire")), HAD),
    ("the notice's take release", BUFFER, TAKE, order(TAKE, WORD.format("release")), None),
    ("take's first load relaxed", BUFFER, "m_middle.load(std::memory_order_acquire)",
     "m_middle.load(std::memory_order_relaxed)",
     "the exchange after it orders; the load only decides whether to exchange"),
    ("a value written after its post", BUFFER,
     "::new (static_cast<void*>(m_slots[m_poster].bytes)) T(from);",
     "const std::uint32_t mine = m_poster;", None),
    ("retire without asking", EXCHANGE, ASK, "m_taken != m_said", None),
    ("retire where any state has settled", EXCHANGE, ASK,
     "m_taken != m_said && (stage.settled(states) || ...)", None),
    ("the answer from before the set used after it", EXCHANGE, BEFORE,
     """const bool all = (stage.settled(states) && ...);
                    const bool set = set_newest(stage);
                    if (all && set) { m_notice.post(m_taken); m_said = m_taken; }""", None),
    ("the notice names the design last posted", EXCHANGE, "m_notice.post(m_taken);",
     "m_notice.post(m_posted);", None),
    ("the notice is one ahead", EXCHANGE, "m_notice.post(m_taken);",
     "m_notice.post(m_taken + 1u);", None),
    ("a set not counted", EXCHANGE, "m_taken = arrived.posted_as;", "", None),
    ("the last notice not kept", EXCHANGE, "m_said = m_taken;", "",
     "the same notice again every call: instructions, no promise"),
    ("not asked again after a set", EXCHANGE, "if (set) {", "if (false) {",
     None),
    ("not asked before a take", EXCHANGE, BEFORE, "const bool set = set_newest(stage);", None),
    ("later or the same", EXCHANGE, "return a > b;", "return a >= b;", None),
    ("the notice never read", EXCHANGE, "m_settled_on = settled_on;",
     "static_cast<void>(settled_on);", None),
    ("a post not counted", EXCHANGE, "m_posted = Count::next(m_posted);", "", None),
    ("the first table not known", EXCHANGE, " && slot != m_first", "", None),
    ("the scan one short", EXCHANGE, "slot = 0; slot < N; ++slot",
     "slot = 0; slot + 1u < N; ++slot", None),
    ("a slot's post not recorded", EXCHANGE, "m_posted_as[slot] = posted_as;", "", None),
    ("a slot recorded a post early", EXCHANGE, "m_posted_as[slot] = posted_as;",
     "m_posted_as[slot] = posted_as - 1u;", None),
    ("any slot posted", EXCHANGE, """std::size_t slot, const T& design) noexcept {
                catenae::check_always(slot < N || slot == elsewhere,""",
     """std::size_t slot, const T& design) noexcept {
                catenae::check_always(slot < N + 2u,""", None),
    ("reset keeps the design waiting", EXCHANGE, "m_designs.reset();", "", None),
    ("reset keeps the notice waiting", EXCHANGE, "m_notice.reset();", "", None),
    ("reset keeps the last notice read", EXCHANGE, "m_settled_on = 0u;\n", "\n", None),
    ("reset keeps the design taken", EXCHANGE, "m_taken      = 0u;\n", "\n", None),
    ("reset keeps the notice sent", EXCHANGE, "m_said       = 0u;\n", "\n",
     "the first call after it says 0 again, the states having settled, and that puts it right"),
    ("reset keeps the count alone", EXCHANGE, "m_posted     = 0u;\n", "\n",
     "generations need only grow: the next is later than all"),
    ("a reset's slot not kept", EXCHANGE, "m_first = slot;", "static_cast<void>(slot);", None),
    ("a reset's slots not cleared", EXCHANGE, "m_posted_as.fill(0u);", "", None),
]


def run(patched, generated, out, index, mutant):
    name, file, old, new, _ = mutant
    where = out / f"{index:02d}"
    shutil.rmtree(where, ignore_errors=True)
    shutil.copytree(patched, where / "include")
    for source in [*HERE.glob("*.h"), *HERE.glob("*4.cpp")]:
        shutil.copy(source, where)
    path = where / "include/catenae/detail" / file if file == BUFFER else where / file
    text = path.read_text()
    if text.count(old) != 1:
        sys.exit(f"{name}: its text is in {file} {text.count(old)} times")
    text = text.replace(old, new)
    if new.startswith("const std::uint32_t mine"):  # the line it moved goes after the exchange
        after = "m_poster                = middle_of(was);"
        assert text.count(after) == 1
        text = text.replace(after, old.replace("[m_poster]", "[mine]") + "\n" + after)
    path.write_text(text)
    build = ["g++-13", "-std=c++17", "-fno-exceptions", "-fno-rtti", f"-I{where / 'include'}",
             f"-I{generated}", f"-I{where}"]
    trap = str(ROOT / "src/handler/trap.cpp")
    programs = {
        "facts4": (["-O1", str(where / "facts4.cpp")], [[]]),
        "model4": (["-O2", str(where / "model4.cpp"), trap], [["1", "600000"], ["2", "600000"]]),
        "threads4": (["-O1", "-g", "-fsanitize=thread", str(where / "threads4.cpp"), trap], [[]]),
    }
    caught = []
    for program, (flags, runs) in programs.items():
        binary = where / program
        subprocess.run([*build, *flags, "-o", str(binary)], check=True)
        said = ""
        for arguments in runs:
            try:
                with ALONE if program == "threads4" else contextlib.nullcontext():
                    done = subprocess.run([str(binary), *arguments], capture_output=True, text=True,
                                          timeout=600, env={"TSAN_OPTIONS": "halt_on_error=1"})
            except subprocess.TimeoutExpired:
                said = "no end in 600 s"
                break
            if "data race" in done.stderr:
                said = "a race"
            elif done.returncode != 0:
                fails = [line for line in done.stdout.splitlines() if line.startswith("FAIL")]
                words = [w for w in ("stale in", "lost in", "stuck in", "STALLED", "words wrong")
                         if any(w in line and " 0 " + w not in line for line in fails)]
                said = f"{len(fails)} FAIL" + (f" ({words[0].replace(' in', '')})" if words else "")
                said = said if fails else f"stopped, code {done.returncode}"
            if said:
                break
        caught.append((program, said))
        binary.unlink()
    shutil.rmtree(where)
    return caught


def main():
    patched, generated, out = (pathlib.Path(a).resolve() for a in sys.argv[1:4])
    wanted = [(i, m) for i, m in enumerate(MUTANTS) if not sys.argv[4:] or m[0] in sys.argv[4:]]
    wrong = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        for (_, mutant), caught in zip(wanted, pool.map(
                lambda w: run(patched, generated, out, *w), wanted)):
            alive = not any(said for _, said in caught)
            expected = mutant[4] is not None
            wrong += alive != expected
            verdict = "alive " if alive else "caught"
            how = "; ".join(f"{p}: {said}" for p, said in caught if said) or mutant[4]
            print(f"{verdict}{'' if alive == expected else ' UNEXPECTED'}  {mutant[0]:45s} {how}",
                  flush=True)
    print(f"{wrong} not as expected of {len(wanted)}")
    return wrong


if __name__ == "__main__":
    sys.exit(main())
