<!-- Copyright 2026 Timothy Place -->

# Audit of the key's design

2026-12-11. The design of the key, `docs/design/key.md`, was filled in today over a throwaway
sketch and its questions answered by the maintainer (its K1 to K30). By the method of the earlier
design audits it is audited before he decides it. This is that audit, of the document and its
sketch `docs/sketches/key/` at `00ada24`. Five independent reviewers each read it through one
lens (the contract in C++; the numerics; the sketch tried against the design's words;
conformance with the library, the plan, the answers and the sources; the evidence and the
counts), each told that the sketch, its patch and its checks were the author's and proved little
by agreeing with the author, and each required to verify a claim before reporting it. The lead,
who wrote the design, then re-ran what stands behind every major finding, and behind the minor
ones that bear on a settled answer, with programs of the lead's own under
`docs/sketches/key/audit/`: `lead_stage.cpp`, `refusal_counts.sh`, and `expander_main.cpp` with
its `CMakeLists.txt`, counted by the sketch's `count.py`. A line quoted below as *lead:* is that
program's output, and its section is named. The reviewers' programs were under the session's
scratch directory and do not survive it.

| Written | The command |
|---|---|
| *lead (`in_place`)*, (`held`), (`mono`), (`agc_sum`) | `build-key/lead_stage in_place`, built as the file's opening comment says |
| *lead (`refusals`)* | `docs/sketches/key/audit/refusal_counts.sh /tmp/keyproto build-key` |
| *lead (`expander`)* | `cmake -S docs/sketches/key/audit -B build-key-audit-m4f ...` as the sketch's README builds a key, then `python3 docs/sketches/key/count.py m4f build-key-audit-m4f /tmp/libinsncount.so` (and `m55`) |

Nothing of the design is built, so nothing here is a defect of the library. Every finding is of
the design, its sketch or its patch. The document is not revised in this change: the choices in
the last section are the maintainer's, and it is revised by them.

## Result

60 findings. The key's mechanism held where it was tried hardest. A keyed stage given its own
input as its key is the library's stage bit for bit in all five formats, over calls of random
length from 0 to 513 frames, zero-length calls among them, and a filter that changes nothing gives
the library's bits wherever the copy is exact, at blocks of 64, 7 and 13. A keyed stage's
`run_held` is its `run` with a key of zeros, bit for bit, in every format, a filter over the copy
advanced over the zeros; reset from storage filled with 0xA5 or 0xFF it gives the zeroed bits. A
filter of exact latency 16 makes the detection 16 frames late exactly, and the stage still
publishes latency 0 and tail 0. Through the chain the key is checked at the boundary with code 11
before the output's room, a key overlapping `out` is caught at the audit level, `latency_before`
reads through `named` and `steady`, `steady` slices a mono key to a stereo stage in calls of 1 to
200 frames, a fixed block refuses a key of the wrong extent at compile time, and the patch builds
without a warning under the repository's sets on GCC 13 and Clang 18 at C++17, 20 and 23. K24's
form, a `key_port` member folded first into the published list, was prototyped in about 20 lines
over the patch and carries a key through `named`, `steady` and a flush. Every count on the four
keys reproduced to the instruction from a clean build, and every number `host_check`,
`chain_check` and `measure` print reproduced ("What held", below). What does not stand is in four
places.

