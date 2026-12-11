<!-- Copyright 2026 Timothy Place -->

# The key: its design

**Status: a draft, of 2026-12-11, filled in over a sketch the same day.** This is the design of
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
section 10 what the draft decides that no answer covers, and sections 11 to 13 the pull requests, what would stop the work, and what this design has not
done. Filled in, it is audited, as `control.md` was, and then he decides it as one decision of
`PLAN.md` section 1, numbered when it lands, a part of CC. Where this document and `PLAN.md`
disagree, `PLAN.md` is right; where it and `control.md` disagree, that document is right, since
it is decided and this is not. Nothing here is built, and no contract header has changed.

It is written over `main` at `9fbf50b`, the oscillator's first part landed. Each number comes
from a throwaway sketch, `docs/sketches/key/`, whose `README.md` gives every command in full. In
this document a name in parentheses is the program that prints the number beside it:

| Written | The command |
|---|---|
| (`host_check`), (`chain_check`) | `build-key/host_check`, `build-key/chain_check`, built as the sketch's `README.md` says, against a checkout with `key.patch` applied |
| (`measure duck`), or any other section | `build-key/measure duck` |
| (`refusals`, case n) | `docs/sketches/key/refusals.sh /tmp/keyproto build-key` |
| (`table` n), a table by its number | `python3 docs/sketches/key/table.py`, over `counts_<key>.json`, which `count.py` wrote under QEMU |
| (`battery`) | the library's own CTest battery, built over the checkout with `key.patch` applied |

A count is of instructions a stereo frame, the mean over 200 calls of 64 frames, on the M4
without an FPU, the M4F, the M33 and the M55; Hexagon was not counted (section 13). It is the
sketch's, of stages written over the library's kernel and not of the library's own, and no
baseline is made from it. On every key the sketch's unkeyed compressor gives the library's
checksum, and a keyed stage in a chain the bare stage's (section 5.3).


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
filters fits the port and says what one of transforms would need. A key made by a chain the
keyed chain holds, the last part of CC's work (`control.md` S34 and 8.5), which covers a key as
it covers a control.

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
  analysis of a source other than the one to which it is applied", the term kept for an
  external signal that is not itself heard; it gives ducking as the example, the processed
  source reduced whenever "the secondary audio input reaches a certain volume level"; and its
  section 2 describes the vocoder as "a multi-band envelope follower on one sound, controlling
  levels of the same frequency bands on another signal". The key is that external signal (K2):
  read, never heard. The paper says nothing of a filter in a detector or of how channels are
  linked, and this design takes neither from it.
- **The library's own.** `compressor` and `expander` rest on the gain computer and the smooth
  decoupled peak detector of Giannoulis, Massberg and Reiss (JAES 60(6), 2012) and on Reiss and
  McPherson's expander (*Audio Effects*, 2014, chapter 6), as their headers cite them. This
  design moves neither: what it changes is which samples the level is taken of. Neither was
  read again for it: the tutorial's author copy is no longer served, and the book's chapters on
  sidechaining, ducking and the de-esser (in its chapter on audio production, by the publisher's
  table of contents) could not be reached. Nothing here is cited to them.
- **Not reached, not cited.** U. Zölzer (ed.), *DAFX*, 2nd ed. (2011), chapter 4's dynamics and
  chapter 8's channel vocoder; V. Verfaille, U. Zölzer and D. Arfib, "Adaptive digital audio
  effects (A-DAFx)", IEEE Trans. Speech Audio Process. 14(5), 2006, which the Frontiers paper
  cites for its classification.

The de-esser of section 4, a compressor detecting a high-passed copy of its own input, is taken
from no source: it is what K4's detector makes possible, and its numbers (section 4.4) are
measured, not quoted. A source that describes it would be cited where the guide's page explains
it, once read.

### 2.3 What the work changes

