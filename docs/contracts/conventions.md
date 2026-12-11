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
construct it excuses (below). A run of `///` lines is at most 72 lines of text, a bare `///`
not counted (`scripts/check_budgets.py`). `include/catenae/gain.h` is the pattern.

Where a component has a design notebook (below, "Software units"), its card has one more line
under the requirements line, "Its detailed design is `design/<name>.md`.", linked to the rendered
page: *detailed* keeps it apart from a stage's design, its configuration. A component below the
depth rule (`design/README.md`) is one software unit, whose card, requirements and code are its
design; its card's `Limits` row also states each template parameter's and each design member's
range and unit, or "none", as `delay.h`'s states "`Frames` from 1 to 2^32 - 1".

`@brief` is the card's alone, under `@file`. A declaration's comment opens with its summary
sentence, which the reference takes as its brief, and a blank line stands above it unless it
opens its block (`scripts/check_layout.py`, `STYLE.md` sections 2 and 3).

## Requirements

A requirement is one promise, one limit or one constraint, with one identifier, `CAT-<AREA>-<nnn>`.
It names its classes of input and its boundary values: "512 compiles, 516 does not", not "at most
about 512". An identifier is never reused: a promise withdrawn leaves a gap.

A header's requirements are a StrictDoc document, `requirements/<stem>.sdoc` (a contract page's are
`requirements/<page>.sdoc`, and the measuring instruments' `measure.sdoc`), whose grammar is
`requirements/catenae.sgra`: each `[REQUIREMENT]` has its `UID`, a `TITLE`, a `KIND` (`Promise`,
`Limit` or `Constraint`), a `WHEN` and a `THEN`, and a `RATIONALE` in words where the reason is not
plain. A Constraint is a requirement that implies a design decision: one that fixes bits through a
method (the grid of an intermediate value, a carry, the Q format of a state, an order of operations
the bits show), or how the library is built. It keeps its text, its tests and its document; a
component's are labelled in the pull request that brings its design notebook, which explains the
method each fixes. A test cites the requirements it pins with a marker on the comment lines directly
above it, `// @relation(CAT-GAIN-002, scope=function)`, any prose above the marker; a compile-fail
case or a link probe uses `scope=line` in its opening comment, since StrictDoc reads a `scope=file`
marker only from a file's first comment line, the banner's. StrictDoc reads the markers, lists each
requirement with the tests that cite it, and on the site with their results
(`scripts/build_site.sh`); `@reqref{CAT-GAIN-002}` in a header or on a page links to its entry.

`scripts/check_requirements.py` fails the build when an identifier is declared twice, when one
is cited by no test, when a test cites none, when a requirement has no WHEN or THEN, when a
test names one in words rather than by its marker, when a marker, a test's words or an
`@reqref` name an identifier no document declares, and when `@req{...}`, the form the
requirements were written in before these documents, is left in a header or on a page. It
resolves each library requirement's verification too (below).

## Two levels

The library's own requirements are `requirements/library.sdoc`, `CAT-LIB-<nnn>`: what catenae
has a stage, a junction or a tool for, what none of its code does, and how it is built. Each
says by what it is verified in a field the others do not have, `VERIFIED_BY`, a way to a line:

| Way | Resolved when |
|---|---|
| `test` | a test cites it with `@relation`, as any requirement is cited |
| `children` | every requirement whose Parent it is, is cited by a test |
| `job <workflow>/<job id>` | the workflow defines the job and runs on every pull request |
| `inspection <path>` | the record exists and names it, saying what was inspected, by whom and when |

A requirement of a header's or a contract page's document is a component's, and descends from one
or more of the library's: its `Parent` relations. They are never written by hand. Each part of
the architecture model (`models/`) names the library requirements its component's Promises,
Limits and Constraints descend from, with overrides for single requirements, and a generator,
`scripts/write_parents.py`, writes them into the documents (the model and the generator come with
the milestone CA's second to fifth pull requests). The trace fails on a `VERIFIED_BY`
outside `library.sdoc`, on a library requirement without one or with one that does not resolve,
and on a Parent that is no library requirement. Until the Parents are written, it reports each
`children` verification with its count instead of failing on it; the measuring instruments'
`measure.sdoc` takes no Parent.

## Software units

A component that meets the depth rule (`design/README.md`) has a design notebook,
`design/<name>.md`, which declares its software units: the parts inside it with a design of their
own (a designer's `from_spec()`, a kernel, a run loop and the state it keeps, a table and the
generator that writes it). A unit's identifier is `CAT-<AREA>-U<nn>`, two digits and a `U`, so the
requirements' pattern never matches it, declared once by an anchor on the line before its heading,
`<a id="CAT-SVF-U03"></a>`, and says where it is on a line of its section, `Where:` and its file
and functions, each in backquotes (``Where: `include/catenae/detail/svf_kernel.h`, `svf_frame` ``).
A test that verifies a unit cites it with `// @design(CAT-SVF-U03)` above the test, above any
`@relation` it carries, which stays on the line directly above the test where StrictDoc reads it
(the trace refuses one that does not), and a notebook's assertion cell, tagged `assert`, cites the
units it checks the same way. The trace fails on a unit declared twice, an anchor not on the line
before a heading, a unit no test of the battery cites (a notebook runs on one host, so its
assertions add to a test and never stand for one), an `@design` marker that stands above no test,
names no declared unit or stands in a notebook outside an `assert` cell, and a unit's location
that does not exist; every test cites a requirement or a unit, and the site's results include the
tests that cite only units. A component below the rule has no unit identifiers: its tests cite its
requirements.

## Measured numbers

A quality a card states of a stage's own output (its SNR on a tone, its imaging and aliasing
products, its program-weighted SNR) is measured by the battery's instruments,
`tests/support/catenae_test/analysis.h`: a least-squares sine fit at a fixed or a tracked
frequency (@reqref{CAT-MEASURE-001}), and the joint fit of a comb of tones
(@reqref{CAT-MEASURE-003}), each reading an integer range as its Q0.15 or Q0.31 fractions
(@reqref{CAT-MEASURE-002}). They are DspTap's, carried (`NOTICE.md`), and have a battery of
their own, `tests/test_analysis.cpp`, and requirements of their own, in
`requirements/measure.sdoc`: an instrument that could not measure a clean signal cleanly would
weaken every bound stated with it.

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
