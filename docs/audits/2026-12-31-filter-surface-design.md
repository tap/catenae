<!-- Copyright 2026 Timothy Place -->

# Audit of the design of the reading, a caller's rows and cuts of any order

2026-12-31. The design that answers the maintainer's FD1 to FD6 of the same day,
`docs/design/filter_surface.md`, was written today over a throwaway sketch,
`docs/sketches/filter-surface/`. It proposes a public reading of a design's response and group
delay, a mend that puts the recursive designers' latency on that one reader, designers that take a
caller's own rows, and low and high cuts of any order in `biquad` and `svf`. It is audited before
the maintainer decides it, by the method of the earlier design audits. This is that audit, of the
document and its sketch at `8b2e3381`, which is two commits of the design over `c5ced9b9`.

Three auditors who did not write the design each read it through one lens:
- the numbers: every number in the design against the program and the kept output that prints it;
- the contracts and the record: the design against the library's contracts, its source checks, the
  plan's settled rows, FD1 to FD6, and the two step branches being built apart from it
  (`claude/outside-names` at `f5d9bf12`, `claude/negative-fir-latency` at `b231a039`);
- the signal processing: the sketch's patches attacked with inputs and builds the sketch did not
  run.

Each was told that the sketch and its outputs were the author's and proved little by agreeing with
the author, and each was required to verify a claim before reporting it. The lead, who did not
audit, then ran every finding again or read the line it names. The auditors' own programs were
under the session's scratch directory and do not survive it. The lead's are in
`docs/sketches/filter-surface/audit/`, whose `README.md` has each command in full; a line quoted
below as *lead (`name`)* is the output file `audit/name.txt`. `r/`, `w/` and `c/` are the sketch's
`response/`, `rows/` and `cuts/`, as the design cites them.

| Written | The command |
|---|---|
| *lead (`scan-audited`)*, (`scan-roots`), (`tail_stops`), (`guard_poles`), (`reading_edges`), (`no_floor`), (`residue_rows`), (`odd_rows`) | `./build.sh TREE PROGRAM && $B/bin/PROGRAM-TREE`: a program over a copy of the tree with `mend.patch` and `rows.patch` (`tree`), or those and `scan_roots.patch` (`roots`), and its core, GCC 13 at `-O2` with contraction off |
| *lead (`ends`)*, (`every_buffer`), (`idle_exact_more`), (`svf_last_bit_more`) | `../cuts/build.sh TREE OUT PROGRAM.cpp [flags] && OUT`: a program over a copy with `cuts.patch`, or with `ramped_ahead.patch` too; the last two are the sketch's own programs under builds it did not run |
| *lead (`taps_spec`)* | `g++ -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti` over seven one-line sources |
| *lead (`mended-roots`)*, (`moved-roots`), (`band-roots`), (`design-time-roots`) | the sketch's own `mended.cpp`, `moved.cpp`, `band.cpp` and the host's design rows, over the revised scan |

## Result

37 findings, 4 of them major: 12 of the numbers (none major), 15 of the contracts and the record
(2 major), 10 of the signal processing (2 major). Every one was reproduced by the lead or read at
its line, except the parts named under findings 23, 34 and 37 and in "Not checked".

**What does not stand as written.** The mended scan, on which sections 3 and 4 rest, states a
deviation of 0 for cookbook designs the designer makes at a Q of 0.03 and under, and for a caller's
rows it depends on how first-order factors are paired into rows (3, 4). The one public header
fails the library's own FFT namespace check, and would hold a library built on catenae to that
namespace for reading a biquad (1). The third spec, `fir_taps`, is not a spec by the contract and
is beyond what FD2 asked (2).

**What needs no choice** has been revised in the design in the same change: every finding but the
choices of the last section. Two fixes were prototyped by the lead, since each had to be shown
possible: the scan with points at real poles and zeros (`audit/scan_roots.patch`) and the FFT
FIR's reading in a header of its own (`audit/fft_fir_response.patch`).

## Major

### The contracts

**1. `catenae/response.h` fails CAT-ABI-002, and holds a second tree to the FFT namespace.**
- **What the design says.** 2.2: one public header, `catenae/response.h`, reads seven designs,
  `fft_fir_design` among them.