- **Contracts.** The stage traits (a stage's key, its three refusals, `has_key`), `port.h` (the
  key's entry), `check.h` (`key_length`, code 11), the chain (the key's entry, its length, its
  slicing, its refusals' words) and `steady` (its slicing): section 3.
- **Holders.** `parallel`, `planar_section`, `agc`'s weighting, `feeding` and `fed_by` refuse a
  key with a message of their own (K11); `generator_traits` refuses a key in a generator's list.
- **Stages.** `compressor` and `expander` gain a third template argument and a fourth (section
  4.1); `agc`'s third takes the same forms (section 4.5).
- **The C ABI.** An eighth kind of row (K19, section 7.3).
- **Words.** The glossary's rows for *key* and *detector*; `PLAN.md`'s sentences of section 8.


## 3. The key's port

The sketch's `key.patch` carries a key through the library as this section describes, over
`include/` at `da12f07`: 126 lines added and 5 removed in ten headers. With it the library's own
battery passes, all 2,020 tests (`battery`), so the patch moves no bit of what takes no key.

### 3.1 What a stage declares

A key is `port<S, K>`, interleaved, in the stage's own sample type (K7): audio, the port the
library already has, and not a control's port. A stage that takes one declares it as
`key_port`, beside `input_port` and `output_port`:

```cpp
template <typename S, std::size_t Ch, typename Detect = detect::input<>, std::size_t Block = 64>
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

Three refusals are the traits', each printing alone (`refusals`, cases 10 to 12): a stage takes
at most one key (K13); a key in another format than the stage's input (K7); and, in the
sketch's form, a key that is not its list's first. Declared as `key_port`, the third cannot be
written, and a planar key takes its place: `port<S, K, layout::planar>` is refused, a key being
one buffer of interleaved frames as a control is one of values (K25).

`stage_traits<T>::has_key` says whether a stage takes one, and `key_port` is read through it.
`has_controls` is true of a keyed stage, since its list is not empty: what holds stages asks the
one or the other by what it means.

### 3.2 The chain's call

```cpp
strip.process(memory, in, out, key<duck>(voice));
strip.process(memory, in, out, control<cutoff, unit::frequency>(sweep), key<duck>(voice));
```

`key<Stage>(values)` names the stage by its type or its name, as `control<Stage, Unit>` does,
and takes any contiguous container of the stage's sample type; with controls it may stand
anywhere among them (`chain_check`, case 5: a key and a control on one stage, the control given
first). A call whose key is missing, extra, twice, of another type, naming no keyed stage, or of
a fixed block's wrong length does not compile. The patch reuses the control's eight refusals,
and so six of the cases print a control's words for a key's mistake (`refusals`, cases 1 to 6):

| The mistake | The patch prints | The library prints |
|---|---|---|
| a keyed stage called without its key | a stage of this chain takes a control the call does not give | a stage of this chain takes a key the call does not give |
| a key to a chain that takes none | this chain takes no control | this chain takes no key |
| a key given twice | a control is given twice | a key is given twice |
| a key's values of another type | a control's values are a contiguous container of its port's sample type | a key's values are a contiguous container of its stage's sample type |
| a key naming no keyed stage | a control names no one controlled stage of this chain | a key names no one keyed stage of this chain |
| a fixed block's key of the wrong length | a control's length is the block's frames | a key's length is the block's frames times its channels |

Each is the same test of the call's facts, asked of the key's entries apart from the controls'
and printing first where a key is the call's first mistake, so that the one message the call
prints names what is wrong (K26). The eight refusals of a control are unchanged.

### 3.3 Its length

A key holds the call's frames times its channels. Its length is in no type, so the entry checks
it at the boundary, after the input's frames and before the output's room, with a code of its
own (K15): `check::key_length`, 11, the next after `control_length`. A fixed block whose key's
length is its type's checks it at compile time; one whose length is not is checked as it enters.
The chain hands each stage its key a block at a time, `n` frames from `done`, `K` values a frame,
and `steady` hands it its pieces the same way (`chain_check`, cases 1 to 3: in uneven calls
from one frame to 513, in a chain of its own block of 16, and through `steady` ahead of a block
stage of 32, a keyed stage given its own input as its key gives the unkeyed chain's bits). At the
audit level a key that overlaps the output is caught, as a control is (`buffers_overlap`): a
stage ahead may write `out` before the key is read.

### 3.4 Where it may enter

A key enters by a control's rule (K9, `control.md` 3.6): every stage ahead of its stage is
frame-synchronous and of ratio 1, checked when the chain's type is formed; behind a block stage
it is refused (`refusals`, case 8), and so inside `oversample` and an STFT region. The patch
prints the rule's message as it stands, which speaks of a control; the library's speaks of "a
stage that takes a control or a key". The chain does not delay a key: a
latency ahead is the caller's to match, read from `latency_before<T>()`.

What a mismatch does is a limit the cards state. A kick that ducks a bass, the kick in the audio
too (`measure late`): where a latency ahead delays the audio and not the key, the key leads, and
the duck begins early, the kick's first 20 ms 3.05 dB lower at 16 frames and 8.38 dB lower at 64,
as a look-ahead would; where the key comes late, made by a path with a latency of its own, the
kick's onset passes before the gain falls, its peak 4.18 dB above the aligned one at 16 frames,
11.07 dB at 64 and 13.88 dB at 256. A key late by a few frames already lets a transient through,
so the guide's page shows `latency_before<T>()` used where a key's path and the audio's differ.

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

What silence does is each stage's own (`measure silent`): a compressor's reduction releases to 0,
its gain its make-up; an expander's closes to its range, so a keyed gate shuts; a leveler's gain
holds, its gate unmet. A compressor's `run_held` costs 98.3 instructions a stereo frame on the
M4F against `run`'s 219.3, and a filtered one's 183.4 against 234.2 (`table` 1, 2).

### 3.6 Holders

A key passes through holders as a control does (K11):

| Holder | A keyed stage inside it |
|---|---|
| a chain, `with_block<N>(...)`, `named` | carried (`chain_check`, cases 1 and 2) |
| `steady` | carried to a stage ahead of its block stage (`chain_check`, case 3); at or after it, refused by the rule |
| `oversample`, an STFT region | refused by the rule |
| `parallel`, `planar_section`, `agc`'s weighting, `feeding`, `fed_by` | refused, each with a message of its own: `catenae: parallel<> carries no key`, and so on (`refusals`, cases 7, 9 and 13) |
| `emit`, `inject` | hold a generator, which takes no key: `generator_traits` refuses a key in a generator's list (the patch does not, section 13) |

### 3.7 Events

A keyed stage's events are a stage's events, `control.md` section 4: none of the three keyed
stages has one.

### 3.8 The vocoder, which this leaves room for

A channel vocoder is a bank of band-pass filters over a modulator, an envelope taken of each
band, and the same bank over a carrier, each band scaled by its envelope and the bands summed
(as the Frontiers paper describes it). As a stage it reads the carrier as its audio and the
modulator as its key, `key_port` the modulator's channels, and writes the carrier's: what K2
defines. A vocoder of filters is frame-synchronous and of ratio 1, so it fits the port and the
rule as the dynamics do, its bank its own and its key copied as the detector's is. A vocoder of
transforms is a block stage, input group N, and the traits refuse a key at input group above 1,
as they refuse a control; `steady` carries a key only to a stage ahead of its block stage. That
vocoder would need a key handed to a block stage a group at a time, the vocoder's design to
decide. Nothing here closes that door: it is the rule of 3.4 and a sentence of the traits.


## 4. The detector

### 4.1 Its type

`compressor<S, Ch, Detect, Block>` and `expander<S, Ch, Detect, Block>` (K17). `Detect` says what
the level is taken of and through which stage:

| `Detect` | The level of |
|---|---|
| `detect::input<>`, the default | the input, as today: the type, the bits and the cost unchanged (K8) |
| `detect::input<F>` | a copy of the input that `F` has filtered: a de-esser, compression that listens to one band |
| `detect::key<K>` | a key of K channels |
| `detect::key<K, F>` | a copy of the key that `F` has filtered |

`Block`, 64 frames by default, is the copy's length where there is a filter, as `agc`'s is (K27), and
reads nothing where there is none. A keyed stage is a type of its own (K8); the sketch's
`sketch::compressor<S, Ch>` is the library's compressor bit for bit in every format, and its
`detect::key<Ch>` given its own input as its key is too (`host_check`, `same`). A stage with a
filter is made from its design and the filter, `compressor<float, 2, detect::input<hp>>(design,
hp{...})`, as `agc` is (CAT-STAGE-014), and has `filter()` beside `design()`; its `make(spec,
filter)` is the designer's.

### 4.2 What a filter may be

A frame-synchronous stage of ratio 1 over the detected signal's port: `port<S, Dc>` where `S`
floats, `port<q4_27, Dc>` in fixed point (section 6), `Dc` the input's channels or the key's. In
q15 and q31 it runs in place over the copy, or the stage does not compile, as `agc`'s weighting
must. It takes no control and no key. It may have a latency (K21): the detection is
then late by it, which the card states, and `measure late`'s numbers say what a late detection
lets through.

### 4.3 Its state, workspace and latency

The filter's state is in the stage's state, after the detector's values; the copy of `Block`
frames of `Dc` channels and the filter's workspace are the stage's workspace, none where there is
no filter. The audio never passes through the filter. The stage's latency is 0 and its tail 0,
whatever the filter's: what the filter delays is the detection.

### 4.4 A de-esser

Speech alternating a vowel (a 180 Hz pulse's first twelve harmonics, a peak of 0.216) and a
sibilant (noise through a band-pass at 7 kHz, its first peak 0.144), each a quarter of a second,
through a compressor of threshold -30 dB, ratio 4 and a soft knee of 6 dB, attack 48 frames,
release 2,400 (`measure deess`). Detecting its input, it takes 12.09 dB off the vowel and 7.50 dB
off the sibilant: the louder vowel decides. Detecting its copy through a high-pass at 5 kHz, Q
0.7071, it takes 0.97 dB off the vowel and 6.49 dB off the sibilant. A filter in the detector is
what makes the compressor a de-esser, and it costs 29.4 instructions a stereo frame on the M4F,
the high-pass's two channels and the copy (253.7 against 224.3, `table` 2).

### 4.5 The leveler's weighting

`agc<S, Ch, Weighting, Block>`'s third argument takes the same forms: `detect::input<W>` and
`detect::key<K, W>`, and `detect::key<K>`. A weighting written alone, as every `agc` is written
today, is `detect::input<W>`, and `unweighted` is `detect::input<>`, so no `agc` changes its type
(K22).


## 5. Each keyed stage

### 5.1 `compressor` and `expander`

The level is the log of the largest magnitude across the key's channels (K6), each frame, as the
input's is today; the gain computer, the detector and the gain are unchanged, and the gain
multiplies every channel of the audio. So a mono key of each frame's larger magnitude gives a
stereo key's gain, bit for bit, in every format (`host_check`: 0 of 96,000 samples differ), and a
mono key on a stereo bus is the usual case.

A voice ducking music (`measure duck`), the compressor at threshold -40 dB, ratio 8, knee 6 dB,
attack 480 frames and release 14,400, keyed by a voice whose peak is 0.216: the music is 23.28 dB
down at the end of a half-second of voice, within 1 dB of that depth 1,404 frames (29.2 ms)
after the voice begins, and 4.56 dB down at the end of a half-second's pause, the release's time
constant 300 ms. The numbers are the existing detector's; what the key adds is which signal it
reads.

A keyed stage costs what the unkeyed one does, less the channels it no longer reads: on the M4F
the float compressor is 224.3 instructions a stereo frame, keyed by one channel 219.3 and by two
225.4, and the keyed expander 185.3 (`table` 1). Through a chain a call of 64 frames is within
11 instructions of the bare stage's, keyed or not, on every key (`table` 4).

### 5.2 `agc`

The level is the weighted mean square of the key's channels, by an `agc_design<S, K>` whose
weights are the key's (K18), its power's scale following the count it sums; the gate reads the
key's level, and the gain multiplies the audio's channels. Given its own input as its key, the
keyed leveler is the library's bit for bit (`host_check`). Keyed by one channel it costs 223.4
instructions a stereo frame on the M4F in float against the unkeyed stereo one's 232.8, and in
q31 330.7 against 342.1 (`table` 3).

### 5.3 The counts

Instructions a stereo frame, the mean call of 64 frames over 200 (table 4: a call). On every
key the sketch's unkeyed compressor gives the library's checksum, and a keyed stage in a chain
the bare stage's.

**Table 1. A keyed compressor and expander in float, against the library's compressor** (`table` 1)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| the library's `compressor<float, 2>` | 3437.0 | 224.3 | 224.9 | 130.8 |
| the sketch's, `detect::input<>` | 3438.0 | 224.3 | 224.9 | 130.8 |
| `detect::key<1>` | 3399.7 | 219.3 | 218.9 | 124.8 |
| `detect::key<2>` | 3428.1 | 225.4 | 225.9 | 131.8 |
| the expander, `detect::key<1>` | 2295.8 | 185.3 | 184.8 | 121.6 |
| `detect::key<1>`, run_held (a flush) | 1352.5 | 98.3 | 97.3 | 70.4 |

**Table 2. A filter over the detector's copy** (`table` 2)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| the library's `compressor<float, 2>` | 3437.0 | 224.3 | 224.9 | 130.8 |
| `detect::input<biquad<float, 2>>` | 4277.1 | 253.7 | 255.4 | 159.3 |
| `detect::key<1, biquad<float, 1>>` | 3825.7 | 234.2 | 234.9 | 138.7 |
| the same, run_held (a flush) | 2064.7 | 183.4 | 184.4 | 139.4 |
| the library's `compressor<q31, 2>` | 238.4 | 238.4 | 242.3 | 258.0 |
| q31, `detect::input<biquad<q4_27, 2>>` | 563.8 | 577.9 | 579.9 | 588.1 |

**Table 3. Fixed point, and the leveler** (`table` 3)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| the library's `compressor<q15, 2>` | 240.8 | 240.8 | 242.8 | 260.4 |
| q15, `detect::key<1>` | 236.3 | 236.3 | 235.4 | 253.2 |
| the library's `compressor<q31, 2>` | 238.4 | 238.4 | 242.3 | 258.0 |
| q31, `detect::key<1>` | 235.0 | 237.0 | 235.0 | 252.8 |
| the library's `agc<float, 2>` | 3766.6 | 232.8 | 231.9 | 152.9 |
| `agc<float, 2>` keyed by one channel | 3562.4 | 223.4 | 222.5 | 150.9 |
| the library's `agc<q31, 2>` | 339.1 | 342.1 | 341.2 | 358.1 |
| `agc<q31, 2>` keyed by one channel | 323.7 | 330.7 | 334.7 | 343.8 |

**Table 4. Through a chain: a call of 64 frames** (`table` 4)

| | m4-softfp | m4f | m33 | m55 |
|---|---:|---:|---:|---:|
| `compressor<float, 2>`, run bare | 219970.1 | 14357.5 | 14390.6 | 8370.4 |
| the same in a chain, `process()` | 219938.2 | 14364.5 | 14397.6 | 8372.4 |
| `detect::key<1>`, run bare | 217581.0 | 14032.7 | 14007.2 | 7984.6 |
| the same in a chain, `process(..., key<K>(k))` | 217515.7 | 14043.7 | 14013.2 | 7987.6 |

### 5.4 The limits each card states

- **A silent key.** The compressor's gain rests at its make-up, the expander's at its range,
  shut, and the leveler's holds where it was (`measure silent`). A keyed gate fed no key mutes
  its audio, and a ducker fed none does not duck.
- **A key out of time.** Section 3.4's numbers: a key late by 16 frames lets a transient 4.18 dB
  above the aligned peak through a hard compressor, by 64 frames 11.07 dB.
- **A filter's latency.** A detection late by the filter's latency, the same numbers.
- **A key of more channels than the audio.** Allowed: the key's count is its own (K6).


## 6. Fixed point

Each keyed stage runs in q15, q31 and Q4.27 by the integer method it has (K10). Unfiltered, a
compressor's or an expander's level is `frame_level_fixed` of the key's own words, as it is of the
input's today, and the leveler's power is `agc_power_fixed` over the key's K channels with
`agc_design<S, K>`'s weights in Q2.14; keyed by its own input each is the library's stage bit for
bit (`host_check`). Keyed by one channel, the q15 compressor costs 236.3 instructions a stereo
frame on the M4F against 240.8, and q31's 237.0 against 238.4 (`table` 3).

A filter runs over a copy in Q4.27 (K28), `convert`'s bits, as `agc`'s weighting does, so a boost in
the filter has four bits of headroom above full scale. The copy is q15's exactly (a shift of 12),
and a filter that changes nothing gives q15's and Q4.27's stage bit for bit; q31's loses four
bits, rounded half up, and its level moves by at most 0.0001 dB at -60 dBFS, 0.0065 dB at -100,
0.0641 dB at -120 and 0.5606 dB at -140 (`measure copy`); over the battery's programme, 8,807 of
96,000 output samples differ from the unfiltered stage's, by at most 36 units of q31
(`host_check`). The cost is the filter's in Q4.27: on the M4F a stereo high-pass over the copy
takes the q31 compressor from 238.4 instructions a frame to 577.9 (`table` 2), the Q4.27 biquad's
64-bit products on a core without them. The card states it, and the guide's page gives a de-esser
in `float`.


## 7. The harness, the C ABI and the pages

### 7.1 The battery

- Each keyed stage against its unkeyed self given its own input as its key, bit for bit in every
  format; a mono key of each frame's larger magnitude against a stereo key; a filter that changes
  nothing against no filter, bit for bit where the copy is exact and within the stated bound in
  q31: what `host_check` does.
- The chain's entries as `chain_check` runs them, a key's length at the boundary
  (`check::key_length`), and the audit's overlap.
- The refusals as compile-fail cases, one to each message of sections 3.1, 3.2 and 3.6, each with
  its control.
- The generic harness's checks of a key, as its five of a control: a keyed stage given its key in
  calls of any length gives the same bits; its flush's key is silence; a key of another length
  traps; a holder carries its key; the stage's `has_key` and its list agree. Each proven on a
  fixture broken in the one way it exists to find.
- The limits of 5.4 measured and pinned.

### 7.2 The ratchet and the probes

The ratchet's rows: a keyed compressor at one and two key channels, a de-esser, a keyed expander
and a keyed leveler, in `float` and q31, a keyed compressor in q15, and a keyed compressor in a
chain. A probe set, `key`, holds a ducker and a de-esser in `float` to no software double, with
its link gate.

### 7.3 The C ABI

The eighth kind of row (K19): a chain whose stage takes a key. The key's values and their count
follow `written`, then each control's as the seventh kind has them, and a key of the wrong
length returns a status of its own, 11, `CATENAE_C_KEY_LENGTH`. The rows are the example's.

### 7.4 The example, its notebook and the guide's page

`examples/ducking.h` and `.cpp` (D53's page is written by a Fable agent over them): a voice-over
ducking music, the key mono on a stereo bus, with `latency_before<T>()` matching a high-pass in the
voice's path; and a de-esser, `detect::input<>` of a high-pass. The notebook draws the duck's gain
against the voice and the de-esser's reduction on a vowel and a sibilant, with the filter and
without, `measure`'s cases. The page is *A key*, after *A filter an LFO sweeps* (K29).


## 8. What this decision rewords

Each sentence keeps its words until the pull request that changes what it describes.

- **The charter.** "dynamics without a side chain" becomes "dynamics, with a key where a stage
  takes one". "Stages with two audio inputs" stays out, with a sentence: "A key, which a stage
  reads and does not output, is not a second audio input: its output is its input's (D63)."
- **D43.** Its last sentence, "A stage with two audio inputs stays out of the charter", gains: "A
  key is not one (D63)."
- **Section 3.5.** "A gain keyed by a second signal (ducking, a de-esser's split) is not
  decided. Section 2 lets two signals meet as channels of one wider port, and such a stage could
  be written so." becomes "A gain keyed by a second signal is the keyed `compressor`,
  `expander` and `agc` (D63)."
- **Section 13.** "and short of one a key, a side port of audio for a compressor or the leveler,
  which D61 leaves to a design and a decision of its own," is struck, and "a gain keyed" with
  it.
- **D59.** "It has one audio input, so it is dynamics without a side chain as section 2 means
  it; a gain keyed by a second signal is not decided here (section 3.5)" becomes "It has one
  audio input and may take a key (D63)."
- **D61.** "Later, each by a design document and a decision of its own: the key, which is audio
  and a side port and no control, and the UART's MIDI queue" becomes "Later: the key (D63), and,
  by a design document and a decision of its own, the UART's MIDI queue"; and its sentence "It
  amends neither the charter nor D19, D43 and D44, which the key's and the queue's decisions
  reword" keeps its words, which stay true.

D63 stands for the number the decision takes when it lands.


## 9. Questions for the maintainer

None is open. The eight the outline put are answered as K13 to K20, and the three that filling
it in raised as K21 to K23.


## 10. What the draft decides that no answer covers

Nothing now. The seven choices the draft had made, D1 to D7, the maintainer kept on 2026-12-11
as K24 to K30.


## 11. Pull requests

By K20, four, each in CC's row after the oscillator's parts:

1. **The detector.** `compressor` and `expander` take `Detect` and `Block`, with
   `detect::input<>` and `detect::input<F>`; `agc`'s third argument takes the `detect` forms
   (K22). No contract header changes: a stage with a filter is a stage as `agc` is. Its battery,
   requirements, ratchet rows for a de-esser in `float` and q31, and the probe set's de-esser.
2. **The key's port.** The traits, `port.h`'s entry, `check.h`, the chain's entries, refusals and
   slicing, `steady`, the holders' refusals and `generator_traits`', over fixtures; the contract
   page (`docs/contracts/control.md` gains a section, or `key.md` stands beside it); the
   generic harness's checks; the compile-fail cases; requirements.
3. **The keyed stages.** `detect::key<K>` and `detect::key<K, F>` in `compressor`, `expander` and
   `agc`, in every format, with their batteries and the ratchet's rows.
4. **The pages.** The example, the C ABI's eighth kind and its section, the notebook, the guide's
   page, the probe set `key` and its ceilings, and the words of section 8.


## 12. What would stop the work

- The library's battery failing over the port's change where the patch's did not: the patch is a
  prototype, and the library's form (K24, K26) is larger.
- A keyed stage's cost on any key above its unkeyed one by more than the channels it reads: none
  is, on the four keys counted (`table` 1 to 3); a key of as many channels as the audio costs at
  most 1.1 instructions a stereo frame more than the input, its second pointer.
- A holder that cannot carry or refuse a key with a message of its own: none was found.


## 13. What this design has not done

- **Hexagon** was not counted: its toolchain and a `qemu-hexagon` with plugins were not built for
  the sketch.
- **The sources** of 2.2 that could not be reached were not read, and nothing is cited to them.
- **The patch** does not give the chain's refusals a key's words, does not fold a `key_port`
  member into the list (K24), and lets a generator declare a key; its sketch of the stages is
  written over the library's kernel and not as the library's own headers, so the cards, the
  requirements and the names are this document's and not yet code's.
- **A filtered leveler's key**, `detect::key<K, F>` in `agc`, is not in the sketch; the compressor's
  copy measures what a filter over a key costs.
- **q31's filtered detector** was measured with a filter that changes nothing; a de-esser's
  numbers are measured in `float` alone.
