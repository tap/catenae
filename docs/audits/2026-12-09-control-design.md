# Audit of the control input's design

2026-12-09. The maintainer asked for an adversarial audit of the design of the control input and
of events: `docs/design/control.md` and its sketch `docs/sketches/control/` (the model, the
skeleton over the library's kernel, the counts on five targets), all at `b30334f`. Five
independent reviewers each read it through one lens (the contract in C++; the numerics;
fixed point and the filter's states; conformance with the library and the plan; the evidence
and the premises), each told that the model and the skeleton were the author's and proved little
by agreeing with him, and each required to verify a claim before reporting it: by a derivation,
by a program of their own, by compiling against the library, by counting on a target. The lead,
who wrote the design, then re-ran what stands behind every major finding with programs of his
own, which are `docs/sketches/control/audit_checks.py` and the one-file programs under
`docs/sketches/control/audit/`; a line quoted below as *lead:* is that file's output, and its
section is named. The reviewers' programs were under the session's scratch directory and do not
survive it.

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of
the design. The document is not revised in this change: the choices in the last section are the
maintainer's, and it is revised by them.

## Result

64 findings. The shape the maintainer settled stands: a control is a typed port beside the
audio, one value a frame, in a unit; the chain's entries can take it in C++17 at no cost to a
chain without one; the tangent's fit is the right form and its `float` and fixed-point figures
hold over every word; the clamp does what S32 says; the kernel under a moving control saturates
and returns; and every instruction count the document quotes reproduces to the instruction on
all five targets ("What held", below). What does not stand is in three places.

**How a control reaches a stage that is not a direct member of the outermost chain.** The
document says a stage is found "wherever it is" and that a chain inside a chain carries its
controls; the library finds a stage among a chain's direct members only, nothing says how a
holder states the controls inside it, and because the held form of `run` is the stage
contract's own `run`, a holder that knows nothing of controls compiles around a controlled stage
and runs it with its control silently held.

**What a fixed-point `make()` accepts over a range.** The proposed count, at a range's two ends
and two points to the octave, raised by 1/32, accepts a design that the library's own `make()`
refuses at a corner inside the range. A state's sum of magnitudes has narrow peaks where the
corner is a small fraction of the rate, 10.8 % high at a quarter of it, and the model's grids
stepped over them. This is one of the six things section 11 says would stop the work. A second
of the six is met as well: `tools/tablegen`'s present route cannot write the `double` table as
the same text on every host.

**What the document says of its own evidence.** The model's "hardest control" was a one-frame
greedy search, and a real search passes the hardest steady `g` by up to 7.5 %; the Limit for a
control that does not move quotes two mild corners where others are three to six orders worse;
the port and the extra channel "cost the same" only because the two forms were not given the
same work.

| Severity | Count | Meaning |
|---|---:|---|
| major | 16 | a claim that does not hold, a bound that fails, a promise the design cannot keep, or a part of the plan the design changes without saying so |
| minor | 34 | a real point with a small fix or a narrow reach |
| note | 14 | recorded so the record is whole |

Nothing found reopens a settled point's intent. Six of them need their wording, or what they
rest on, decided again (S22, S26, S28 with S29, S30 and S31's Limit), and seventeen choices are
the maintainer's (the last section).

## Major

### The contract in C++

**1. A stage inside a holder is not found from the outer chain, so 3.4's lookup and 3.9's
"carried" cannot both hold.** The call names a control by its stage, `control<cutoff,
unit::frequency>(c)`, "found as `stage<T>()` finds it" (3.4), and 3.9 has a chain inside a
chain, `steady` and `named` each carry a control "wherever it is". `stage<T>()` looks among a
chain's direct members alone (`chain.h`, `answering<T, Stages...>`; CAT-CHAIN-016). The pipe
flattens `a | (b | c)`, so the case arises with `with_block<N>(...)`, a named chain, `steady` and
`oversample`. The lookup the design needs is not defined, and 4.1's events have the same gap.
*Lead (`lookup`):* a stage named `cutoff` is found in `gain | (named | gain)`; in `gain |
with_block<16>(named | gain)`, `gain | steady{named | gain}` and `gain | name<section>(named |
gain)` the compiler says "catenae: stage<T>(): this chain has no stage of type T, and none named
T".

**2. Nothing says how a holder states the controls inside it.** 3.2 gives a stage
`using controls = control_list<...>` and "at most one control of each unit", checked when the
traits are formed. A chain is a stage, and a nested chain with two swept filters is then a stage
with two frequency controls: by 3.2 it does not compile, and by 3.9 it is "carried". The same
missing mechanism is what `parallel` and `planar_section` need in order to refuse, and what the
outer chain needs in order to know which of the call's controls go inside. *Lead:* by reading;
3.2 and 3.9 at `b30334f` say no more than is quoted.

**3. The held form is the stage contract's own `run`, so a holder that is not taught runs a
controlled stage with its control silently held; and "declares nothing new" reads a capability
from a missing member.** 3.2's second form, "every control held", is the four-argument `run`
every holder calls. 3.9 teaches `parallel`, `planar_section` and `steady` to refuse; it does not
list `agc`'s weighting, `feeding`, `fed_by` (two of the six checked entries, which call
`chain.process` with four arguments), `oversample`, the public `chain_body::run`, the harness's
driver, or a wrapper a reader writes. "Forgetting one does not compile" (3.4) is true of the
chain's checked entry alone. And `stage_traits<T>::controls` is "empty where none is declared",
where the rule is that nothing is inferred from a member that is missing (D10; `stage_traits`
asserts `is_in_place` and `has_exact_latency` declared even where false). *Lead (`holders`):* a
stage with both forms of `run`, inside `planar_section`, `steady`, `with_block<16>` and as
`agc`'s weighting: each "compiles; of 64 frames, 64 by the held form and 0 with a control".

**4. 3.5's rule is sufficient, not "exactly when", and whether a chain is accepted depends on
how it is spelled.** "The frames a stage sees in one step [are] the call's own ... exactly when
every stage before it is frame-synchronous and has a ratio of 1." After `up2 | down2` a stage is
handed the call's own frames, and the rule refuses it; `leaves_of` reads through `chain` and
`blocked_chain` only, so the same two stages inside a `named` are one leaf of ratio 1 and are
accepted. *Lead (`entry`):* `up2 | down2 | probe`, 200 frames in, the probe's steps 64 64 64 8,
the chain's own blocks; `chain<up2, down2>` has 2 leaves (`up2` at 2:1, and `down2` at 1:2 and not
frame-synchronous alone), and `named<pair, chain<up2, down2>>` has 1, at 1:1 and
frame-synchronous. The narrowing from
`PLAN.md` section 13's words ("every stage before it is frame-synchronous") to "and of ratio 1"
is right and is not stated as one.