- **What is so.** `fft_fir_design.h` includes `fft.h`, so by the rule of
  `scripts/check_fft_namespace.py` the reader's header holds a transform and must open the FFT
  namespace, and so must every file that includes it: the taps designer's unit, and under step 1's
  check for another tree a header of a library built on catenae that reads a biquad.
- **Found by** the contracts auditor, with the check over the patched copy and with
  `claude/outside-names`' script over a second tree of one header.
- *Lead:* `python3 scripts/check_fft_namespace.py` in the copy with the two patches:
  "include/catenae/response.h: holds a transform (it includes a header of the FFT namespace) and
  does not open CATENAE_BEGIN_FFT_NAMESPACE", the same of `src/fir_taps_latency.cpp`, "2
  finding(s)"; the unpatched tree: "13 file(s) hold a transform, each in the FFT namespace". The
  step-1 script over a second tree whose one header includes `catenae/response.h`:
  "include/eq/curve.h: holds a transform ... and does not open EQ_BEGIN_FFT_NAMESPACE"
  (`audit/README.md`, section 2).
- **Fix.** No choice. The FFT FIR's reading goes in a header of its own between the FFT
  namespace's macros; `response.h` includes nothing that reaches `fft.h`; a designer includes the
  kernel. *Lead:* over `audit/fft_fir_response.patch` the check prints "14 file(s) hold a
  transform, each in the FFT namespace" and the second tree passes. The pull request runs the
  check, and its outside proof reads a design through `response.h`.

**2. `fir_taps` is not a spec by the contracts a spec has, and is beyond FD2.**
- **What the design says.** Section 4: "adds three specs", "A default spec is rows that pass their
  input, read at 0". 4.5: "`fir_taps` makes a design held by value".
- **What is so.** A span of static extent has no default, so `fir_taps<4>{}` does not compile
  (CAT-STAGE-027); it has no `with_` setters (CAT-STAGE-015); it views the caller's taps and
  `holds_view` is false of it, so a mailbox takes it (CAT-FIR-DESIGN-003 mended that for a design);
  a design of 256 `float` taps is refused by a `static_assert` that names the sketch, and the
  design states no limit. FD2's step 4 is "a caller's own rows", the lead's note L6 "two specs",
  FD5 puts FIR design later, and D64 names the factory over taps `from_taps()`. The only question
  on it, Q22, asks about a negative latency.
- *Lead (`taps_spec`):* "default: does not compile"; "setter: does not compile: ... has no member
  named 'with_reference_frequency'"; "holds_view_is_false: compiles"; "mailbox: compiles";
  "taps_256: does not compile: ... static assertion failed: catenae: the sketch's taps entry makes
  a design held by value"; "taps_64: compiles".
- **Fix.** The maintainer's (Q29): the taps entry leaves this work, or is designed to the
  contract. Either way the sentence on a default spec is said of the two it is true of.

### The scan

**3. The mended scan states a deviation of 0 for cookbook designs of low Q.**
- **What the design says.** Section 3: after the mend "the search finds more than stated" in 197
  of 1,170 `double` biquads "by at most 1.88 %".
- **What is so.** The sketch's set stops at a Q of 0.0625. Under a Q of 0.5 a section's poles are
  real, and at 0.03 they are about a thousand times apart; the scan places its points about the
  section's geometric-mean corner and never bisects a band's edge against DC or Nyquist, so it
  misses the band about each pole.
- **Found by** the signal-processing auditor over 432 mended designs.
- *Lead (`scan-audited`):* six responses at eight corners, Q from 0.5 to 0.001, stated against a
  search of 512 points to the octave. At Q 0.5, 0.3, 0.1 and 0.0625, 0 of 48 state under 0.95 of
  the search (the least 0.9811). "Q 0.03: 48 designs made, 17 state under 0.95 of the search; the
  least stated/searched 0.0000 (lowpass f 0.001 ...: nominal 5305.15, stated 0, searched 2691.09)";
  33 of 48 at each of Q 0.01, 0.003 and 0.001. In all, 116 of 384.