**The held form.** The library promises that a stage with controls, run by `run_held`, writes
what `run` writes with every control repeating its last value (CAT-STAGE-021, the control page,
and the harness's check). The key is published as the first entry of that list, and K23 has
`run_held` read it as silence. So the promise, the page and the harness's check all contradict
K23, and the harness's driver gives every entry one value a frame where a key of K channels reads
K. The design changes none of them.

**What the sketch's filter does.** The sketch runs every detector's filter in place over its
copy, in every format, whether the filter is in place or not, where 4.2 allows a filter that is
not in place in `float`, `double` and Q4.27. A legal filter then detects the wrong level. And
because of it the sketch copies where `agc`'s form, which 4.1 cites, would not, so the de-esser's
cost in table 2 counts a copy the library's form would not make.

**What the counts were read as.** 5.1 and section 12 say a keyed stage costs what its unkeyed
self does, less the channels it no longer reads. The unkeyed expander was never counted. Over
the same signal, its key the sample of larger magnitude so that the two outputs are the same
bits, the keyed expander costs a third more on the M4F and the M55: the library's loop leaves the
exponential out once the gain is at rest, and the sketch's keyed loop does not.

**The words.** Section 8 rewords six places and leaves out the rows of `PLAN.md` the key's
mechanism makes false (D10, D27, D50, and four of sections 3, 4 and 7). Section 11 puts ratchet
rows and a probe in the first and third pull requests, where K20 has the harness after the keyed
stages. And the traits' refusals do not each print alone, as 3.1 says: under the patch five of
the thirteen cases print two or three messages, one of them false.

| Severity | Count | Meaning |
|---|---:|---|
| major | 6 | a claim that does not hold, a promise the design cannot keep, a contract it contradicts, or a settled answer it departs from |
| minor | 30 | a real point with a small fix or a narrow reach |
| note | 24 | recorded so the record is whole |

No answer of K1 to K30 is contradicted by a finding of the mechanism. Two have their grounds
changed: K20, whose order section 11 does not keep (5), and K22, whose "spelling" is two types or
an alias that D24 refuses (31). K23 stands, and what it contradicts is the library's own promise
of the held form (1). K26's "six" is not all the refusals a key's mistake meets (21). Seven
choices are the maintainer's (the last section).

## Major

### The contract in C++

**1. The held form's promise, the control page and the harness contradict K23, and the design
changes none of them.** 3.1: "`has_controls` is true of a keyed stage". 3.5 and K23: "a keyed
stage's `run_held` reads its key as silence". 7.1: the generic harness's checks of a key, "as its
five of a control". CAT-STAGE-021 (`requirements/stage.sdoc`): WHEN "A stage with controls is run
by ``run_held``", THEN "It writes the bits ``run`` writes with every control repeating its last
value"; `docs/contracts/control.md` says the same, and the harness's `held_is_run_repeating`
checks it over the stage's published list, which holds the key. CAT-STAGE-020's "A stage whose
list is empty takes no control, and declares the run of four arguments" is false under K24 for a
stage that declares a `key_port` and no `controls`. And the harness's driver gives each entry of
the list one value a frame (`driver::fill_one`), so a key of two channels reads past its buffer.
Section 2.3 lists the contracts the work changes and names no requirement; section 8 names none
either. Two reviewers ran the library's harness over a keyed stage of the patch: "after 200
frames, run_held is not run with every control repeating its last value", and under ASan with a
stereo key "heap-buffer-overflow ... READ of size 4 ... located 0 bytes after 288-byte region".
*Lead (`held`):* "a keyed compressor's run_held after 4800 frames, against run with the key
repeating its last value (-0.3809), over 2400 frames: 4800 of 4800 samples differ; the gain at
the end -7.85 dB held, -14.14 dB repeating". The requirement, the page's row and the harness
are reworded in the key's port pull request: a key is silent in the held comparison and the
driver gives each entry its `values_per_frame`. That follows from K23 and is no choice; how a
stage with a key and no control is told from one with a control is Q13.

**2. The traits' refusals do not each print alone, and one of them prints a false message.** 3.1:
"Three refusals are the traits', each printing alone (`refusals`, cases 10 to 12)". 3.6: holders
refuse a key "each with a message of its own" (K11). 3.1: "what holds stages asks the one or the
other by what it means". `refusals.sh` shows only the first message of a case. Three reviewers.
*Lead (`refusals`):* "case 10: 3 message(s)", at most one key, each of a unit of its own, and the
key first; "case 11: 2 message(s)", "a key is in its stage's own sample type" beside the key
first, for a stage whose key is `float` on a `float` stage (the patch's `key_format_of` reads the
list's first entry, there a control); and cases 7, 9 and 13 two each, "parallel<> carries no
control: give the stage the branches' channels" with "parallel<> carries no key", and the same
pair for `planar_section` and `agc`'s weighting. A reviewer shows `feeding` and `fed_by` print
their pair too, and K24's prototype prints both for `parallel` over a stage that declares no
control at all. `has_controls` is true of a keyed stage and the design names no trait for a
control besides the key, so a holder cannot ask "by what it means" with the two traits it has,
nor a holder of holders. Q13.

### The sketch

**3. The sketch runs every detector's filter in place over its copy, and a legal filter detects
the wrong level.** 4.2: "A frame-synchronous stage of ratio 1 over the detected signal's port:
`port<S, Dc>` where `S` floats ... In q15 and q31 it runs in place over the copy, or the stage
does not compile, as `agc`'s weighting must." So in `float`, `double` and Q4.27 a filter that is
not in place is allowed. `key_sketch.h` copies each piece into the workspace and runs the filter
with that one buffer as input and output in every format, and never reads `is_in_place`; `agc`'s
weighting reads the input and writes the workspace in `float` and Q4.27, and needs no copy. Nor
does the sketch refuse a q15 filter that is not in place, or check the filter's output port,
which `agc` checks (a filter writing one channel for two compiles and reads past what it wrote).
*Lead (`in_place`):* a filter that swaps two channels, declared not in place, over a programme
whose largest magnitude a swap leaves alone, "95978 of 96000 samples differ, by up to 0.32 dB"
from the library's compressor; a reviewer's swap by `mix` differed by up to 17.94 dB. And 4.4's
"it costs 29.4 instructions a stereo frame on the M4F, the high-pass's two channels and the copy"
counts a copy that `agc`'s form, which 4.1 makes the model, does not make in `float`.

### The evidence

**4. The keyed expander costs a third more than its unkeyed self, which was never counted.** 5.1:
"A keyed stage costs what the unkeyed one does, less the channels it no longer reads: ... and the
keyed expander 185.3 (`table` 1)". Section 12: "A keyed stage's cost on any key above its
unkeyed one by more than the channels it reads: none is, on the four keys counted (`table` 1 to
3)". Table 1 has no unkeyed expander, so neither claim could be checked from the document, and
185.3 sits beside the compressor's 224.3. The evidence reviewer counted both over one signal,
the key each frame's sample of larger magnitude so that the outputs are the same bits: on the M4F
the library's `expander<float, 2>` 129.6 instructions a stereo frame and the keyed 176.1, on the
M55 88.4 and 117.2; the library's loop has a branch that leaves `expf` out once the reduction is
at rest, and the sketch's keyed loop calls it every frame. *Lead (`expander`):* "exp_lib 8379.3 a
call", "exp_key1 11271.6", checksums equal, 130.9 and 176.1 a stereo frame on the M4F; on the
M55 88.5 and 118.5; the compressor, keyed and not over the same signal, 219.3 and 224.3 on the
M4F and 124.7 and 130.7 on the M55, which keeps 5.1's sentence for the compressor. The source of
neither loop has the branch: the compiler makes it in the one and not in the other. Q15.

### Conformance

**5. Section 11 departs from K20's order.** K20: "the detector stage ...; the key's port ...; the
keyed `compressor`, `expander` and `agc` in every format; then the harness, the example, the C
ABI's section, the notebook and the guide's page." Section 11's first pull request brings
"ratchet rows for a de-esser in `float` and q31, and the probe set's de-esser", its third "the
ratchet's rows", and its fourth "the probe set `key` and its ceilings", so the probe is in two
places. No row of section 1 marks the departure. *Lead:* by reading, section 11 against K20. The
library's milestones have put each part's ratchet rows in that part's pull request (CC's first
part had its five), which is what the draft followed; K20 says otherwise. Q12.

**6. Section 8 leaves out the rows the key's mechanism makes false.** Section 8 rewords the
charter, D43, 3.5, 13, D59 and D61. D10 (`PLAN.md` line 68): "nothing is inferred from a member
that is missing", with one exception "stated as one: a stage with no `controls` member takes no
control (D61)"; a stage with no `key_port` takes no key is a second. D27 (line 69) allows one
run-time check at a fixed block, "an entry that takes a control checks that control's length",
and its audit clause names a control; 3.3 adds a key's. D50 (line 63): "a chain that holds a
control has entries that take each control after `out` and none without them". Section 3.2's
table row "A stage with no `controls` member takes none" (line 184), section 3.4's bullet on
`check::control_length` (353 to 355), section 4's bullet on controls (557), and section 7.5's "A
seventh kind came with ..." (997), which K19's eighth kind extends. D61 listed each row it amended;
2.3 lists the contracts and section 8 does not carry them to the plan. One reviewer. *Lead:*
`grep -n` finds each sentence at the line given.

## Minor

| | Where | Finding |
|---|---|---|
| 7 | 5.1 | **A mono key of each frame's larger magnitude is not a stereo key's gain at the most negative word.** "bit for bit, in every format (`host_check`: 0 of 96,000 samples differ)". The magnitude of -32768 is not a q15 word. `host_check` reports this case as `differ == 0 \|\| is_fixed_point`, passing every fixed format whatever it counts, and its programme never reaches full scale. Two reviewers. *Lead (`mono`):* over a programme one frame in four at the most negative word, "q15 192 of 48000 samples differ", "q31 0 of 48000". A key of the sample of larger magnitude, sign kept, gives 0 in every format (a reviewer's). The words say "the sample of larger magnitude". |
| 8 | 5.2, K18 | **The keyed leveler's powers add, so a mono key reads 3 dB below a stereo key of the same programme.** 5.2: "the weighted mean square of the key's channels ... its power's scale following the count it sums". In `float` `agc_power` is the weighted sum; in fixed point the scale is a unit and the level takes it out again. The scale does follow K: a key of (v, 0) is `key<1>` of v bit for bit. Two reviewers. *Lead (`agc_sum`):* two equal channels at -30 dBFS RMS, target -20 dB, "keyed by both channels ... 6.924 dB", "keyed by one of them ... 9.855 dB". Q14. |
| 9 | 3.4 | **The late key's test moves the kick and not the bass.** `measure late` writes the audio as `kick(t - lag) + 0.1 sin(2 pi 55 f / fs)`, so the bass's phase against the kick moves with the lag. Delaying the whole audio, as a latency would: late by 16, 64 and 256 frames +4.26, +11.33 and +11.46 dB, not 13.88 at 256; leading -2.99, -9.01 and -10.35 dB. The 16-frame figures stand within 0.1 dB; the growth from 64 to 256 is the bass. The reading of the signs stands. One reviewer. |
| 10 | 4.4 | **"The louder vowel decides" is not what the test shows.** The sibilant alone, the vowel replaced by silence, is still cut by 6.81 to 7.19 dB, and the vowel alone by 11.92: each is cut by its own level. The high-pass does not deepen the sibilant's cut (7.50 to 6.49 dB); it stops the vowel being compressed, its copy 15.2 dB down at 2,160 Hz. The conclusion holds and its reason does not. One reviewer. |
| 11 | 6, 7.1 | **"At most 36 units" is one programme's figure, and the level's figures are of positive samples.** Over other designs a filter that changes nothing moves q31 by 652 units (a compressor at -60 dB, ratio 20, make-up 20 dB), 99 and 76; 7.1 asks the battery for "the stated bound". The copy rounds the signed value half up, so a negative tie's magnitude rounds down: 0.0646 dB at -120 dBFS and 0.5993 at -140, where `measure copy`, rounding magnitudes, prints 0.0641 and 0.5606. And "the battery's programme" is `host_check`'s. Three reviewers. |
| 12 | 5.4 | **A flush behind a latency the key was matched to detects the audio's last frames against silence.** A caller who delays the key by `latency_before<T>()` holds its last L frames in that delay; the flush gives the stage zeros while the audio's last L frames come out. A gate behind a delay of 300 frames, a hit 250 frames before the end: -13.47 dB where a matched key gives -0.63. A ducker moves 0.15 dB. K16 stands; the card states it. One reviewer. |
| 13 | 4.2, 5.4 | **A filter's latency is not "the same numbers" as 3.4's.** A de-esser with a linear-phase FIR high-pass at 5 kHz of 15, 31 and 63 taps moves the sibilant's onset by up to 0.35, 0.64 and 1.15 dB and the mean by 0.04 dB at most, far below 3.4's kick. And `detect::input<F>` cannot be realigned by any delay ahead, which delays the audio and its copy alike; only the key's form can. One reviewer. |
| 14 | 6 | **"Four bits of headroom above full scale" is for an input within full scale.** A Q4.27 stage given 8.0 (+18 dBFS, legal in the format) through a +12 dB boost reduces by 22.56 dB where its level asks 27.05, the copy pinned at 16; `agc`'s card states the same limit for its weighting. One reviewer. |
| 15 | 7.1 | **The harness's driver cannot run a key of more than one channel** (finding 1's overflow), **and two of 7.1's five checks cannot be made as worded.** "A key of another length traps": the harness drives a stage's `run`, and 3.3 gives the length check to the chain's entry alone; the sketch's `run` reads the key without a check even at audit, where a library stage checks `out.size() >= in.size()`. "The stage's `has_key` and its list agree": `has_key` is computed from the list, so no fixture can break it at run time; it is a compile-fail case. Two reviewers. |
| 16 | 4.1, D54 | **A keyed stage whose filter holds a view does not say so, and D54 is not addressed.** `agc` publishes `holds_view` and `is_chain` after its weighting, and D59 records that D54's 512 bytes follow the weighting's. The sketch publishes neither: a compressor over `fir<float, 1, 255>` goes into a mailbox where the filter alone does not. K21 names a short FIR. Three reviewers. Q16. |
| 17 | 4.1, K27 | **`Block = 0` compiles, and a filtered stage then never returns.** `agc` asserts `Block >= 1`. One reviewer. |
| 18 | 4.2, 3.6 | **The filter is a holder the design does not list.** 4.2: "It takes no control and no key". In the sketch a keyed compressor as another's filter is refused only by an overload that does not match; it is not in 3.6's table or 7.1's compile-fail cases, and K11 asks a message of its own. Two reviewers. |
| 19 | 3.2 | **Table 4 is "at most 11 more", not "within 11".** On the M4 without an FPU the chain is 31.9 and 65.3 instructions a call cheaper than the bare stage. One reviewer. |
| 20 | 5.3, 6, 12 | **The keyed rows read another signal than the unkeyed ones.** The input changes level every 20 calls, the key every 10, and `comp_key2` draws its key from the same generator, so the input of its later calls is not kind 1's. Like for like, with checksums equal: q15 keyed by one channel 239.8 against 240.8 on the M4F (the design 236.3), 255.9 against 260.4 on the M55; a key of as many channels as the audio costs the compressor 1.98 more on the M4F and the stereo-keyed leveler 4.06 in `float` and 9.64 in q31, so section 12's "at most 1.1 instructions" does not hold. One reviewer. |
| 21 | 3.2, K26 | **The chain meets more than six of a key's mistakes.** Two keyed stages of one type in one chain print "a stage with a control has one type or name in its chain"; a key's values given bare print "a control is given as control<Stage, Unit>(values)". Neither is in 3.2's table. One reviewer. |
| 22 | 3.1, 3.8 | **The traits' shared refusals speak of controls to a stage that declares none.** A keyed stage with no `run_held` prints "a stage with controls declares std::size_t run_held(...)", with a run of four "a stage with controls has no run of four arguments", at an input group of 2 "a stage that takes a control is frame-synchronous", and whose `run` takes no key "...each control's input_view", which does not say where the key goes. One reviewer. |
| 23 | 3.6, 3.4 | **The holders' refusals are cited to cases that do not try them.** 3.6 cites cases 7, 9 and 13 for `feeding` and `fed_by`, which no case compiles; 3.4 has `oversample` and an STFT region refused by the rule, and no case shows either. Reviewers compiled `feeding`, `fed_by` and `oversample` and found them refused as said; the STFT region is unchecked. Two reviewers. |
| 24 | 13 | **Section 13's list of what was not done is short.** Not counted: the unkeyed expander (4), the leveler keyed by as many channels as its audio, `double`, Q4.27, the expander in fixed point, a q15 leveler. Not shown by a sketch program: `check::key_length` at run time (a reviewer's prints "check_failed: code 11"), the audit level's overlap. GCC alone for the refusals; every `measure` section in `float`, not only the de-esser; `measure silent` runs `run` over a zero key, not `run_held`; `chain_check`'s fifth case in one order (the other holds, a reviewer's). And the patch's key is a class of its own, `key_port<S, Ch>` with `unit_type = key_kind`, where the design's is a plain `port<S, K>`, the name colliding with K24's member. Three reviewers. |
| 25 | `PLAN.md` 13 | **The strike in section 13 breaks the sentence that stays.** Struck: "and short of one a key, ... which D61 leaves to a design and a decision of its own,". What follows, "as it leaves the UART's MIDI queue;", then has no antecedent. "'a gain keyed' with it" quotes part of an item that reads "a gain keyed by a second signal (D59, section 3.5)", and the next paragraph ends "A key is not one of its uses, being audio (the design's S4), and stays above", which is false once the key leaves the list. One reviewer. |
| 26 | 8 | **Other sentences on a side chain or two signals.** The charter: "Two signals meet only as channels of one wider port ... or as groups of channels" (`PLAN.md` 126 to 127). Section 4: "Both forms are what a side chain is later built from" (545 to 546). D59's body: "The level is the mean square of a copy of the input that `Weighting` has filtered" (79), and 3.5's table "Configured \| an `agc_design<S, Ch>`", both wrong for a keyed `agc`. `control.md`'s S1 names "a compressor's side chain" as a case for controls, and the design does not say how it stands to it. One reviewer. |
| 27 | 2.3, 3.6, K11 | **`oversample` refuses a key by the rule's message, not one of its own.** K11 lists it among the holders refusing "each with a message of its own"; 2.3 leaves it out of that list and 3.6 has it "refused by the rule", as `control.md` 3.10 and the library's `control_in_oversample` case have a control. The design is right by `control.md`, and does not say K11's words do not hold for it. Two reviewers. |
| 28 | 2.1 | **S34 and 8.5 are read as more than they say.** 2.1: the chain that holds the chain making its control "covers a key as it covers a control (`control.md` S34 and 8.5)". S34 speaks of a control; 8.5 leaves open "whether it takes that case, and if so how it stands to ... the key's side port". One reviewer. |
| 29 | 2.2, 3.8 | **The Frontiers paper is characterised beyond what it says.** The three quotes are word for word. But the paper calls ducking external-adaptive when the trigger is not heard ("This would be a case where the term external adaptive is appropriate", of pads ducked by a kick "we can not hear"); a voice over music, K29's example, is its cross-adaptive case. And 3.8's vocoder, "a bank of band-pass filters ... each band scaled ... and the bands summed (as the Frontiers paper describes it)": the paper mentions no band-pass filters and no sum, and calls the vocoder "an application of cross-synthesis". One reviewer, from the paper's text. |
| 30 | 2.2 | **Two citations.** Verfaille, Zölzer and Arfib (2006) is in IEEE Transactions on Audio, Speech, and Language Processing 14, 1817 to 1831, as the Frontiers paper lists it, not "IEEE Trans. Speech Audio Process. 14(5)". Reiss and McPherson's sidechaining, ducking and de-esser are sections, by the publisher's contents within one chapter, Audio Production (12 in the first edition), not "the book's chapters"; the placement is probable, the listing not labelling its heading. One reviewer. |
| 31 | 4.5, K22 | **K22's two spellings are two types, or an alias D24 refuses.** As a class template `agc<float, 2, kw>` and `agc<float, 2, detect::input<kw>>` are two types, and `stage<T>()`, `latency_before<T>()` and `key<T>` find the one written; as an alias the old spelling's type changes, its target a second template, which D24's "no `basic_<name>`" rules out. And "the library's own pages write the `detect` form": `examples/leveling.h` writes `agc<float, 2, biquad<float, 2, 2>>`, the guide's Leveling page includes it, and no pull request of section 11 changes them. Two reviewers. Q18. |
| 32 | glossary | **"Key" and "detector" each have two senses.** "Key" is a bench target throughout (`bench.yml`'s six keys, `bench/README.md`, `PLAN.md` 1445), and the design writes "A keyed stage's cost on any key" and "on every key". "Detector" is the `Detect` form in K4 and section 4's title, and Giannoulis's peak detector in 5.1 ("the gain computer, the detector and the gain are unchanged"), and `agc` has a `detector_port`. Rule 6 of `PLAN.md` 11.2 asks a row telling them apart, as *profile*'s does. One reviewer. |
| 33 | 7.4 | **The de-esser is written `detect::input<>` of a high-pass.** 4.1's table has `detect::input<>` as the unfiltered default; a de-esser is `detect::input<F>`. One reviewer. |
| 34 | 10, 11 | **"Nothing now" leaves two things open.** The second pull request's "`docs/contracts/control.md` gains a section, or `key.md` stands beside it" is undecided, and the filter as a holder (18) and D54 (16) are unsaid. One reviewer. Q17. |
| 35 | 8, 11 | **Section 8 and section 11 disagree on when the plan's words change.** 8: "Each sentence keeps its words until the pull request that changes what it describes"; the fourth pull request has "the words of section 8", all of them, though the keyed stages land in the third. One reviewer. |
| 36 | 3.6, `generator_traits` | **K24 changes the generator's refusal.** 3.6: "`generator_traits` refuses a key in a generator's list"; in K24's form it refuses a generator that declares `key_port`, and a `key_port` that is not audio (a spectrum) needs a refusal of its own. K24's "`controls` lists controls alone" holds of a stage's own member; the traits' published list and a holder's hold the key. Whether `keyed<>` is public decides whether 3.1's third refusal "cannot be written". One reviewer. |

## Notes

| | Where | Note |
|---|---|---|
| 37 | 3.2 | A key in a format that shares storage with the stage's, a Q4.27 signal's words to a q31 stage, compiles; a control has the same limit. K7 is checked on storage alone. |
| 38 | 3.2 | A local named `key` hides `key<Stage>`: `key<D>(key)` fails on both compilers. The guide does not name a buffer `key`. |
| 39 | 7.3 | The eighth kind's "the key's values and their count" does not say whether the count is of values or frames, and the kind adds a parameter to the 22 sections' macros (44 places in the manifest), mechanically. |
| 40 | 4.1 | The sketch's unkeyed compressor publishes a 16-byte state and `rests_at_zero` 0 where the library's has 8 and 1, the q15 expander 16 where 12; it has no `set_design()`, `make()` or `filter()`, and its `agc` no `Block`, though its comment says so. The bits are the library's. |
| 41 | 7.1 | `host_check`'s q31 line accepts any count of differing samples; a reviewer's run differed in 773 of 60,000. |
| 42 | 5.1 | "Within 1 dB of that depth 1,404 frames (29.2 ms) after the voice begins" is from a gain of -4.56 dB, the third onset; from rest it is 1,508 frames (31.4 ms). Recovery to within 1 dB of unity takes about 944 ms. 1,404 frames is 29.25 ms. |
| 43 | 5.4 | `measure silent`'s leveler case cannot fail: the gain is at its +12 dB limit. Inside its limits, gated, the gain holds within +0.06 dB as the envelope falls to the gate; ungated it rises 2.0 dB. `measure` prints 11.76 and then 11.77 dB. |
| 44 | 5.4 | "A keyed gate fed no key mutes its audio": it attenuates by its range, which mutes in `float` only near 200 dB and in fixed point above about 168.6 dB. |
| 45 | 3.4 | "The kick's first 20 ms 3.05 dB lower" is the peak over those 20 ms. |
| 46 | 5.3 | The checksums hash two samples a call, 400 of 25,600, and are printed by `count.py`, not by `table.py`, the command the design names. |
| 47 | 4.4 | The voice is "a pulse train's first twelve harmonics, each 1/h": sines at 1/h are a sawtooth's spectrum. |
| 48 | 4.4 | `measure deess`'s "the last second" is frames 144,000 to 168,000, one vowel and one sibilant. |
| 49 | 5.1 | `measure duck`'s "a compressor over music" runs over a constant 1e-3; a keyed gain does not depend on its audio, so the numbers stand. |
| 50 | 3.5 | On the M55 a filtered keyed stage's `run_held`, 139.4, costs more than its `run`, 138.7; 3.5 quotes the M4F. |
| 51 | 4.4 | The counted de-esser (release 4,800, make-up 3 dB, the ratchet's noise) is not 4.4's measured one (release 2,400, no make-up). The 29.4 is still 253.7 - 224.3. |
| 52 | 3 | "126 lines added and 5 removed in ten headers" names no command; `git diff --stat` in the patched checkout prints it. |
| 53 | 3 | "So the patch moves no bit of what takes no key": the battery checks pinned outputs and what its tests assert, not every bit. |
| 54 | header | "The oscillator's first part landed": at `9fbf50b` its second, `oscillator.h` and `phasor.h`, had landed too. |
| 55 | 8 | The charter's new sentence, "is not a second audio input", stands beside K2's "a second audio signal a stage reads" and the quoted "secondary audio input". |
| 56 | 3.3 | The audit level's overlap of a key and `out` is caught (code 72) and not checked at the boundary, as said. |
| 57 | 3.5 | K23 held where it was tried: a flush through a keyed stage with a high-pass over its key, behind a delay of 300, is `run` and then a silent key; through `steady` it is zeros and a zero key. |
| 58 | 6 | The de-esser of 4.4 in q31 and in q15, its filter in Q4.27, cuts -12.09 and -7.50 dB unfiltered and -0.97 and -6.49 through the high-pass, as `float` does: what 13 of the design says was not measured. |
| 59 | 3.1 | A planar `key_port` is refused alone in K24's prototype (K25), and a conditional base beside `one_to_one_immediate` makes the member "absent otherwise" at no byte. |
| 60 | 2.2 | Giannoulis, Massberg and Reiss (JAES 60(6), 2012) and Reiss and McPherson (2014, chapter 6) are cited as the library's headers cite them; the works not reached are said to be not cited. |

## What held

- **The mechanism, bit for bit.** Keyed by its own input, `compressor`, `expander` and `agc` with
  `detect::key<2>` are the library's stages in `float`, `double`, q15, q31 and Q4.27, over calls
  of random length from 0 to 513 frames partitioned unlike the library's run. A filter that
  changes nothing gives the library's bits at blocks of 64, 7 and 13 wherever the copy is exact,
  q15's frames at -32768 among them. `run_held` is `run` with a key of zeros in every format, the
  filter advanced over them. D49 from 0xA5 and 0xFF. A filtered keyed stage is the same however
  the calls divide the frames. K18's scale: K = 1, and K = 2 given (v, 0), the same bits in every
  format.
- **K21 and 4.3.** A `delay<float, 1, 16>` as the filter makes the detection 16 frames late
  exactly, and the stage publishes latency 0, tail 0 and residue 0.
- **The chain.** Code 11 at the boundary for a mono key one value short, a two-channel key given
  one value a frame and a fixed block's short key, before the output's room; code 11 free in
  `check.h` and the C ABI's statuses; the overlap at audit; `latency_before` 10 through `named`
  and 15 through `steady`; `steady`'s slicing; fixed blocks of the right extent at K = 1 and 2,
  a wrong one refused at compile time; the entry rule refusing a keyed stage in `oversample`, an
  STFT region and after `steady`'s block stage; `chain_check`'s five cases in another build; the
  thirteen refusals' first messages as 3.2's table and 3.1 say; K14's order; K25.
- **Warnings and standards.** The patch's headers give no warning under `tools/warnings/` on GCC
  13 and Clang 18 at C++17, 20 and 23.
- **The numbers.** The duck (23.28 dB, 4.56 dB, 1,404 frames, a 300 ms release); the de-esser
  over four seeds of a reviewer's own noise (the vowel 12.09 dB; the sibilant 7.15 to 7.59;
  through the high-pass 0.97 to 1.07 and 6.13 to 6.56), its filter Butterworth at -3.01 dB at 5
  kHz; silence's rests; q15's copy a shift of 12 and its level the sample's at all 65,536 values;
  q31's copy `convert`'s bits.
- **The counts.** Every row of all 20 workloads on the four keys from a clean build, mean,
  worst, checksum and `.text`, as committed; `table.py` printing the same; every figure in the
  prose; the checksums' equalities; "Total Tests: 2020".
- **The record.** K1 to K20 word for word as first recorded, K21 to K23 the draft's
  recommendations, K24 to K30 its D1 to D7; every passage of `PLAN.md` and D61 that section 8
  quotes verbatim; the references to `control.md`; the library's names, codes and requirements
  the design cites; the patch's size; the three Frontiers quotes word for word; no breach of the
  binding rules.

## Not checked

MSVC and AppleClang for the patch and K24's prototype; Hexagon for anything. The library's whole
battery over K24's form, which is a prototype of 20 lines. The C ABI's eighth kind and the
harness's key checks, which nothing prototypes. The keyed leveler with a filter, which the sketch
does not have. Reiss and McPherson's and Zölzer's texts, which no one reached. The lead did not
run again the numerics reviewer's models (findings 9 to 14), the like-for-like counts other than
the expander's and the compressor's (20), or the notes.

## What is the maintainer's

Each with the lead's recommendation. None is acted on in this change. Their numbers follow the
design's own questions, Q9 to Q11.

| | Choice | Recommended |
|---|---|---|
| Q12 | **The harness's place in the order** (5). K20 has it after the keyed stages; the library's milestones have put each part's rows with it. | Each part brings its ratchet rows and its probe's figures, as CC's earlier parts did, and K20's "then the harness" means the generic harness's key checks and the probe set `key` in the last: the first pull request counts its de-esser, the third its keyed stages, and the probe is in the fourth alone. The other way moves every row to the fourth, and the first three land uncounted. |
| Q13 | **How a holder tells a key from a control** (1, 2, 22). | `has_controls` means a control besides the key, read from the stage's own `controls`; `has_key` the key; and the published list, the key first, is what the chain and the harness walk, asked as a list and not through `has_controls`. Each holder then asks the one or the other and prints one message; CAT-STAGE-020 and 021, the control page's rows and the traits' shared refusals are reworded by it, the held comparison giving the key silence (K23) and the driver each entry's values a frame. The other way keeps `has_controls` as the list's and adds a third trait for a control besides the key, which every holder and every holder of holders then asks. |
| Q14 | **A keyed leveler's channels** (8). | They add, as an unkeyed leveler's do ("the channels' powers add", its card), so a key's level is its programme's sum: 5.2's words say "sum", and the card states that a mono key of a stereo programme reads 3.01 dB below the programme and that a weight of 2 restores it. The other way divides by the key's count, and a keyed leveler given its own input is no longer the library's stage bit for bit. |
| Q15 | **The expander at rest** (4). | The library's keyed and unkeyed loops write the rest in their source: open and at rest the frame is the input, the exponential left out, as `expander.h` already promises of fixed point ("open and at rest, the output is the input bit for bit"). The keyed stage then costs what the unkeyed one does, and the counts carry the unkeyed expander's row beside the keyed. The other way states the third on the card. |
| Q16 | **What a filter held by a keyed stage publishes** (16). | As `agc` does: `holds_view` and `is_chain` follow the filter, so a stage over a long FIR goes into a mailbox only where the filter does, and D54's 512 bytes follow the filter's. |
| Q17 | **The key's contract page** (34). | A section of `docs/contracts/control.md`, the key entering by the control's rule and sharing its list, the call and the flush; with K24 the section says how the key is declared apart. The other way is a page of its own, `docs/contracts/key.md`, linked from the control page. |
| Q18 | **K22's spelling** (31). | Two types with the same bits, said so: `agc<S, Ch, W>`, a weighting written alone, is the type it is today, and `agc<S, Ch, detect::input<W>>` a second; a chain finds the one it holds by the spelling it was written with. The library's example and the guide's Leveling page are written in the `detect` form in the fourth pull request, the page by a Fable agent. The other way withdraws the bare spelling and rewrites every `agc` with a weighting. |

The rest are corrections the design document owes without a choice: the requirement, page and
harness of finding 1 reworded by Q13; the sketch's filter run from its input into the workspace,
its in-place rule, its output port, its `Block` and its holder's refusal, and 4.4's cost counted
again (3, 17, 18); the rows section 8 leaves out, the strike's sentence, and the other places
(6, 25, 26); the mono key's words (7); the late key's test with the whole audio delayed, the
de-esser's reason, the copy's figures with negative samples and a bound said as a level, the
flush's and the filter's limits, the headroom (9 to 14); the harness's checks said as they can be
made (15); the counts like for like, table 4's words, and section 12's (19, 20); the chain's
refusals in a key's words, all of them, and the traits' (21, 22); the cases cited and the STFT
region tried (23); section 13 (24); `oversample` (27); S34 (28); the sources and their citations
(29, 30); the glossary's two rows (32); the de-esser's spelling (33); the timing of section 8's
words (35); K24's consequences (36); and the notes (37 to 60).

## What this does to the plan

The pull requests of section 11 stand in K20's order, with Q12 deciding where the counts go. The
first, the detector, cannot start from 4.2 and 4.4 as written: the sketch's filter is mended
(3), Q16 is decided, and the de-esser counted again. The second, the key's port, cannot start
from 3.1 and 3.6 as written: Q13 is chosen first, and with it the requirements, the control
page and the harness's driver are reworded in that pull request (1, 15). The third waits for
Q14 and Q15. Section 8 is rewritten with every row of finding 6 before the plan's words change,
and section 12's stops are tried again after Q15. Nothing here touches the oscillator's later
parts or the MIDI queue.