**5. A joint between two ports that are not one type changes D6 and CAT-PORT-003, unstated; and
`control_port<S, Unit>` does not name what it carries.** 3.3's table joins a control port to a
plain port of one channel, and the reverse (S26). D6: "Two stages join when one's output port
and the next one's input port are the same type"; CAT-PORT-003 says the same; `joint` ends in
`static_assert(std::is_same<Out, In>::value, ...)` (`port.h`); the kinds of D17 do not join each
other today. The port's first argument is "the stage's sample type", and in fixed point the port
carries the unit's format whatever that is: `control_port<q15, unit::frequency>`, `<q31, ...>`,
`<q4_27, ...>` and `<q7_24, ...>` are four types for one port, which is why 3.3 compares "units
and sample types" and not types, and D29 has a fixed-point port name its Q format in its type.
The sketched port also lacks what every port has (`format`, `value_type`, `values_per_frame`,
`input_view`, `output_view`, which `chain.h` and `stage_traits.h` read of a stage's main ports,
and `octaves_to_frequency`'s main ports are control ports). *Lead:* by reading `port.h` 172 to
196, `PLAN.md`'s row for D6 and `requirements/port.sdoc`; section 10 lists five requirements
documents that gain and not `port.sdoc`.

**6. The C ABI's control row cannot be built as worded.** 3.11 adds a seventh kind of row,
`C(name, control, value type)`, after which "an entry's `process` ... takes one `const <value
type>*` more for each `C` row". The manifest is an X-macro list with no generator: each row
expands alone, and an entry's `_process` is declared by its own `X` row's expansion with a fixed
parameter list (`capi/catenae_c.h`, `CATENAE_C_DECLARE_CHAIN`). A seventh kind changes every
section's signature, `CATENAE_C_<NOTEBOOK>(X, J, M, D, P, R)`, against "No existing section
changes", and the texts that count six kinds (`PLAN.md` 7.5, CAT-CAPI-003,
`catenae_c_manifest()`, the notebooks' bridge). "The boundary check is the C++ entry's"
contradicts CAT-CAPI-005, "A wrong call is a status, never the handler": a control pointer with
no count cannot be checked, and a null one needs a status. The kind lands in pull request 1,
which has no notebook and so no row to test it. *Lead:* by reading `capi/catenae_c.h` 185 to 233,
`capi/catenae_manifest.h` 9 and `requirements/c_abi.sdoc`.

### What the decision reaches

**7. "One design type serves both" and "today's stage keeps its type, bits and cost" (S28, 6.1)
cannot both hold.** The design then needs `svf_design<S, Sections>` to carry the range as two
words of the control's format (6.4), the corner a held control rests at before any frame (3.6: a
design holds `g`, and a shelf's `g` is not its corner), and the shelf's factor (6.1). Today the
stage is exactly its design, so every uncontrolled `svf` grows by those words: in its
configuration, in each mailbox slot that carries a design and in each table in ROM. A pin breaks
(`tests/test_svf_design.cpp`, "seven words a section, the numbers and the ramp",
CAT-SVF-DESIGN-014), against S31's "D58's designer and its pins do not move"; the card's "264
bytes" and the C ABI's configuration sizes move, and `svf_double`'s capacity of 128 holds 96
bytes and four more doubles exactly. `from_table(rows, numbers, ramp_frames)`, the settled way
to a cheap fixed-point design, cannot state a range, a rest corner or a factor, and the document
never mentions it. *Lead (`facts`):* bytes of design and of stage, `float` one section 72 and
72, `double` 96 and 96, `float` four 152 and 152, `double` four 264 and 264.

**8. The key and the MIDI queue change the charter and the rule on threads, and the document
says the key does not.** S4 makes a key "audio, not a control", and 8.1 "a side port of audio.
Its own channel count, in the stage's own format ... short of `PLAN.md` section 2's stage with
two audio inputs", with no reason given. The plan: section 2 has "dynamics without a side chain"
in and "Stages with two audio inputs" out; D43 keeps such a stage out of the charter; and
section 13 names the key as a use of the *control input*, which is what made it short of two
audio inputs. 8.2's queue is "a primitive beside the mailbox" between an interrupt and the audio
thread, where two threads meet only through a junction or a mailbox (D19, D44), and a MIDI
parser is in no line of the charter. More widely, the document flags one addition to a contract
header (`sample_format.h`) as part of the decision; the design also changes `port.h`,
`stage_traits.h`, `chain.h`, `check.h`, `generator_traits.h` and `stage.h`, the rows D6, D10
with D35, D17, D29, D50, D55 and D58, and `PLAN.md`'s sections 2, 3.1, 3.2, 3.4, 7.5 and 13, and
lists none of them. *Lead:* by reading `PLAN.md` 111 to 125 and 1709 to 1718; `grep -n -i event
PLAN.md` finds nothing, so "section 13 leaves both open" is true of the control input and there
is no entry for events to point anywhere.

**9. S22's "no jitter", 4.3's "pays nothing, which is what S22 does with MIDI" and section 2's
reading of Puckette cannot all hold.** A packet stamped at frame s and applied at s + 64 with no
jitter lands inside the next call unless s is a multiple of 64, so it needs 4.3's split and its
price; applied at the block's edge it is free and has up to a block of jitter. The outline's own
question put it so. In Puckette's chapter the conversion that costs nothing is his first,
"fast-as-possible", of which he says the result may not be a good likeness when updates are
fast; the one with no jitter is his second, "nearest-sample". S22 as settled is the second,
delayed by a block; section 2 calls it the first. *Lead:* by reading the three passages and the
chapter's text as it was read for the design.

### The filter under a control

**10. The count over a range accepts designs that `make()` refuses inside the range.** 6.5: a
section's sum is "below the largest at any lower corner by at most 1.8 %", "the largest over a
range is above the larger of its two ends by at most 1.7 %", and a dense search "finds a sum
above that count's largest by at most 1.4 %". All three are wrong by a factor of six or more. A
state's sum of magnitudes has narrow peaks where the corner is a small fraction of the rate: at
a quarter of it the sum is 2Q exactly, and a reviewer's search at 1,920 corners to the octave
found the worst miss of two points to the octave 10.29 % at Q 100, 9.07 % at Q 25 and 4.28 % at
Q 4, 10.2 to 10.7 % in cascades at resonance 1, and 19.7 to 20.4 % for a morph cascade, whose
sum dips at a quarter of the rate. The model's grids (400 corners over twelve octaves, 120 a
range) step over the peaks. A denser regular grid does not help: 10.29 % is left at 32 points to
the octave. Counting also at the rate's fractions p/q inside the range, with a 64th of an octave
either side, leaves 2.92 % with q to 12 and 1.91 % with q to 24, by the same reviewer's measure.
This is section 11's fifth stop. *Lead (`range`):* the model's own sums at Q 93 are 148.801 at
0.2 of the rate, 186.000 at 0.25 and 173.106 at 0.26; the count of that range is of its two
ends, 173.106, raised by 1/32 178.515, against 180; the library's q31 `make()` accepts at 0.2
and 0.26 and refuses at 0.25; and the skeleton over the design made at 0.2, its control held at
a quarter of the rate, has each state at its limit of 180 full scales in 59,681 of 120,000
frames on that state's worst input. At Q 100 the sum at a quarter of the rate is 200.00 and at
most 186.68 a 16th of an octave either side.

**11. A control inside its range takes a state past the hardest steady `g`, by more than the
margin; the model's search could not have found it.** 6.5: "In none of the twelve does the
hardest control the model can make pass the hardest steady `g` of its range ... Nothing shows
that none can." The model's last column chooses, each frame, the `g` and the input's sign that
raise `ic1² + ic2²` most after that one frame. Its column is below the steady one in all twelve
rows, though a steady `g` is itself a control: a search that cannot find a case inside its own
space shows nothing by not passing it. Two reviewers ran value iteration over every sequence,
independently. The twelve hold (1.000 to 1.002 of the hardest steady). Other ranges do not: a
control that sits at the top of a range just under a quarter of the rate, with a few frames at
the bottom to re-phase, locks the resonance to a quarter of the rate, which the range excludes.
One reviewer ran that witness through the q31 kernel: at Q 97 over 0.42 to 0.49 of Nyquist,
where every steady corner is acceptable with the 1/32, it holds a state at 180 for 235 frames.
*Lead (`states`):* a ladder of one `g` returns the steady sum (2.884482 both ways); over 0.42 to
0.49 of Nyquist at Q 97, steady 172.03 and reached 182.09 (+5.8 %); over 0.46 to 0.498 at Q 100,
180.40 and 193.99 (+7.5 %); over 0.25 to 0.45 at Q 10, 16.78 and 17.28 (+3.0 %); each reached
value is the sequence run forward through the model's own `frame()`. 7.5 % is the largest found,
not a bound, and cascades, joints and q15 were not searched.

**12. A shelf's factor takes `g` out of the makers' bounds and, in fixed point, out of its
word; 6.2 and 6.4 do not stop it.** The stage takes "`g` times or over √A from the design's
gain" (6.1), and `make()` refuses "a range outside the designer's bounds (`svf_min_frequency`,
`svf_max_frequency`)" (6.2). The designer bounds the row's own `g`, which for a shelf is the
corner's times or over √A, 0.5012 to 1.9953 over ±24 dB; none of 6.2's three refusals looks at
it. A q31 high shelf of +24 dB at 0.1 with `highest_frequency` 0.49 passes 6.2 as worded, and at
the clamp's highest word its `g` is 63.49 where Q5.26 ends at 32 and the kernel's divisor and
reciprocal are written for `g` below 32. In `float` nothing overflows and `g` is twice the bound
the designer's range was measured for. A shelf also has one section, so 6.1's "one multiply a
section" and 6.3's "`Sections` multiplies" are one multiply. *Lead (`shelf`):* √A at 24 dB is
1.995262; the q31 `make()` accepts a +24 dB high shelf's corner up to 0.4801164 of the rate and
a +24 dB low shelf's from 1.9952e-04; the fit at the clamp's highest word is 31.8205, times √A
63.49; at 0.49 the product passes 32 from a boost of 0.195 dB.

**13. 6.8's Limit for "a control that does not move" quotes its two mildest corners, and
section 7's "with a control that carries `g` itself it is the designed filter" is not always
true.** The document: in `float` at most 2.38e-07 at 0.1 and 4.17e-07 at 0.4; in q31 "none at
0.1" and at most 25 of the last bit at 0.4; in q15 "none at 0.1". Three reviewers swept it. One
last bit of `g` is 4.7e-5 of the corner at 1e-4 of the rate, and at a resonance the phase moves
2Q times that. "None at 0.1" is a coincidence of that corner: the fit's word is the designer's
at about half of the corners from 1e-4 to 0.01 and at 4.9 % of those from 0.25 to 0.49, where
they are up to 296 last bits apart in a band, and 2,862 at the very top, which the model's own
`tangent` prints and the document does not quote. And under a control `a1` is two Newton steps
from the frame before's: from the designed `a1` at the designed divisor those steps give another
word at 285 of 1,980,033 pairs of `g` and `k`, a reviewer found, so even the designer's own `g`,
held, is not always the designed stage. 3.10's second check, "within the bound the stage's card
states", has no one number to use. *Lead (`held`):* one low-pass section, a sine at the corner
whose output peaks near 0.9 of full scale. q31 at 1e-4 of the rate: `g` designed 21083, fitted
21082; apart by 1.125e+05 of the last bit at Q 0.7071 (81.9 dB under the peak), 1.838e+06 at Q 10
(60.4 dB) and 6.507e+06 at Q 100 (46.5 dB, and that run had not settled in its 400,000 frames).
q31 at 0.1: the same word, the same output. q31 at 0.4: 26 at Q 0.7071. `float` at 0.1 and Q
100: 1.925e-05, 93.4 dB under. q15 at 1e-4 and Q 30: 78 of the last bit, 51.4 dB under.

**14. The latency's deviation, widened to the range's two ends, does not cover a band-pass.**
6.7, by S30: the latency is the nominal at the design's own corner, "its deviation widened to
cover the range's two ends". Where the nominal is taken at the corner it is equal at f and 0.5 -
f and least at a quarter of the rate, so two ends either side of a quarter cover nothing between
them. The five responses whose nominal is at DC or Nyquist are covered by their ends. *Lead
(`latency`):* the library's own designs. Band-pass, Q 10, 0.1 to 0.4 of the rate: 34.026 ±
17.925 at both ends, and 24.170 needed at 0.2581, 1.35 times. Q 50: 1.39 times. Q 10 over 0.05
to 0.45: 1.60 times. Low-pass and notch: 1.00.

**15. The `double` table cannot be written by `tools/tablegen`'s present route as the same text
on every host.** 6.3 has `tools/tablegen` write the tangent's coefficients, the `double` fit
"made in mpmath at 40 digits". The generator's route (`log_domain_tables.cpp`) solves the
Vandermonde system by elimination in the host's `long double`, whose own comment says the x87's
and aarch64's solves differ in a coefficient's 13th digit: harmless in Q2.30, not in a `double`
table. A reviewer ran that elimination in C++: the x87 gives 1 of 12 coefficients correctly
rounded, and a `long double` that is a `double` (MSVC, Apple arm64) gives 0 of 12 and a fit forty
times worse (161.59 of 2^-53). The `float` and Q2.30 tables are the same at every precision, so
pull request 3's `float` and fixed-point halves are untouched. This is section 11's third stop,
for `double`. *Lead (`table`):* degree 11 as doubles, the solve in 53 bits and in 64 bits: 1 of
12 coefficients are the 400-bit solve's; in 113 bits, 12 of 12. Degree 5 as floats: 6 of 6 at
each.

### The evidence

**16. "The two cost the same, within 1.2 %" (7.2) is not like for like, and 3.4 cites it for
what it does not measure.** The skeleton's `run`, the port's form, carries the ramp's
bookkeeping every frame; `run_extra_channel` has none of it. The ramp's branch and the extra
channel's interleave cost about the same, and the 1.2 % is the two cancelling. The design's
choice is not weakened, since the port is the cheaper; the sentence is wrong. And 3.4's "the
names cost no instruction: the sketch counts ..." cites workloads none of which goes through a
chain: they call the skeleton's `run` with raw pointers, with no `named`, no `control<T, Unit>`
and no slice a step. Nothing in the sketch counts what addressing or slicing a control costs a
chain. *Lead (`forms`), on the M4F, two channels of `float`, a call:* as recorded, the port
6,234.0 and the extra channel 6,297.0 (+1.0 %); neither carrying the ramp, 5,591.0 and 6,297.0
(+12.6 %); both carrying it, 6,234.0 and 6,940.0 (+11.3 %).

## Minor

| | Where | Finding |
|---|---|---|
| 17 | 3.7 | `chain_latency_before<T>` is "a constant" only where every stage ahead has an exact latency. A chain's latency is a run-time sum, and `biquad` and `svf` have none exact. *Lead (`facts`):* `has_exact_latency` is 1 for `fir` and `chain<delay, gain>`, 0 for `biquad`, `svf` and `chain<biquad, gain>`. |
| 18 | 3.9 | `steady`'s refusal message can never be the one printed: a stage with a control after a block stage is refused by 3.5 when the inner chain's type is formed, before `steady<>` is. The compile-fail case's `// Expect:` is 3.5's message. |
| 19 | 4.1, 4.2 | Events. The listing does not compile: `stage_state` is a static member of the chain, with no form in the namespace (CAT-CHAIN-020 gives `stage` and `apply_design` only). Section 4 has no table of holders, and a stage inside `planar_section` has `Ch` states. 3.7's point about alignment holds for events and is not said. "Any stage that declares an event" (4.2) stands beside "No new mechanism is added" (4.1): nothing declares an event. |
| 20 | 3.8, 6.8, 7.4 | "Once a frame" cannot be cited as the document has it. A requirement is cited by a test under `tests/`, and the ratchet is not one. The rows cannot show it either: in `float` the excess a channel (13.0) is under half a fit (28.2), so a row cannot tell "computed once, filtering dearer" from "computed twice in eight". 3.8 quotes two of the three counts; the third is 170.8 at eight channels. It is true by construction, and the frame-at-a-time loop is 44 % dearer a channel than the steady filter in `float` (42.8 against 29.8). |
| 21 | 3.4 | A control that overlaps the call's own buffers, with a chain that runs in place, is not mentioned: the stage would read a control the chain has already written over. |
| 22 | 3.4 | The entries leave four points open: a sixth refusal (a control given twice), a fixed block's count against a control's length at run time, the order of the checks, and one message for a wrong call, not a cascade of them. |
| 23 | S18, S26, 3.3 | "S18's chain compiles as written" is true of 3.3's quotation, which drops S18's last `\| filter`. By 3.3's third row the whole chain compiles with a mono filter and filters the frequency signal as audio, and does not compile with a stereo one. S18's last pipe is not a joint in this design until S34's part. |
| 24 | 6.2, S29 | `svf_spec` gains two members "beside `frequency`", and `tests/svf_reference.h` and `tests/test_designs.cpp` write the spec by position: placed beside `frequency`, a `q` of 0.9 becomes `lowest_frequency`; appended, the library's warning set refuses the seven-value initialiser. D58's row lists the spec's members and changes too. |
| 25 | 2, 3.5, 5.1, 6.3 | The plan's words the design departs from without saying so. The CS row says what the control carries "is measured by the ratchet before it is chosen", and S31 chose the fit from a sketch whose counts make no baseline. `PLAN.md` 3.3 says "Unit types for a spec's members are not decided", and `unit::frequency` is a fraction of Nyquist where every spec's `frequency` is cycles per sample, so the tag cannot type a spec's member later. |
| 26 | S24, 8.3 | The generators' amendment reverses sentences it does not name: D55's "what writes a signal and reads nothing" and "an oscillator whose pitch is a signal ... is a stage", the contract page's last paragraph, CAT-GENERATOR-001 and the glossary's row. 8.3 gives `generate` one form, and an `emit` after a stage with a tail runs during a flush, so a generator needs the held form too. |
| 27 | 4.2, 6.8 | Candidate requirements the trace cannot take. "A control at audio rate \| Limit \| ... Nothing is promised" has no boundary value a test could pin. "The dead band \| Limit \| CAT-SVF-006 stands" restates a requirement. 6.8 puts all of them in `svf.sdoc`, and the range, what `make()` refuses over it and what a controlled design reports are `svf_design.h`'s. |
| 28 | 10 | What section 10 does not name. Requirements documents: new ones for `unit.h`, `offset`, `octaves_to_frequency` and the tangent's table; `port`, `sample_format`, `check`, `gain`, `convert`, `log_domain`, `svf_design`, `c_abi`, `named`, `agc`, `feeding` and `fed_by` gain. Glossary rows for *port*, *joint*, *format*, *generator* and *key*. The umbrella. An image for the batteries of pull requests 1 and 2 (`catenae_tests` passed the M55's 2 MB at the audit level by 900 bytes). The table's `tablegen.*` check. A probe and a link gate for `octaves_to_frequency` in `float`, which is what holds "no call into the maths library". The cards' budget: `svf_design.h`'s is at 57 of 60 lines. And 8.4, a delay's time, has no step, where S34 defines the end as "everything section 10 lists". |
| 29 | 5.3 | `octaves_to_frequency` in fixed point is not "the log domain's exp2": `exp2_q4_27` rounds to Q4.27 and is 0 below 2^-28, and 5.3's table needs 1 at -31 octaves. It is a new function over the same polynomial, and `log_domain.h`'s card and requirements gain. |
| 30 | 4.4, 8.2 | "Losing nothing" beside "of a fixed capacity, never waiting, its overflow counted": a queue of fixed capacity that never waits loses what overflows, and the count is of what it lost. |
| 31 | 6.3, 2 | The tangent's fit is uncited: interpolation at the Chebyshev points and the rate 17 + √288 are the method section 2 cites Trefethen for, for the exp2 polynomial only. |
| 32 | 6.5, 6.7 | Two things said of requirements that they do not say. "With no input nothing grows (CAT-SVF-013), so the output only falls": the requirement is of `ic1² + ic2²`, and the output is a mix of nodes whose weights move with `g`. A reviewer ran the q31 kernel: a high-pass at 0.4, a constant then zeros, the control dropped to 0.001 a frame later, and the output rises 22.1 dB. And CAT-SVF-027's return is for a design that does not move. |
| 33 | words | *control* has two senses in the repository already (a compile-fail case's control, which 3.9 itself uses; `filter_sweep`'s control thread). "The design's own `frequency`" (3.6, 6.2, 6.6, S30): a design holds `g`. `unit::level` is signed and the glossary's *level* is a magnitude. "The rows between two designs are no design" is `ramped_biquad`'s limit, not D58's. |
| 34 | 6.5 | As worded, `make()` raises every fixed-point count by 1/32, and 6.2 makes a spec with no range a range of one point: the accepted set's edge moves, against S31. *Lead (`margin`):* 176.2 full scales raised by 1 + 2^-10 is 176.37, by 1 + 1/32 181.71, and the limit is 180. A range of one point has to be counted as today. |
| 35 | 5.3, 6.3 | Several "within" figures are of samples, and over every word they are larger. Fixed-point octaves: 15.64 of q31's last bit, not 14.34 ("every word of the top octave" was every 997th). `float` octaves: 1.867e-04 cents, not 1.7e-04. The fixed fit above a quarter of the rate: 20.28, not 17.67. `float` at degree 4: 5.04, not 4.6, so "degree 5 is where the polynomial stops being the error" is true of fixed point (2.21 and 58.01 at degree 4), which the sentence does not quote. `double` at degree 11: 4.33 of 2^-53 over its own range, not 3.3 over 5,001 points of `float`'s, and degree 10 is no worse (4.22). The `tan` rows are the host's libm, not newlib's. The headline figures hold: 4.6 in `float` at degree 5 over every `float`, 1.05 in fixed point to a quarter of the rate over every word. |
| 36 | 5.3 | `octaves_to_frequency` in `float`. It returns exactly 1.0f for the 54,525,952 floats from -8.94e-08 up to 0, outside S7's [-1, 1), and with "an o at or above 0 gives the largest value below 1" beside that it steps down at 0. The skeleton that was counted returns 1.0f at and above 0 and for a NaN, which through the clamp takes a filter to its highest corner where the document's rule takes it to its lowest. A large negative o, an infinity and a subnormal result are not stated, and the whole part by a cast is undefined for a NaN. |
| 37 | 5.3, 6.3 | In `double` the octave stage is right to 5.7e-09 of 2^o, the degree-5 polynomial's own error, and sits ahead of a tangent held to 4e-16. A `double` chain is then the reference for the `float` chain by a factor of 19 only. |
| 38 | 6.4, 6.5, 6.7 | The clamp's words. How the spec's range, a `float` in cycles per sample, becomes two q31 words is not said, and the author's two programs differ (429,496 and 429,497 at the lowest; 41 words apart at the highest). At the lowest word the fit gives 21,082, the makers' lower bound with no word to spare. `make()` should count and report at the fit's words of the clamp's words, not at the designer's `g` there, which is another word. |
| 39 | 6.6 | A shelf's factor is not among the words 6.6 ramps, so a change of a shelf's gain under a control steps the corner while the mixes ramp. Two reviewers disagreed on whether it is heard, and both were right at their corners. *Lead (`shelf_ramp`), -12 to +12 dB over 4,800 frames:* at 0.01 of the rate with a sine at 0.002, the output's largest second difference over the steady signal's is 29.1 with the factor stepped and 1.1 with it ramped for a high shelf, 3.5 and 1.0 for a low one; at 0.2 of the rate, 1.0 to 1.2 either way. |
| 40 | 6.3 | The fixed-point fit is biased low by half a last bit (mean -0.506 to a quarter of the rate), each product and the quotient being floored. Rounding the quotient, one addition, brings it within 0.551 with no bias, and the fit's word is then the designer's at 98.7 % of corners from 1e-4 to 1e-3 where it is at half of them now. |
| 41 | 6.6 | "The new design's range takes effect at once" beside the old design's `k`. A reviewer's case: an old design of Q 100 over a range to 0.2, a new one of Q 0.7071 over a range to 0.49, the control asking for 0.49 throughout: the largest state is 305.8 full scales over a ramp of 4,800 frames where today's stage, its `g` ramped beside `k`, reaches 31.7. |
| 42 | 6.5 | `a1` under a control is up to 1.25 of Q1.30's last bit below the quotient, not CAT-SVF-029's 1.2, over about 105 million frames of a reviewer's; by derivation about 1.254. It is never above. |
| 43 | 6.7 | "The tails and the residue: the largest at any of those points" is not true of the `float` residue, which near the deadbeat row (Q 0.5 at a quarter of the rate) is 90 times the counted points' (4.72e-34 against 5.24e-36). In q31, q15 and `double` the largest is at a counted point. |
| 44 | 6.5 | Three cells of the table of octaves a second are the search's ceiling: the model brackets the ratio of `g` a frame in 1 to 2. With the bracket opened they are 160,804, 201,869 and 52,730 where the table has 47,999 twice and 47,932. The table is of a rising control; falling, the limits are higher. |
| 45 | 11 | The last stop, "costing a channel more than the ramp does today, which the skeleton does not", is already met by the skeleton on the M55 in `float`: 42.3 a channel against the ramp's 41.0. |
| 46 | 4.3 | "About 125 to 245 instructions a stage" is one split point of two chains divided by their stage counts. Over eight split points on the M4F a reviewer counted 180 to 418 added for three stages and 943 to 1,287 for six; the second three stages add 763 to 1,030 where the first add 180 to 418, so a stage is not the unit. The M4 without an FPU (66 and 542) is left out. |
| 47 | 7.4 | "A control costs less than a ramp does today, at every channel count on the Cortex-M cores, in `float` and in q31" is false on the M4 without an FPU in `float` at all three counts (2,657.4 against 2,559.1 at one channel). The ramp's row includes a ramp's start in every call, 2.3 instructions a frame in `float` and 11.8 in q31, and the control's rows do not go through a chain. The conclusion stands on the three cores with an FPU. |
| 48 | 6.5, 7.4 | "The sketch's fast control costs 17 to 30 instructions a section a frame more than its slow one" is given as the division's cost, and the same pair has the opposite sign at eight channels. Counted apart on the M4F by a reviewer, the quotient and one step cost 31 more than two Newton steps, so the figure is about right there and the document has no measurement that says so, on any key. |
| 49 | 7 | "Within 5.1 %" of the M4F's: no command prints it, and from the records it is 5.0 % of the M4F's or 5.3 % of the M4's. |
| 50 | 2, 8.2 | M2-104-UM's section numbers. 7.2.2 has the 16 bits and the tick; that devices negotiate the timestamps is section 4, and that they cannot be translated to a MIDI 1.0 byte stream is 4.1.1, which also says a translator "may generate JR Timestamps based on the time of reception", which bears on 8.2 and is not mentioned. |