- **Fix.** No choice: the scan takes points about each real pole's and real zero's own corner, and
  bisects the band's edges to DC and to Nyquist. *Lead (`scan-roots`)*, over
  `audit/scan_roots.patch`: "384 designs, 0 under 0.95, the least stated/searched 0.9988". The
  sketch's own measures over it are under "What the revised scan moves".

**4. For a caller's rows the stated deviation depends on how real factors are paired.**
- **What the design says.** 4.1: `everywhere` is "under the search over all points by at most
  0.44 %", over 115 cuts and boosts.
- **What is so.** The same cause as 3. A filter of two low and two high shelves, its first-order
  factors paired far apart in each row, states less than the same filter paired near.
- *Lead (`scan-audited`):* "two low and two high shelves, far: stated deviation 2083.33, dense
  search 2487.59, stated/search 0.8375"; "the same filter, paired near: 2487.51 ... 1.0000";
  "random real pairs, two rows: 393 made, 15 under 0.95 of the search, the least 0.6339"; "one row:
  1985 made, 99 under 0.95, the least 0.0034".
- **Fix.** No choice, the same as 3. *Lead (`scan-roots`):* the far pairing 0.9998; "two rows: 393
  made, 0 under 0.95, the least 0.9998"; "one row: 1985 made, 0 under 0.95, the least 0.9996".

**What the revised scan moves** (lead, each on the host alone). `r/mended.cpp` over it
(`mended-roots`): the nominal is still the reading bit for bit in every design; the search finds
more than stated in 171 of 1,170 `double` biquads, at most by 1.76 %, and in 154 of 1,080 `float`
ones, at most 1.76 %, where the audited scan had 197 and 1.88 %, 176 and 2.88 %. `r/moved.cpp`
(`moved-roots`): of 14,513 designs 1,282 have a number moved again from the mend as audited, the
deviation alone, by at most 3.03 % (a `float` biquad of Q 0.0625 at 0.000104, 12,259.4 to
12,630.8); no nominal, tail, residue or held word. `w/band.cpp` (`band-roots`): `everywhere` still
at most 0.44 % under the search. `w/status.cpp` and `w/roundtrip.cpp` print the same bytes. The
host's design rows (`design-time-roots`): 1.008 times the audited mend's for the cookbook, 1.083
for the svf, 1.104 for a q31 Butterworth of order 8, every checksum the same. Not run over it: the
six battery images, the M4F, any other compiler.

## Minor

### The numbers

**5. The FFT FIR's reading in `double` is quoted from the kinder of two lines.** 2.2 and Q12 have
"1.99e-15 in `double`". (`r/checks`) has two lines: over 997 frequencies "double 1.99e-15, float
1.06e-06", and at and beside its bins "double 2.33e-15, float 2.43e-07". Read by the lead. **Fix:**
the larger of each, 1.06e-6 and 2.33e-15.

**6. The `float` reading's accuracy is given for Q 0.5 to 10 alone.** (`r/accuracy`) has a second
block, Q 10 to 90: 1,008 biquads, 1.12e-03 dB in the pass band and 1.27e-02 dB at -20 to -60 dB,
against 2.17e-04 and 7.82e-03. Read by the lead. **Fix:** a row for Q 10 to 90, and the Limit of
the reading's pull request states the wider range.

**7. Q5's "1.05 %" is the `double` Butterworth's.** (`r/moved`): 0.0105 is `butterworth4 double`.
In `float` a Butterworth's deviation moves by up to 37.3 % (order 2 at 0.000101, 461.539 to
289.554), 6.17 % at order 4 and 18.3 % at order 8. Read by the lead. **Fix:** both formats in Q5.

**8. On a tone the host's fade is quieter than `ahead`, and the design's sentence leaves it out.**
5.2 gives the tone's figures for today's ramps and for `ahead`, and Q23 recommends `ahead` as "the
one form measured both quiet and exact when idle". (`c/order_change_summary`), across parity, the
50 Hz tone, at 0, 64, 1,024, 4,800 and 48,000 frames: `ahead` 0.084, 0.17, 0.206, 0.208, 0.182;
two stages and a fade 0.07, 0.07, 0.07, 0.015, 0.001; the same with the new one run ahead 0.004,
0.004, 0.004, 0.001, 0. `ahead` is quiet on a constant and as the fixed-point ramp on a tone. Read
by the lead. **Fix:** the figures go in 5.2; which of Q23's options is the maintainer's (Q23).

