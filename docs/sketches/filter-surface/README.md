<!-- Copyright 2026 Timothy Place -->

# The filter surface: sketches

Throwaway evidence for `docs/design/filter_surface.md`: the reading of a design's response and
group delay, a designer that takes a caller's own rows, and low and high cuts of any order in
`biquad` and `svf`. Nothing in the library builds on it, and nothing is copied from it unread. It
goes when the design's last pull request lands.

Everything here was measured on 2026-12-31 over `c5ced9b9`. Each patch was applied in a copy of
the tree and never in a checkout; the copies and their builds are not kept. Every number the
design quotes is printed by a program here into an output file kept beside it, and each
directory's `README.md` gives the command for each.

| Directory | What it is | The design cites it as |
|---|---|---|
| `response/` | The reader, `response_at(design, f)` and `group_delay_at(design, f)`, over its kernel; and the mend, `mend.patch`, by which the recursive designers take their latency and deviation from that one reader, with every stated number of 14,513 designs before and after it, six images of the battery, and the ratchet's design rows | `r/` |
| `rows/` | `rows.patch`, over the mend: `biquad_rows`, `svf_rows` and `fir_taps` through the existing `from_spec()`, with the latency's band, the low-frequency guard, the tails, the round trip, the statuses and what each entry costs | `w/` |
| `cuts/` | `cuts.patch`, over the unmended tree: the order in the type and in the spec for both families, a change of order under signal in six forms, two optional patches (`ramped_ahead.patch`, `svf_unrounded.patch`), and the two families side by side (`neutral.md`) | `c/` |
| `audit/` | The audit of 2026-12-31 (`docs/audits/2026-12-31-filter-surface-design.md`): the lead's programs that run its findings again, each with its output, and two prototypes of fixes, `scan_roots.patch` (the scan with points at real poles and zeros, over the mend) and `fft_fir_response.patch` (the FFT FIR's reading in a header of its own) | `a/` |

So (`r/honest`) in the design is `response/honest.txt`.

The design was audited at `8b2e3381` and revised. No program or patch of the three directories was
changed by the revision, so they are the sketch as it was audited and there is no `as_audited/`.
What the audit measured, and the numbers the revised design takes from it, are `audit/`'s, which
has its own `README.md`. The revised scan of `audit/scan_roots.patch` was measured on the host by
`response/mended.cpp`, `response/moved.cpp`, five programs of `rows/` and the host's design rows,
and by nothing else: `response/failing.txt`, the M4F's design times and every output of `rows/`
but those five are of the scan as it was audited.

## Reading them

- The three were written apart and then revised by a review each. Where a `README.md` says "the
  review", it means that reading of its first version, and where it says `lead.md` and L1 to L12,
  the working notes the design was written from. Neither is kept. What they settled is in the
  design. The maintainer's are its section 1 and, since he decided it, the answers of its
  section 6; a `README.md` here that speaks of a proposal or of a choice left was written before
  them.
- The commands name directories of the machine they ran on. The shell variables at the head of
  each `README.md` are all a reader changes to run them elsewhere.
- The patches are not one tree. `rows.patch` applies over `mend.patch`. `cuts.patch` applies over
  `c5ced9b9` itself, so its designers' times are of the unmended designers. No tree held all
  three.
- The two cost tables count what a designer links differently: `rows/cost-m4f.txt` counts
  software-double routines, and `cuts/links_m4f.txt` counts those and the double maths library's
  together.
- `response/moved-before.txt.gz`, `moved-after.txt.gz` and `runs/after-svf.txt.gz` are whole
  outputs, compressed; `moved.txt` and `failing.txt` are what the design reads from them.

## What no sketch ran

The whole battery, the compile-fail and link cases, the C ABI, the examples, the notebooks and the
source checks over any patch; any compiler but GCC 13 on the mended core (Clang 18 built the
reader's constant expressions and the cuts' exactness programs); the M55, Hexagon, the audit
level and the sanitizers. The design's section 9 lists the rest.