## Notes

| | Where | Note |
|---|---|---|
| 51 | 3.6 | With a control a `flush` adds 861 bytes of code against 275 without (x86-64, `-Os`, a reviewer's prototype of the entries): the held form is a second body of the stage's loop. |
| 52 | 3.10 | Harness checks 2 and 4 are not generic: each needs to know what the stage's control means. Check 3 is where the held form is defined, and whether a flush before any frame rests at the fit of the rest corner or at the design's own `g` decides it against S31's Limit; the document does not say. |
| 53 | S20, S29 | S20 still reads "In fixed point". S25 says it amends S13; S29 does not say it amends S20. |
| 54 | 1, 2 | "Three of T2's four costs fall": T2's first is "a control beside fixed-point audio, or at another rate", and a control at another rate is out of scope, so it is three less half of one. |
| 55 | 6.3 | The integer fit is defined only inside the clamp: below c = 32,768 the divisor is 0, and above 2,104,774,717 the quotient passes 2^31. Inside it the smallest divisor is 170,080,545 and the largest quotient 2,135,440,702; the function should assert both. On a Cortex-M4 the "division of 64 bits by 32" is a call of `__aeabi_uldivmod`. |
| 56 | 6.5 | Under a control the words' damping reaches 3.74 % from `k a2` at Q 100, at a corner of 0.4999, where CAT-SVF-DESIGN-012 quotes 1.73 % over the battery's designs. The makers' line is 12.5 %, and nothing is refused: over every `float` c at four values of `k`, none. |
| 57 | 5.3 | "-33 and below: 0" hides that every word below -32 is 0. |
| 58 | 7 | Numbers that are printed only after arithmetic the document does not show, each checked and right: 125 to 245, "two to four times", "seven times", 67.4, 17 to 30 and 118, 13, 49, 18 and 61, 28.4 and 88.3. With no command: 1.33 ms, the designer's bounds, 180 and 45. |
| 59 | 6.5 | "At most 5.04 times" is the largest over the model's 84 ranges, not a bound (another seed gives 5.06). Timed on the host with the library's `make()`, a q31 range costs 3.3 to 3.9 times its longest point. A `float` or `double` `make()` over a range has no cost stated: 26 points are 17 to 23 designs. |
| 60 | sketch | The README and the model: `double` needs mpmath, where the docstring says "numpy and nothing else"; `model.py` with no argument also rewrites `control_tables.h`; `count.py` runs four emulators at once. |
| 61 | 7.3 | The slow control keeps c at or below 0.25, so `g_tan_f32`'s 74.1 is `tanf` on its cheapest path, never the reciprocal's branch. `tan` is undercounted, which favours the document's conclusion. |
| 62 | 2 | Brandt's 4.2 places impulses where the slave resets; the band-limited step is 6.1 and the MinBLEP 6.3. "Sections 4.2 and 6.3" is fair taken together. |
| 63 | 6.7 | A practical tail after a control has moved is 120 dB below the states where the control stopped, which were made at other corners (30 dB apart across `float`'s range at Q 100), not below what the held corner's own filter would hold. The exact tails are unaffected. |
| 64 | S23 | "32-bit values that a q31 control takes without loss" is true word for word only if an unsigned controller is mapped onto the bipolar range; as a value on [0, 1) q31 holds 31 bits. Not checked further. |

## What held

- **The entries.** A reviewer's prototype of the chain's entries with trailing controls builds in
  C++17 with GCC 13 and Clang 18, leaves today's calls unchanged, reaches each of the five
  refusal messages, and costs a chain without a control nothing: no byte of state or workspace
  and no instruction. `flush` needs no change. Check code 10 is free. `named` carries, since it
  derives from its stage.
- **3.5's rule as a sufficient one.** No stage that is frame-synchronous at ratio 1 was found to
  hand the next anything but the call's own frames; `steady` from outside is 1:1 and hands its
  inner configuration the call's frames a piece at a time; `up2` is frame-synchronous at 2:1 and
  rightly refused.
- **The rules.** Nothing proposed needs C++20, an exception or the heap. The names follow the
  naming rule and shadow nothing. The sample type is first in every new template, and a value
  parameter with a default has `biquad_overflow`'s precedent. One new boundary code where a
  caller's buffer enters; the clamp is behaviour, not a check. An event is `const` on the
  configuration and acts on the state. The largest design has room for new words under the
  mailbox's limit. Lengths are in frames throughout.
- **The tangent's form.** R(u) = tan(π√u/2)(1 - u)/√u is analytic in u, its nearest pole at u =
  9, and an interpolant's error falls by 34.0 a degree against 17 + √288 = 33.97. A reviewer's
  own coefficients agree with the sketch's to 1e-13 and are the same six Q2.30 words.
- **The fit in `float`:** within 4.608 of 2^-24 over every one of the 103,693,263 floats of the
  range, 4.636 with Horner's steps fused. **In fixed point:** within 1.050 of the last bit to a
  quarter of the rate over every word, never falling from one word to the next over all
  2,104,104,521, every intermediate inside its word; the skeleton's function and the model's
  give the same word at every one.
- **Every frame's `g` and `k` is damped as the makers ask**, shelves apart (finding 12): in
  `float` over every c at four values of `k`, none refused, with contraction off and on; in
  `double` over 10 million pairs; in fixed point over 60,001 values of c by 33 of `k`, `a1` by
  the quotient and by two Newton steps from a seed 1/256 away on either side.
- **The clamp** gives the range's lowest for both NaNs, minus infinity, zeros, negatives and
  subnormals, and its highest for plus infinity, 1 and 2, in `float` and `double`.
- **The octave stage in fixed point** never falls over every word of 34 octaves, is within
  1.032e-04 cents over the top eight and 0.1056 over eighteen, and each row of its table of ends
  is right.
- **5.1, every figure**, recomputed in mpmath.
- **The kernel under a moving control.** No state passes 180 full scales in q31 or 45 in q15
  under a new control every frame, a 7 Hz sine or the two ends by turns; with zeros in and the
  control still moving the output is 0 within 29,363 frames. The reciprocal is never above the
  quotient and does not accumulate over 4 million frames. q15 below its lowest corners shows no
  control feedthrough.
- **The tails with the control held between counted points**, in `float` under flush-to-zero:
  the output is last above the residue at 0.93 to 0.97 of the reported tail.
- **6.5's twelve cases**, over every control sequence: 1.000 to 1.002 of the hardest steady `g`.
- **Every count.** 45 of 45 scenarios on each of the five targets reproduce in mean, worst call
  and checksum; every cell of the tables the document quotes from them is what `table.py`
  prints; every model section prints what the document quotes (findings 35 and 44 apart). The
  sketch's build is the ratchet's in effect, the README's reason for the `float` checksums
  holds, `exp2f` is `powf` on the M4F and the M33, and Hexagon has no divide.
- **The sources.** The quotations of Puckette, Brandt and M2-104-UM are word for word, and each
  fact taken from them is there (findings 9, 50 and 62 apart). T1, T2, T3 and T12 say what the
  document says they say. Every requirement, decision and section cited exists and, findings 29
  and 32 apart, says what it is cited for.

## Not checked

Cascades, joints and q15 under a moving control chosen to be the hardest: the searches are of
one section in the double model, and one witness through the q31 kernel. The lead confirmed
finding 11 in the double model only. The variants of findings 16, 46 and 47 on the M55 and
Hexagon: they were counted on the M4F, and two on the M33. newlib's `tanf`, which the targets
link and no reviewer could run for accuracy. What a consumer's `-ffinite-math-only` does to the
clamp's `!(c >= low)`: GCC 13 on x86-64 kept it. The cost of a ranged `make()` on a target: host
timing only. Whether a tail is reported short at a range's lowest end, where the designer's word
and the fit's differ by one. The UART's battery under `qemu-system-arm`. The MIDI 1.0 Detailed
Specification, which the design does not cite. Anything of the later parts (8.1 to 8.5) beyond
what the document says of them.

## What is the maintainer's

Each with the lead's recommendation, and numbered on from the design's Q20. None is acted on in
this change.

| | Choice | Recommended |
|---|---|---|
| Q21 | **The held form's name, and whether `controls` may be missing** (3, 2). | The held form is not `run`: a controlled stage has the form with its controls and a second of another name, so a holder that knows nothing of controls does not compile around it. `controls` stays optional, stated as the exception to D10 it is: with the held form renamed, a missing list can no longer hide a control. |
| Q22 | **How a holder states its controls, and how far the lookup reaches** (1, 2). | A holder publishes the controls inside it with the stages they belong to, composed as arrival numbers are; `control<T, Unit>(c)` is found through that list. `stage<T>()` and CAT-CHAIN-016 do not change, and an event is spelled through each holder, as a design's setter is today. "At most one of each unit" is a rule for a stage that runs, not for a holder. |
| Q23 | **3.5: the rule as worded, or exact on the composed prefix** (4). | The rule as worded, said to be sufficient, with `leaves_of` reading through `named` so that a spelling does not change the answer. `up2 \| down2 \| stage` is refused; `steady` and `oversample` are one leaf by their own contract. |
| Q24 | **`agc`'s weighting, `feeding`, `fed_by`** (3). | Each refuses a stage or a chain with a control, with its own message, in 3.9's table. A junction that carries one waits for S34's document. |
| Q25 | **The port's type, and D6** (5). | `control_port<Format, Unit>`, its first argument the format it carries, with an alias from a stage's sample type; a joint of two control ports is `is_same` again. S26's two rows with a plain port are stated as the amendment of D6 and CAT-PORT-003 they are. |
| Q26 | **Where the range, the rest corner and the shelf's factor live** (7, 24). | A second design type that holds an `svf_design` and what the control needs, as `ramped_biquad_design` holds a `biquad_design`, made from `svf_spec` and a range of its own aggregate. `svf_design`, its pin, the C ABI's sizes and `from_table()` then do not move and `svf_spec` gains nothing. It rewords S28's "one design type" and S29's "the spec names the range". |
| Q27 | **The C ABI's row** (6). | A chain row of its own kind that carries its controls' value types; each control's pointer comes with its count; a null or a wrong count is a status. It lands with the first section that uses it, in step 3, and the decision names `PLAN.md` 7.5, CAT-CAPI-003 and the bridge. |
| Q28 | **The key, the MIDI queue, and what gets a design of its own** (8, 26). | S4 stands. Steps 5 and 6 each get a design document and a decision of their own, which reword the charter's two lines with D43, and D19 with D44; this decision amends neither and says so. The generators' amendment stays in this one (S24) with the sentences it replaces listed, and `generate` gets the held form. |
| Q29 | **S22: no jitter, or the block's edge** (9). | No jitter, as settled: a packet is applied at its stamp and a block, which splits the call, and the MIDI part carries the split's price. 4.3's last sentence goes and section 2's mapping is corrected. |
| Q30 | **What a fixed-point `make()` counts over a range, and what acceptance promises** (10, 11, 34). | Count at the two ends, at two points to the octave and at the rate's fractions to 24ths inside the range with a 64th of an octave either side, its cost measured in the model before it is fixed. A range of one point is counted as today; a wider one keeps the 1/32. Acceptance promises no saturation at any steady corner of the range. Under a moving control the card states a Limit: a state can pass the steady worst case, by 7.5 % in what was found and by no known bound, where the kernel saturates and returns, with the witness as its test. Section 11's fourth and fifth stops are reworded to match. |
| Q31 | **The shelf** (12, 39). | `make()` refuses a range either of whose ends, times the factor, leaves the makers' bounds of `g`, and the card says a shelf's widest range is narrower by √A. The factor is a ramped word. |
| Q32 | **The Limit for a control that does not move** (13, 40). | S31 stands. The Limit is stated as the corner's error, with the output's consequence at stated designs, the worst Q the test runs among them; 3.10's second check takes its bound from the design. The fit's quotient is rounded, and a frame keeps the frame before's `a1` where the divisor did not move, so that the same `g` is the same filter. |
| Q33 | **The tangent's tables, and `double`** (15, 35, 37). | All three tables come from one Python generator over mpmath in the notebooks' pinned environment, with `--check` in CI, as the near-linear third-bands' rows do. Degree 10 in `double` unless the exhaustive measure separates it from 11. The octave stage in `double` gets a polynomial of `double`'s worth from the same generator, since `double` is the golden model. |
| Q34 | **The latency over a range** (14). | Widened over every counted point, and over a quarter of the rate where the range holds it. |
| Q35 | **A new design's range during a ramp** (41). | The stage clamps to the intersection of the two ranges until the ramp lands. |
| Q36 | **`octaves_to_frequency`'s ends in `float` and `double`** (36). | The result is clamped to the largest value below 1; a NaN gives a NaN; the table of ends gains rows for `float` and `double`; the cost is counted on that. |
| Q37 | **How "once a frame" is seen, and the CS row's "by the ratchet"** (20, 25). | Once a frame is a requirement pinned by a test, a fixture that counts what it derives; the ratchet's rows are its record, not its proof. Step 3 opens with the ratchet's measurement of the fit against `tan`, so the CS row stands as it reads. |

The rest are corrections the design document owes without a choice: the constant that is not
one (17), the message that cannot fire (18), the events' listing and its table of holders (19),
the entries' open points (21, 22), S18's last pipe (23), the plan's words (25), the candidate
requirements (27), what section 10 names (28), the fixed-point octaves' own function (29), the
queue's wording (30), the citation (31), the two requirements misread (32), the words (33), the
sampled figures (35), the clamp's rounding (38), `a1`'s figure (42), the `float` residue (43),
the table's ceiling (44), the counts' wording (45 to 49), the section numbers (50), and the
sketch's faults: the greedy search (11), the two forms' unlike work (16) and the skeleton's
`octaves_fit` (36).

## What this does to the plan

The seven steps stand, in their order. The first grows: a holder's published controls and the
lookup through them (Q22), the port's form and D6's amendment (Q25), the held form's name
(Q21), and every holder's refusal (Q24); the C ABI's row leaves it for step 3 (Q27). Step 3
cannot start from section 6 as written: Q26 and Q30 to Q35 are decided first, in the model, and
the model's search and its grids are replaced before any number of 6.5 is quoted again. Steps 5
and 6 wait on decisions of their own (Q28). Of section 11's six stops, two are met on paper (the
count over a range, and `tablegen` for `double`), one is met by the skeleton already on one
target (45), and one needs new words (Q30); the list is rewritten with the document. A response
file says what was done for each finding once the maintainer has chosen.
