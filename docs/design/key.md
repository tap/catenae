<!-- Copyright 2026 Timothy Place -->

# The key: its design

**An outline.** This is the shape of the design of a *key*, a second audio signal a stage reads
beside the audio it processes and does not output. `PLAN.md` section 13 defers it ("short of [a
stage with two audio inputs] a key, a side port of audio for a compressor or the leveler"), section
3.5 leaves "a gain keyed by a second signal (ducking, a de-esser's split)" undecided, and D61 left
it a design and a decision of its own (`docs/design/control.md`, S4, S42 and 8.1), with room made
for it: the call's form of 3.5, the list of 3.3 and the rule of 3.6.

Section 1 is what the maintainer settled with the author on 2026-12-11, before anything was
written. Sections 2 to 8 list what each will say once filled in, and section 9 the questions the
document puts to him. He reads this outline before it is filled in. Filled in, it is audited, as
`control.md` was, and then he decides it as one decision of `PLAN.md` section 1, numbered when it
lands, a part of CC. Where this document and `PLAN.md` disagree, `PLAN.md` is right.

Each number the filled document quotes will come from a throwaway sketch, `docs/sketches/key/`, and
be quoted with the command that prints it. This outline quotes none.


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


## 2. Scope and sources

**In.** The key's port: what a stage declares, what a holder publishes, what the chain's call
takes, and where a key may enter. The detector stage of `compressor` and `expander` (K4), and the
keyed `compressor`, `expander` and `agc` (K5), in every format (K10). What the plan says that this
decision rewords (section 8). And the harness's rows, an example, the C ABI's section, a notebook
and a guide page, as for every milestone.

**Later, each by a design of its own.** The vocoder (K2). A key made by a chain the keyed chain
holds, which is the last part of CC's work (`control.md` S34, 8.5) and covers a key as it covers a
control.

**Out.** A keyed `limiter` (K5). A key at a rate other than its stage's input. A key in another
format (K7). A stage that outputs its key, or mixes it into its output: that is a stage with two
audio inputs, which section 2 keeps out.

**Sources.** Each is read before it is cited, and one that is not read is not cited. To be read:
- D. Giannoulis, M. Massberg and J. D. Reiss, "Digital Dynamic Range Compressor Design: A
  Tutorial and Analysis", JAES 60(6), 2012: the side chain, and where a detector's filter sits.
  `compressor` already cites it for its detector.
- J. D. Reiss and A. McPherson, *Audio Effects: Theory, Implementation and Application* (2015),
  chapter 6: ducking, the de-esser, and the sidechain filter.
- U. Zölzer (ed.), *DAFX: Digital Audio Effects*, 2nd ed. (2011): chapter 4's dynamics with a
  side chain, and the vocoder's chapter, for what K2 must leave room for.


## 3. The key's port

1. **What a stage declares.** A key port: its sample type (the stage's, K7) and its channel count
   (K6). A list of them beside `controls`, or one at most (Q1). Where `run` takes the key among
   `out` and the controls (Q2).
2. **The chain's call.** `key<T>(k)` beside `control<T, Unit>(c)`, in any order, found through
   the list a holder publishes (`control.md` 3.3); the refusals, each printing alone, as 3.5's
   eight do: no key for a keyed stage, a key for a stage that takes none, two for one stage, a key
   of the wrong channel count or type.
3. **Its length.** A key holds the call's frames times its channel count. The boundary check of
   a control's length (`check::control_length`, code 10) or one of its own (Q3); overlap with the
   audio at audit, as `buffers_overlap` is for a control.
4. **Where it may enter.** 3.6's rule (K9), with `latency_before<T>()`.
5. **In a flush.** A flush runs with no input, so it has no key. What a keyed stage detects then
   (Q4).


## 4. The detector stage

1. **Its type.** `compressor<S, Ch, Detector>` and `expander<S, Ch, Detector>`, `Detector`
   defaulting to none, so today's types and bits are unchanged (K8). What a detector may be: a
   frame-synchronous 1:1 stage over the detected signal's port, as `agc`'s `Weighting` is.
2. **Its port.** The stage's own channels when it detects its input; the key's when it is keyed.
   The detector runs over a copy, and the audio never passes through it, as `agc`'s weighting.
3. **How keyed and detector combine in the type** (Q5): one parameter naming what is detected
   and how it is filtered, or two.
4. **Its state, workspace and latency.** The detector's state in the stage's; its workspace, the
   copy's frames, in the stage's; no latency on the audio, the detector's own delay stated as a
   detection late by that much.


## 5. Each keyed stage

1. **`compressor` and `expander`.** The level is the largest magnitude across the key's channels
   (K6), in the log domain as today; everything after the level is unchanged. What a stereo key
   costs over a mono one.
2. **`agc`.** The level is the weighted mean square of the key's channels; the design's channel
   weights are the stage's (Q6). Its gate reads the key's level.
3. **The limits each card states.** A key that is silent while the audio is not: the gain at its
   rest, or at its floor. A key out of time with the audio by a latency the caller did not match.


## 6. Fixed point

Each keyed stage in q15, q31 and Q4.27 by the integer method it already has: the key enters the
same detector in the same word. What changes is the reduction across the key's channels and, for
`agc`, the weights. A model in integers checks each, as `agc`'s fixed point was.


## 7. The harness, the C ABI and the pages

1. **The battery.** Each keyed stage against its unkeyed self given the key as its input, bit for
   bit where the two must agree; the refusals as compile-fail cases; the generic harness's checks
   of a key, as its five checks of a control.
2. **The ratchet and the probes.** A keyed `compressor`, a de-esser and a keyed `agc` per format;
   a probe set and its link gate.
3. **The C ABI.** A kind of row for a chain whose stage takes a key (Q7).
4. **An example**, its notebook and the guide's page (D53): a voice-over ducking music, and a
   de-esser.


## 8. What this decision rewords

- `PLAN.md` section 2, the charter: "dynamics without a side chain" in, "stages with two audio
  inputs" out. A key is neither: the document gives the words.
- D43, which keeps such a stage out (`control.md` 8.1).
- Section 3.5's "a gain keyed by a second signal ... is not decided".
- Section 13's two entries: the key, and the gain keyed by a second signal.
- D59's "It has one audio input, so it is dynamics without a side chain as section 2 means it".
- D61's sentence that the key is left to a design and a decision of its own.


## 9. Questions for the maintainer

- **Q1.** A stage takes at most one key, or a list of them as a list of controls?
- **Q2.** Where `run` takes the key: after `out` and before the controls, or after them.
- **Q3.** A key of the wrong length is the boundary's `control_length` (code 10), or a check and
  code of its own.
- **Q4.** In a flush a keyed stage detects silence, so a compressor's gain returns to its rest;
  or holds the key's last level, as `run_held` holds a control.
- **Q5.** The keyed stage's type: one parameter that says what is detected and through which
  stage (`detect::input<Filter>`, `detect::key<K, Filter>`), or a channel count of the key and a
  detector, each its own parameter.
- **Q6.** A keyed `agc` with a key of K channels: weights of the key's channels in its design, or
  the key's channels weighted equally.
- **Q7.** The C ABI: a kind of row of its own for a keyed chain, or the seventh kind's controls
  widened to carry a key.
- **Q8.** The pull requests: the port and the chain's entries first, then the detector stage, then
  the keyed stages in every format, then the pages; or another order.
