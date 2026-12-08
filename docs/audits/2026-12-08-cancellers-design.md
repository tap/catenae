<!-- Copyright 2026 Timothy Place -->

# Audit of the cancellers' design

2026-12-08. Before bringing it to him, as the maintainer chose that day (the design's C18), an
adversarial audit of `docs/design/cancellers.md` at `36a11b5`, the draft of milestone CC and of
D60. Three independent reviewers each read it through one lens: fidelity to MuTap and the
algorithms; conformance with catenae's settled decisions and contracts; and the evidence, the plan,
its cost and its risks. Each worked from the document and the code (MuTap at `c6ce7a7`, DspTap,
catenae), was told the document was the author's and proved nothing by agreeing with itself, and
was asked to verify a finding before reporting it: by reading the code at a line, by a count, or by
a program of its own against the real headers. The lead, who wrote the design, then checked what
stands behind every major finding; a line quoted below as *Lead:* is that check, with what it read
or ran. The reviewers' programs were in the session's scratch directory and do not survive it; the
one that settles the design's central premise is kept as `docs/sketches/cancellers/oracle/`.

No code of the cancellers exists yet in catenae, so nothing here is a defect of the library. Every
finding is of the design.

## Result

58 findings, after the three reports' overlaps were merged. The shape stands: one `canceller`
for both uses, references and microphones as channels of one port, the suppressor and the loop as
stages of their own, the forward path as any chain. So does the premise the port's order rests on,
more strongly than the draft claimed: MuTap's harness, compiled over catenae's transform, prints
MuTap's committed x86-64 lines as they are (finding 54). What does not stand is the draft's account
of **what MuTap's code actually does** in five places, its treatment of **the loop's size, latency
and tail** against the stage contracts, a **detector that cannot fit a configuration**, MuTap's
**third-party test material and a rejected stage** carried as if they were its own, and a plan that
**puts its riskiest premise last** and costs nothing it should.

| Severity | Count | Meaning |
|---|---:|---|
| major | 25 | a statement of MuTap that is wrong, a contract the design breaks, a promise it cannot keep, or a plan that would fail |
| minor | 28 | a real point with a small fix or a narrow reach |
| note | 5 | recorded so the record is whole |

Nothing found reopens a decision of `PLAN.md` section 1. Five findings ask for a sentence in D60
(1, 4, 7, 41, 44), and fourteen choices are the maintainer's (the response's first section).

## Major

### The contracts

**1. `feedback_loop` is not a chain, and the `is_chain` exemption does not cover it.** The draft
registers the loop as a chain "since it holds a chain" (7.1). `stage_traits.h` describes `is_chain`
as whether a type is a chain, and CAT-STAGE-007's reason is that a chain holds its stages'
configurations and nothing else; the loop holds a design of its own (the delay, whether it is
closed, the aux routing). The precedent for a stage that holds another is `agc`, whose exemption
follows its weighting's (`agc.h:636`, D59: "the 512 bytes of D54 follow the weighting's, as
`named`'s follow its stage's"). Registered as a chain, the loop would also escape CAT-STAGE-019,
which binds "a stage that is not a chain" (finding 4). *Lead:* `grep -rn 'struct is_chain<'
include/catenae` lists `oversample`, `agc`, `chain`, `blocked_chain`, `planar_section`, `named`
and `const T`; `agc` and `named` follow what they hold.

