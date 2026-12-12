<!-- Copyright 2026 Timothy Place -->

# The key: its design

**Status: a draft, of 2026-12-11, filled in over a sketch the same day, audited the same day
(`docs/audits/2026-12-11-key-design.md`) and revised by the maintainer's answers to it and by
every finding (`docs/audits/2026-12-11-key-design-response.md`). The maintainer decided it the
same day: it is D65, *A key*, numbered when it lands. Its first two pull requests, the detector and the key's port, are written; the keyed stages and
the pages are not yet in the library.** This is the design of
a *key*, a second audio signal a stage reads beside the audio it processes and does not output.
`PLAN.md` section 13 defers it ("short of [a stage with two audio inputs] a key, a side port of
audio for a compressor or the leveler"), section 3.5 leaves "a gain keyed by a second signal
(ducking, a de-esser's split)" undecided, and D61 left it a design and a decision of its own
(`docs/design/control.md`, S4, S42 and 8.1), with room made for it: the call's form of 3.5, the
list of 3.3 and the rule of 3.6.

Section 1 is what the maintainer settled on 2026-12-11: K1 to K12 before anything was written,
K13 to K20 his answers the same day to the eight questions the outline put to him, K21 to K23
his answers to the three that filling it in raised, K24 to K30 the seven choices the draft
had made that he kept, and K31 to K37 his answers to the seven the audit of the same day put to
him (`docs/audits/2026-12-11-key-design.md`, its Q12 to Q18, each as recommended). Sections 2 to
8 are the design, each choice he made marked with its row, as (K6). Section 9 says what is open,
section 10 what the draft decides that no answer covers, and sections 11 to 13 the pull
requests, what would stop the work, and what this design has not done. Its pull requests are
section 11's, a part of CC, the first of them the detector. Where this document and `PLAN.md`
disagree, `PLAN.md` is right; where it and `control.md` disagree, that document is right, since
its contract is built and this is not. No contract header has changed yet.

D64, accepted the same day after K37, renamed four things and changed no behaviour, and sections
2 to 13 are in its words: what one call passes is a *buffer*, a stage that takes its input a
group of frames at a time a *segmented stage*, a buffer whose count of frames is in its type a
*fixed extent*, the most frames a chain hands its stages at a time its *chunk* (`with_chunk<N>`,
and `agc`'s fourth argument `Chunk`), a factory `from_spec()`, `inject` `overlay`, and the guide's
`strip` `channel_strip`. Section 1's rows, the audit and its response, and the sketch, all
written before it, keep their words, read through D64's list.

It is written over `main` at `9fbf50b`, the oscillator's first two parts landed. Each number comes
from a throwaway sketch, `docs/sketches/key/`, whose `README.md` gives every command in full. In
this document a name in parentheses is the program that prints the number beside it:

| Written | The command |
|---|---|
| (`host_check`), (`chain_check`), (`harness_check`) | `build-key/host_check`, `build-key/chain_check`, `build-key/harness_check`, built as the sketch's `README.md` says, against a checkout with `key.patch` applied |
| (`length_check short`), or another case | `build-key/length_check short` |
| (`measure duck`), or any other section | `build-key/measure duck` |
| (`refusals`, case n) | `docs/sketches/key/refusals.sh /tmp/keyproto build-key`, which prints every message a case gives |
| (`table` n), a table by its number | `python3 docs/sketches/key/table.py`, over `counts_<key>.json`, which `count.py` wrote under QEMU |
| (`battery`) | the library's own CTest battery, built over the checkout with `key.patch` applied |
| (`patch`) | `git -C /tmp/keyproto diff --stat`, in the checkout with `key.patch` applied |

A count is of instructions a stereo frame, the mean over 200 calls of 64 frames, on the M4
without an FPU, the M4F, the M33 and the M55; Hexagon was not counted (section 13). It is the
sketch's, of stages written over the library's kernel and not of the library's own, and no
baseline is made from it. Every workload reads one input, and a key is drawn from it outside the
count, so that a keyed compressor or expander writes its unkeyed self's bits: on every key the
sketch's unkeyed compressor and expander give the library's checksums, each keyed stage whose
key reproduces its input's detection its unkeyed self's, and a keyed stage in a chain the bare
stage's (`table` 5). In this document a *key* is the second signal; the targets counted are
named by their cores.


## 1. What was settled on 2026-12-11

| | Settled |
|---|---|
| K1 | The key serves four uses: ducking by another signal (a voice-over pulling music down, a kick making a bass pump); detection of a filtered copy of a stage's own input (a de-esser, compression that listens to one band); a gate keyed by another signal (an expander opened by a kick); and the leveler moved by another signal's level. |
| K2 | And it leaves room for a fifth, a vocoder: a modulator and a carrier. The key is defined as a second audio signal a stage reads and does not output, so a vocoder's modulator is a key on a stage whose audio is the carrier. This document shows that a vocoder fits; the vocoder itself is built by a design of its own. |
| K3 | An outside key reaches its stage as a side port given at the chain's call, beside the audio, as a control is: `process(st, ws, in, out, key<compressor<...>>(k))`. It is not channels of a wider input port. |
| K4 | `compressor` and `expander` take a detector stage as a type, as `agc<S, Ch, Weighting>` takes its weighting, so a de-esser and compression that listens to one band need no second signal. The detector stage filters whichever signal the stage detects, its own input or its key. |
| K5 | The stages that take a key are `compressor`, `expander` and `agc`. `limiter` does not: a limiter guards its own output. |
| K6 | A key has a channel count of its own, in its type. The stage reduces it as its detector reduces its own input: `compressor` and `expander` the largest magnitude across the key's channels, `agc` each channel weighted before its mean square. A mono key on a stereo bus is the usual case. |
| K7 | A key is in its stage's own sample type. A key in another format is converted in the chain that makes it. |
| K8 | A keyed stage is a type of its own, and a chain that holds it is called with its key or does not compile, as a controlled stage must be given its control. An unkeyed stage is the stage as it is today, its bits unchanged. |
| K9 | A key enters by a control's rule (`control.md` 3.6): every stage ahead of its stage is frame-synchronous and of ratio 1, checked when the chain's type is formed. A latency ahead is the caller's to match, read from `latency_before<T>()`. The chain inserts no delay. |
| K10 | The keyed stages come in every format each stage has: `float`, `double`, q15, q31 and Q4.27 for `compressor` and `expander`, and the leveler's. |
| K11 | A key passes through holders as a control does: `named` and `steady` carry it; `parallel`, `planar_section`, `oversample`, `agc`'s weighting, `feeding` and `fed_by` refuse it, each with a message of its own. |
| K12 | The key is a part of CC, by a design document and a decision of its own, its pull requests listed in CC's row after the oscillator's. |
| K13 | A stage takes at most one key. Every use in K1 and K2 has one second signal, and a key of several channels (K6) carries a stereo or surround one. |
| K14 | `run` takes the key after `out` and before the controls: `run(st, ws, in, out, key, controls...)`, a stage's signals before its parameters, the controls last as D61 has them. |
| K15 | A key whose length is not the call's frames times its channel count is refused at the boundary by a check of its own, `check::key_length`, its code the next after `control_length`'s 10, with a status of its own in the C ABI. |
| K16 | In a flush a keyed stage's key is silence, zeros as the flushed audio is, so a compressor's gain releases toward its rest and a keyed gate closes. A keyed stage has no held form. |
| K17 | A compressor's or an expander's detection is one parameter of its type, `compressor<S, Ch, Detect>`, which says what is detected and through which stage: `detect::input<>` (the default, today's type and bits), `detect::input<Filter>`, `detect::key<K>` and `detect::key<K, Filter>`. |
| K18 | A keyed `agc`'s design weighs the key's K channels: it is `agc_design<S, K>`, its power's scale following the count it sums, so a key's channel can be left out as an input's can today. |
| K19 | The C ABI has an eighth kind of row, a chain whose stage takes a key: the key's values and its count after `written`, then any controls as the seventh kind has them. The seventh kind is left as it is. |
| K21 | A detector's filter may have a latency. The detection is then late by it, and the stage's card states it as a limit; a short FIR high-pass is a common de-esser's filter. |
| K22 | `agc`'s weighting written alone, as every `agc` is written today, stays a spelling of `detect::input<W>`, so no `agc` changes its type; the library's own pages write the `detect` form. |
| K23 | K16's "no held form" means that the key is not held at its last level: a keyed stage's `run_held` reads its key as silence, the chain keeps no zeros of its own for a key, and a flush calls the form it calls today. |
| K24 | A stage declares its key as `key_port`, beside `input_port` and `output_port`, and the traits publish it as the first entry of its list; `controls` lists controls alone, the meaning D61 gave it. |
| K25 | A key is a plain `port<S, K>`, interleaved; a planar one is refused with a message of its own. |
| K26 | The chain's six refusals that a key's mistake can meet have a key's words, asked of the key's entries apart from the controls', and the rule of where a key may enter names both. |
| K27 | `Block` is the fourth template argument of `compressor` and `expander`, 64 frames by default, as `agc`'s is: the copy's length where there is a filter. |
| K28 | A filtered detector's copy is Q4.27 in fixed point, as `agc`'s weighting's is, though q31 loses four bits by it, which the card states. |
| K29 | The example is a voice-over ducking music, a mono key on a stereo bus, and a de-esser; the guide's page is *A key*, after *A filter an LFO sweeps*. |
| K30 | A generator takes no key, refused with a message of its own; a generator driven by a signal takes it as a control. |
| K31 | Each pull request brings the ratchet's rows and the probe's figures of what it builds, as CC's earlier parts did; K20's "then the harness" is the generic harness's checks of a key and the probe set `key`, which land in the last. |
| K32 | `has_controls` means a control besides the key, read from the stage's own `controls`, and `has_key` the key; the published list, the key first, is what the chain and the harness walk, asked as a list. Each holder asks the one or the other and prints one message. The held form's promise, the control page's rows, the traits' shared refusals and the harness's driver are reworded by it: in the held comparison the key is silent (K23), and the driver gives each entry its values a frame. |
| K33 | A keyed leveler's channels add, as an unkeyed leveler's do: a key's level is its channels' weighted sum, and the card states that a mono key of a stereo programme reads 3.01 dB below the programme and that a weight of 2 restores it. |
| K34 | The expander's loops, keyed and unkeyed, write its rest in their source: open and at rest the frame is the input, the exponential left out. The counts carry the unkeyed expander beside the keyed. |
| K35 | A filter held by a keyed stage decides what the stage publishes, as `agc`'s weighting does: `holds_view` and `is_chain` follow the filter, and D54's 512 bytes follow the filter's. |
| K36 | The key's contract is a section of `docs/contracts/control.md`, saying how the key is declared apart from the controls. |
| K37 | K22's two spellings are two types with the same bits: `agc<S, Ch, W>`, a weighting written alone, is the type it is today, and `agc<S, Ch, detect::input<W>>` a second; a chain finds the one it holds by the spelling it was written with. The library's example and the guide's Leveling page are written in the `detect` form in the fourth pull request. |
| K20 | The key's pull requests land in this order: the detector stage (`detect::input<Filter>`), which changes no contract; the key's port and the chain's entries, over fixtures; the keyed `compressor`, `expander` and `agc` in every format; then the harness, the example, the C ABI's section, the notebook and the guide's page. |


## 2. Scope, sources, and what the work changes

### 2.1 Scope

**In.** The key's port: what a stage declares, what a holder publishes, what the chain's call
takes, where a key may enter and what a flush gives it (section 3). The detection of
`compressor` and `expander`, a type that says what is detected and through which filter (K4,
K17, section 4). The keyed `compressor`, `expander` and `agc` (K5, section 5), in every format
each has (K10, section 6). The harness's rows, an example, the C ABI's section, a notebook and a
guide page (section 7). What the plan says that this decision rewords (section 8).

**Later, each by a design of its own.** The vocoder (K2): section 3.8 shows that a vocoder of
filters fits the port and says what one of transforms would need. A chain that holds the chain
making its control, the last part of CC's work: `control.md` S34 speaks of a control, and 8.5
leaves to that design whether it takes a key's case too and how it stands to the key's port.

**Out.** A keyed `limiter` (K5). A key at a rate other than its stage's input, of another format
than its stage's (K7), or planar. A stage that outputs its key or mixes it into its output: that
is a stage with two audio inputs, which the charter keeps out (section 8). A key for a
generator, which reads no audio (K30).

### 2.2 Sources

Each source was read before it is cited, and one that was not read is not cited. What could not
be reached is said, since the reader may hold a copy.

- **Read.** J. D. Reiss and Ø. Brandtsegg, "Applications of Cross-Adaptive Audio Effects:
  Automatic Mixing, Live Performance and Everything in Between", *Frontiers in Digital
  Humanities* 5:17, 2018, doi:10.3389/fdigh.2018.00017, open access. Its section 3.3 names an
  effect *external-adaptive* when "the system derives its control processing variables from
  analysis of a source other than the one to which it is applied", and gives ducking as the
  example, the processed source reduced whenever "the secondary audio input reaches a certain
  volume level". It keeps that term "exclusively for cases where the external signal itself is
  not heard", as with synth pads ducked by a bass drum that "we can not hear"; where the signal
  that controls is heard too, as a voice over music is, the effect is its *cross-adaptive* case.
  Its section 2 says the vocoder "is based on a multi-band envelope follower on one sound,
  controlling levels of the same frequency bands on another signal", and calls it "an
  application of cross-synthesis". The key is the signal that controls, read by its stage and
  not output by it (K2), whether or not it is heard elsewhere: K29's voice-over is the paper's
  cross-adaptive case, and a kick the listener does not hear its external-adaptive one. The paper
  says nothing of a filter in a detector, of a vocoder's filters, or of how channels are linked,
  and this design takes none of them from it.
- **The library's own.** `compressor` and `expander` rest on the gain computer and the smooth
  decoupled peak detector of Giannoulis, Massberg and Reiss (JAES 60(6), 2012) and on Reiss and
  McPherson's expander (*Audio Effects*, 2014, chapter 6), as their headers cite them. This
  design moves neither: what it changes is which samples the level is taken of. Neither was
  read again for it: the tutorial's author copy is no longer served, and the book's sections on
  sidechaining, ducking and the de-esser, probably within its chapter on audio production (12 in
  the first edition, by the publisher's table of contents, whose listing does not label the
  heading), could not be reached. Nothing here is cited to them.
- **Not reached, not cited.** U. Zölzer (ed.), *DAFX*, 2nd ed. (2011), chapter 4's dynamics and
  chapter 8's channel vocoder; V. Verfaille, U. Zölzer and D. Arfib, "Adaptive digital audio
  effects (A-DAFx): a new class of sound transformations", *IEEE Transactions on Audio, Speech,
  and Language Processing* 14, 1817 to 1831, 2006, as the Frontiers paper lists it and cites it
  for its classification.

The de-esser of section 4, a compressor detecting a high-passed copy of its own input, is taken
from no source: it is what K4's detector makes possible, and its numbers (section 4.4) are
measured, not quoted. A source that describes it would be cited where the guide's page explains
it, once read.

### 2.3 What the work changes

- **Contracts.** The stage traits (a stage's `key_port`, folded first into its published list;
  `has_key`, and `has_controls` narrowed to a control besides the key (K32); the key's refusals
  and the shared ones reworded), `port.h` (the key's entry), `check.h` (`key_length`, code 11),
  the chain (the key's entry, its length, its slicing, its refusals' words) and `steady` (its
  slicing): section 3.
- **Requirements and pages.** CAT-STAGE-020 and 021 (`requirements/stage.sdoc`), the rows of
  `requirements/control.sdoc` that speak of a stage with controls or a held run, and
  `docs/contracts/control.md`, which gains the key's section (K36), the held form's promise
  saying that a key is silent (K32); the generic harness's driver and held comparison.
- **Holders.** `parallel`, `planar_section`, `agc`'s weighting, `feeding` and `fed_by` refuse a
  key with a message of their own (K11), and a detector's filter refuses one too; `oversample`
  and an STFT region are refused by the rule of 3.4, as a control is there (section 3.6);
  `generator_traits` refuses a generator that declares `key_port` (K30).
- **Stages.** `compressor` and `expander` gain a third template argument and a fourth (section
  4.1), and the expander's loops write its rest (K34); `agc`'s third takes the same forms as a
  second spelling (section 4.5, K37).
- **The C ABI.** An eighth kind of row (K19, section 7.3).
- **Words.** `PLAN.md`'s sentences of section 8, and two rows of the glossary, each telling its
  senses apart as *profile*'s row does (`PLAN.md` 11.2, rule 6): *key*, the second signal a
  stage reads, and not the bench's targets, which `bench.yml` and `bench/README.md` call its six
  keys and this document calls cores; and *detector*, the `Detect` form that says what a stage's
  level is taken of, and not the peak detector of Giannoulis, Massberg and Reiss that smooths it
  nor `agc`'s `detector_port`.


## 3. The key's port

The sketch's `key.patch` carries a key through the library as this section describes, over
`da12f07`: 210 lines added and 37 removed in eleven headers, 47 and 12 in the generic harness,
and the expectations of ten compile-fail cases put in the new words (`patch`). With it the
library's own battery passes, all 2,020 tests (`battery`): what it checks of what takes no key,
its pinned outputs among them, does not move.

### 3.1 What a stage declares

A key is `port<S, K>`, interleaved, in the stage's own sample type (K7): audio, the port the
library already has, and not a control's port. A stage that takes one declares it as
`key_port`, beside `input_port` and `output_port`:

```cpp
template <typename S, std::size_t Ch, typename Detect = detect::input<>, std::size_t Chunk = 64>
class compressor {
  public:
    using input_port  = port<S, Ch>;
    using output_port = port<S, Ch>;
    using key_port    = port<S, 1>;   // where Detect is detect::key<1>; absent otherwise
    ...
};
```

The traits publish it as the first entry of the stage's list, `control_at<Stage, keyed<port<S,
K>>>`, ahead of any control the stage declares, so a holder publishes it in the list it already
publishes (3.3 of `control.md`) and the chain's call finds it as it finds a control. The stage's
`run` takes the key after `out` and before the controls (K14), and a stage with a key has
`run_held`, the work in a flush (section 3.5), and no `run` of four arguments, as a stage with a
control has none. The sketch's patch writes the key's port into `controls` itself, as its first
entry; declared apart, as here, `controls` keeps the meaning D61 gave it, and the traits do the
folding (K24).

Three traits are published (K32). `has_key` says whether a stage takes a key; `has_controls`
whether it takes a control besides the key, read from its own `controls`; and the published
list, the key first, is what the chain and the harness walk, asked as a list. A holder that
refuses a key asks `has_key` and one that refuses a control `has_controls`, so each prints one
message (`refusals`, cases 7, 9 and 13 to 15). The traits' shared refusals, of a stage with a key
or controls, name both: "a stage with a key or controls declares std::size_t run_held(...)", "...
has no run of four arguments", "a stage that takes a key or a control is frame-synchronous,
input_group 1". In the patch the list is written by hand, and `has_entries` is what the shared
refusals ask; in K24's form it is `has_key || has_controls`.

Three refusals are the key's own, each printing alone (`refusals`, cases 10 to 12): a stage takes
at most one key (K13); a key in another format than the stage's input (K7), checked on its
storage as a control's is, so a Q4.27 key to a q31 stage, both 32-bit words, compiles; and, in
the sketch's form, a key that is not its list's first. Declared as `key_port`, the third cannot
be written by a stage, and a planar key takes its place: `port<S, K, layout::planar>` is refused,
a key being one buffer of interleaved frames as a control is one of values (K25). In K24's form a
`key_port` that is not an interleaved port of samples, a spectrum's, is refused as well; the
patch, which writes the key into its list, has no such case.

CAT-STAGE-020's "A stage whose list is empty takes no control, and declares the run of four
arguments" becomes a stage that declares neither `key_port` nor `controls`; CAT-STAGE-021's held
form writes "the bits `run` writes with every control repeating its last value and its key
silent" (K23); `control.md`'s rows on the held form say the same. Under the patch's harness a
keyed stage passes every generic check, mono and stereo keys, with a filter in place and not,
in q15 too (`harness_check`), and the held comparison tells a silent key from a key repeating
its last value.

### 3.2 The chain's call

```cpp
channel_strip.process(memory, in, out, key<duck>(voice));
channel_strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep), key<duck>(voice));
```

`key<Stage>(values)` names the stage by its type or its name, as `control<Stage, Unit>` does,
and takes any contiguous container of the stage's sample type; with controls it may stand
anywhere among them (`chain_check`, case 5, in either order). A call whose key is missing, extra,
twice, of another type, naming no keyed stage, given bare, of a fixed extent's wrong length, or
naming a type two keyed stages share does not compile. Each refusal is the same test of the
call's facts asked of the key's entries apart from the controls', printed in a key's words where
the controls pass it (K26), so the one message a call prints names what is wrong (`refusals`,
cases 1 to 6, 23 and 24):

| The mistake | It prints |
|---|---|
| a keyed stage called without its key | a stage of this chain takes a key the call does not give |
| a key to a chain that takes none | this chain takes no key |
| a key given twice | a key is given twice |
| a key's values of another type | a key's values are a contiguous container of its stage's sample type |
| a key naming no keyed stage | a key names no one keyed stage of this chain |
| a fixed extent's key of the wrong length | a key's length is the buffer's frames times its channels |
| a key given bare, not as `key<Stage>(values)` | a control is given as control<Stage, Unit>(values), a key as key<Stage>(values) |
| two keyed stages of one type, a key naming it | a stage with a control or a key has one type or name in its chain |

The last two are the control's refusals with both named: a bare span is neither, and a type is
one stage's whether it takes a key or a control. The eight refusals of a control are unchanged.
A local variable named `key` hides `key<Stage>`, as one named `control` would hide that; the
guide names no buffer `key`.

### 3.3 Its length

A key holds the call's frames times its channels. Its length is in no type, so the entry checks
it at the boundary, after the input's frames and before the output's room, with a code of its
own (K15): `check::key_length`, 11, the next after `control_length` (`length_check`: a mono key
one value short and a stereo key given one value a frame each print code 11, and a right key
with too little room for the output code 2). A fixed extent, whose key's
length is its type's, checks it at compile time; one whose length is not is checked as it enters.
The chain hands each stage its key a chunk at a time, `n` frames from `done`, `K` values a frame,
and `steady` hands it its pieces the same way (`chain_check`, cases 1 to 3: in uneven calls
from one frame to 513, in a chain of its own chunk of 16, and through `steady` ahead of a segmented
stage of 32, a keyed stage given its own input as its key gives the unkeyed chain's bits). At the
audit level a key that overlaps the output is caught, as a control is (`buffers_overlap`): a
stage ahead may write `out` before the key is read.

### 3.4 Where it may enter

A key enters by a control's rule (K9, `control.md` 3.6): every stage ahead of its stage is
frame-synchronous and of ratio 1, checked when the chain's type is formed; behind a segmented stage
it is refused (`refusals`, case 8), and so inside `oversample` (case 16) and between an STFT and
its inverse (case 17). The rule's message names both: "a stage that takes a control or a key
follows only frame-synchronous stages of ratio 1". The chain does not delay a key: a latency
ahead is the caller's to match, read from `latency_before<T>()`.

What a mismatch does is a limit the cards state. A kick that ducks a bass, the kick in the audio
too, the audio, kick and bass together, moved against the key (`measure late`). Where a latency
ahead delays the audio and not the key, the key leads, and the duck begins early, as a
look-ahead would: the peak over the kick's first 20 ms is 2.99 dB lower at 16 frames, 9.01 dB at
64 and 10.35 dB at 256. Where the key comes late, made by a path with a latency of its own, the
kick's onset passes before the gain falls: that peak is 4.26 dB above the aligned one at 16
frames, 11.33 dB at 64 and 11.46 dB at 256. A key late by a few frames already lets a transient
through, so the guide's page shows `latency_before<T>()` used where a key's path and the audio's
differ.

### 3.5 In a flush

A flush runs with no input, so it has no key: a keyed stage's key is silence (K16), and the
chain calls its `run_held` in a flush, as it calls a controlled stage's. A keyed stage writes
`run_held` as its work over a key of zeros: unfiltered, it steps its detector by silence's level
and reads nothing; filtered, it feeds its filter zeros over its own copy, so the filter's ring
is still detected. The chain keeps no buffer of zeros for it. The patch's chain runs a keyed
stage behind a delay of 300 frames through its flush, and its output is the stage's `run` over
the audio and then `run_held` over the delay's tail, bit for bit (`chain_check`, case 4). A keyed
stage with controls holds them in `run_held` as a controlled stage does, its key silent, as
`control.md` 3.7 has a flush hold a control.

K16 says that a keyed stage has no held form, and K23 says what that means: the key is not
held at its last level. The stage's `run_held` holds no key; it is the form the chain already
calls in a flush, and reads its key as silence.

What silence does is each stage's own (`measure silent`, by `run` and by `run_held` alike): a
compressor's reduction releases to 0, its gain its make-up; an expander attenuates by its range,
so a keyed gate shuts; a leveler's gain holds, its gate unmet, within 0.06 dB over 2 s (8.92 to
8.98 dB, inside its limit of +12). A compressor's `run_held` costs 98.3 instructions a stereo
frame on the M4F against `run`'s 219.3, and a filtered one's 183.4 against 231.9 (`table` 1,
2); on the M55 the filtered one's `run_held`, 139.4, costs more than its `run`, 136.3.

A flush behind a latency the key was matched to detects the audio's last frames against
silence: a caller who delays the key by `latency_before<T>()` holds its last frames in that
delay, and the flush gives the stage zeros while the audio's last frames come out (K16). A hit of
200 frames 250 frames before the end, behind a delay of 300 (`measure flush`): a gate keyed by it
passes it 2.16 dB down where the key's last frames are given, and holds it at its range, 60 dB
down, in the flush; a ducker keyed by it ducks it 4.31 dB given its key, and not at all in the
flush. The card states it: a caller who wants the tail detected gives its last frames itself,
by `process` and not `flush`.

### 3.6 Holders

A key passes through holders as a control does (K11):

| Holder | A keyed stage inside it |
|---|---|
| a chain, `with_chunk<N>(...)`, `named` | carried (`chain_check`, cases 1 and 2) |
| `steady` | carried to a stage ahead of its segmented stage (`chain_check`, case 3); at or after it, refused by the rule |
| `oversample`, an STFT region | refused by the rule of 3.4, as a control is there (`refusals`, cases 16 and 17) |
| `parallel`, `planar_section`, `agc`'s weighting, `feeding`, `fed_by` | refused, each with a message of its own: `catenae: parallel<> carries no key`, and so on (`refusals`, cases 7, 9 and 13 to 15) |
| a detector's filter | refused: "a detector's filter takes no key" (`refusals`, case 19) |
| `emit`, `overlay` | hold a generator, which takes no key: `generator_traits` refuses a generator that declares `key_port`, "a generator takes no key: what drives it from a signal is a control" (K30; in the patch, a key in its list, case 18) |

K11's "each with a message of its own" holds of the five that refuse by a message; `oversample`
and an STFT region refuse by the rule, whose message names a key, as `control.md` 3.10 has them
refuse a control. Each case prints one message (`refusals`, every case).

### 3.7 Events

A keyed stage's events are a stage's events, `control.md` section 4: none of the three keyed
stages has one.

### 3.8 The vocoder, which this leaves room for

A vocoder follows the envelope of each of several bands of one sound and sets the levels of the
same bands of another by them (the Frontiers paper, section 2.2); built of filters, a bank over
each signal, its bands scaled and summed, it is the channel vocoder of the literature this
document could not reach (section 2.2), and the shape here is this document's. As a stage it reads the carrier as its audio and the
modulator as its key, `key_port` the modulator's channels, and writes the carrier's: what K2
defines. A vocoder of filters is frame-synchronous and of ratio 1, so it fits the port and the
rule as the dynamics do, its bank its own and its key copied as the detector's is. A vocoder of
transforms is a segmented stage, input group N, and the traits refuse a key at input group above 1,
as they refuse a control; `steady` carries a key only to a stage ahead of its segmented stage. That
vocoder would need a key handed to a segmented stage a group at a time, the vocoder's design to
decide. Nothing here closes that door: it is the rule of 3.4 and a sentence of the traits.


## 4. The detector

### 4.1 Its type

`compressor<S, Ch, Detect, Chunk>` and `expander<S, Ch, Detect, Chunk>` (K17). `Detect` says what
the level is taken of and through which stage:

| `Detect` | The level of |
|---|---|
| `detect::input<>`, the default | the input, as today: the type, the bits and the cost unchanged (K8) |
| `detect::input<F>` | a copy of the input that `F` has filtered: a de-esser, compression that listens to one band |
| `detect::key<K>` | a key of K channels |
| `detect::key<K, F>` | a copy of the key that `F` has filtered |

`Chunk`, 64 frames by default, is the length of what the filter writes at a time where there is
a filter, as `agc`'s is (K27, which wrote it `Block`, as `agc` did before D64), at least 1, and reads nothing where there is none. A keyed stage
is a type of its own (K8); the sketch's `sketch::compressor<S, Ch>` is the library's compressor bit for bit in every format, and its
`detect::key<Ch>` given its own input as its key is too (`host_check`, `same`). A stage with a
filter is made from its design and the filter, `compressor<float, 2, detect::input<hp>>(design,
hp{...})`, as `agc` is (CAT-STAGE-014), and has `filter()` beside `design()`; its `from_spec(spec,
filter)` is the designer's.

### 4.2 What a filter may be

A frame-synchronous stage of ratio 1 whose input and output are the detected signal's port:
`port<S, Dc>` where `S` floats, `port<q4_27, Dc>` in fixed point (section 6), `Dc` the input's
channels or the key's. It takes no control and no key. As `agc`'s weighting does, in `float`,
`double` and Q4.27 it reads the detected signal itself and writes the workspace, in place or
not; in q15 and q31 it runs in place over a Q4.27 copy, or the stage does not compile. The sketch
refuses each of the rest with a message of its own (`refusals`, cases 19 to 22: a filter with a
key, a `Chunk` of 0, a q15 filter not in place, a filter whose output is another port), and a
filter not in place gives the library's bits where it changes no level (`host_check`, a filter
that exchanges two channels, in `float`, `double` and Q4.27).

It may have a latency (K21): the detection is then late by it, and the card states it. A
linear-phase FIR high-pass at 5 kHz of 15, 31 and 63 taps, against the same output realigned by
its latency, moves the level over a sibilant's first 20 ms by at most 0.12, 0.26 and 0.49 dB and
the mean by less than 0.01 dB (`measure fir`), far less than 3.4's kick lets through a late
key. `detect::input<F>` cannot be
realigned by a delay ahead, which delays the audio and its detection alike; only the key's form
can, a key made through the filter and the audio delayed by its latency.

### 4.3 Its state, workspace and latency

The filter's state is in the stage's state, after the detector's values; what the filter writes,
`Chunk` frames of `Dc` channels, and the filter's workspace are the stage's workspace, none where
there is no filter, and a filter not in place has `Chunk` frames of zeros beside them for a
flush. The audio never passes through the filter. The stage's latency is 0 and its tail 0,
whatever the filter's: what the filter delays is the detection. What the stage publishes of what
it holds follows the filter (K35): `holds_view` and `is_chain` are the filter's, so a stage over
a long FIR goes into a mailbox only where the FIR does, and D54's 512 bytes follow the filter's,
as `agc`'s follow its weighting's.

### 4.4 A de-esser

Speech alternating a vowel (a sawtooth's spectrum: a 180 Hz fundamental's first twelve
harmonics, each 1/h, a peak of 0.216) and a sibilant (noise through a band-pass at 7 kHz, its
first peak 0.144), each a quarter of a second, through a compressor of threshold -30 dB, ratio 4
and a soft knee of 6 dB, attack 48 frames, release 2,400 (`measure deess`, over one vowel and one
sibilant, frames 144,000 to 168,000, four seeds of the noise). Detecting its input, it takes
12.09 to 12.11 dB off the vowel and 7.30 to 7.52 dB off the sibilant; detecting its copy through
a high-pass at 5 kHz, Q 0.7071, it takes 0.97 to 1.30 dB off the vowel and 6.23 to 6.49 dB off
the sibilant. Each alone: the vowel 11.92 dB detected and 0.00 through the high-pass, the
sibilant 7.01 to 7.17 dB and 6.24 to 6.46. So each is cut by its own level, and what the filter
does is stop the vowel being compressed, the high-pass 15.23 dB down at the vowel's twelfth
harmonic, 2,160 Hz; it does not deepen the sibilant's cut. A filter in the detector is what makes
the compressor a de-esser, and it costs 25.8 instructions a stereo frame on the M4F, the
high-pass's two channels reading the input and writing the workspace (250.1 against 224.3,
`table` 2, a counted de-esser of release 4,800 and make-up 3 dB, the ratchet's noise).

### 4.5 The leveler's weighting

`agc<S, Ch, Weighting, Chunk>`'s third argument takes the same forms: `detect::input<W>`,
`detect::key<K, W>` and `detect::key<K>`. A weighting written alone, as every `agc` is written
today, stays the type it is, and `agc<S, Ch, detect::input<W>>` is a second type with the same
bits (K37): a chain finds the one it holds by the spelling it was written with, `stage<T>()`,
`latency_before<T>()` and `key<T>` each by the type written. Neither is an alias of the other,
which D24 would refuse. The library's example (`examples/leveling.h`) and the guide's Leveling
page, which includes it, are written in the `detect` form in the fourth pull request, the page by
a Fable agent.


## 5. Each keyed stage

### 5.1 `compressor` and `expander`

The level is the log of the largest magnitude across the key's channels (K6), each frame, as the
input's is today; the gain computer, Giannoulis's peak detector and the gain are unchanged, and
the gain multiplies every channel of the audio. So a mono key of each frame's sample of larger
magnitude, its sign kept, gives a stereo key's gain, bit for bit, in every format, over a
programme that reaches q15's and q31's most negative word (`host_check`: 0 of 96,000 samples
differ). The magnitude itself would not do: that of -32768 is not a q15 word. A mono key on a
stereo bus is the usual case.

A voice ducking music (`measure duck`), the compressor at threshold -40 dB, ratio 8, knee 6 dB,
attack 480 frames and release 14,400, keyed by a voice whose peak is 0.216: the music is 23.28 dB
down at the end of a half-second of voice and 4.56 dB down at the end of a half-second's pause,
the release's time constant 300 ms. From rest the duck is within 1 dB of its depth 1,508 frames
(31.42 ms) after the voice begins, and from the 4.56 dB a pause leaves, 1,404 frames (29.25 ms);
after a single burst the gain is within 1 dB of unity 45,859 frames (955.4 ms) after the voice
ends. The numbers are the existing detector's; what the key adds is which signal it reads.

A keyed stage costs what the unkeyed one does, less the channels it no longer reads (`table`
1, each key drawn from the input). On the M4F the float compressor is 224.3 instructions a
stereo frame, keyed by one channel 219.3 and by two 226.3; the library's expander 130.9 and the
keyed expander by one channel 120.9, each writing the input where it is open and at rest (K34),
the exponential left out. In q31 the library's expander is 214.4 and the keyed one 147.6, the
same bits (`table` 3, 5); the difference was not traced, and the third pull request counts the
library's loops as K34 writes them. Through a chain a call of 64 frames costs at most 3
instructions more than the bare stage on the M4F, the M33 and the M55, keyed or not; on the M4
without an FPU the unkeyed chain costs 93.8 fewer and the keyed one 70.0 more, of some 217,000
(`table` 4).

### 5.2 `agc`

The level is the weighted sum of the squares of the key's channels, by an `agc_design<S, K>`
whose weights are the key's (K18), the channels' powers adding as an unkeyed leveler's do (K33);
the gate reads the key's level, and the gain multiplies the audio's channels. Given its own input
as its key, the keyed leveler is the library's bit for bit (`host_check`). A mono key of a stereo
programme therefore reads 3.01 dB below the programme, and a weight of 2 on the key's channel
restores it; the card states it. Keyed by one channel it costs 230.9 instructions a stereo frame
on the M4F in float against the unkeyed stereo one's 232.8, and in q31 328.6 against 338.1; keyed
by two channels, as many as its audio, 236.9 and 345.7, 4.1 and 7.6 more than the unkeyed one
for the same bits (`table` 3).

### 5.3 The counts

Instructions a stereo frame, the mean call of 64 frames over 200 (table 4: a call). Each key is
drawn from the input: a mono key each frame's sample of larger magnitude, a stereo key the input
itself. The workloads that wrote the same bits on each key are `table` 5's: the library's
compressor, the sketch's, both keyed forms and both in a chain; the expander's three; q15's and
q31's compressor keyed and not; q31's expander keyed and not; the leveler keyed by two channels
and the library's, in `float` and q31; and the two held forms, whose silent keys give the same
output.

**Table 1. A keyed compressor and expander in float** (`table` 1)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| the library's `compressor<float, 2>` | 3436.6 | 224.3 | 224.8 | 130.7 |
| the sketch's, `detect::input<>` | 3436.6 | 224.3 | 224.8 | 130.7 |
| `detect::key<1>` | 3397.9 | 219.3 | 218.8 | 124.7 |
| `detect::key<2>` | 3432.5 | 226.3 | 226.8 | 131.7 |
| `detect::key<1>`, run_held (a flush) | 1352.5 | 98.3 | 97.3 | 70.3 |
| the library's `expander<float, 2>` | 1815.0 | 130.9 | 132.6 | 88.5 |
| the sketch's expander, `detect::input<>` | 1817.1 | 130.9 | 132.6 | 88.5 |
| the sketch's expander, `detect::key<1>` | 1739.7 | 120.9 | 121.5 | 78.7 |

**Table 2. A filter over the detected signal** (`table` 2)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| the library's `compressor<float, 2>` | 3436.6 | 224.3 | 224.8 | 130.7 |
| `detect::input<biquad<float, 2>>` | 4273.3 | 250.1 | 251.6 | 154.5 |
| `detect::key<1, biquad<float, 1>>` | 3824.5 | 231.9 | 232.4 | 136.3 |
| the same, run_held (a flush) | 2064.8 | 183.4 | 184.4 | 139.4 |
| the library's `compressor<q31, 2>` | 234.3 | 234.3 | 237.3 | 255.9 |
| q31, `detect::input<biquad<q4_27, 2>>` | 564.9 | 579.0 | 581.0 | 574.0 |

**Table 3. Fixed point, and the leveler** (`table` 3)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| the library's `compressor<q15, 2>` | 237.7 | 237.7 | 240.7 | 258.3 |
| q15, `detect::key<1>` | 236.8 | 236.8 | 239.8 | 255.9 |
| the library's `compressor<q31, 2>` | 234.3 | 234.3 | 237.3 | 255.9 |
| q31, `detect::key<1>` | 231.3 | 231.4 | 235.3 | 252.4 |
| the library's `agc<float, 2>` | 3752.7 | 232.8 | 231.9 | 152.8 |
| `agc<float, 2>` keyed by one channel | 3625.1 | 230.9 | 229.9 | 151.7 |
| `agc<float, 2>` keyed by two channels | 3756.7 | 236.9 | 235.9 | 155.9 |
| the library's `agc<q31, 2>` | 338.1 | 338.1 | 339.1 | 361.1 |
| `agc<q31, 2>` keyed by one channel | 325.6 | 328.6 | 328.6 | 336.9 |
| `agc<q31, 2>` keyed by two channels | 345.7 | 345.7 | 347.7 | 363.7 |
| the library's `agc<q15, 2>` | 326.6 | 324.5 | 326.6 | 337.2 |
| `agc<q15, 2>` keyed by one channel | 321.6 | 324.6 | 325.6 | 328.9 |
| the library's `expander<q31, 2>` | 214.1 | 214.4 | 219.1 | 242.6 |
| q31's expander, `detect::key<1>` | 147.5 | 147.6 | 146.6 | 152.8 |

**Table 4. Through a chain: a call of 64 frames** (`table` 4)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| `compressor<float, 2>`, run bare | 219941.5 | 14357.2 | 14389.3 | 8367.4 |
| the same in a chain, `process()` | 219847.7 | 14360.2 | 14392.3 | 8368.4 |
| `detect::key<1>`, run bare | 217463.1 | 14034.2 | 14001.3 | 7980.4 |
| the same in a chain, `process(..., key<K>(k))` | 217533.1 | 14035.2 | 14003.3 | 7982.4 |

### 5.4 The limits each card states

- **A silent key.** The compressor's gain rests at its make-up, the expander's at its range, and
  the leveler's holds where it was (`measure silent`). A keyed gate fed no key attenuates its
  audio by its range, which mutes it only where the range is that deep, and a ducker fed none
  does not duck.
- **A key out of time.** Section 3.4's numbers: a key late by 16 frames lets a transient 4.26 dB
  above the aligned peak through a hard compressor, by 64 frames 11.33 dB.
- **A flush behind a matched latency.** Section 3.5's: the audio's last frames are detected
  against silence.
- **A filter's latency.** A detection late by the filter's latency, which a key's path can
  realign and `detect::input<F>` cannot (section 4.2).
- **A mono key of a stereo programme, keyed leveler.** 3.01 dB below the programme (section 5.2).
- **A key of more channels than the audio.** Allowed: the key's count is its own (K6).


## 6. Fixed point

Each keyed stage runs in q15, q31 and Q4.27 by the integer method it has (K10). Unfiltered, a
compressor's or an expander's level is `frame_level_fixed` of the key's own words, as it is of the
input's today, and the leveler's power is `agc_power_fixed` over the key's K channels with
`agc_design<S, K>`'s weights in Q2.14; keyed by its own input each is the library's stage bit for
bit (`host_check`). Keyed by one channel, the q15 compressor costs 236.8 instructions a stereo
frame on the M4F against 237.7, and q31's 231.4 against 234.3 (`table` 3).

A filter runs over a copy in Q4.27 (K28), `convert`'s bits, as `agc`'s weighting does. The copy
is q15's exactly (a shift of 12), and a filter that changes nothing gives q15's and Q4.27's stage
bit for bit. q31's loses four bits, the signed value rounded half up, so a negative sample's
magnitude rounds down at a tie: the level moves by at most 0.0001 dB at -60 dBFS, 0.0065 dB at
-100, 0.0641 dB at -120 for a positive sample and 0.0646 dB for a negative one, and 0.5606 and
0.5993 dB at -140 (`measure copy`). The card states the bound as a level: below -100 dBFS the
level of a filtered q31 detector is not its own bits'. Over `host_check`'s programme, 1,962 of
96,000 output samples differ from the unfiltered stage's, by at most 48 units of q31, a figure of
that programme and design and no bound; the battery pins the bound as a level.

The copy has four bits of headroom above full scale for an input within it: a Q4.27 stage,
whose input may itself be above full scale, given 8.0 (+18 dBFS) through a boost of 12 dB in its
filter, its copy at its rail of 16, reduces by 40.56 dB where `float` reduces by 45.05 (`measure
headroom`); `agc`'s card states the same limit for its weighting. The cost is the filter's in
Q4.27: on the M4F a stereo high-pass over the copy takes the q31 compressor from 234.3
instructions a frame to 579.0 (`table` 2), the Q4.27 biquad's 64-bit products on a core without
them. The card states it, and the guide's page gives a de-esser in `float`.


## 7. The harness, the C ABI and the pages

### 7.1 The battery

- Each keyed stage against its unkeyed self given its own input as its key, bit for bit in every
  format; a mono key of each frame's sample of larger magnitude against a stereo key, over a
  programme that reaches the most negative word; a filter that changes nothing against no filter,
  bit for bit where the copy is exact, and in q31 within the level's bound of section 6: what
  `host_check` does.
- The chain's entries as `chain_check` runs them, a key's length at the boundary
  (`check::key_length`, as `length_check` shows it), and the audit level's overlap.
- The refusals as compile-fail cases, one to each message of sections 3.1, 3.2, 3.6 and 4.2,
  each with its control (`refusals`' 24 cases).
- The generic harness's checks run over a keyed stage as `harness_check` runs them, its driver
  giving each entry its values a frame and its held comparison a silent key (K32). Two checks of
  a key are compile-fail cases and not the harness's: a key of another length is refused at the
  chain's entry, which the harness does not drive, and `has_key` is computed from the list, so no
  fixture can make it disagree.
- The limits of 5.4 measured and pinned.
- On the realtime sanitizer's leg (`PLAN.md` 7.3) the generic harness runs each stage's `run`
  through a function marked nonblocking, so a keyed stage, its filter and its held form are held
  there to no allocation, lock or blocking call on the paths the battery runs, as every stage is.

### 7.2 The ratchet and the probes

By K31 each pull request brings the rows of what it builds: the first a de-esser in `float` and
q31; the third a keyed compressor at one and two key channels, a keyed expander and the unkeyed
expander beside it (K34), a keyed leveler, in `float` and q31, a keyed compressor in q15, and a
keyed compressor in a chain. The last brings the generic harness's checks of a key and the probe
set `key`, a ducker and a de-esser in `float` held to no software double, with its link gate.

### 7.3 The C ABI

The eighth kind of row (K19): a chain whose stage takes a key. The key's values and their count,
a count of values (the call's frames times the key's channels), follow `written`, then each
control's as the seventh kind has them, and a key of the wrong
length returns a status of its own, 11, `CATENAE_C_KEY_LENGTH`. The rows are the example's.

### 7.4 The example, its notebook and the guide's page

`examples/ducking.h` and `.cpp` (D53's page is written by a Fable agent over them): a voice-over
ducking music, the key mono on a stereo bus, with `latency_before<T>()` matching a high-pass in the
voice's path; and a de-esser, `detect::input<F>` of a high-pass. The pull request also writes
`examples/leveling.h` and the Leveling page in the `detect` form (K37). The notebook draws the duck's gain
against the voice and the de-esser's reduction on a vowel and a sibilant, with the filter and
without, `measure`'s cases. The page is *A key*, after *A filter an LFO sweeps* (K29).


## 8. What this decision rewords

Each sentence keeps its words until the pull request that changes what it describes: the second
pull request rewords the rows of the key's port (D10, D27, D50, 3.2, 3.4 and section 4's
controls), the third those of the keyed stages (3.5, its table, D59), and the fourth the rest
(the charter, D43, section 4's side chain, 7.5 and 13).

- **The charter.** "dynamics without a side chain" becomes "dynamics, with a key where a stage
  takes one". "Stages with two audio inputs" stays out, and its sentence "Two signals meet only
  as channels of one wider port (`mix`, cross-correlation) or as groups of channels (`parallel`)"
  gains: "or as a stage's key, a second signal it reads and does not output, its output its
  input's (D65)."
- **D43.** Its last sentence, "A stage with two audio inputs stays out of the charter", gains: "A
  stage with a key is not one: it reads a second signal and outputs only its input (D65)."
- **D10.** "One exception is stated as one: a stage with no `controls` member takes no control
  (D61)" becomes "Two exceptions are stated as such: a stage with no `controls` member takes no
  control (D61), and one with no `key_port` member takes no key (D65)."
- **D27.** "except that an entry that takes a control checks that control's length once at run
  time (D61)" becomes "except that an entry that takes a control or a key checks its length once
  at run time (D61, D65)"; and "that a control given to a chain's entry does not overlap the
  output" becomes "that a control or a key ...".
- **D50.** "a chain that holds a control has entries that take each control after `out` and none
  without them (D61)" becomes "a chain that holds a control or a key has entries that take each
  after `out` and none without them (D61, D65)".
- **Section 3.2's table.** "A stage with no `controls` member takes none." gains "A stage that
  reads a key declares `key_port`, and its `run` takes the key after `out` and before the
  controls; one with no `key_port` takes none (D65)."
- **Section 3.4.** "an entry that takes a control, whose length is in no type, checks it there
  too (`check::control_length`, D61)" becomes "an entry that takes a control or a key, whose
  length is in no type, checks it there too (`check::control_length`, `check::key_length`, D61,
  D65)".
- **Section 4, the controls' bullet.** It gains a sentence: "A key enters by the same rule, is
  given as `key<Stage>(values)` among the controls, and is silent in a flush (D65)."
- **Section 4, `parallel`.** "Both forms are what a side chain is later built from." becomes
  "Both forms place a delay beside an arm; a key is given at the call (D65)."
- **Section 3.5.** "A gain keyed by a second signal (ducking, a de-esser's split) is not
  decided. Section 2 lets two signals meet as channels of one wider port, and such a stage could
  be written so." becomes "A gain keyed by a second signal is the keyed `compressor`,
  `expander` and `agc` (D65)."; and its table's "Configured | an `agc_design<S, Ch>` from a
  spec, and the `Weighting` stage by value" becomes "an `agc_design<S, Ch>`, or `<S, K>` keyed by
  K channels, from a spec, and the `Weighting` stage or `detect` form by value".
- **D59.** "The level is the mean square of a copy of the input that `Weighting` has filtered"
  gains "or of its key (D65)"; and "It has one audio input, so it is dynamics without a side
  chain as section 2 means it; a gain keyed by a second signal is not decided here (section
  3.5)" becomes "It has one audio input and may take a key (D65)."
- **Section 7.5.** After "A seventh kind came with `svf`'s cutoff at signal rate (D61) ...", "An
  eighth came with the key (D65): a chain whose stage takes a key, its values and their count
  after the output, a count that is not the call's frames times the key's channels the status
  `CATENAE_C_KEY_LENGTH` (11)."
- **Section 13.** In the list of what is later, "a stage with two audio inputs (section 2), and
  short of one a key, a side port of audio for a compressor or the leveler, which D61 leaves to
  a design and a decision of its own, as it leaves the UART's MIDI queue;" becomes "a stage with
  two audio inputs (section 2); the UART's MIDI queue, which D61 leaves to a design and a decision
  of its own;"; and "a gain keyed by a second signal (D59, section 3.5)" is struck with the comma
  before it. In the next paragraph "A key is not one of its uses, being audio (the design's S4),
  and stays above." becomes "A key is not one of its uses, being audio (the design's S4); it is
  D65."
- **D61.** "Later, each by a design document and a decision of its own: the key, which is audio
  and a side port and no control, and the UART's MIDI queue" becomes "Later: the key (D65), and,
  by a design document and a decision of its own, the UART's MIDI queue"; and its sentence "It
  amends neither the charter nor D19, D43 and D44, which the key's and the queue's decisions
  reword" keeps its words, which stay true.
- **`control.md`.** Its S1 names "a compressor's side chain" among the cases a control serves:
  it is a control's case where the side chain's level is computed elsewhere and given as a
  control, and the key's where the stage takes the signal itself. The key's section (K36) says
  so; S1 keeps its words.

D65 stands for the number the decision takes when it lands: D63 is CA's, on its own branch, and
D64 the names'.


## 9. Questions for the maintainer

None is open. The eight the outline put are answered as K13 to K20, the three that filling it
in raised as K21 to K23, and the seven the audit put as K31 to K37.


## 10. What the draft decides that no answer covers

Nothing now. The seven choices the draft had made, D1 to D7, the maintainer kept on 2026-12-11
as K24 to K30. What the audit left to the document without a choice, the response file lists:
among it, the filter as a holder (section 4.2) and D54 for a stage over a filter, which K35
decides (section 4.3), and the key's contract page, which K36 decides.


## 11. Pull requests

By K20 and K31, four, each in CC's row after the oscillator's parts:

1. **The detector.** `compressor` and `expander` take `Detect` and `Chunk`, with
   `detect::input<>` and `detect::input<F>`, the filter reading the input in `float`, `double` and
   Q4.27 and over a Q4.27 copy in q15 and q31, its refusals, and `holds_view` and `is_chain`
   following it (K35); `agc`'s third argument takes the `detect` forms as a second spelling
   (K37). No contract header changes: a stage with a filter is a stage as `agc` is. Its battery,
   requirements, and the ratchet's rows for a de-esser in `float` and q31 (K31).
2. **The key's port.** The traits (`key_port`, `has_key`, `has_controls` narrowed, K32),
   `port.h`'s entry, `check.h`, the chain's entries, refusals and slicing, `steady`, the holders'
   refusals and `generator_traits`', over fixtures; the key's section of
   `docs/contracts/control.md` (K36), CAT-STAGE-020 and 021 and the control's requirements
   reworded, the harness's driver and held comparison; the compile-fail cases; requirements; the
   plan's rows of the port (section 8).
3. **The keyed stages.** `detect::key<K>` and `detect::key<K, F>` in `compressor`, `expander` and
   `agc`, in every format, the expander's rest written (K34), with their batteries, the ratchet's
   rows (K31) and the plan's rows of the stages.
4. **The harness and the pages.** The generic harness's checks of a key, the probe set `key` and
   its ceilings (K31); the example, `examples/leveling.h` and the Leveling page in the `detect`
   form (K37); the C ABI's eighth kind and its section; the notebook; the guide's page; and the
   rest of section 8's words.


## 12. What would stop the work

- The library's battery failing over the port's change where the patch's did not: the patch is a
  prototype, and the library's form (K24) is larger.
- A keyed stage's cost on any key above its unkeyed one by more than the channels it reads, like
  for like: none is on the four keys counted (`table` 1 to 3). A key of as many channels as the
  audio costs the compressor 2.0 instructions a stereo frame more than its unkeyed self on the
  M4F and 1.0 on the M55, and the leveler 4.1 in `float` and 7.6 in q31 on the M4F, its key's
  channels read beside the audio's.
- A holder that cannot carry or refuse a key with one message of its own: none was found
  (`refusals`, every case one message).


## 13. What this design has not done

- **Hexagon** was not counted: its toolchain and a `qemu-hexagon` with plugins were not built for
  the sketch. MSVC and AppleClang did not compile the patch; the refusals were compiled by GCC
  alone.
- **The sources** of 2.2 that could not be reached were not read, and nothing is cited to them.
- **The patch** writes the key into `controls` and does not fold a `key_port` member into the
  list (K24), so its `has_entries` stands for K24's `has_key || has_controls`; its key is a class
  of its own, `key_port<S, Ch>` with `unit_type` `key_kind`, where the design's is a plain
  `port<S, K>` declared as a member of that name. It rewords no requirement and no page; its
  sketch of the stages is written over the library's kernel and not as the library's own
  headers, with no `set_design()`, `from_spec()` or `filter()`, its state laid out apart from the
  library's, so the cards, the requirements and the names are this document's and not yet code's.
  It is over `da12f07`, before D64 and the realtime sanitizer's leg, and does not apply to `main`
  as it stands (`git apply --check docs/sketches/key/key.patch` at `4435b95`): `chain.h` has moved
  under it and three of the compile-fail cases it rewords are renamed by D64. The second pull
  request writes its changes again over `main`, in D64's words.
- **Not counted.** `double`, Q4.27, the expander in q15, a q15 de-esser, the unkeyed sketch
  expander in q31.
- **A filtered leveler's key**, `detect::key<K, F>` in `agc`, is not in the sketch; the compressor's
  copy measures what a filter over a key costs.
- **The de-esser** is measured in `float`; the audit's reviewer found it in q31 and q15, its
  filter in Q4.27, to cut as `float` does (its note 58), which no sketch program prints.
- **The audit level's overlap** of a key and `out` was shown by the audit (its note 56) and not
  by a sketch program.
