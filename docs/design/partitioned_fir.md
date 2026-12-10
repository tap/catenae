<!-- Copyright 2026 Timothy Place -->

# A long FIR by partitioned convolution: a proposal

This is a proposal for a stage that convolves with a response of seconds, loaded at run time: a
reverberator from a measured room, a loudspeaker's correction, a cabinet. `fft_fir` is one partition
(its block at least the taps less one), so a response of 96,000 taps there is a block of 96,000 frames
and a latency to match. The stage proposed here splits the response into partitions of one block each
and runs them over a delay line of past spectra, so its latency is one block whatever the response's
length. `PLAN.md` says what is decided, and where this document and `PLAN.md` disagree, `PLAN.md` is
right.

**As proposed, 2026-12-10.** Nothing of it is decided. It was written on a question from outside the
library: CatTools, which carries TapTools' objects onto catenae's contracts, could not carry
`tap.convolve~`, a uniformly partitioned convolver of four paths (true stereo) whose response is loaded
from a Max buffer while audio runs. It has not been audited. It has no sketch yet, and so it quotes no
measured number; the sizes in section 6 are counted from the layout. Section 10 says what is measured
before it is decided.

Contents: 1 scope and sources; 2 what the library has; 3 the stage; 4 the arithmetic; 5 the design
and its storage; 6 the state and its size; 7 replacing the response while audio runs; 8 where the
work falls; 9 formats and bits; 10 the evidence; 11 the requirements and the battery; 12 the pull
requests, as a candidate; 13 questions for the maintainer.


## 1. Scope and sources

