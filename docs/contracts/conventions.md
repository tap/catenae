# Cards and requirements {#conventions}

<!-- Copyright 2026 Timothy Place -->

How a contract is written down (PLAN.md section 11.2, rules 1 to 3).

## The card

A stage's header opens with its card: one `@file` and `@brief` line; a paragraph that says in
words what the stage does, the method it uses (cited where it is published) and what it
assumes of its caller; a table of fixed fields; and a line that links its requirements, in
`requirements/<stage>.sdoc`, with `@reqref{CAT-<AREA>-<nnn>}`. The fields are these, in this
order, each a row on one line within the column limit, since Doxygen renders a line that
continues a cell as a row of its own, with an empty label:

| Field | What it says |
|---|---|
| Ports | the port types in and out |
| Ratio | L/M, in place or not, the input group, the shortfall and lead |
| Configured | by what design, and which setters run between calls |
| State | what it holds, and how it rests (`rests_at_zero` or `reset`) |
| Workspace | what a call needs, or none |
| Latency | what `nominal` and `deviation` measure |
| Tail | `tail_frames()` and the residue it holds to, over which designs |
| Formats | the sample formats it is instantiated for |
| Limits | each known failure mode, in words; each is a requirement of kind Limit, pinned by a test |

A header of the vocabulary (a span, a ratio, the traits) has a card of the same shape with
the fields its contract needs. A card states the present, in words: what the code used to do
is the changelog's, and why it is so is its requirements' RATIONALE. It names no decision, no
section of the plan and no assumption by number; a deviation's number stays beside the
construct it excuses (below). A run of `///` lines is at most 60 lines of text, a bare `///`
not counted (`scripts/check_budgets.py`). `handoff.h` and `gain.h` have this card; a header
not moved yet keeps the earlier one, with a `Method` row, a `Rationale` row naming decisions
by number, and its requirements as `@req` below the table (next section).

`@brief` is the card's alone, under `@file`. A declaration's comment opens with its summary
sentence, which the reference takes as its brief, and a blank line stands above it unless it
opens its block (`scripts/check_layout.py`, `STYLE.md` sections 2 and 3).

## Requirements

A requirement is one promise, or one limit, with one identifier, `CAT-<AREA>-<nnn>`. It names
its classes of input and its boundary values: "512 compiles, 516 does not", not "at most about
512". An identifier is never reused: a promise withdrawn leaves a gap.

A stage's requirements are a StrictDoc document, `requirements/<stage>.sdoc`, whose grammar
is `requirements/catenae.sgra`: each `[REQUIREMENT]` has its `UID`, a `TITLE`, a `KIND`
(`Promise` or `Limit`), a `WHEN` and a `THEN`, and a `RATIONALE` in words where the reason is
not plain. A test cites the requirements it pins with a marker on the comment lines directly
above it, `// @relation(CAT-GAIN-002, scope=function)`, any prose above the marker; a
compile-fail case or a link probe uses `scope=file` in its opening comment. StrictDoc reads the
markers, lists each requirement with the tests that cite it, and on the site with their
results (`scripts/build_site.sh`); `@reqref{CAT-GAIN-002}` in a header links to its entry.

A header not moved yet, or a contract's page (`docs/contracts/`), declares a requirement as
`@req{CAT-<AREA>-<nnn>}` in a `///` comment, with a bare `///` above it, and Doxygen collects
it onto the requirements page; a test cites it on the comment line directly above it,
`// Verifies CAT-SPAN-004.`, and a compile-fail case or a link probe in its opening comment.

`scripts/check_requirements.py` reads both and fails the build when an identifier is declared
twice, when one is cited by nothing, when a test cites none, when a citation names an
identifier nothing declares, when a document's requirement has no WHEN or THEN or is cited in
words rather than by its marker, and when a marker or an `@reqref` names an identifier no
document declares.

## Measured numbers

A quality a card states of a stage's own output (its SNR on a tone, its imaging and aliasing
products, its program-weighted SNR) is measured by the battery's instruments,
`tests/support/catenae_test/analysis.h`: a least-squares sine fit at a fixed or a tracked
frequency, and the joint fit of a comb of tones. They are DspTap's, carried (`NOTICE.md`), and
have a battery of their own, `tests/test_analysis.cpp`: an instrument that could not measure a
clean signal cleanly would weaken every bound stated with it.

@req{CAT-MEASURE-001} The sine fit recovers an exact tone in float to its storage's
quantisation, above 100 dB, and, tracked, a tone 5 ppm from its guess to within 1e-10 of a
cycle a frame, where the fit at the guess is below 80 dB.

@req{CAT-MEASURE-002} An integer range is read as its Q0.15 or Q0.31 fractions, exactly: its
fit is the double instrument's on those fractions bit for bit, a quantised sine's residual is
1/sqrt(12) of an LSB within a factor of 2, and an exponent e reports the fit of x 2^e.

@req{CAT-MEASURE-003} A comb's value is within the sum of its amplitudes, and the joint fit
reaches the quantisation floor: above 90 dB on exact tones in float, and within 1 dB of
83.86 dB in Q15 and of 180.15 dB in Q31 on a quantised comb of 12 tones.

## Pins

A promise of exact bits is kept by a pin: a fingerprint (FNV-1a-64 over an output's words) or
a value under `tests/support/`, which the battery compares the library's own output with. A
requirement that says a stage reproduces its pin names that comparison.

The converters' pins and the recursive designs' were first recorded from SampleRateTap at
`4496888` and DspTap at `4b30a02`, the libraries those stages were ported from (`NOTICE.md`),
and were recorded from those commits again, identical, on 2026-12-03. Both libraries are
retired, and the pins are catenae's own. One moves only in a change that means to move the
numbers: the change says so, and takes the new value from the battery's own output.

## Other identifiers

`AOU-<nnn>` is an assumption of use: what the library requires of its integrator and cannot
check, or checks only at the audit level (@ref assumptions); a card says the assumption in
words. `DEV-<nnn>` is a deviation: what knowingly departs from the rules the library is written
to (@ref deviations), cited beside the construct it excuses. A suppression of a warning cites
one, and `scripts/check_suppressions.py` counts the citations against it.
