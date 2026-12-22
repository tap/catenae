<!-- Copyright 2026 Timothy Place -->

# OSC adversarial review, 21 December 2026

Author self-review of the [proposal](../design/osc.md) and its isolated
sketches. No independent reviewer or production approval implied. Major means
the issue blocks the affected production feature. Reproduce with the
[runner and fault script](../sketches/osc/README.md). See the
[response](2026-12-21-osc-design-response.md) for dispositions.

| ID | Severity | Challenge and observed evidence |
|---|---|---|
| A1 | Major | Can a length change preserve validity? In checks.cpp changing the outer element size from 36 to 16 leaves an empty child and a legal sibling. An initial test incorrectly required rejection. A 16-byte prefix of the mutation seed is also a legal empty bundle. |
| A2 | Major | Can the last child cause partial delivery? The 32nd bad tag fails validation. A second unregistered control in flow.cpp leaves the candidate group unpublished. Multiple queue pushes would lose this property. |
| A3 | Major | Could a blob size wrap padding arithmetic? The all-ones size is rejected before rounding. Unaligned input and nonzero fill are exercised. On a narrower size type implicit narrowing before the comparison needs explicit protection. |
| A4 | Major | Could a successful parser accept an invalid method? Yes. Slash plus ASCII is weaker than the pattern grammar. Trusted descriptors can contain bad paths. A float can carry nonfinite data. Duplicate signatures give two hits. |
| A5 | Major | Can a borrowed view survive slot reuse? A copied group survives clearing the source. The view type itself has no lifetime enforcement. A concurrent writer could change lengths between validation and preparation. |
| A6 | Major | Can time sorting change musical order? Changing strict comparison to inclusive reverses ties. Consuming the right boundary fires early. Truncating fractional frames fires early. Era rollover defeats raw timestamp ordering. |
| A7 | Major | Can a future burst starve an immediate command? Fill eight slots and request an earlier ninth. The insertion fails even though the next block could use it. A FIFO with only front inspection can hide it entirely. |
| A8 | Major | Can one pattern exhaust dispatch or exceed group capacity? Four slots bound output in the sketch. No full matcher, expansion proof or nested publication path exists. |
| A9 | Moderate | Do fast reads establish codec superiority? The exact case has one path, one signature and warm bytes. Symbols omit linked memory routines. The host has no measured embedded timing equivalence. |
| A10 | Moderate | Are compatibility and safety established? The reference covers only /pair with i,f. Mutations concentrate on one seed. Neither random bytes nor round trips independently establish protocol conformance. |

The sanitizer run accepted 5794 of 170496 prefix replacements, including
unchanged bytes and valid changes to timestamps and data. No sanitizer
diagnostic occurred with leak detection disabled. The 50000 route comparisons
agreed. These are finite observations. The acceptance count is descriptive.

The fault script detected eight of eight injected changes by assertion text:
exact-fit capacity rejection, skipped padding, a 33rd element, rejected equal
dates, rounded-down time, reversed ties, inclusive block end and accepted
duplicate routes. This checks specific assertions independently of the
sanitizers. It cannot detect missing requirements.
