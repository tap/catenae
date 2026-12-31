<!-- Copyright 2026 Timothy Place -->

# The response to the audit of the design of the filter surface

The audit is `2026-12-31-filter-surface-design.md`: 37 findings, 4 of them major, on
`docs/design/filter_surface.md` and its sketch at `8b2e3381`. This file records what was done
about it. It is a record: it is not kept up to date with the design, and where the two differ the
design is right, and `PLAN.md` over both. Nothing of the reading, the rows or the cuts is built,
and no file of the library has changed.

"Design" below is `docs/design/filter_surface.md` at the commit that adds this file, and a number
one of its sections. The design is 6,981 words (`wc -w`), under its 7,000, so several findings are
answered in a sentence or a table's row where the audit's record has the whole evidence.

No program or patch of the sketch's three directories (`response/`, `rows/`, `cuts/`) was changed,
so there is no `as_audited/`: what the design quotes as `r/`, `w/` and `c/` is what was audited.
What the audit ran, and the two patches that prototype a fix, are a fourth directory,
`docs/sketches/filter-surface/audit/`, cited as `a/`, whose `README.md` has each command; the
sketch's top `README.md` says so.

## The decisions

None is made. The audit left eleven choices to the maintainer. Each is a question of the design's
section 6, with its options, what was measured and the design's own recommendation, and the
design's text is conditional on each:

| Question | Findings | What is open |
|---|---|---|
| Q3 | 13 | CAT-BIQUAD-DESIGN-011: amended, a refusal added, or withdrawn. |
| Q9 | 14 | The reader's names against `PLAN.md` 3.3's `group_delay(f)`. |
| Q11 | 17 | A frequency that is not finite. |
| Q14 | 33 | The controlled svf's argument, beside the traits' `control_at`. |
| Q16 | 14 | The rows entry's name, against D64's "every `from_spec()` takes a spec". |
| Q19 | 20 | The guard of biquad rows, with what 1p keeps. |
| Q23 | 8 | The `float` and `double` biquad ramp, read with the fade's numbers. |
| Q29 | 2 | Whether the taps entry is part of this work. |
| Q30 | 14 | The svf's third section, against D58's "1, 2 or 4". |
| Q31 | 15 | The count of pull requests, against FD2's three. |
| Q32 | 18 | Whether FD3 reaches text written before it. |

Q1 to Q28 keep their numbers; Q3, Q5, Q9, Q11, Q14, Q16, Q19, Q22, Q23 and Q28 are reworded, and
Q29 to Q32 are new. Q16 was the question of a template or plain overloads; it is now the entry's
name, with the old question's two forms as its options (a) and (b).

## The major findings

**1. `catenae/response.h` holds a transform.** Reproduced: `scripts/check_fft_namespace.py` fails
the header over the patches, and step 1's script fails a second tree's header that includes it.
The design's 2.2 now has two headers: the FFT FIR's reading is `catenae/fft_fir_response.h`,
between the FFT namespace's macros, and `response.h` includes nothing of a transform.
`a/fft_fir_response.patch` prototypes the split: the check then prints 14 files that hold a
transform and passes, the second tree passes, and a template that reads both a `biquad_design` and
an `fft_fir_design` compiles. Section 7's second item names both headers and the outside project's
proof, and every item passes the FFT namespace's and the umbrella's checks. The patch was built
with `-fsyntax-only` and no more.

**2. `fir_taps` is not a spec.** Reproduced (`a/taps_spec`): no default, no setters, a view where
`holds_view` is false, and an entry that makes only a design held by value. It is the maintainer's
choice, Q29, and the design recommends that the entry leave this work. Section 4 opens by saying
the taps are Q29's, 4.5 is headed "if Q29 keeps them" and says what the entry must become, and the
default-spec sentence is now of the two rows specs alone. Section 7's third item has no taps.