**2. `steady` and `parallel` are not exempt from 512 bytes, so the draft's loop in `steady{}` does
not compile in `double`.** A reviewer put a 600-byte stage in `steady` and it was refused at
`stage_traits.h:343`. Counted for `double`, two microphones and the guard, the draft's loop
(the canceller's design without the detector 408 bytes, `mix<double, 6, 2>` 104, `mix<double, 2,
1>` 24, `parallel` 24, a `gain` arm 16, the loop's own fields about 8) is about 568 bytes. In
`float` it is about 330. *Lead:* the same `grep` has no specialisation for `steady` or `parallel`.

**3. The loop's exact latency cannot be `Forward`'s.** From a microphone to the feeds the loop is
`F / (1 + F G^ z^-(B + d))`: a recursive response around an adapting estimate, not every frequency
delayed alike (the glossary's exact latency). `fft_fir_any`, a response of any phase, states none.

**4. A closed loop states no tail, against CAT-STAGE-019.** The draft says a closed loop "need not
decay" (7.4) and leaves `closed` true by default; O3 said what an open loop reports, not what a
closed loop's `tail_frames()` returns or what a flush of one does. A flush in catenae is zeros fed
for the tail, which the stage cannot tell from silence, so a card's sentence cannot carry it.

**5. The howl detector's design cannot fit 512 bytes, and the draft's stop condition blames the
wrong part.** Counted as `sizeof` of structs with MuTap's configuration fields (values `S`, counts
32 bits, flags `bool`): the canceller's design in `double` is 392 bytes at one microphone without
the detector (Kalman core 80, speech prewhitening 40, shadow 16, latch and rescue 80, the guard's
policy 136, thresholds 16 a microphone, command counts 12), 408 at two, 440 at four, fitting to
eight; in `float` 232 to 256. The detector's own is 1,144 bytes in `double` and 640 in `float`, its
resonators' coefficients (three for each of 32 bands) 768 and 384 of that. So no detector design
fits, nor `tap{howl_detector{...}}`, which holds the analyzer by value. The draft's "the guard's
policy is the larger part" is wrong: it is 136 bytes. A detector held by view makes the canceller
and the loop `holds_view`, and a mailbox refuses such a design, which undoes the draft's O1 (a
command is a design posted like any other). *Lead:* `howl_detector.h:465`, `bands = 32`.

**6. `canceller_design` as an aggregate contradicts D37.** D37: "Anything computed from run-time
numbers is a *design*, made by `make()`, which can fail"; the designs a designer makes are classes
made by `make()` or a checked `from_table()` (`agc_design.h`). The aggregate designs (`gain_design`
and four others) are the few that hold numbers no designer computes. The spec is the aggregate
with setters (CAT-STAGE-015), and the draft has no `from_table()`.

**7. The suppressor's receive guard and the loop's bus gain are gains keyed by a second signal,
which is not decided.** The receive guard attenuates the send while the far end is active (6.3);
the bus gain is the guard's, computed in the canceller from the microphones and applied by the loop
to the feeds (7.5). `PLAN.md` 3.5: "A gain keyed by a second signal (ducking, a de-esser's split)
is not decided"; D59 calls the leveler "dynamics without a side chain". The draft's D60 says
"nothing passes between them but forward", which the bus gain contradicts.

**8. The detector and the guard have no published source, and the detector was derived from code.**
The draft's sources cite nothing for either. MuTap's `THIRD_PARTY_NOTICES.md` derives the detector
from faust-icc's `howlDetect` (MIT, a named holder) and FAUST's `fi.resonbp` after STK; the guard's
state machine, thresholds and strikes are MuTap's own. D12 holds catenae to published literature;
the leveler's gate, which no source describes, stood only by the maintainer's choice that it is the
stage's own and named so on its card (D59).

**9. The battery's reverb, and the rows that rest on it, are vendored FAUST material.** The 19.40 dB
the draft quotes for the guard's bus stage (7.5) and every reverb row are measured with FAUST's
Dattorro plate (`re.dattorro_rev`, after STK-4.3) and faust-icc, generated by FAUST 2.88.0 from
libraries under LGPL-2.1-or-later with an exception (`third_party/faust/README.md`,
`THIRD_PARTY_NOTICES.md`), included by `tests/support/reverb_rig.h:44` and `howl_runs.h:48`. The
draft carries those rigs (11.2) and is silent on `third_party/`. Whether catenae carries
third-party code under a licence is a D33 question, the maintainer's.

**10. `spectral_reverb` is MuTap's measured negative result, carried as a library stage.**
`spectral_reverb.h:25-38`: "A MEASURED NEGATIVE RESULT. Kept so the measurements that reject it can
be re-run, not as a product stage": behind PEM and the Kalman core it costs +2.83 to +30.57 dB of
runaway gain where the plate costs -1.37 to +0.88 (`docs/reverb-afc.md`). The draft's 8.3 gives it
a table design and requirements, and C16 was chosen without this. *Lead:* read at those lines.

### MuTap's code

**11. Two features of MuTap's Kalman core are missing, and the oracle cannot see that they are.**
`initial_uncertainty_decay` (`fd_kalman.h:138`, used at 250 and 317) and the narrowband guard
(`narrowband_guard`, `narrowband_hold_blocks`, 164-168, its logic 413-445, which also freezes
adaptation). `aec_chain_preset` sets the decay prior to 0.5 for hops of 6 to 12 ms and, in `float`,
always sets `narrowband_guard = 0.8F` with a hold of `max(8, 187 / ratio)`; claims 117 and 119
depend on it. A reviewer's port with the guard off still matched the `float` `fd_kalman` line
exactly: the corpus never trips it, and at block 256 and 48 kHz the decay prior is off.

**12. The suppressor adds one block of latency, not none.** `postfilter.h:329-330`: "The
constrained gain filter is linear-phase with block_size samples of delay — the postfilter's only
added latency"; the zero-phase gain response is centred at tap B (603-611); claim 115 gates
`2 * 1000 * block / fs` counting it. The draft says the opposite in 4.2, 6.1 and 6.2, and gives
`steady{canceller | residual_suppressor}` as `Block - 1` late, which is `2 Block - 1`. *Lead:* read
at those lines.

**13. The draft merges two shadows into one, and its design holds one of them.** `pem_afc`'s shadow
(`pem_afc.h:125-131`, 239-244) runs a core of default configuration, mean squares smoothed by
`shadow_smoothing` (0.9742; the AFC preset `exp(-B / (fs 0.051))`), updated only while adapting,
and gives the ratio the guard reads. `aec_chain`'s (`postfilter.h:960-965`, 1167-1174) clones the
main core's configuration (its novelty and narrowband guard included), sums powers smoothed by the
core's `noise_smoothing`, and tests `m_pm <= 2 m_ps + regularization` with a halving counter; it
drives the rescue. The draft holds only "the shadow's transition and smoothing".

**14. A guard and a rescue in one canceller would send the guard back to arming after every
lift.** `reinflate_uncertainty()` raises every P to at least its initial value (`fd_kalman.h:242-
252`), so the uncertainty ratio returns to 0 dB or above; the guard re-arms when A' returns to
`restart_a_db` (-1 dB) after having fallen (`howl_guard.h:1016`), and arming ducks 30 dB (237).
MuTap never composed the two: `pem_afc` has no rescue and `aec_chain` no guard. The draft admits
both in one canceller. *Lead:* read at those lines.

**15. The draft's bus gain would duck the backing track; MuTap's never does.** MuTap's guard bus
stage is `m_safety`, run before the output delay line (`afc_chain.h:398-406`), and aux is added
after it (410-415: `out[i] = alt[i] + a[i]`). The draft routes aux through `Forward` and scales the
feeds, aux included. *Lead:* read at those lines.

### Numbers and bits

**16. One row of bits on every target does not hold for the designer, the guard, the detector or
the suppressor's oracle lines as the draft plans them.** catenae's `float` designers call the
target's maths library (`src/svf_design.cpp`: `tan`, `exp`, `log`), so "a table the designer
writes" holds different values on different targets. The guard and the detector take `log10` of
signal-dependent values every block (`howl_guard.h:536-537`; `howl_detector.h:343, 350, 417, 422,
639, 715`) and `pow` of state in the guard's ramps (`howl_guard.h:831, 1171, 1189`), which no
designer can move. And MuTap's `postfilter` and `aec_chain` lines contain glibc's `cosf` (the
window, `postfilter.h:264-269`) and `powf` (958, 1110). The draft's list (9.2) named only `pow`,
`exp` and `cos` with constant arguments.

**17. `make()` cannot equal MuTap's presets field for field in a `float` designer that links no
software double.** MuTap computes those fields in `double` and casts (`afc_preset.h:115`,
`postfilter.h:1245, 1284-1287`, `howl_detector.h:512, 532-533`). Computed in `float` with `powf`
and `expf`, the two 48 kHz geometries the draft pins agree with glibc; at 16 kHz and block 256, a
geometry MuTap certifies, 2 of 6 fields differ (`noise_smoothing` 0.728999913 against 0.728999972,
and `gain_release`); across 15 geometries 10 of 90. Newlib's `powf` on the Arm legs is a further
unknown (unverified).

**18. On the back-end legs, a transform's tolerance does not bound an adaptive recursion.** The
draft compares the canceller there "within the tolerance the parity battery gives a transform, as
`fft_fir`'s is". `fft_fir` has no feedback; an adaptive filter's error after thousands of blocks has
no bound from one transform's. MuTap measured it: with vDSP, two `float` rows fail with a bimodal
draw, and MuTap's root `CMakeLists.txt` turns vDSP off for the cancellers
(`docs/itu-compliance.md`, "On Apple, MuTap uses Ooura for float32, not vDSP", and MuTap#31).
*Lead:* read there.

### The plan

**19. `docs.yml` cannot run the claims images.** The draft has it build and name them (11.4);
`docs.yml` has a 30-minute limit and `scripts/build_site.sh` runs each image `CATENAE_TESTS` names,
and the claims images are most of 6,800 CPU-seconds. It would also run them on a second leg.

**20. The guard's, the two-microphone and the reverb headlines come from sweeps no CI image can
run, and some are printed by no test.** `docs/howl-guard.md`'s headline columns are `MUTAP_SLOW`
sweeps of 245 to 2,079 s each; `docs/reverb-afc.md`'s sweeps sum to 67,810, 73,998 and 106,197
CPU-seconds, with about five hours of audible rigs in Python; `docs/two-mic-afc.md`'s Conditions
take 12,462 and 2,747 s and its per-factor tables are computed from output "no test in the repo
prints". The draft puts "every closed-loop and guard claim" in a claims image.

**21. The claims job's time is not estimated, and nothing keeps it to one leg.** MuTap's own figure
(`docs/production-readiness-plan.md:314`): "420 tests, 6,805 CPU-seconds ... 24 over 60 s cost
4,531 s", run serially, host not stated; MuTap then moved its claims to a nightly run. catenae's
hosted tests have a CTest limit of 300 s, a hosted job 180 minutes, every leg runs the whole suite
at both levels (and at C++20 and 23 on `main`), and waf runs `--alltests`. Nothing in the draft adds
`-LE claims` anywhere; a serial run of about 1.9 hours fits no job as written.

**22. The bare-metal cost is not estimated.** The three images run on every leg under QEMU,
Cortex-M4 soft float included, where `float` is software. MuTap never ran an M4; its note in
`tests/bare_metal_main.cpp`: the tonal PEM headline alone took 1,085 s under QEMU's mps2-an505 and
84 s on the mps3-an547. catenae's M4 soft-float job already takes 58 to 66 of its 100 minutes, and
each bare-metal image has a CTest limit of 600 s.

**23. The riskiest premise is built first and tested last.** The canceller's own rescue (C6) lands
in 12.1; the stop condition on it is decided by the G.168 path-change rows, in 12.5, after 12.2 to
12.4 build on it. The guard (12.4) reads the canceller's statistics, not the suppressor, so 12.5
can come before 12.4.

**24. Pull request 12.4 is several precedents' worth.** Its carried code alone is 2,813 lines
(`afc_chain.h`, `howl_guard.h`, `howl_detector.h`, `frequency_shifter.h`), with about 10,100 lines
of tests and support, and on top of it O1, O2, O3, the bus gain and 7.7's new measurement. catenae's
pull requests of C3 to C5 were about 3,000 to 3,800 lines each, the largest without tables 10,566.

**25. Moved rows would be compared with MuTap's printed figures from other hosts, unpaired and
without criteria.** MuTap's headline rows differ by up to 3.23 dB across hosts
(`docs/production-readiness-audit.md` 6), and many of its register's host columns say "not stated".
12.6 moves rows after section 13 has retired MuTap and removed the oracle. 10.1 has no pass rule;
MuTap's own plan for the same change had one (lag within one, at least 99 % same voicing, at most
0.5 % false voicing, at least five times cheaper).

## Minor

**26. `echo_explained` is not a smoothed ratio, and with the draft's one-pole statistic the latch's
timing depends on the time constant.** `postfilter.h:580`: `m_echo_explained = sum_syy / (sum_sdd +
eps)`, the window's instantaneous powers over the eight-block Hann window (the comment at 248 that
calls it smoothed is wrong). On MuTap's corpus, the draft's statistic latches at block 99
unsmoothed, 105 at 20 ms, 117 at 51 ms, 148 at 100 ms, and not within 400 blocks at 0.2 or 0.5 s;
MuTap's latches at block 104.

**27. The rescue's counters and thresholds are described wrongly.** The hold is 20 blocks at every
geometry (`postfilter.h:883`; 107 ms only at block 256 and 48 kHz, 320 ms at 16 kHz), so a hold in
seconds moves the 16 kHz rows; the drop counter halves on an active block that does not fire and
the cooldown zeroes it (1125-1138), and the shadow's halves too (1172-1174); `rescue_drop_ratio` is
0.5 (913), not 2; with `guard_attenuation_db <= 0` MuTap's rescue is armed from block 0 (1007);
and `aec_chain` resets the whole chain on either stage's watchdog trip (1029-1032).

**28. Carrying the per-bin arithmetic "with new indices" does not reproduce the bits.** A port must
also keep the real-only DC and Nyquist expressions and their association (`fd_kalman.h:478-481,
499-508`), the cross-bin sum orders (DC, then Nyquist, then bins 1 to B - 1: 427-431, and
`fdaf.h:339`), the NLMS normalizer's ring-slot order (`fdaf.h:251-253`), which a shared ring must
keep too, and the comfort noise's two draws per bin with the imaginary draw's sign
(`postfilter.h:671-673`). A port with those rules gave 0 differing samples in both formats; with
every bin through the complex formulas and sums in natural order, 188,014 of 204,800 in `float`.

**29. The Kalman decrement is misdescribed.** The factor 1/2 is unconditional (`fd_kalman.h:502,
507, 517`), not "under the gradient constraint", and the novelty factor multiplies the decrement.

**30. Several references leave three statistics unstated.** The IPC's chance level `p_n / m_eff`
(`fdaf.h:411`) becomes `R P / M`; the novelty statistic (`fd_kalman.h:355`) and the narrowband
guard's concentration are per reference, with no rule for more than one.

**31. The draft's command counts are not safe across `reset()` or a mailbox that keeps the latest.**
`reset()` zeroes the counts the state last saw, so every nonzero count fires again; a soundcheck's
start and end can arrive in one design, in no stated order.

**32. The canceller's "exactly 0" latency holds for the microphones only.** A reference channel's
response in a residual is `-H^`, of any phase; the draft does not say whose latency it states.

**33. "Whatever the filter" is false for a non-finite filter**: NaN times 0 is NaN, so the
estimates never reach 0 (5.2 against 5.12).

**34. The suppressor states no tail, residue or seed.** Its comfort fill follows a
minimum-statistics floor that decays geometrically after zeros and never reaches 0, and its noise
has a seed (CAT-NOISE-004's private default seed is the rule).

**35. The draft's code does not compile as written.** `constexpr` stages are built from designs a
run-time `make()` returns; `decltype` of a `constexpr` object names a const type, which a holder
refuses (CAT-CHAIN-017). And 8.4's forms do not exist: catenae has no `identity` stage, `parallel`
splits a port's channels between its arms (a dry and wet pair needs a fan-out `mix<S, 1, 2>`
first), and a block-stage arm needs `steady<>`.

**36. The spectral reverb's table design has no maker and no holder** (8.3): a table design comes
from `make()` or a checked `from_table()`, and its storage's owner and the acknowledgement of
`PLAN.md` 6.3 on the host's thread are unstated.

**37. `path()` is a new boundary entry, and a host cannot reach the canceller's workspace inside a
chain.** Its run-time indices and the caller's span are an entry D27's list does not name; `chain.h`
has `stage_state` and no workspace accessor. The reading has no count of new readings, as a meter's
has.

**38. The FFT namespace is not stated.** Each header that holds a transform, and `feedback_loop.h`,
which holds a canceller, opens `CATENAE_BEGIN_FFT_NAMESPACE` (CAT-ABI-002,
`scripts/check_fft_namespace.py`).

**39. D47's instantiation in q31 is not addressed.** CI instantiates every stage's contract for
q31 (`tests/q31_traits.cpp`); "fixed point deferred" must say what each stage does there.

**40. The new words need glossary rows**, and two are taken: *guard* (the guard band filter, guard
bits) and *reference* (the leveler's level reference, the scipy references). Residual, path,
shadow, latch, rescue, strike, duck, soundcheck and feed are new.

**41. The loop's delay set at run time should be decided in D60**, so that it does not read as a
way around D43, which defers a delay whose length is set at run time.

**42. 7.3 asserts one thing twice and misses two**: "Forward's input group divides B" and "B a
whole multiple of Forward's input group" are one; the canceller's input group being B, and
`Forward`'s format being the canceller's, are missing.

**43. The notebooks' names do not follow `docs/contracts/c_abi.md`**, which puts
`notebooks/<page>.ipynb` beside each page.

**44. Claims at `boundary` on one leg depart from `PLAN.md` section 8**, where every leg runs both
levels and a milestone ends green on every leg; D60 must carry the sentence.

**45. The non-finite reading's argument is inverted, and its reach unstated.** The DC sum sees any
non-finite residual sample by itself; MuTap's measurement (`watchdog.h`) shows instead that a
faulty bin reaches the residual, and only on its own engine (CMSIS-DSP and vDSP were not measured,
`watchdog.h:74-75`). With prewhitening the spectrum tested is the prewhitened error, not the raw
one; the narrowband guard's hold freezes adaptation too; and the suppressor's and the guard's
checks are not placed, though claim 120 covers every stage.

**46. The pitch search's dependents are incomplete, and its error is misdescribed.** Changing the
prewhitened error moves D, whose usable window is about 1 dB, and A', so the guard's thresholds
depend on 10.1 too (`docs/production-readiness-audit.md` 2), as do rows 21 to 27 and 56 to 68. And
the transform's error is relative to the zero lag, the window's energy, not "the largest lag's".

**47. Material unplaced or miscounted.** `tests/fixtures/` has four rooms (`rir_cabin`, `rir_hall`,
`rir_rehearsal`, `rir_studio`), not three; 11.2 omits `karaoke_asg.h` and `window.h`; no pull
request places `test_afc_chain.cpp`, `test_convergence_stats.cpp`, `test_reverb_*` or
`test_spectral_reverb*`; the room generator imports pyroomacoustics, which its requirements file
does not pin; claims 86, 87, 111 and 112 have measured values only in `docs/itu-compliance.md`.

**48. 11.1 misreads the claims register.** Of the rows whose gate is "none", the register calls 13
findings and 22 a document's table, a fixture or a configuration constant; rows 41 to 43 were both
"not carried" and "gets a test or is dropped"; the rows marked `DRIFT` (16, 78, 80, 81, 108) and
row 109's inconsistency are not addressed.

**49. Wrong details.** "Two presets", then three named (5.9); the fingerprint rows are not "each
their own" (Hexagon's equals macOS arm64's, and the M33's the M55 split-radix leg's for `fdaf`,
`fd_kalman` and `pem_afc` in `float`); "51 casts" is 51 lines holding 56; 432 against 46 µs, 19.40
dB and 6,800 CPU-seconds are quoted without commands, and 19.40 dB is a macOS figure; section 13
retires MuTap at 12.5 with "every claim carried" though rows 103 and 125 to 127 land in 12.7;
`GuardPresetForcesTheDetectorsGeometry` (`test_afc_preset.cpp:284`) needs the guard and compares
with MuTap-Max, which section 13 forbids after retirement; D60's "any forward chain" against 7.3's
requirements.

**50. The real-time cost on the embedded keys is a risk nowhere.** From MuTap's ratchet,
`afc_speech_256` at 48 kHz is about 843 M instructions a second of audio on the M55, 754 on the M33,
255 on Hexagon, and at block 64 3,177, 2,603 and 822 (upper bounds: setup included). The speech
predictor is the feedback default.

**51. The oracle covers less than the draft implies.** Not the guard, the detector, the shifter,
`afc_chain`, the narrowband guard or the decay prior (finding 11); and the rescue never fires on the
corpus (MuTap's latches at block 104 and makes no lift), so the `aec_chain` line can match after the
redesign of the rescue if the suppressor's receive guard reproduces MuTap's exactly.

**52. The detector's loop period** (`loop_period_s`, `howl_detector.h:471`, a parameter of
`afc_guard_preset`) depends on the loop's delay and `Forward`'s latency; the draft does not mention
it.

**53. MuTap's wake-word work has no home.** `tools/ml/kws/` and `docs/wake-word-*.md` are neither
carried nor left with C4, which covers only the learned suppressor.

## Notes

**54. The draft's "recomputed once" step is unnecessary: MuTap's committed lines carry as they
are.** Two reviewers built MuTap's harness, one over DspTap at its pin `2137d86` (it prints
`linux-gcc.txt`'s fourteen lines; hashing `x + 0` and setting flush-to-zero change none) and one
over catenae's transform behind an adapter (the ten lines of the components that are not learned,
with and without `x + 0`). *Lead:* `docs/sketches/cancellers/oracle/run.sh /home/user/MuTap
/home/user/DspTap` on x86-64 Linux, GCC 13.3.0, glibc 2.39, catenae `36a11b5`: "oracle: the 10
lines are MuTap's linux-gcc row".

**55. MuTap's `pem_afc` `double` line on the M33 differs from x86-64's**, though the M33's `double`
is software, `fdaf` and `fd_kalman` `double` match there, and `lpc.h` and `pem_afc.h` call only
`std::sqrt`. Some operation that depends on the target is unidentified, and the first stop
condition may trip on the soft-double legs. *Lead:* `grep 'pem_afc double'
tests/fingerprints/linux-gcc.txt tests/fingerprints/m33.txt` in MuTap: `e67db00b2fcdb383` and
`8be29a607cd6e387`.

**56. The MPS2 boards' linker scripts leave a 64 KB stack**, and a `double` canceller's state is
about 82 KB: safe only while the battery holds states static. The M4 has no stack limit register.

**57. O5 would carry a patent search into the repository**; the maintainer may want counsel's view
before it is published with the library.

**58. `bench.yml` allows 45 minutes a key**, and the speech scenarios compile at three standards;
probably enough, not checked.

## What held

Checked and found right by at least one reviewer: section 3's line counts (7,988 in 17 headers,
18,931 and 5,870, 127 rows); the arrival numbers of a block stage against `fft_fir.h`; the
canceller's tail of `(P + 1) B - 1` for a finite filter; the ring of `(MaxDelay + B) R`; the
channel counts of the sketch's forward chain; references and microphones as channels of one port,
which meets the charter's rule on two inputs; the transform's sign, frame and `2 / N` inverse, and
that every per-bin operation in MuTap's cores commutes with conjugation; `x + 0` sufficient; the
894,456 multiply-adds of the pitch search, its cross term exactly the window's autocorrelation (the
residual starts from zero state); 432 against 46 µs (`HANDOFF.md:21-25`) and the ratchet's 12.84,
5.69 and 3.59; 19.40 dB (`howl_guard.h:185`) and 44.25 dB; the lags and windows at 48 and 96 kHz;
the shadow's 0.999 and 3 dB, the latch's 0.9 over 20 blocks, the receive tracker; the guard's need
of the Kalman core and a shadow; the state's size (a recount gives 10,057 to 10,317 `float`s); the
shared ring moving no bits if it keeps MuTap's slot order; `fft_accepts` and
`CATENAE_TEST_EMULATED`; D24's naming, the banner, `reset` and the requirement documents' names; and
D53's guide chapters by Fable-model agents.
