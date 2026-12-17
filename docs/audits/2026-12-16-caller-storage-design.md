<!-- Copyright 2026 Timothy Place -->

# Audit of the design of storage the caller supplies

2026-12-16. The design of storage the caller supplies and of a delay set at run time,
`docs/design/caller_storage.md`, was drafted today over a throwaway sketch, from the maintainer's
answers of the same day (its M1 to M16). By the method of the earlier design audits it is audited
before the maintainer decides it. This is that audit, of the document and its sketch
`docs/sketches/caller_storage/` at `2e2835f`. Five independent reviewers each read it through one
lens: the contract in C++; the numerics; the sketch tried against the design's words; conformance
with the library, the plan, the answers and the sources; and the evidence and the counts. Each was
told that the sketch, its patch and its checks were the author's and proved little by agreeing with
the author, and each was required to verify a claim before reporting it. The lead, who wrote the
design, then re-ran what stands behind every major finding, and behind the minor ones that bear on
a settled answer. The lead's programs are under `docs/sketches/caller_storage/audit/`:
`lead_stage.cpp` and `wrap_m33.sh`. A line quoted below as *lead:* is that program's output, and
its section is named. The reviewers' programs were under the session's scratch directory and do
not survive it.

| Written | The command |
|---|---|
| *lead (`smaller`)*, (`waiting`), (`split`), (`clamp`), (`keys`) | `lead_stage smaller`, built as the file's opening comment says, over the sketch's host build |
| *lead (`wrap`)* | `docs/sketches/caller_storage/audit/wrap_m33.sh build-cs-m33`, over the sketch's M33 build: the same file for the M33, run under `qemu-arm -cpu cortex-m33`, semihosted |
| *lead (`objdump`)* | `llvm-objdump -d` from the Hexagon toolchain the sketch's README names, over the sketch's `catenae_icount_callmax_trial_delay` and `..._reset_2s` images |
| *lead (`thesis`)* | `pdftotext -layout` over `ch3_pt1_fir.pdf` to `ch3_pt4_transients.pdf` of Välimäki's thesis (below), then `grep -ci hermite` and `grep -n -i cross-fad` |

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of the
design, its sketch or its patch. The document is not revised in this change: the choices in the
last section are the maintainer's, and it is revised by them.

## Result

63 findings. The design's mechanism held where it was tried hardest.

**The reads and the crossfade.** A model in exact rationals over the whole input history agrees with
the stage at rest, in two reads and in three. It agrees to 4.4e-16 in `double` and 3.1e-7 in
`float`, over random scenarios: lines of 0 to 13 frames that wrap every few frames, fades of 0 to 60
frames, larger and smaller longests, calls of zero length, third reads (M10) and waiting fourth
designs (M15). The crossfade is continuous where a third read starts, and the fade's last frame is
the new read exactly.

**The contract through the chain.** Through the patched chain, the delay gives the same bits bare as:
- by its type or by its name;
- inside `steady` and on an arm of `parallel`;
- nested, with a `constexpr` chain reset over a static `memory_of` and a C array;
- with a control and a key beside it;
- and in a flush.

**Messages and warnings.** The eight refusals of the chain's reset each print one message on GCC 13
and Clang 18 at C++17, 20 and 23. The patch raises no warning under the repository's sets.

**What did not move.** The bench, the probes and the trial compile as before. Every count on all five
keys reproduced from a clean build: mean, worst, checksum and `.text`. Every number `host_check`,
`measure`, `chain_check`, `length_check` and `harness_check` print reproduced too.

What does not stand is in five places.

**The tails.**
- The design says a design's longest is fixed while a state lives. Its sketch refuses only a longer
  one, so a smaller longest leaves the tail short.
- The practical tail is computed from the design, and misses an older fade that is still running or
  a design that waits (M15).
- A chain's flush can end with the line still at full scale.

**What M15 does in a call.** The waiting design is taken at the top of the next call, not where the
third fade ends. So the output depends on how the caller splits its calls and on the chain's chunk.

**Where a check can live.** The audit check of a design that outgrows its backing is worded as the
stage's. But a stage outside the library cannot raise a check, and a configuration cannot see its
states. That check, and the boundary check on 32-bit targets, are not what the design says: on the
M33, a `backing_size()` that wraps passes the boundary.

**The words and the sources.**
- Section 7 leaves out D10 and D37's sentence, which the design contradicts.
- The delay's time at signal rate (M4) is moved onto the echo without the maintainer's answer.
- The Hermite read is Keys' cubic convolution, not Laakso et al.'s.
- The crossfade has a published treatment the draft did not find.

**One cause.** The trial delay's 17.7 times on Hexagon is given a cause the disassembly does not
show.

| Severity | Count | Meaning |
|---|---:|---|
| major | 10 | a claim that does not hold, a promise the design cannot keep, a contract it contradicts, or a settled answer it departs from |
| minor | 35 | a real point with a small fix or a narrow reach |
| note | 18 | recorded so the record is whole |

**Effect on the settled answers.**
- No answer of M1 to M16 is contradicted by a finding of the mechanism.
- M2's "latency and tail stay true" does not hold as the sketch builds it (findings 2, 3 and 14).
  It holds if a state's longest is held fixed, which is Q1.
- M4 is departed from without an answer (7).
- M6's citation is in question (8).
- M15 is not built as worded (4).

Nine choices are the maintainer's (the last section).

## Major