**3. The scan understates the deviation of a section with real poles far apart.** Reproduced
(`a/scan-audited`): 116 of 384 designs at Q 0.5 to 0.001 state under 0.95 of a search, and one
states 0 for 2,691. `a/scan_roots.patch` revises `src/latency_scan.h`: 65 points about each real
pole's and real zero's own corner, and the band's edges bisected to DC and to Nyquist. Under it 0
of the 384 are under 0.95, the least 0.9988 (`a/scan-roots`). The design's section 3 says the scan
as audited was wrong and where, makes the revised scan the mend, and gives both scans' numbers.
The revised scan was measured on the host: `mended.cpp` (`a/mended-roots`), `moved.cpp`
(`a/moved-roots`: 1,282 of 14,513 deviations move again, by at most 3.03 %, and nothing else),
`band.cpp` (`a/band-roots`), and the design rows (`a/design-time-roots`: 1.000 to 1.104 times the
audited mend). Not run over it: the six battery images, the M4F's design time and stack, any other
compiler. The design's section 9 says so.

**4. The deviation depended on how factors are paired into rows.** Reproduced: far pairing stated
0.8375 of the search, and one row of random real poles as little as 0.0034. Under the revised
scan those are 0.9998 and 0.9996 (`a/scan-roots`). The design's 4.1 says so, and section 7's
third item tests real poles paired far.

## The minor findings

**5. The FFT FIR's `double` number.** The design's 2.2 row reads "within 1.06e-6 in `float` and
2.33e-15 in `double`", the larger of `r/checks`'s two `double` lines.

**6. `float`'s accuracy past Q 10.** The table of 2.3 has a row for Q 10 to 90 (1.12e-03 dB and
1.56e-03 dB in the pass band, a delay within 9.04e-03, 1.27e-02 dB on the skirt), and section 7's
second item makes `float`'s error to Q 90 a Limit.

**7. Q5's 1.05 %.** Q5 gives both: 1.05 % in `double` and 37.3 % in `float`, the K-weighting's
3.1e-4.

**8. A tone, and the fade.** The table of 5.2 has the tone's rows: today's ramp, `ahead`, and two
stages with a fade whose new stage runs ahead. The text says no ramp is silent on a tone and that
`ahead` there is as the fixed-point ramp. Whether `ahead` is still the choice is Q23, reworded
with those numbers; the design recommends it, worded as quiet on a constant. The fade with the new
stage reset (0.07, 0.07, 0.015, 0.001) is in the record and `c/order_change_summary`, and was cut
from the design's table for its length.

**9. The svf's row.** It reads 8.52e-06 at every length, the across-parity figure.

**10. The round trip's counts.** The design's 4.3 has them by format: 32 of 1,800 in `float` and
`double`, 22 of 1,420 in the fixed formats, and 78 of 1,768 of a `float` design's own words.

**11. CAT-FIR-DESIGN-006.** Section 7 says a requirement's number is the next free one when its
pull request is written, and that step 2 takes CAT-FIR-DESIGN-006. The design names no new number.

**12. The mend's list.** Section 3 now says what states the 1,025 points (the cards of
`biquad_design.h` and `loudness_design.h`, no requirement) and what states the 256 least normal
values (CAT-BIQUAD-015, with what cites it), and that one of the ten failing tests is that Limit.
Section 7's first item rewords CAT-BIQUAD-DESIGN-001 and takes CAT-BIQUAD-015 by Q6.

**13. Q3 and CAT-BIQUAD-DESIGN-011.** Q3 names the Limit and its three options. The design
recommends amending it, with a test that measures the stage. It is the maintainer's.

**14. The settled rows the design rewords.** Section 6 opens with the list: D56 (Q23), D58 (Q8,
Q30), D64 (Q16), `PLAN.md` 3.3 (Q9) and FD2 (Q31). The third section is Q30 and the entry's name
Q16, both new as choices; the names against 3.3 are in Q9.

**15. Five pull requests where FD2 has three.** Section 7 says the split is the document's, and
Q31 asks it.

**16. What the pull requests left out.** Section 7's opening now holds, for every item: its rows
of `CLAUDE.md` and `PLAN.md` under CE, its cards, the glossary's rows, ratchet rows and a link gate
for each probe set, and the source checks. The items add the outside project's proofs (2, 3), the
glossary's words (*reading*, *latency band*, *cut*, *idle row*), compile-fail cases for the svf's
count of sections, and that issue 170 stays open for band-pass and band-stop.

**17. A frequency that is not finite.** The design's 2.2 says the sketch stops the program and
that the choice is Q11's, which has the three options and recommends a response that is not a
number.