**9. The `svf`'s row of 5.2's table is not of the case its heading names.** Across parity at
resonance 0 (`c/svf_order_change`) the `float` svf reads 8.52e-06 at every length; 1.01e-05 and
9.48e-06 are of changes within one parity. Read by the lead. **Fix:** the row, and 5.3's.

**10. The round trip's exceptions are miscounted.** 4.3 has "32 of 1,800 in `float` and
`double`". (`w/roundtrip`): the `float` biquad's own words return in 1,690 of 1,768 made, 78
refused. Read by the lead. **Fix:** the counts by format, as the file prints them.

### The contracts and the record

**11. A requirement number collides with step 2.** Item 3 has "CAT-FIR-DESIGN- from 006";
`claude/negative-fir-latency` adds CAT-FIR-DESIGN-006 and CAT-FFT-FIR-DESIGN-005 (read by the
lead in that worktree's `requirements/`). **Fix:** numbers are the next free when each pull
request is written, and the design names none past the mend's.

**12. The mend's list of what moves misnames its requirements and names no test.** No requirement
states the 1,025 points: the cards of `biquad_design.h` and `loudness_design.h` do. The 256 least
normals are CAT-BIQUAD-015's alone, which `stage.sdoc`, `biquad.sdoc` and a test cite.
CAT-BIQUAD-DESIGN-004 is "The tails", which the mend does not reword. The ten failing tests are
named in the sketch only, and the main image, the analyzers', the C ABI's battery, `tutorial/`,
the outside project and the guide's pages were not run. Read by the lead (`grep` of
`requirements/` and the two headers). **Fix:** the list corrected, the ten named by their file.

**13. Q3 asks for a Limit that exists.** CAT-BIQUAD-DESIGN-011, "A float design at a low
frequency", is a Limit pinned by `biquad_design.AFloatDesignsLowFrequencyGainIsAsStated`. Read by
the lead. **Fix:** Q3's options are to amend it, add a refusal, or withdraw it.

**14. Settled rows the proposals reword are not named.** D56 alone is flagged. D58 has the svf "of
1, 2 or 4 sections" and its nominal latency a closed form; the design gives it 3 sections and a
scanned nominal. D64 has every `from_spec()` take a spec, "what a caller asks a designer for, in
the caller's units", and names the factory over taps `from_taps()`; the design passes held rows
through `from_spec()`, and Q16 asks only how the overload is declared. `PLAN.md` 3.3 has
"`group_delay(f)` is a design-time free function"; the proposed name is `group_delay_at`. Read by
the lead in `PLAN.md`. **Fix:** a list of each settled row with the question that covers it; the
svf's third section (Q30), the entry's name (Q16) and the reader's names (Q9) are the
maintainer's.

**15. Five or six pull requests against FD2's "a pull request each".** FD2 is three. Section 7
has the mend, the reading, the rows and two of cuts, with Q23's ahead of the fourth. No question
asks. **Fix:** the maintainer's (Q31); section 7 says the split is the document's.

**16. The pull requests leave out what a catenae pull request carries.** No row of `CLAUDE.md` or
`PLAN.md` or the milestone, which both step branches write as CE; no outside proof for the
reading; no link-gate test by name; no compile-fail cases or probe set for the svf's cuts, whose
`static_assert` message changes; cards for the mend alone; glossary rows for *reading* only,
which sits beside the row *read*, and none for cut, order, idle row or latency band, whose
"passband" is a third sense; issue 170's third need not said to stay open; `latency_band.h` not
in the umbrella. *Lead:* `python3 scripts/check_umbrella.py` over the patched copy: "catenae.h:
does not include catenae/latency_band.h", "... catenae/response.h", "2 finding(s)";
`check_layout.py`: 15 findings. **Fix:** each item lists these.