### The stage

**1. On a 32-bit target `backing_size()` wraps, the boundary check passes, and the line overruns.**
- **What the design says.** Section 3.3: "at least `backing_size()` values, or the handler with
  `check::backing_length`". Section 4.1 lists `from_spec`'s refusals.
- **What the sketch does.** Its `from_spec` refuses only `longest_frames > 0xFFFFFFFF - reach`.
  `backing_size()` is `(longest + reach) * Ch` in `std::size_t`, which is 32 bits on every Cortex-M
  key, and the line's index wraps the same way.
- **Found by** two reviewers. One ran it on the M33 under `qemu-arm` ("after 9 frames: guard values
  changed 12"), the other on the M4F under `qemu-system-arm`.
- *Lead (`wrap`):* "sizeof(size_t) 4"; "2 channels: the least longest that wraps 2147483645 frames,
  12.43 hours at 48 kHz"; "8 channels: ... 536870909 frames, 3.11 hours at 48 kHz"; "longest 2^31,
  stereo, Hermite: from_spec accepted, backing_size() 6"; "the chain's check, size >=
  backing_size(), over 6 values: passes"; "the state's line 2147483651 frames, over a backing of
  3"; "after 4 frames, values past the backing written: 2".
- **Correction.** No real delay is that long, but a time computed wrongly can be: a negative
  number converted to `std::uint32_t`. The boundary check is there to stop exactly that. The
  designer cannot know `Ch`, so the stage refuses a design whose `(longest + reach) * Ch` passes
  `SIZE_MAX`, at its construction and at `set_design`. The card and 4.1 list the refusal, and the
  battery pins it on a 32-bit leg. This is a correction, not a choice.

**2. A design with a smaller longest leaves `tail_frames()` short. A flush ends with the line at full
scale, and CAT-STAGE-019 fails.**
- **What the design says.** 4.5 says the tail "covers every read the state can hold, since a
  design's longest is fixed while the state lives (section 3.5)". The draft's D5 says the same.
- **What the sketch does.** 3.5, and the sketch with it, refuse only a longest that grows. A smaller
  one is accepted, its tail is computed from it, and a fade from the old, longer time keeps reading
  past it.
- **Found by** three reviewers. Through the patched chain: "after a smaller longest: flush(exact)
  wrote 11 frames, its last 0.99725; the next call on silence writes 0.997".
- *Lead (`smaller`):* bound at longest 1000 and time 900, ones for 2000 frames, then longest 10,
  time 5 and fade 4096: "tail_frames() 13, practical_tail_frames() 4104, flush_residue() 0"; "the
  tail's last frame 0.99683; after it, 887 frames not zero, the largest 0.99658".
- **Correction.** A configuration's tail cannot read the state. So either the longest is truly fixed
  while a state lives, or the tails are a Limit. That is Q1.

**3. The practical tail understates the output while an older fade runs or a design waits (M15).**
- **What the design says.** 4.5: "its practical tail is the design's time plus its fade". The
  sketch also adds the read's reach.
- **What the sketch does.** Under M15, a fourth design waits while a third read's fade at an older,
  longer time still runs, and the practical tail is the waiting design's. The same happens with a
  design set mid-fade whose time is the one fading in: it is never taken, so the older fade's
  length rules.
- **Why it matters.** A chain's flush feeds the practical tail by default, so it truncates real
  output.
- **Found by** two reviewers: "a fourth design (time 10, fade 0) waits ... Its practical tail is 13
  frames, and after them the output is still 0.5000"; "flush(practical) wrote 70 frames, its last
  1".
- *Lead (`waiting`):* bound at 4000 with time 3000, then time 1000 fade 6000, time 500 fade 6000,
  then time 10 fade 0: "phase 2 (2: three reads); practical_tail_frames() 13, tail_frames() 4003";
  "the tail's last frame 1.00000; after it, 2987 frames not zero, the largest 1.00000".
- **A further point.** At time = longest the practical tail passes the exact one (4867 against
  4803 at a fade of 64).
- **Correction.** Q3.

**4. M15's waiting design is taken at the top of the next call, not where the third fade ends. The
output depends on the caller's split and on a chain's chunk.**
- **What the design says.** 4.4 and M15: "a fourth design waits until the third read's fade ends".
- **What the sketch does.** Its `take_design` runs only at the top of `run`. When the third fade ends
  inside a call, `run` falls to rest on the third read for the rest of the call.
- **Found by** the words reviewer, through the patched chain, the same calls and designs run through
  `chain(name<slap>(H1))` and through `with_chunk<16>(...)`: "63 of 328 frames differ, the first
  at frame 88". That breaks CAT-CHAIN-010, that a chunked chain writes what the default chunk
  writes.
- *Lead (`split`):* designs set at frames 256 (fade 1000), 512 (a third, fade 100) and 528 (a fourth,
  fade 50, which waits), the third fade ending at frame 612: "calls of 16: the fourth taken at
  frame 624; calls of 256, 256, 16, 1024, 496: at frame 1552"; "977 of 2048 frames differ between
  the two splits, the first at frame 624".
- **Why the checks missed it.** `host_check`'s model takes designs only at its calls, so it shares the
  sketch's behaviour, and `harness_check` drives one design.
- **Correction.** The stage takes the waiting design on the frame the third fade ends, as 4.4 words
  it. The battery adds a fade that spans calls, and M15's wait, under any split and any chunk.
  This is a correction, not a choice.

### The contract in C++

**5. `check::backing_outgrown` cannot be written as worded by a stage outside the library, and it
contradicts "nothing is checked per call".**
- **What the design says.** 3.5: "a stage records in its state the length it was bound with, and a
  design whose `backing_size()` passes it is refused at the audit level". 3.3: "nothing is checked
  per call".
- **Why it cannot be built that way.** A configuration cannot see its states (D34), so the check can
  only run where a state meets its design, which is in `run`, on every call. The sketch's
  `take_design` is exactly that. The only way to raise an audit check is `detail::check_audit`
  (`include/catenae/check.h`, inside `namespace detail`), and `scripts/check_detail.py` keeps
  `detail` out of the examples and the guide. So the guide's own stage, or any author M3 invites,
  cannot meet M2's check.
- **What the patch does.** It names code 73 and checks nothing: a design that outgrows its backing
  passes `apply_design` and `set_design` without a word ("backing_size now 202, bound with 8:
  nothing refused at boundary").
- **Found by** two reviewers.
- **Correction.** Q2.

### The words

**6. Section 7 rewords neither D10 nor the sentence of D37 that the design contradicts.**
- **D10.** 3.1 reads the absence of `backing_value` as "D10's exception, stated as one". D10's row
  states exactly two exceptions, controls (D61) and the key (D65). D61 and D65 each listed D10
  among the rows they reworded.
- **D37.** It says "A design that fixes a size (a tap count) is a type, and a template argument of
  its stage". A run-time `longest_frames` fixes the backing's size, and D37's sentence is why the
  trial's `MaxFrames` is a template argument. Section 7's "storage the caller supplies serves a
  state as well as a table design" leaves that sentence standing.
- **Found by** the conformance reviewer. The lead read both rows of `PLAN.md` section 1.
- **Correction.** Section 7 gains D10 (three exceptions, the third a stage with no `backing_value`)
  and D37's sentence ("unless what it sizes is a backing the caller supplies"). With them come the
  other rows of finding 26.

**7. The design moves M4's later part onto the echo without the maintainer's answer.**
- **What M4 says.** "Its time at signal rate is a later part, needing a unit D61 does not have."
- **What the design does.** 2.1 says it "belongs with the echo's glide rather than with this stage".
  Section 7 rewords section 13 to have it "now waiting on the echo (M9)". Section 10 has no part
  for it, and section 8 says none is open.
- **Assessment.** The reasoning may be right: with M7's crossfade a moving time is not a moving read
  point. But M9 says nothing about it, so it changes a settled answer.
- **Found by** the conformance reviewer.
- **Correction.** Q4.

### The sources

**8. The Hermite read's weights are Keys' cubic convolution at a = -1/2, and Laakso et al. probably
do not give them.**
- **What the design says.** 2.2 and M6 cite Laakso, Välimäki, Karjalainen and Laine 1996 for "the
  4-point, 3rd-order Hermite interpolator".
- **What could not be read.** The paper (IEEE SPM 13(1), 30 to 60) is closed. Neither reviewer who
  tried could read it.
- **What was read.** Välimäki's 1995 thesis is the survey's groundwork, and its chapter 3 treats
  linear interpolation as first-order Lagrange. Its 4-point interpolators are third-order Lagrange,
  piecewise parabolic and splines.
- **Where the weights come from.** They are Keys' kernel, R. G. Keys, "Cubic convolution
  interpolation for digital image processing", IEEE Trans. ASSP 29(6), 1981, at a = -1/2. That is
  the Catmull–Rom spline: a Hermite cubic whose tangents are central differences.
- *Lead (`keys`):* "the sketch's Hermite weights against Keys' kernel at a = -1/2, 1000 fractions in
  double: largest difference 2.23e-15". *Lead (`thesis`):* "hermite: 0" in each of chapter 3's four
  parts.
- **Why it matters.** Under D12 the stage's formula must stand on the literature, and today it
  stands on TapTools' code.
- **Correction.**
  - Cite Keys 1981, with Catmull and Rom 1974 for the spline.
  - Keep Laakso et al. for linear, as first-order Lagrange, and for the framing of fractional delay.
  - Mark M6's citation as checked against Keys and not against the paper.

**9. The crossfade has a published treatment, which the draft says it has not found.**
- **What the design says.** 2.2: "The draft cites no published treatment of crossfading a delay's
  taps yet ... the audit is asked to look."
- **Välimäki 1995, §3.5.4.** The thesis is *Discrete-Time Modeling of Acoustic Tubes Using
  Fractional Delay Filters*, Helsinki University of Technology, chapter 3, part 4, at
  `users.spa.aalto.fi/vpv/publications/vesan_vaitos/`. Its §3.5.4, "Transient Elimination
  Methods for Time-Varying Recursive Filters", describes the crossfade. *Lead (`thesis`):*
  - "typically two copies, H1 (z) and H2 (z), of the time-varying filter are used. The input signal
    is connected to both of these filters";
  - "the outputs of the filters are cross-faded (e.g., using linear interpolation)";
  - "it may be necessary to cross-fade between three or four filters", citing Jot et al. 1995 for
    auralization.

  Its three or four are filters interpolated over angle, not a third read begun mid-fade as M10's
  is. It is the published method all the same: two filters fed one input, their outputs faded
  linearly.
- **US 5,781,461.** Jaffe and J. O. Smith III, Stanford, filed 1996, granted 1998. Its title is
  "Digital signal processing system and method for generating musical legato using multitap delay
  line with crossfader". Its abstract names "a crossfader that crossfades between the outputs of
  the two readers". Google's page lists it as "Expired - Fee Related", which is a label and not a
  legal finding.
- **Found by** the conformance reviewer. The lead read the thesis's passage itself.
- **Correction.**
  - Cite §3.5.4 for the crossfade and its linear law.
  - Record the patent as prior art, its status to be confirmed rather than taken from the label.
  - Say that M10's third read is the design's own extension of the method.

### The evidence

**10. The trial's 17.7 times on Hexagon is given a cause the image does not show.**
- **What the design says.** 4.7 and the README's finding 3 put the cost on "a `floor`, ... two
  integer remainders each, which Hexagon has no instruction for, and ... the Horner form".
- **What the evidence reviewer measured.** Variants of the trial's header, counted with the sketch's
  own workload, in packets a stereo frame:
  - 452.2 as committed;
  - 450.1 with the remainders replaced by compares;
  - 350.6 with `floor` inlined;
  - 212.1 with the mix branch removed alone.
- **Why the mix branch costs 240 packets.** Clang hoists `cosf` and `sinf` of the mix's angle out of
  the channel loop and calls them every frame, though at a mix of 100 the source returns before
  reaching them. The sysroot's musl `floorf`, `cosf`, `sinf` and `memset` are compiled without
  optimization.
- *Lead (`objdump`):* in the trial's image, `call 0x22d30 <cosf>` at 0x21b88 and `call 0x24b60
  <sinf>` at 0x21b94, on the path every frame takes, after the ramps and ahead of the two calls of
  `floorf`; `__qdsp_umodsi3` is called twice.
- **On the M4F the cause is partly right.** Instructions a frame saved: `floor` 41.6, the remainders
  33.2, the DC blocker and flush 78.7, the ramps 18.4, the mix branch 20. The ramps and the mix
  branch are not named in the design.
- **Correction.**
  - State the cause per key, and drop "which Hexagon has no instruction for".
  - Say that the Hexagon figure includes the speculated `cosf` and `sinf` and the sysroot's
    unoptimized libm, or quote the trial with them removed.

## Minor

**11. The other holders 3.6 names do not refuse as worded.**
- **What the design says.** `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a
  generator refuse a backing "as they refuse a control or a key".
- **What the patch does.** It writes refusals only for `planar_section` and `oversample`.
- **Each holder:**
  - `feeding` runs a chain with a backing correctly ("pushed 16, pulled 16").
  - `fed_by` runs it too, but its own `reset()` fails with the chain's message.
  - `compressor<float, 1, detect::input<H1>>` is accepted with `has_backing` false, and its reset
    fails with the stage traits' advice, which itself fails ("this chain takes no backing").
  - `emit` and `overlay` refuse only in the generator traits' words.
- Two reviewers. Q5.

**12. `backing()` over a value that no span views prints raw errors.**
- An lvalue `float` or a `float*` gives "no matching function for call to 'data'" twice.
- Clang never reaches the patch's own `static_assert`, whose wording, "a container that is neither
  const nor a temporary", does not fit a value that is not a container.
- The constness test belongs inside the facts `control()` already reads.

**13. Nothing gives a member's `backing_size()` through a holder, and the harness refuses every
holder.**
- **What is missing.** `backing_at` holds a type and a value type alone. `c.stage<P>()` does not
  reach into `steady`. The C ABI's `_backing_size` of the index-th entry needs a size query.
- **What the harness does.** The patched driver asserts "the harness drives a stage with a backing
  of its own; a holder's is its chain's", so a chain, `steady` or `parallel` that holds a delay
  cannot run the generic checks.
- **Its wording.** 6.1 promises the checks "a form that takes a backing for each state". It names
  `chunking_is_bit_exact`, which does not exist: the harness has `splitting_is_bit_exact`. And 3.4
  says the harness copies states, which it does not: each check makes new drivers.
- Two reviewers. Q6.

**14. Under the boundary level's clamp, `latency()` is false.**
- 3.5 clamps the time in the state, and `latency()` reads the design.
- *Lead (`clamp`):* bound at longest 1000, then a design of longest and time 2000: "latency() 2000.0
  frames; the impulse leaves 1000 frames late; tail_frames() 2003".
- It follows an audit-level refusal, so the card states it as a Limit of the boundary level. Q1
  narrows it.

**15. "Nominal, with no deviation" is not true of an interpolated read.**
- The library's deviation is how far the group delay departs from the nominal (`stage_latency`, the
  glossary's `latency` row: "nominal with a stated deviation").
- At fraction 0.37 the group delay departs from the fraction by 0.1135 frames up to half of Nyquist,
  and by 1.3078 up to 0.9 of it. Linear and Hermite have the same phase at every frequency sampled.
- Two reviewers. Q9.

**16. "Hermite at a fraction of 0 is the truncated read bit for bit" (4.3) holds only for finite
input other than -0.**
- -0 in gives `0x80000000` from the truncated read and `0` from Hermite or linear, since `-0 * x`
  and the sum start from `S(0)`.
- An infinity makes NaN in three more frames than the truncated read under Hermite, through `0 *
  inf`.
- `host_check`'s noise has neither value.
- Three reviewers. Q7.

**17. The NaN limit of 4.6 says "twice that while a crossfade", but three reads spread a NaN three
times.**
- One NaN spoils 3, 6 and 12 frames for truncated, linear and Hermite.
- Cause: the held blend multiplies the second read even at a held gain of 0.

**18. The fade's gain is `k * (1 / L)`, not 4.4's `k / L`, and the two gains sum to 1 only to
rounding.**
- In `float` the two forms differ on 1,445 of 4,799 frames at L = 4800, 584 of 999 at L = 1000, and
  none at a power of two.
- `(1 - g) + g` is not 1 on 1,596 frames.
- Above 2^24, `float(k)` makes the gain a staircase: at L = 2^32 - 1 it reaches 1 at k = 4294967168,
  127 frames early, and never passes 1.
- The form is stated, since pins will fix its bits. Q8.

**19. 4.5's practical tail omits the read's reach.** The sketch's is time + reach + fade: 547 =
480 + 3 + 64 (`chain_check`'s flush line).

**20. 4.1 writes `delay_line_design<S>`, and lists fewer of `from_spec`'s refusals than the sketch
makes.**
- The sketch's type is `delay_line_design<S, Read>`, as it must be, since the weights number 1, 2
  or 4 by `Read`.
- The sketch also refuses a fraction other than 0 for a truncated read, and a longest past
  2^32 - 1 - reach.

**21. The stage has neither the `with_` setters nor `from_spec()` (CAT-STAGE-015, 017).** CLAUDE.md:
"a new such stage gets one". Neither the design nor the sketch has them.

**22. 4.1's "the spec is in frames, as every spec in the library is" is false.**
- `ppm_spec` has `integration_ms` and `return_ms`, and `async_servo_spec` has seconds and a rate.
- The glossary's `spec` row says "in the caller's units".
- The reason that stands is the glossary's rule that a time is counted in frames, with D58's spec in
  the stage's type.

**23. Section 12 says the overlap check is "named in the prototype".** The patch names codes 12 and
73 alone.

**24. The trait the design names is not in the patch, and the trait in the patch is not in the
design.**
- 3.4 and section 10 name `views_backing<State>`. The patch has `owns_backing` and `has_backing`.
- As worded, `views_backing` cannot be composed for a chain: a chain's state is a nested type, so a
  partial specialization on it is non-deducible. GCC says "template parameters not deducible", and
  Clang says it "will never be used".
- M1 asks only for a trait that says so. The trait can be keyed on the stage, as `has_backing`
  already is.

**25. The public trusted resets bind nothing and still mark the state ready.**
- `c.reset_backings(m.state)` with no backing compiles and sets `ready`.
- The process after it ends in a segmentation fault at the boundary level, and at the audit level too
  (SIGSEGV in `write_frame`, with no `state_not_reset`).
- Cause: `reset_member` skips an own-backed stage that no view names.
- So 3.4's "the audit level's `ready` word catches a call before reset" no longer holds.
- Fix: reachable only by holders, or its list asserted there too.

**26. Section 7 leaves out other places that state what the backing changes.** Beyond finding 6:
- PLAN.md 3.2, the `state` row ("everything one instance remembers") and the `reset` row ("exactly
  one of the two");
- 3.4's boundary list;
- section 4's reset;
- 7.5's storage, `init`'s arguments and "six kinds of row";
- 9.7's cost paragraph;
- D50's `memory_of` ("a single instance");
- the glossary's `state`, `reset` and `holder` rows;
- `docs/contracts/stage.md`, `chain.md` and `c_abi.md`;
- CLAUDE.md's paragraph on CG ("T5").

**27. The assumptions of use are incomplete.**
- 3.4 names one: a copied state is not a second instance.
- Missing: the backing's lifetime and exclusive use, as AOU-013 states for a plan's.
- Missing: a backing that aliases `process`'s `in` or `out`, which the audit level does not check
  (its overlap check is at reset, against other backings and the state).

**28. 3.6 and 6.3's "a dry and wet pair through `parallel`" misdescribes D43.**
- `parallel` runs its arms on two groups of one port's channels.
- A pair needs the channels duplicated ahead of it and summed after. The example says how.

**29. 4.6 does not carry M9's wording.** M9 asks the card to say that an echo that repeats cannot be
built from the stage, a chain having no cycles. 4.6 says "It has no feedback".

**30. The float card does not state Hermite's overshoot.**
- The sum of the weights' magnitudes reaches 5/4 at a fraction of 1/2, and -1, 1, 1, -1 reads 1.25.
- A `float` delay ahead of a `convert` to q15 clips. Section 5 states it for fixed point alone.

**31. 3.7's C ABI.**
- Status 12 follows the C ABI's 11, `CATENAE_C_KEY_LENGTH` (D65). One reviewer's "11 unassigned" is
  wrong.
- The parenthesis "(D45: ... its size a function the ABI exports)" presents a rewording as D45's
  own words, where D45 has sizes as constants.
- A null or misaligned backing is not addressed.
- The existing row with a run-time size has `_<maker>_layout`, a precedent 3.7 does not follow.

**32. A chain with a backing still answers a detection of `reset(state&)`.**
- 3.2: such a chain "has no `reset(state&)`".
- The patch's variadic reset is unconstrained and fails a `static_assert` when called bare. So
  detection by SFINAE sees a reset that exists, and a generic holder that dispatches by detection is
  caught late.
- The patch also adds `reset(memory&, ...)`, which the design does not mention.

**33. `planar_section`'s refusal gives a wrong reason.**
- It says "its channels share one state's stages". The header says the opposite: `Ch` states of the
  mono chain.
- The reason is that one `backing<Stage>` cannot bind `Ch` states.

**34. 3.2's "16 cases, 16 messages" is weaker than it reads.**
- `refusals.sh` keeps only `static assertion failed` lines.
- On GCC, cases 12 to 14 and 16 also fail on an error of the test file's own ("explicit
  specialization ... outside its namespace").
- On Clang those print three errors each. That cascade is the library's existing one, not new.
- Case 15 prints two on every compiler.
- The 16 messages are 14 distinct: cases 3 and 4 share one, and so do 12 and 14.

**35. The reset's cost on Hexagon is already a `memset`.**
- 4.7 says the stage "would write its zeros with `std::memset`, which the sketch does not", and the
  README's finding 5 that Hexagon's compiler does not widen the loop.
- Both compilers make the loop one `memset` (768,024 bytes on Hexagon).
- So 3.13 packets a value is the sysroot's unoptimized `memset`, and the remedy changes nothing.
- *Lead (`objdump`):* `call 0x27e20 <memset>` in the `reset_2s` image.

**36. The Horner workload behind the draft's D1 is not "kind 4 in the Horner form".**
- Kind 12 is a structure of its own: its line a compile-time length, called with literals, each tap
  wrapped by a branch.
- The stage's own read in the Horner form has kind 12's checksum and costs:

| Key | The stage in the Horner form | Kind 12 as quoted |
|---|---:|---:|
| M4F | 96.6 | 104.3 |
| M4 | 1455.6 | 1460.6 |
| M33 | 96.6 | 104.3 |
| M55 | 98.4 | 99.2 |
| Hexagon (packets) | 42.7 | 27.2 |

- The draft's D1 holds, and on Hexagon strongly: 25.6 is 1.67 times cheaper, not 1.06.

**37. A truncated read's cost over the fixed `delay` has another cause than the one given.**
- With the stage's line made a constant length, the Arm keys do not move (M4F 30.5 against 29.5).
- The likelier cause is two indices, each with its own wrap, where the fixed `delay` reads and writes
  one slot.
- "At a little more" is 2.4 times on Hexagon and 1.9 on the M55.

**38. "A third read costs about 1.4 times two" holds for Hermite on the Arm keys only.**
- Hermite is 1.41 on the M4F, 1.47 on the M4 and 1.93 on Hexagon.
- Linear is 1.69 on the M4F and 1.48 on Hexagon.
- Section 11 puts Hermite's M4F figure alone to the maintainer.

**39. The tone's 7.94e-05 (4.6) is a phase, not a property; the fade's -2.99 dB is an estimate.**
- **The tone.** At the fade's middle frames the output is (2/4096)·|sin| of that frame's phase, which
  ranges up to 4.883e-04 over phase. The law is that two antiphase reads leave |1 - 2g| of the tone.
- **The fade.** The expected value over those 256 frames is -3.005 dB. -2.99 is a noise estimate
  within its error, so quote -3.01.

**40. The README's account of `harness_check`'s negative control overstates.** With a reset that
does not zero the line, all three tests fail, but only `reset_ignores_storage` among the checks
does; the other three pass.

**41. The README's finding 1, "0 values differing over 100 frames".** It is a time of 100 frames,
compared over 5,800 frames.

**42. A design set mid-fade at the time already fading in, with a different fade, is never taken.**
- The sketch's `same()` compares times and fractions alone.
- So a new fade length is lost, and the older one rules (finding 3).
- The design should say which it means.

**43. A name on a holder does not name the backings inside it.**
- `backing<A>` over `name<A>(steady<H2>)` is refused with "names no stage".
- Two named holders of `H2` are told "give each a name".
- The controls behave the same way, so this is consistent, but the advice misleads.

**44. A holder written outside the library needs `detail::reset_member` and
`detail::concat_backings`.** M3 invites any stage to take a backing, so a holder of one is the
same reader's.

**45. D47 is not addressed.**
- D47 puts fixed point in a stage's first version where the stage is a copy (`delay`).
- A truncated `delay_line` at rest is such a copy, and M5 defers it.
- Section 7 could say why D47 does not apply: the crossfade multiplies.

## Notes

46. The weights' form is the more accurate as well as the cheaper. Over 10^6 random cases in
`float` its largest error is 4.264e-07 (rms 4.20e-08), against Horner's 8.630e-07 (rms 5.30e-08).
The draft's D1 can say so.

47. Neither the reads nor the crossfade pass a constant exactly. Hermite at rest gives it back in
2269 of 3999 fractions. A crossfade of two truncated reads of a constant differs from it in 63,759
of 399,900 frames. `a + g(b - a)` is exact for equal reads (Q8).

48. 9.537e-07, the largest difference between the weights' and Horner's outputs, is the largest of
10^6 draws, not a bound.

49. The README's ratios (1.6, 3.9, 4.5, 17.7, 1.4) are derived from printed numbers, not printed as
its "each number the design quotes is printed" says.

50. 4.2's "the same line `MaxFrames` would have bought": the trial's line is `MaxFrames + 4` frames
a channel.

51. In C++20 a `std::span` temporary is refused as "neither const nor a temporary"; the patch
admits `catenae::span` alone.

52. The audit level's overlap check cannot see a backing passed later as a call's `in` or `out`
(finding 27).

53. Existing code does not move under the patch. The bench, the probes and the trial give the same
syntax-only results before and after it. A member pointer to `reset(state&)` still compiles for a
chain with no backing. The C ABI's `chain_init` calls `c->reset(*st)`, unchanged.

54. A chain with a backing needs `init` code of its own in the C ABI: for such a row the generic
`chain_init` meets the chain's `static_assert`. 3.7 should say how a buffer handed in from Python
lives.

55. *Backing* has no earlier sense in the headers, contract pages or requirements. But `with.h`
says "the `with_<member>()` it backs", and "back end" runs through the FFT, so the glossary row
should tell the senses apart.

56. 3.2's example `echo_chain` blurs M9's line between this delay and the echo.

57. The README's finding 4 title is unqualified, while its figure is the M4F's (finding 38).

58. The README's finding 3 leaves out the trial's three ramp ticks and its conversion from ms to
frames every frame.

59. The Laakso citation could not be read by any reviewer (finding 8).

60. Under M15 a fade of 2^32 - 1 frames holds a waiting design for about a day at 48 kHz.

61. Clang adds "no type named 'body'" under `oversample`'s new assertion (case 11), a cascade.

62. Section 2.2's request that the audit look for the crossfade's sources is answered by finding 9.

63. T5 is closed by the mechanism: binding at reset is the trial's `prepare(sr, max_ms)`.

## What held

- **The mechanism against an exact model.** The model is in rationals over the whole history,
  written again from 3.5, 4.3 and 4.4. The stage agrees with it to 4.4e-16, 5.3e-16 and 3.9e-16 in
  `double` at rest, in two reads and in three (Hermite), and to 3.1e-7 in `float`. The scenarios
  were random:
  - lines of 0 to 13 frames;
  - times at the longest, with fractions at 0, 1/2 and the value just below 1;
  - fades of 0 to 60;
  - a larger longest (clamped) and a smaller one;
  - calls of zero length;
  - third reads, and waiting fourth designs.
- **The reads.** The reach and least times are right, and the clamp keeps every read inside the
  line. The response tables are exact from the weights, and equal on the stage to 0.001 dB. Linear's
  -3.010 dB at half Nyquist for a fraction of 1/2 is cos(π/4).
- **The contract.**
  - The chain's eight refusals and "takes no backing" each print one error on GCC 13 and Clang 18,
    at C++17, 20 and 23, with `-fno-exceptions -fno-rtti`, once the test file's own error is fixed.
  - The patch raises no diagnostic under `tools/warnings/gcc.txt` and `clang.txt`.
  - Every entry of the chain works with a backing:
    - a `constexpr` chain reset over `memory_of` and a C array;
    - a fixed extent;
    - `with_chunk<16>` around an inner chain;
    - a named stage with `stage<>`, `apply_design<>` and `latency_before<>`;
    - a control, and a key and a control, at `process` and `flush`;
    - `parallel` of two named delays inside `steady` inside a chain, from a const chain.
  - The harness's control and key checks pass on such a stage.
  - The design keeps D49's form: states are plain aggregates, and the traits refuse `reset(state&)`
    or `rests_at_zero` beside a backing.
- **Through the chain.** A backing reaches the delay through a flattened `chain(inner)` and through
  `with_chunk<16>(inner)`. With `oversample`'s refusal removed, a chain over `oversample<2, H2>`
  resets and runs, as the README's finding 7 says.
- **The counts.** Every row of the 15 workloads reproduced on all five keys from a clean build: mean,
  worst, checksum and `.text`. Each workload was checked to measure what its row says: every fade
  workload ends in its phase with k at 12,800; the rest workloads stay at rest; and the markers
  bracket only `run` or the reset. Truncated and the fixed `delay` share their checksum on every
  key. `table.py` prints every figure of 4.7.
- **D3.** A `float` design made from volatile values links no `__aeabi_d*` on the M4F, and only
  `__aeabi_f*` and `__aeabi_ui2f` on the M4 with no FPU.
- **The battery and the checks.**
  - `length_check` gives code 12 for `short`, `empty` and `second`, and passes `right`.
  - `harness_check` passes 3 of 3 and its negative control fails 3 of 3.
  - `chain_check` writes 547 frames in its flush.
  - 3.2's own example compiles and resets with a C array under `CATENAE_CONSTINIT` (`backing_size
    192006, the array 192006`).
- **The record.**
  - The answers M6 to M8 and M10 to M16 are each in the design.
  - M10 and M15 are in the sketch's phases, and M12 in the patch.
  - Codes 12 and 73 are free in `check.h`.
  - Naming follows D24.
  - The design is clean of D64's retired words.
  - The spec in `S` follows D58's precedent.

## Not checked

- MSVC and AppleClang, for the patch.
- The library's battery of 2,166 tests over the patch, which no reviewer built again; the lead ran it
  twice before the audit.
- Laakso et al. 1996, which no one could read.
- The patent's legal status beyond Google's label.
- The lead did not re-run:
  - the numerics reviewer's exact model and its response tables (findings 15 to 18);
  - the evidence reviewer's variant counts (10, 35 to 38), past the disassembly;
  - the contract reviewer's holder cases (11 to 13, 24, 25, 32 to 34);
  - the notes.

## What is the maintainer's

Each choice comes with the lead's recommendation. None is acted on in this change. The draft put no
question of its own, so they are numbered from Q1.

| | Choice | Recommended |
|---|---|---|
| Q1 | **A longest that differs from the one a state was bound with** (2, 14, the draft's D5). | A state's longest is fixed while it lives. A design whose `longest_frames` is not the one its state was bound with is the caller's broken precondition: refused at the audit level by Q2's check, which reads "differs" where 3.5 reads "passes". At the boundary level the tail, the practical tail and the latency hold only while it is the same, a Limit on the card. A longer or shorter line is a reset with a backing of its size. The other way accepts a smaller longest and states the tails as a Limit wherever it differs, since a configuration's tails cannot read its states. |
| Q2 | **Where the audit check of a design against its backing lives** (5). | The chain's. At the audit level the chain's reset records in its own state the `backing_size()` each own-backed stage was bound with, and each call compares it with that stage's design. A stage writes nothing for it, so an author outside the library meets M2 with no `detail` name. 3.3 then says the audit level checks this on every call, which D27 allows. The boundary level's clamp stays the stage's, which reads its own state's length. The other way gives every stage with a backing a member, `bound_size(const state&)`, which the chain compares. |
| Q3 | **The practical tail** (3, 19, 42). | The exact tail, `longest_frames + reach`. A configuration cannot see the fades its state runs, and under Q1 only the exact tail covers every read its line holds. A caller who knows its delay is at rest flushes fewer frames. The other way keeps time + reach + fade, and the card states as a Limit that it covers a delay at rest or in its own design's fade, and not one with an older fade running or a design waiting (M15). |
| Q4 | **The delay's time at signal rate** (7). | It waits on the echo, as the draft has it, and M4's "later part" becomes the echo's. A crossfaded time is not a moving read point, and the echo's tape-loop scrubbing, which the maintainer asked for with M9, is one. The other way keeps it a later part of this design, as M4 words it: a control of a new unit that starts a crossfade as it moves. |
| Q5 | **The holders that should refuse a backing** (11). | They refuse it at first, as M12 has `planar_section` and `oversample` do. That covers `agc`'s weighting, a detector's filter, `feeding`, `fed_by` and a generator, each in a backing's words beside its refusal of a control and a key. Carrying a backing through `feeding` and `fed_by`, whose caller resets the chain, is a later change. The other way has them carry one now, `fed_by`'s free reset taking the backings. |
| Q6 | **A size query through what holds stages** (13). | What holds stages publishes `backing_sizes()`, an array in the order of `backings`. A caller sizes each backing from the chain alone, the C ABI's `_backing_size` reads it, and the harness's driver allocates from it and drives a holder; 6.1 is reworded to what was built. The other way leaves the caller to keep each stage's configuration aside to ask it, and the harness drives a stage alone. |
| Q7 | **Hermite at a fraction of 0** (16). | The claim is limited to finite input other than -0, and the kernel stays one. The other way has the designer choose a copy at a fraction of 0, which makes the claim true and saves the multiplies, at the price of a branch on the read in every frame. |
| Q8 | **The crossfade's form** (18, 47). | `a + g·(b - a)`, with `g = k·(1/L)` stated as the form and exactly `b` on the fade's last frame. A constant then passes a crossfade unchanged and the battery pins it, at one multiply fewer a channel. The sketch is counted again. The other way keeps `(1 - g)·a + g·b`, and the card states that a constant moves by its rounding. |
| Q9 | **The latency's deviation** (15). | The designer reports it as the largest departure of the read's group delay from the nominal, over stated points up to half of Nyquist, as `svf_controlled_design` reports its numbers over stated points. The card states the band and that above it the departure is larger. The other way reports 0 and states the departure as a Limit, against the glossary's "a stated deviation". |

The rest are corrections the design document owes without a choice:
- the 32-bit refusal (1) and M15 taken on its frame, with its test (4);
- D10, D37 and the other rows and pages (6, 26);
- the sources (8, 9);
- the trial's cause stated per key (10), and the other evidence (35 to 41);
- `backing()`'s messages, the traits' names, the trusted reset's reach, the reset's detection and
  `planar_section`'s reason (12, 24, 25, 32, 33);
- the refusals' count (34);
- the latency under the clamp (14);
- the limits (16 to 18, 30, 39);
- 4.1's type, refusals, setters, `from_spec()` and spec (20 to 22);
- section 12 (23);
- the assumptions (27);
- `parallel`'s pair (28);
- M9's words (29);
- the C ABI (31);
- names on holders and holders outside the library (43, 44);
- D47 (45);
- the notes (46 to 63).

## What this does to the plan

The pull requests of section 10 stand as the draft orders them.

The first, the contract, cannot start from 3.3 to 3.6 as written. Q1, Q2, Q5 and Q6 are chosen
first, and with them the audit check's place, the holders' refusals and the size query are written
into it.

The second, the stage, cannot start from 4.4 and 4.5 as written:
- the sketch takes M15's design on its frame (4);
- the stage refuses a size that wraps (1);
- Q3, Q8 and Q9 are chosen, and the sketch is counted again after Q8.

Section 7 is rewritten with every row of findings 6 and 26 before the plan's words change.

Section 2.2 cites Keys and Välimäki's §3.5.4 before the stage's card is written.

Q4 decides whether the echo's design, which the maintainer asked for next, carries the time at
signal rate. Nothing here touches the oscillator's later parts, the MIDI queue or the chain that
holds the chain making its control.