**In.** `partitioned_fir<S, In, Out, Block, Partitions>`: an FIR from each of `In` channels to each of
`Out` channels (a matrix of paths, true stereo its 2 by 2), each path's response up to `Partitions *
Block` taps, by uniformly partitioned overlap-save. Its design, a table in storage the caller supplies,
made by `make()` from the responses as `fft_fir_design` is made from its taps. A response replaced
while audio runs, by the acknowledgement `PLAN.md` 6.3 already describes, and optionally crossfaded
over a block. `float` and `double`.

**Out.** Non-uniform partitions, which take the latency below a block at a long response's cost
(Gardner; Garcia; Wefers, below): their large partitions' transforms must be spread over many calls,
a time-distributed transform (Hurchalla), and that is a design of its own once this one is measured.
Fixed point (13, V7). A response that changes every block (an adaptive filter): that is the cancellers'
(D62), whose filter is in its state and not in a design.

**Sources.**

- Overlap-save: Stockham, "High-speed convolution and correlation", AFIPS 1966; Oppenheim and
  Schafer, *Discrete-Time Signal Processing*, 3rd ed., 8.7.3, which `fft_fir.h` cites.
- Uniform partitions in the frequency domain, with a delay line of spectra: Kulp, "Digital
  equalization using Fourier transform techniques", AES 85th Convention, 1988; the same structure
  under adaptation is Soo and Pang, "Multidelay block frequency domain adaptive filter", IEEE Trans.
  ASSP 38(2), 1990, which the cancellers' design builds on.
- Non-uniform partitions, for what is out: Gardner, "Efficient convolution without input-output
  delay", JAES 43(3), 1995; Garcia, "Optimal filter partition for efficient convolution with short
  input/output delay", AES 113th Convention, 2002; Hurchalla, "A time distributed FFT for efficient
  low latency convolution", AES 129th Convention, 2010.
- The whole family, and the exchange of a filter while it runs: Wefers, *Partitioned convolution
  algorithms for real-time auralization*, RWTH Aachen dissertation, Logos, 2015.


## 2. What the library has

Most of what the stage needs is decided and built:

- **The transform and the product** are `fft_fir`'s, in the compiled core
  (`detail/fft_fir_kernel.h`) at contraction off, so on the own engines its bits are a function of
  the input and the design alone, on every target.
- **A table design in storage the caller supplies** is D37's, and `fft_fir_design` is one: a view
  (`holds_view`), made by `make(taps, table, workspace)` off the audio path.
- **Replacing a table design while audio runs** is `PLAN.md` 6.3's acknowledgement: the control thread
  posts the new table's identity, the audio thread posts back the generation it now runs, and the
  control thread reuses a table's storage only after seeing a later generation acknowledged. The
  mailbox refuses to carry a view (`mailbox.h`), and names this route. No stage has used it yet: this
  would be the first, and its example the protocol's first in the library (7).
- **A long state sized by the type** is what the cancellers do (D62): their state holds the
  references' spectrum ring, `Refs * Partitions` spectra of `Block + 1` bins, a plain aggregate in
  `.bss` (`cancellers.md` 5.10). A convolver's delay line is the same ring.

What is new is the stage itself, the ring and its sum over partitions, the matrix of paths, and the
first use of 6.3. Neither T5 (a state in storage the caller supplies) nor D43's deferred run-time
delay is needed (6).


## 3. The stage

| Contract | |
|---|---|
| Ports | `port<S, In>` in, `port<S, Out>` out |
| Ratio | 1:1, input group `Block`, up to `Block - 1` frames behind, never ahead, quantum `Block`, as `fft_fir` |
| Configured | a `partitioned_fir_design<S, In, Out, Block, Partitions>`, a view (`holds_view`); `set_design()` between calls |
| State | per input channel the block before, the block so far and a ring of `Partitions` spectra; the ring's position; rests at zero |
| Workspace | a frame of `Block + 1` bins for each output channel's sum, and the engine's scratch |
| Latency | its design's (each path's response has its own; the stage states none of its own, as `fft_fir_any`), the waiting for a block apart |
| Tail | (P + 1) Block - 1 frames, P the design's longest path in partitions; exact and practical, no residue |

`Block` is a power of two the FFT takes at 2 Block, or a length D60 admits. `Partitions` is the most
the type holds; a design uses up to that many on each path (5). Inside `steady<>` the stage is
frame-synchronous, `Block - 1` frames later, as `fft_fir` is.

`fft_fir` is the case of one partition and one path a channel. It stays as it is, its bits and its
card unchanged: the new stage does not replace it, and the battery holds the two equal where both
apply (11).


## 4. The arithmetic

For each block k, each input channel i's segment of 2 Block frames (the block before and this one)
is transformed, `X_i[k]`, and written into the ring over the oldest. Each output channel o's spectrum
is

```
Y_o[k] = sum over i, sum over p from 0 to P_io - 1 of   H_io[p] * X_i[k - p]
```

and its inverse transform's last `Block` samples are the output, exactly the linear convolution of
each input with each path's response, summed (Kulp; Wefers). `H_io[p]` is the transform of
partition p of path (i, o), its `Block` taps followed by `Block` zeros. `P_io` is the path's count of
partitions in the design, 0 for a path that is absent.

**The order of the sum** is fixed, so that the bits do not depend on anything but the input and the
design: for each output channel and each bin, over i in order and within each i over p from `P_io -
1` down to 0. The oldest first lets the partitions past the first be summed before the block
completes (8) without moving a bit. The sum is in the compiled core with the product, at contraction
off.

A block costs `In` forward transforms of 2 Block, `Out` inverse ones, and the sum of P_io products of
`Block + 1` bins over every path. The products are the cost that grows with the response.


## 5. The design and its storage

`partitioned_fir_design<S, In, Out, Block, Partitions>` is a view of a table of `In * Out *
Partitions` spectra of `Block + 1` bins, with each path's count of partitions, `P_io`, and its
latency. The counts are numbers in the design, not the type: `Partitions` fixes the size of the table
and of the state, and a shorter response uses fewer. That is the cancellers' choice C3 for their
reference delay (a value within a maximum of the type) carried to a length, and it is put to the
maintainer as V2 against D37's "a design that fixes a size is a type".

```cpp
using reverb = partitioned_fir<float, 2, 2, 512, 188>;   // true stereo, up to 96,256 taps a path
using design = reverb::design_type;