**17. A reader that stops the program on a frequency that is not finite is in no question.** Q11
covers finite frequencies. D21 and D22 have what can fail return a status, FD2's step 4 says "does
not stop the program" of the rows, and `check::argument_out_of_range`'s words are of "a stage's
own function, or a slot's number". Read by the lead in `check.h`. **Fix:** the maintainer's (Q11,
with the case added).

**18. FD3 reaches text that stands today, and the design does not list it.** The guide's A filter
that moves has "The direct form loses its gain at a low corner. A sweep that goes low takes a
`float` biquad where its coefficients nearly cancel" under its argument for `svf`, and `PLAN.md`
section 13 says a `float` filter that holds its gain is answered by `svf`'s form. Read by the lead
(`guide/src/filter_sweep.md`, lines 75 to 79). **Fix:** the maintainer's (Q32).

### The signal processing

**19. A rows designer returns a design that stops the program one call later.**
- **What the design says.** Section 4: each entry "has no check that stops the program".
- *Lead (`tail_stops`):* "biquad rows, a2 1 double steps under 1: made, latency -1 +-
  1.80144e+16, tails 18446744073709551615 and 18446744073709551615"; a chain of that design and a
  plain low-pass asked for its tail: "Illegal instruction", "exit status 132", the chain's own sum
  of tails under `check_always`. A `float` svf's rows whose mixes are m and 1/m: at m 1e20 and
  1e25 `out_of_range`, at 1e30 "made, latency 9.9975 +- 0, tails 18446744073709551615"; band-pass
  mixes at 1e25: made, the same tails, and its chain stops too.
- **Fix.** No choice: rows whose exact tail is not under a bound the card states are
  `out_of_range`, and the svf's rows designer takes the mixes' scale out before the scan and the
  tail search. Both join the status test. Neither was prototyped.

**20. Guard 1p keeps `float` rows far from the rows given.** 4.2 quotes 1.593 dB as the worst kept
case. Rows of two real poles, one far under the format's lowest frequency, pass 1p, which compares
the pair's geometric-mean corner. *Lead (`guard_poles`):* "20000 rows made in double; in float
20000 kept and 0 refused"; "the float design is from the double one by over 0.5 dB in 2728, over
1.593 dB in 921, over 3 dB in 314"; "the largest: ... poles at tangents 1.08e-08 and 15.6 ...:
14.74 dB at f 0; nominal float 2.52277e+08, double 4.62336e+07". The auditor's largest was 10.35
dB. **Fix:** the guard's form is Q19, the maintainer's, with these numbers in it.

**21. "Its own type's in value" fails under two further fused builds.**
- **What the design says.** 5.1: an order in the spec gives the type's own output "in five builds
  with and without fused multiply-adds", the `svf`'s in one.
- *Lead (`idle_exact_more`):* `g++ -O3 -march=haswell -ffp-contract=fast`, both trees: "double
  biquad, at rest ...: 12 cases and 2132200 frames differ, by 8.76e-13 at most". `clang++-18`, the
  same flags: "float ramped_biquad, two ramps ...: 12 cases and 662123 frames differ, by 0.00087"
  with today's ramp and "708705 frames ... 0.000521" with `ahead`. *Lead (`svf_last_bit_more`):*
  `clang++-18 -mfma -ffp-contract=fast`: `float` 5,885 frames differ in 4 cases, `double` 22,031
  in 12, none by more than one last bit; the three other flag sets 0.
- **Fix.** No choice: the property is of a build with contraction off, which the battery pins;
  under a caller's contraction the two types are two programs. Section 8's stop names its build.

**22. The neutral table is kind to the `float` biquad at the ends of its range.** 5.3 gives noise
distances at three corners and a range of corners "made". *Lead (`ends`)*, the shipping stages'
settled gain on a tone against the Butterworth formula: "float biquad low-pass at 0.0001, tone at
0.0001: N 2 -2.94 (-3.01) N 5 -4.01 N 8 -3.96 N 16 -9.83"; "tone at 0.0003: ... N 8 -76.10
(-76.34) N 16 -109.19 (-152.68)"; the `float` svf -3.01 and -76.34 at order 8; `double` and q31
biquads within 0.05 dB to order 16. What a high-pass at 0.0001 leaves of a tone a decade under,
the output's largest value, orders 2, 4, 6, 8: `float` biquad -40.1, -52.7, -54.5, -53.9; `float`
svf -40.0, -80.0, -115.0, -114.9; `double`, both, -40, -80, -120, -160. The auditor's numbers
differ in the last digits (another settling time); the finding is the same. The q15 svf's top
corners are short for a high-pass too: 0.4895, 0.4890, 0.4884 (`c/meaning`, lines 207 to 209).
**Fix:** rows in 5.3 for both families, and the q15 cell for both responses.