**18. FD3 and standing text.** Q32, with the guide's sentence quoted. Section 7's last item reads
the page under FD3 and Q32.

**19. A design that stops the program one call later.** Reproduced (`a/tail_stops`): tails of
`SIZE_MAX` from a `double` row and from a `float` svf's mixes, and a chain that holds one stops
with status 132 when its tail is asked for. Section 4 has the paragraph: rows whose exact tail is
not under a bound the card states are `out_of_range`, and the svf's designer takes the mixes'
scale out before it scans. The statuses' table has the tail's row, and section 8 stops the work if
a rows design can stop a chain. Neither fix is prototyped, which section 9 says.

**20. What 1p keeps.** Reproduced, and worse than reported: 14.74 dB at worst over 20,000 rows of
two real poles (`a/guard_poles`; the auditor's largest was 10.35 dB). The design's 4.2 has the
number and Q19 the choice, with 1s's 407 refusals beside it.

**21. The builds an exactness is of.** Reproduced (`a/idle_exact_more`, `a/svf_last_bit_more`).
The design's 5.1 says "with contraction off", names the two builds that differ and by how much,
and says a caller's contraction makes the two types two programs. Q25's wording and section 8's
stop both name the battery's build.

**22. The ends of the range.** Measured (`a/ends`). The table of 5.3 has three rows for them: a
`float` low-pass at 0.0001 at its corner and at three times it, and what a `float` high-pass there
leaves of a tone a decade under, for both families; the q31 row says it is within 0.05 dB to order
16; and the q15 svf's top corners are given for both responses.

**23. The reading's edges.** Partly reproduced (`a/reading_edges`): a zero one `float` step from
the circle reads the limit where the words' delay is -3.02e7, and a first-order row reads half a
frame off at 1e-30. Not reproduced: the gain's overflow outside 1e-19 to 1e19, since the
response's two parts were right with the numerator scaled from 1e-36 to 1e36. The design's 2.2
says the library's test is scaled to take the limit on the circle alone and where a product
underflows, and that it is not prototyped; it also says which type a nominal is the reading's bits
in.

## The notes

- **24.** The no-floor figure is cited to `a/no_floor`, which prints it.
- **25.** 5.2 says an order of 1 has no pair, so resonance does not raise it.
- **26.** 2.3 says "within 3" and that each count holds the bracket's 13 instructions.
- **27.** 4.5 says "`float` and q15".
- **28.** 4.4 has the cost of four rows, 6,400,475.
- **29.** 5.3 gives the host's figure for an order 8 at rest beside the M4F's, and has the q31
  low-pass row at 20 Hz. The q31 row at 1 kHz, where the two families are the same, was not
  carried.
- **30.** The design's opening says its base is two commits behind `main`, which its branch takes
  before it is decided. The branch was not merged or rebased here.
- **31.** 4.3 has one rule for a stated deviation of -0, step 2's, in every entry.
- **32.** Section 7's second item has the two headers' calls qualified and the outside project
  listing the four names under CAT-OUTSIDE-006.
- **33.** Q14 says what the name mirrors, and 2.2 that a stage, a chain or another design gets a
  message of the library's. The choice is the maintainer's.
- **34.** Section 7's fourth item says the cuts change one line of `tests/test_biquad_fixed.cpp`.
  The count of 87 sources was not run again, and the design no longer quotes it.
- **35.** Measured (`a/every_buffer`): `ahead` under a design at every buffer is in 5.2's table.
- **36.** Measured (`a/residue_rows`): the bound's looseness is in section 3's table, and Q6 and
  section 9 say it is not proved.
- **37.** Measured (`a/odd_rows`): the statuses' table has a numerator of zeros and the real poles
  at 0.999 and -0.999. The auditor's svf row refused in all three fixed formats was not
  reproduced: the row tried here is refused in q15 alone. Why the real poles are refused in fixed
  point was not traced.

## What was not done

- The revised scan is a prototype, measured on the host alone. It was not tuned, and Q7's cost is
  still the audited scan's on the M4F.
- The tail's bound, the svf's mixes taken out of scale and the reader's scaled test are stated in
  the design and not prototyped.
- The three patches of the sketch and the audit's two were not applied together.
- The 87-source sweep and the M33's costs were read from the kept outputs and not run again.
- The design's branch still stands on `c5ced9b9`.