static design::table_type slots[2];                       // caller's storage, two responses
auto d = design::make(responses, slots[0], workspace);    // off the audio path; expected<design, status>
```

`make()` takes each path's taps (any count up to `Partitions * Block`; none for an absent path), cuts
them into partitions, transforms each, and writes the table. It works in `double` as
`fft_fir_design::make()` does, so a table's bits are a function of the taps on every host, and a
`float` image that makes tables links the software double on a target without one (V5). It refuses,
with a status, a path longer than the type, a tap that is not finite, and a bin that does not fit the
format. Its latency is each path's stated one, as `fft_fir_any`'s design states its latency.
`from_table()` takes a table made elsewhere (a constant in ROM that `tools/tablegen` wrote, or one
read from a file), and checks it, a constant at compile time and otherwise through the handler.

The stage's configuration is the view and the counts: `In * Out` counts and a pointer, within D54's
512 bytes up to about a hundred paths.


## 6. The state and its size

The state is a plain aggregate sized by the type: for each input channel the two blocks of the
segment and a ring of `Partitions` spectra. It is not T5's state in caller storage: its size is a
constant of the type, and a static one is in `.bss` as the cancellers' is.

Counted from that layout, not measured, with a `float` bin 8 bytes (two `float`s) and `double` 16:

| Response | Block | Partitions | Table, a path, `float` | Ring, a channel, `float` | True stereo, `float`: table, ring |
|---|--:|--:|--:|--:|--:|
| 2 s at 48 kHz | 512 | 188 | 771,552 B | 771,552 B | 3,086,208 B; 1,543,104 B |
| 2 s at 48 kHz | 128 | 750 | 774,000 B | 774,000 B | 3,096,000 B; 1,548,000 B |
| 10 s at 48 kHz | 512 | 938 | 3,849,552 B | 3,849,552 B | 15,398,208 B; 7,699,104 B |

`double` is twice each. The ring a channel is the size of one path's table, since both are
`Partitions` spectra of `Block + 1` bins.

**What the type costs a host.** A host whose longest response is a setting (a Max attribute, as
`tap.convolve~` has) picks `Partitions` at compile time and pays its ring whatever it loads: a
convolver built for ten seconds holds ten seconds' ring for a two-second response. This is T5's case
(`trial/README.md`) in another stage, and the reason it is not needed here is that the ring is the
stage's whole memory and is a constant a host can choose; a host with a few choices instantiates a
few types. If T5 is decided, the ring moves to the caller's storage with no change to the arithmetic
(V3).


## 7. Replacing the response while audio runs

A response changes by a new design over another table, by 6.3's acknowledgement:

1. the control thread makes a design into a table the audio thread is not reading, and posts the
   slot's identity and a generation through a mailbox;
2. the audio thread takes it at the top of a call, applies the slot's design with `set_design()`
   between calls, and posts back the generation it now runs through a second mailbox;
3. the control thread writes into the old slot only after it has seen that generation.

The design itself crosses the threads in the slot's storage beside its table, written before the
post, so what the mailbox carries is an index and a number and owns everything it refers to. The
control thread never waits: a load that finds no slot acknowledged free says so, and the host tries
again on its next tick (TapTools' engine waits, bounded; this one does not).

Two slots are enough for one control thread. Whether the library gives the protocol a type of its
own, a table exchange of `Slots` designs with its two mailboxes, or leaves it to the example, is V4:
this is its first use, and every later table design (a bank of the asynchronous converter made at
run time, a long `fir`) would write the same lines.

**The step at the exchange.** The ring holds the input's spectra and not the response's, so a new
design applies from the next block to the past input too: the output is exactly the new response's
convolution from that block on, with a step where the two outputs differ. A reverberator's tail cut
off and replaced is heard. The stage can instead crossfade over one block: for the block after an
exchange it computes both sums and both inverse transforms and fades linearly from the old output to
the new, which needs the old design's view for one more block, and so the acknowledgement is posted
one block later (Wefers discusses the exchange with a crossfade). It doubles that block's work (8).
Whether to crossfade, always or as a design's choice, is V6.


## 8. Where the work falls

`fft_fir` does all of a block's work on the call that completes it, and its card counts the worst
callback. Here that work grows with the response: on the completing call, the forward transforms, the
whole sum and the inverse transforms. For a host that runs a callback of 64 frames over a block of
512, seven calls only copy and the eighth does everything.

The sum's oldest-first order lets the partitions past the first be summed before the block completes:
`X[k - p]` for p of 1 or more is known from the block before. A stage that sums them over the block's
earlier calls, in the same order, a share a call by the frames it has, leaves to the completing call
the transforms and partition 0, and gives the same bits however the input is cut into calls. It costs
a frame of `Block + 1` bins for each output channel in the state to hold the partial sum. Whether the stage
spreads its sum (V1) is decided on the numbers section 10 measures: the worst callback with and
without, and the cost an output.


## 9. Formats and bits

`float` and `double`, the transforms and the sum in the compiled core at contraction off, so one row of
bits on every target on the own engines; the back ends (D28) as `fft_fir` takes them. Fixed point is
not designed here: q31 and Q4.27 as `fft_fir` has them would need the sum of up to `In * Partitions`
products of a bin held without overflow, a block shift chosen over a sum whose length is a run-time
count, and a table's exponent per partition or per path (V7).

A non-finite input spoils its channel's outputs for P + 1 blocks, the blocks whose segments and ring
hold it, and every output it has a path to: a limit on the card, as `fft_fir`'s two blocks are.


## 10. The evidence

Before the decision, a sketch under `docs/sketches/partitioned_fir/`, throwaway, over the library's own
transforms, measures on the M4F, the M33, the M55 and x86-64, and quotes each number with its command:

- instructions an output and in the worst callback, for one path and for true stereo, at blocks of 128
  and 512 and responses of 0.25, 0.5 and 2 s (the boards' memory decides which fit; the M55's DDR holds
  the longest), with the sum done on the completing call and spread over the block (V1);
- the same response through `fft_fir` at one partition, where both apply, so that the latency each
  buys is set against its cost;
- the exchange's block with a crossfade, against a block without (V6);
- `make()`'s cost for a 2 s response, in `double` and in `float` (V5).


## 11. The requirements and the battery

`requirements/partitioned_fir.sdoc` and `partitioned_fir_design.sdoc`: the output against the linear
convolution, the latency, the tail, the arrival numbers, the order of the sum, the counts, the
exchange, the non-finite limit; each limit a requirement of kind Limit that a test pins.

The battery, in an image of its own on every leg: the generic harness; against a direct convolution in
`double` with compensated sums, at every path of a 3 by 2 matrix with paths of unlike lengths and one
absent; against `fft_fir` bit for bit at one partition and one path; the same bits in any chunking,
with the sum spread or not; a count changed between designs with no reset; the exchange through the
acknowledgement under the thread sanitizer and, on the bare-metal legs, with a timer interrupt as the
poster (`tests/bare_metal/`), the control thread never writing a slot the audio thread reads; the
crossfade's block against its formula; `make()`'s refusals; pins of the outputs as `fft_fir`'s are
pinned. The harness gains ratchet rows and a probe, and the link-stage gate holds a probe that runs a
table from ROM to no software double.

An example (`examples/convolution.cpp`): a control thread loading responses into two slots while the
audio thread runs a true-stereo convolver, its C ABI section and its executed notebook, against
scipy's `oaconvolve`; and the guide's chapter, written by a Fable agent (D53).


## 12. The pull requests, as a candidate

1. The stage and its design in `float` and `double`, the sum on the completing call or spread as V1
   decides, the matrix of paths, `make()` and `from_table()`, the requirements and the battery but the
   exchange.
2. The exchange: V4's type or the example's lines, the crossfade as V6 decides, its batteries under
   the thread sanitizer and on the bare-metal legs; the example, the C ABI section, the notebook, the
   ratchet rows, the probe and the guide's chapter.

Its relation to CX (D62) is V8: the ring and the sum over partitions are the cancellers' too
(`cancellers.md` 5.10), and whichever lands first writes them in the compiled core for the other to
use.


## 13. Questions for the maintainer

Each with its recommendation.

| | The question | The recommendation |
|---|---|---|
| V1 | The sum on the completing call, as `fft_fir`'s work is, or spread over the block's calls in the same order | Decide on 10's numbers; the spread is the expected answer for a response of seconds, since it is the same bits and the worst callback is what a host sizes its thread for |
| V2 | Each path's count of partitions a number in the design within the type's `Partitions`, or a type | A number, as the cancellers' C3 has their delay: a host loads responses of any length into one type, and the ring does not move when the count does |
| V3 | The ring in the state sized by the type, or in caller storage (T5) | In the state now; the stage needs nothing T5 would give but a smaller ring for a host that chose a large `Partitions`, and moves to T5's form unchanged if T5 is decided |
| V4 | The acknowledgement as a type of the library's (a table exchange with its two mailboxes) or as the example's lines | A type: this is the first table design replaced at run time and not the last, and the protocol is the kind of code that is written wrong once in each copy; it is then a primitive beside the mailbox, a decision of its own under D44 |
| V5 | `make()` in `double`, as `fft_fir_design`'s, or in the stage's type, as `svf`'s designer | `double`, for one row of bits from any host; the cost on a target without double hardware measured (10) and stated |
| V6 | At an exchange, a step, a crossfade over one block, or the design's choice | The design's choice, crossfade by default: a reverberator's step is audible, and an equaliser's correction may want the exact switch |
| V7 | Fixed point now or later | Later, with its own measurement, after `float` and `double` have landed |
| V8 | The ring and the sum shared with CX's canceller, and which lands first | Shared, in the compiled core; CX's first pull request is the first to need them, so it writes them and this stage uses them, unless this work is wanted first |
| V9 | The name | `partitioned_fir`, beside `fft_fir`; `convolver` names what a host does with it rather than what it is |