**23. Three edges of the `float` reading are not stated.**
- *Lead (`reading_edges`):* a notch at 0.25 whose `b2` is one `float` step under `b0`: "the float
  reading's delay at 0.25 9.52631, the words' -3.0199e+07 ... the designer states 0.104972 +-
  3.00508e+06"; at 8 steps 9.52631 against -3.77486e+06; at 32 steps both -943708, and 4 % apart
  at the next `float` frequency. A first-order high-pass row read at 1e-30: 16.4204, where 0,
  1e-21 and above read 15.9204.
- **Not reproduced:** the gain's overflow outside 1e-19 to 1e19 of a row's scale. The response's
  two parts are right with the numerator scaled from 1e-36 to 1e36 (their magnitude taken in
  `double`); the auditor's zero and infinity are what a caller's own square of them in `float`
  gives.
- **Fix.** No choice: 2.2 says which type the nominal is the reading's bits in, the test for a
  zero on the circle is scaled so that it is taken on the circle alone, the limit is taken where a
  product underflows, and the example takes a magnitude without squaring in `float`.

## Notes

24. 4.1's deviation with no floor, 2.156e7, had no kept output. *Lead (`no_floor`):* "a point kept
from 0 of the largest power: latency {4.46454, 2.15643e+07}".

25. 5.2's "at 0.5 +3.010 dB" is false of order 1, which reads -3.010 dB there (`c/meaning`, line
4): a first-order section has no pair for `resonance` to scale.

26. 2.3's "within 2 instructions" is 3 for the FFT FIR at hop 512 (92,249 and 92,252), and each
count holds the measuring bracket's own 13 instructions on the M4F, 15 on the M33.

27. 4.5's mean of 64 is made in `float` and q15; in `double` it is refused (`w/fir`, line 1).

28. 4.4's table is of one row. Four rows cost 6,400,475 instructions and 30,148 bytes in `float`,
and the prototype's `float` path 321,418 (`w/cost-m4f`).

29. 5.3's costs are the M4F's. On the host a `float` order 8 at rest is 179.1 for `biquad` and
186.3 for `svf` (`c/counts_host`). The distances are a high-pass's: a q31 low-pass at 20 Hz of
order 6 is -113.0 dB for `biquad` and -139.3 for `svf`, and at 1 kHz, order 8, both read -92.6
where the `double` output passes full scale (`c/distance`).

30. The design's base, `c5ced9b9`, is two commits behind `main` (`a422b43c`, pull request 194),
whose wording of D77 FD6 cites. *Lead:* `git merge-base --is-ancestor a422b43c HEAD` fails in the
design's worktree and passes in both step branches'.

31. Step 2 states a deviation of -0, or one subnormal under flush-to-zero, as 0
(CAT-FIR-DESIGN-006 there); 4.3 has "a stated deviation below 0" as `out_of_range` and says
nothing of the two. The rows patch refuses a negative nominal from taps and accepts one from
biquad and svf rows.

32. `response.h` calls `response_at` and `group_delay_at` unqualified inside its templates. Step 1
(CAT-OUTSIDE-006) has such calls qualified and each name that takes a caller's type listed in the
outside project. No failure was built.

33. Three names sit close to existing ones: `at_control(c)` mirrors the published type
`control_at<Stage, ...>`, `fir_taps` sits beside `fir_taps_estimate()`, and `butterworth_response`
is a fourth response enumeration. `response_at(stage, f)`, of a chain or of a crossover's design
gets the compiler's "no matching function" and no message of the library's.

34. 87 existing sources that name these filters compile, syntax only, against the mend with the
rows and against the cuts. **Not run again by the lead.** The cuts' patch edits one existing test
line, in `tests/test_biquad_fixed.cpp` (read by the lead in the patch), which item 4 does not name.

35. `ahead` holds under a host that sets a design at every buffer. *Lead (`every_buffer`)*, a 20
Hz high-pass, a constant of 0.5, the order toggled every 16 buffers, a ramp of 64 frames: today's
`float` ramp "largest 75.99, any design settled 7.612e-05"; `ahead` 5.433e-05, and at most
1.296e-04 over the six cases. On a 50 Hz tone a swept corner reaches 0.80 against 0.50 settled in
today's ramp, in `ahead` and in q31 alike, which is the ramp's known swell.

36. The residue's bound and the exact tail held on `float` rows with poles 1e-3 to 1e-5 inside the
circle, one section and eight. *Lead (`residue_rows`):* "the largest part of the stated residue
left after the exact tail: one section 0.000693, eight 4.33e-06". The bound says little where it
is loose: for eight equal sections 1e-5 inside the circle it states a residue of 4.09e+16 where 0
was held. It is not proved.

37. Odd rows. *Lead (`odd_rows`):* a numerator of zeros is made in every format, "latency 1.66667
+- 1.53405": a filter that passes nothing states a latency. Real poles at 0.999 and -0.999 are
made in `float` and `double` ("998.5 +- 999.499, tails 1417471 and 13811") and `out_of_range` in
the three fixed formats; the reason was not traced; its gain is 500 at DC and at Nyquist, more
than the bell of +40 dB that 4.3 has refused there. An svf row of k 0.01 is refused in q15 and, in
the lead's run, made in q31 and Q4.27, where the auditor reports all three refused, of another
row.

## What held

- **The numbers.** Every kept output the numbers auditor ran again came out byte for byte: of
  `response/`, the checks, the three-way comparison, the sums, the accuracy, both sides of the
  mend's measures and of what moved, the six battery images (372 pass before; 362 pass and 10 fail
  after) and the M4F's costs and four design rows; of `rows/`, fifteen outputs; of `cuts/`, the
  bits, the changes of order and the M4F's counts. No number was found typed in.
- **The record.** Section 1 is FD1 to FD6 word for word, and nothing else is worded as the
  maintainer's. No proposed identifier exists in `include/` or `src/`. No compile-fail case
  becomes compiling code. The design's tables and questions recommend neither family. The mend
  needs the private kernel alone, so it builds without the public reader. Neither the companion
  library's name nor a model's is in the design or the sketch.
- **The signal processing.** The fold of any finite frequency; the statuses for rows that are not
  finite or have poles on the circle; the residue's bound and the exact tail under attack (36);
  `ahead` under a host that redesigns every buffer (35).

## Not checked

- No cross build by any auditor but the numbers auditor's M4F: nothing on the M33, the M55, arm64
  or Hexagon, at the audit level, under a sanitizer or with MSVC. `ahead`'s exactness on a core
  with a fused multiply-add other than x86-64 is unmeasured.
- The battery over the rows or the cuts, and the six images over the revised scan.
- The three patches applied together, or over either step branch.
- The `fir_taps` entry, the FFT FIR's reading, the controlled svf with an order and a rows
  design's `passband` were not attacked.
- The fixed-point sums' count for hostile svf rows, beyond the statuses of 37.
- `check_naming.py`, `check_shifts.py`, clang-tidy and the header comments' budget over the
  patched headers.
- The lead did not run again: the 87 sources of 34, the M33's costs, and the auditors' walk of the
  q15 svf's corners, which the sketch's own output confirms.

## The choices that are the maintainer's

Each is a question of the revised design's section 6, by its number there, with the design's own
recommendation. None is acted on, and the design's text is conditional on each.

| | The choice (findings) | Options | Recommended |
|---|---|---|---|
| Q29 | **Is the taps entry part of this work** (2). | (a) No: step 4 is the two rows specs, and an FIR's taps wait for FD5's designer. (b) Yes, designed to a spec's contract: taps it owns or a `from_taps()` that is no spec, defaults, setters, `holds_view`, a stated limit. | (a). FD2 says rows; an author with taps has `from_table()` today and, with the reading, `group_delay_at` of the design it makes. |
| Q23 | **The `float` and `double` biquad ramp, read with the fade's numbers** (8). | (a) `ahead`; (b) today's ramp, with a Limit and a host's fade on the card; (c) `ahead` only where a section changes kind, not prototyped. | (a), worded as quiet on a constant and as the fixed-point ramp on a tone: it ends 87 full scales from the library's own ramp. The card gives the fade's 0.004 on a tone at twice the stage's cost. |
| Q30 | **The svf's third section** (14). D58 has 1, 2 or 4. | (a) 3 is admitted and D58 reworded; (b) orders 5 and 6 are asked in the spec of four sections. | (a): in (b) an order 5 costs four sections' 112.5 instructions a frame at every order, and in fixed point differs from its own type by a last bit. |
| Q16 | **The rows entry's name** (14). D64 has every `from_spec()` take a spec. | (a) `from_spec(rows)` by a template whose count is deduced; (b) the same by plain overloads; (c) a named factory, `from_rows(rows)`. | (c): it never meets `from_spec({})`, where (b) makes 7 calls ambiguous, and D64 stands as worded, with `from_taps()` its precedent. The sketch built (a). |
| Q9 | **The reader's names against `PLAN.md` 3.3** (14), which has `group_delay(f)`. | `response_at` and `group_delay_at`; or `response` and `group_delay`. | The `_at` pair: the frequency is the second argument of both, and 3.3's passage is reworded. |
| Q31 | **The count of pull requests** (15). | (a) Three, as FD2 words it: the mend inside the reading's, the cuts in one. (b) Five, and one ahead of the cuts if Q23 is (a). | (b): the mend moves 11,766 stated deviations and ten tests' pins and adds no surface, and `ahead` moves every ramp's bits. |
| Q11 | **A frequency that is not finite** (17). | (a) A check that stops the program; (b) a response that is not a number, and nothing linked; (c) read as 0. | (b): a reader is arithmetic over a design, has no buffer of a caller's to check, and a constant expression can hold it. |
| Q32 | **Does FD3 reach text written before it** (18). | (a) Yes: the cuts' page rereads the guide's A filter that moves and the two families' cards; (b) no, FD3 is of new text. | (a) for the guide and the cards: a measured sentence stays and one that says which to take goes. `PLAN.md` section 13 is the record and keeps its words. |
| Q19 | **The guard of biquad rows, with what 1p keeps** (20). | 1p; 1s, each real pole alone, which refuses 407 of 2,268 designs made today; form 2; none. | 1p, its card stating both worsts kept, 1.593 dB for a bell and 14.74 dB for real poles far apart, and that the reading lets an author check a design against its rows. |
| Q14 | **The controlled svf's argument, beside `control_at`** (33). | `at_control(c)`; another spelling; two bare numbers. | `at_control(c)`: `control_at` is a type the traits publish and a caller does not write. A stage, a chain or another design gets a message of the library's. |
| Q3 | **CAT-BIQUAD-DESIGN-011** (13). | Amend it with the reading's and the stage's numbers; add a refusal; withdraw it. | Amend it. |

The rest are corrections the design owed without a choice, and has: the header (1), the scan (3,
4), the numbers (5 to 7, 9, 10, 24 to 29), the requirements and the lists of the pull requests
(11, 12, 16, 31, 32, 34), the tails and the odd rows (19, 37), the builds an exactness is of (21),
the ends of the range (22), the reading's edges (23), the base (30), and what held under a host
(35, 36).

## What this does to the plan

The order of section 7 stands, under Q31.

The mend cannot start from `mend.patch` as audited: its scan is revised first (3, 4), and the six
battery images, the M4F's design time and the stack are measured again over the revised scan, with
Q7's tuning. The numbers it moves are the audited mend's and, for 1,282 designs, a deviation more.

The reading starts from two headers and not one (1), with the outside proof and the edges of 23.

The rows wait on Q16, Q19 and Q29, and gain the tail's bound and the svf's scale (19), neither
prototyped.

The cuts wait on Q23 and Q30, and their cards on the rows of 22.

Nothing here touches the two step branches. The design's branch takes `main` before it is decided
(30).
