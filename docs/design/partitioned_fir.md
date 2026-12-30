<!-- Copyright 2026 Timothy Place -->

# A partitioned FIR: a response of any length loaded at run time, and the exchange that replaces it

**Status: decided on 2026-12-25. It is D74 of `PLAN.md`, *A response of any length, and the
exchange that replaces it*, numbered when it lands, and its work is the milestone CV, before C9. It
was revised the same day by the audit of the draft
(`docs/audits/2026-12-23-partitioned-fir-design.md`, 66 findings and 14 questions) and by the
maintainer's answers of 2026-12-23 to 25. What was done for each finding is in
`docs/audits/2026-12-23-partitioned-fir-design-response.md`. The maintainer accepted section 13's 41
items as written, and no question is open (section 12). Of its pull requests the first, the change
to `steady`, is written, and so is the exchange, ahead of the stage by the maintainer's word of
2026-12-30 (section 15); none of the stage's code is (section 2.2).**

This is the design issue 131 asks for, *A partitioned convolution with an impulse response loaded
at run time*. `fft_fir` runs a response whose length is in its type, a whole response a hop. A
response of seconds, whose length a host learns when it opens a file, needs a stage whose history
and whose table are the caller's storage, and a way to replace that table while the stage runs. The
work has three parts: `partitioned_fir`, the stage; `exchange<T>`, `PLAN.md` 6.3's acknowledgement
as a type; and the stage's fade from one response to the next.

The proposal of 2026-12-10 on the branch `proposals/partitioned-fir` (`bfedaeb`) had the same name
and rows of its own numbered V1 to V9, which are not this document's. It kept its history in the
state and shared the form with the cancellers. D67 and D71 overtook both, and this design
supersedes it (N35).

**How numbers are cited.** Each names the program that prints it. The programs are throwaway
sketches under `docs/sketches/partitioned_fir/`, whose `README.md`s give every command:

| Directory | What it holds | Its programs |
|---|---|---|
| `fourth/` | the stage and its designer, counted on the host, the M4F and the M55 | `stage4`, `takeup4`, `accuracy4`, `bound4`, `table4.py`, `rom4.sh`, `backends.sh`, `forms.sh`, `f4_image`, `mutants4.sh` |
| `exchange4/` | the exchange and its slots, over the mailbox's buffer factored out | `model4`, `threads4`, `served4`, `schedule4`, `facts4`, `count4.py`, `mailbox_moves.sh`, `mailbox_tests.sh`, `mutants.py`, `refused.sh` |
| `together4/` | the two as a host would write them | `two_threads4`, `turns4`, `mistakes4.py`, `take4.py`, `page4`, a `refused.sh` of its own |
| `structures/` | the chosen structure beside four others | `table.py` |

A digit after a program is its section, as `stage4 5`. The files of the directory itself,
`second/`, `third/`, `exchange/`, `together/`, `check/` and `audit/` are the draft's evidence and
its audit's, and are history. What still leans on them is cited by finding: "first 22" is finding 22
of the directory's own `README.md`, "second 39" of `second/README.md`, "exchange 12" of
`exchange/README.md`. The sketches carry template arguments of their own, by which they ran the
rules not taken too; the code shown here leaves those out.

Counts are instructions, the M4F's unless a key is named; a callback is 64 frames unless a length
is given. No time is quoted. A response is named by its seconds at 48 kHz: 0.5 s is 24,000 taps, 63
partitions at Hop 128 and 16 at Hop 512; 2 s is 96,000 taps, 250 and 63. What was not measured is
said to be so where it is leaned on, and section 17 lists it.

Where this document and `PLAN.md` disagree, `PLAN.md` is right. An item marked (V9), (Q12) or (R1)
is a row of section 1, and one marked (N8) a row of section 13. The audit's section numbers and its
N numbers are the draft's.

## 1. What was settled

V rows are the draft's questions, but for V23, which the revision raised. Q rows are the audit's,
and R rows what the draft raised for the owners of other contracts (section 14). The dates are of
December 2026. V1 and V2 were answered before the draft, and the rest of the 23rd's after the audit.
V8 was the first of the 24th's, and the structure was then chosen beside four others. V4, V9, V16
and Q11, with all of the 25th's, were answered after the fourth sketch.

The rows use words the sections below define. A *partition* is 3 `Hop` taps of a response. The
*binding* is the reset that gives a state its ring of input spectra, sized for the longest response
the state will be given. B is that response's count of partitions, and P the count of the longest
path in the design that stands.

| Row | What was settled | Date |
|---|---|---|
| V1 | A matrix of paths, `In` by `Out`: one forward transform and one history an input, one inverse transform an output, a sum between them; a path may be absent. | 23 |
| V2 | The stage, then the exchange as a library type. | 23 |
| Structure | Partitions of 3 `Hop` taps in segments of 4 `Hop` frames, one segment a hop, the 3 fixed. | 24 |
| V8, Q2 | No `Spread`: all of a hop's work is in the call that completes it. Spreading it may come later by a decision of its own. | 24 |
| V3 | The stage's name is `partitioned_fir`. | 23 |
| V4 | The sum is oldest partition first, input by input. | 24 |
| V5 | The history is a backing whose value is a bin, `complex<S>`. | 23 |
| Q12 | The partitions' spectra are a table the design views, not a backing. This departs from the issue's words, which have both as backings. | 23 |
| V6, Q10 | `sized_table_view<T>`, a view whose length is a number, with an entry for storage that is const. | 23 |
| V7 | The designer works in the stage's own type alone. | 23 |
| Q9 | The designer is a template in a header. | 23 |
| Q8 | The spec keeps views of the taps, and is marked as holding them. | 23 |
| V22 | `partitioned_fir_spec{}` is silence. | 23 |
| Q13 | `from_table()` returns the design or a status, and is `constexpr`. The hops are every one the constant transform takes, D60's among them; `exchange<T>` takes only a `T` that holds a view; and the card makes no exception for a table written in place. | 23 |
| Bound | The spec states the longest response a state will be given in taps, `longest_taps`, rounded up to whole partitions inside. Every design carries the binding's, silence too. | 25 |
| V10, Q3 | A design for another bound meets no check at the boundary level. The chain's check, code 73, finds it at audit, and the cut is a Limit, as `delay_line`'s is. | 23 |
| V21 | Latency {0, 0}, not exact; a response's own delay is its content, a Limit. | 23 |
| Tails | Two. The exact is the binding's, (3 B + 1) `Hop` - 1. The practical, a flush's default, is the design's, (3 P + 1) `Hop` - 1, or `Hop` where a stage that fades goes to no path. The card says to reset before a longer response after a default flush. | 25 |
| V11 | The kernel is scalar first. A form in two loops may follow, moving no bit. | 23 |
| V9 | A design set between calls is taken up by the hop that completes next, as `fft_fir`'s is. | 24 |
| V15, Q5 | A step by default, or a linear fade over one hop, by the stage's argument `Change`. | 24 |
| Q4 | The fade's weight is (n + 1)(1 / `Hop`), and its last frame is the new output itself. | 24 |
| V12 | `exchange<T>`, with a contract page of its own. | 23 |
| V13, Q6, R3 | It is made of two of the mailbox's triple buffers, factored out of `mailbox.h`. | 23 |
| V14 | It is an object, as a mailbox is. This follows V13 and was not asked apart. | 23 |
| Q1 | The audio thread's call names every state that runs through the stage: in words, as assumptions, and in a form that takes them all. | 23 |
| V16 | A member, `take_into(stage, states...)`, called once before the run, with two tables on the page. The card states the rate, and names a second call after the run for a callback of a hop or longer. | 24 |
| Q11 | The names: `retired(g)`; `slots.writable_slot(designs)`; `slots.elsewhere`. The audio side's notice is private, inside `take_into()`. | 24 |
| V17 | A helper holds the slots, `exchange_slots<N>`. A design that views no slot may be posted. One that views a slot is posted through the helper alone. | 23 |
| Generations | 64 bits. | 25 |
| R8 | `settled(state)` is this stage's member, asked by the exchange, and not the stage contract's. | 23 |
| `fft_fir` | It gains a `settled(state)` that is always true, with the exchange. Both cards and the page say it is the cheaper stage where a response has at most `Hop` + 1 taps. Nothing switches between the two. | 25 |
| V18 | The C ABI reaches a design of this kind by a thirteenth kind of row, `L`. | 23 |
| V19 | Fixed point is a later part, after a model. | 23 |
| V20, Q14 | A milestone, CV, before C9. | 23 |
| Q7 | The design cites only what was read. | 24 |
| Code | The design goes on now, and the code waits (section 2.2). | 24 |
| V23 | `steady` passes on `settled(state)` where the stage it holds has it. It is read as landing with the exchange (section 12). | 25 |
| N1 to N41 | Section 13's items, each as written. | 25 |
| R1 | D37 gains a clause: a table the caller supplies may have its size a number. | 23 |
| R2 | `fir_design` does not view a table for this. The limit is stated, and `PLAN.md` section 13 gains a row. | 24 |
| R4 | `steady` runs in place only where the stage it holds has one port type, and otherwise out of place. | 24 |
| R5 | `steady` answers to the type it holds, for `stage<T>()`, `stage_state<T>()` and `apply_design<T>()`, and passes on `design()` and `set_design()`. | 24 |
| R6 | A holder's name binds the backing of what it holds. | 24 |
| R7 | The exchange is a fourth place where two threads meet, and D44's rule on ownership excepts it. | 23 |
| R9 | Answered by the contracts as they stand (the audit's note 59). | 23 |

The change to `steady` that R4 to R6 ask is `docs/design/steady.md`, called the note on `steady`
here. The maintainer decided it on 2026-12-25, with two answers more. A `steady` answers to the name
of the stage it holds as well as to its type. And a lookup that would find a `steady` by what it
holds is refused where a backing of that type or name reaches another stage.

## 2. Scope, sources, and what the work changes

### 2.1 Scope

In it:

- A segmented stage that convolves each of `In` channels with a response of any length for each of
  `Out` channels, by overlap-save in partitions, the history a backing and the design a view of a
  table in the caller's storage (sections 3 and 4). `float` and `double` first.
- The designer that makes that table from the responses' taps (section 4).
- A design set between calls on the thread that runs the stage (section 5).
- The exchange, by which a control thread hands over a design that holds a view and learns when the
  storage it viewed may be written again (section 6), and the stage's fade (section 7).
- The harness, the C ABI's section, the example, the notebook and the guide's page (section 10).

Not in it (N34):

- **Spreading a hop's work over the hop's calls** (V8). The rule of section 5.2 would have to change
  for it, since a hop's work would begin before its last frame.
- **Partitions of unlike lengths**, and zero latency inside the stage. A caller composes the second
  (section 8.2).
- **A switch to `fft_fir` for a short response.** The caller names the stage (section 8.1).
- **Reading a file, resampling a response to the stream's rate, trimming it, normalising it, a
  pre-delay, a dry and wet mix.** They are the host's, or `delay_line`'s, `mix`'s and `gain`'s.
- **A hop or a count of channels chosen at run time.** `Hop`, `In` and `Out` are the stage's type
  (D13). A host that offers several partition lengths compiles a stage for each.
- **A response that changes every hop.** An adaptive filter's coefficients are its state's and not a
  design's; the cancellers are another library's (D71).
- **A response longer than the binding, without a reset** (sections 4.5 and 8.3).
- **Fixed point**, until its model is read (section 9).

### 2.2 Sources

The arithmetic and the structure:

- A. V. Oppenheim and R. W. Schafer, *Discrete-Time Signal Processing*, 3rd ed., section 8.7.3, for
  overlap-save.
- K. Eneman and M. Moonen, "Iterated Partitioned Block Frequency-Domain Adaptive Filtering for
  Acoustic Echo Cancellation", *IEEE Transactions on Speech and Audio Processing* 11(2), March 2003,
  pp. 143-158, equations 1 to 4, read as the authors' report ESAT-SISTA/TR 2000-83. In their
  letters a partition is P taps and a hop L frames, and partition p reads the spectrum p P / L hops
  back. This stage is that filter at P = 3 L, without its adaptation.

What a host needs, read and not carried (`NOTICE.md` gains nothing):

- Issue 131 of tap/catenae, and CatTools at `ca8da95`, whose `README.md` lists tap.convolve~ as the
  object it cannot carry.
- TapTools at `a2b2260`, `include/taptools/conv_engine.h` and `book/src/convolve.md`. Its engine has
  two inputs and two outputs over four paths, any of them absent; a capacity fixed when the stream
  starts, a longer response cut to it; a scale applied as a response is loaded; two slots of spectra
  behind one atomic word; a swap that steps; a `clear()`; and an output one partition late. Its
  wrapper adds a mix, a gain, a pre-delay, a bypass and a mute, and chooses the paths by the
  buffer's channels.

The library's own: D13, D19, D28, D34, D37, D39, D44, D54, D60, D64 and D67; `PLAN.md` 3.3 and 6.3;
and `fft_fir.h`, `table_view.h`, `mailbox.h`, `steady.h` and `chain.h` as they stand at `1cad1908`.

Patents that a search on 2026-12-23 and 24 found, among others, each with the status Google Patents
listed when its page was read (N36):

| Number | Title | Granted | Listed |
|---|---|---|---|
| US 5,502,747 | Method and apparatus for filtering an electronic environment with improved accuracy and efficiency and short flow-through delay | 1996-03-26 | Expired - Lifetime |
| US 6,625,629 B1 | System and method for signal processing using an improved convolution technique | 2003-09-23 | Expired - Lifetime |
| US 8,626,810 B2 | Method and system for finite impulse response (FIR) digital filtering | 2014-01-07 | Active |
| US 9,189,457 B2 | Method for distributing computing load in a data processing system | 2015-11-17 | Active |

No library code of the stage is written until the maintainer says that a reading by someone qualified
is done. On 2026-12-30 the maintainer had the exchange built without waiting, with `fft_fir`'s
`settled(state)` and `steady`'s, and nothing else.

### 2.3 What the work changes in the library

- **A table whose size is a number.** This design's table is as long as the response, known only
  when a host loads it, so `table_view.h` gains a second view and D37 a clause (section 4.2).
- **A backing of bins.** Every backing so far holds samples (section 3.3).
- **A state that views a design's table**, in a stage that fades alone (section 7.1).
- **The acknowledgement as a type**, a fourth place where two threads meet (section 6).
- **A question the exchange asks of a stage**, `settled(state)`, which this stage has and `fft_fir`
  gains (section 7.1).
- **`steady`**, twice: by a change of its own ahead of this work, the note on `steady` (sections
  3.8 and 14), and by the `settled(state)` it passes on, which comes with the exchange (V23).

## 3. The stage

### 3.1 Its type and its card

`partitioned_fir` (V3), in `catenae/partitioned_fir.h`; its spec and its design are in
`catenae/partitioned_fir_design.h`, as `svf`'s are split (N1):

```cpp
enum class partitioned_fir_change : std::uint8_t {
    step, // the hop that takes a new design up is the new design's, whole
    fade, // that hop is the old design's faded to the new one's over its Hop frames
};

template <typename S, std::size_t In, std::size_t Out, std::size_t Hop,
          partitioned_fir_change Change = partitioned_fir_change::step>
class partitioned_fir;
```

| Contract | |
|---|---|
| Ports | `port<S, In>` in, `port<S, Out>` out |
| Ratio | 1:1, input group `Hop`, up to `Hop` - 1 frames behind, never ahead, quantum `Hop` |
| Configured | a `partitioned_fir_design<S, In, Out, Hop>`, a view (`holds_view`); `set_design()` between calls |
| State | the last 4 hops of the input, their place and count; the ring's view, its length and its newest spectrum; in a stage that fades, the last hop's design's view |
| Backing | `In` x (3 (B - 1) + 1) x (2 `Hop` + 1) bins, the ring of input spectra, zeroed by the reset; B is section 3.3's |
| Workspace | one channel's 2 `Hop` + 1 bins, and the transforms' scratch where the engine takes some |
| Latency | {0, 0}, not exact: a response's own delay is the response's; the waiting for a hop apart |
| Tail | exact (3 B + 1) `Hop` - 1 frames; practical (3 P + 1) `Hop` - 1, or `Hop` where a stage that fades has no path; no residue |
| Formats | `float` and `double`; q31 and Q4.27 a later part (section 9) |
| Cost | all of a hop's work on the call that completes it; the other calls only copy |
| Cheaper | a response of at most `Hop` + 1 taps, at a hop the host already has, is `fft_fir`'s (section 8.1) |
| Limits | section 3.11's, each a row of the card |

P is the design's longest path in partitions, and B the partitions its ring is bound for.

It is a segmented stage as `fft_fir` is. `input_group` and `output_quantum` are `Hop`,
`max_shortfall` is `Hop` - 1, `max_lead` 0, `is_in_place` false, and `outputs_from_rest(n)` is the
whole hops in n frames. Its state is reset over a backing (D67), so it declares `backing_value`,
`backing_size()` and `reset(state&, span<backing_value>)`, and neither `reset(state&)` nor
`rests_at_zero`. The stage and its design each hold a transform, so both headers open the FFT
namespace (CAT-ABI-002).

`Hop` is even, at most 16,384, and a length for which `fft_accepts_constant<S>(4 Hop)` holds
(section 3.4; N2). A stage has at most 124 paths, `In` x `Out`, refused by the count and not by the
size, so the number is one on every target and reaches a stage outside a chain too (N3): at 124
paths the configuration is a chain's largest, 512 bytes, where a pointer is 64 bits (`stage4 6`;
D54).
The count of partitions is in no type: it is each path's number in the design.

Beside what the stage contract asks, its public members are (N4):

| Member | |
|---|---|
| `from_spec(spec, table, scratch)`, `from_spec(spec, table)` | the stage, or the designer's status (CAT-STAGE-017); the second form where the transform takes no scratch |
| `design()`, `set_design(design)` | CAT-STAGE-014; neither can fail |
| `backing_size_for(longest_taps)` | static: the bins a ring for responses of up to that many taps holds |
| `settled(state)` | whether the state reads no design but the one the stage holds (section 7.1) |

### 3.2 The arithmetic, and the order of the sum

A path's response is cut into *partitions* of 3 `Hop` taps, the last one shorter where the response
ends in it. A partition's taps are followed by `Hop` zeros and transformed over 4 `Hop`, once, when
the design is made. At each hop k, each input's segment, its last 4 `Hop` frames, goes through one
forward transform into the ring: X_i[k], 2 `Hop` + 1 bins. Output o's spectrum is, bin by bin,

```
Y_o[k] = sum over i, and over p from 0 to P_io - 1, of H_io[p] X_i[k - 3 p]
```

and the last `Hop` of the 4 `Hop` values of its inverse transform are written. H_io[p] is the
transform of path (i, o)'s taps 3 p `Hop` to 3 (p + 1) `Hop` - 1, scaled by 1 / (2 `Hop`), the 2/N
that `fft_fir`'s spectrum carries. P_io is the path's count of partitions, 0 for a path that is
absent. An output that no path reaches is written as zeros with no transform; an input is
transformed whether or not a path reads it, since a later design may (N6).

It is overlap-save (Oppenheim and Schafer, 3rd ed., 8.7.3): of a segment of 4 `Hop` the last `Hop`
values are the linear convolution with up to 3 `Hop` + 1 taps. The structure is the filter of
Eneman and Moonen (2003, equations 1 to 4) without its adaptation: a partition longer than the hop
by a whole factor reads one spectrum in that factor, here partition p the one of 3 p hops before.
The factor is fixed at 3, the maintainer's choice of 2026-12-24.

One partition's product, 2 `Hop` + 1 bins multiplied and accumulated, is a *term*. A hop has the sum
of the P_io terms.

Against the convolution in long double, over a 3 by 2 matrix whose paths are 40 `Hop` + 17 taps,
none, `Hop`/2 - 3, 2 `Hop` + `Hop`/3, 3 `Hop` and 3 `Hop` + 1, the largest error is, in dB re the
output's peak (`stage4 1`):

| | Hop 64 | Hop 256 | Hop 480 |
|---|---|---|---|
| `float` | -133.9 | -133.3 | -132.3 |
| `double` | -307.7 | -308.3 | -308.8 |

**The order of the sum is fixed** (V4), so the bits are a function of the input and the designs. For
each output the inputs go in ascending order, and within an input the partitions from the oldest,
P_io - 1, down to 0. One product is (c + id)(a + ib) = (ac - bd) + i(ad + bc), each product rounded
and then each sum. A sum's first term overwrites and the rest are added, which saves zeroing the
sum first (N5).

The reason is accuracy, for a response that falls: its small terms are added before its large ones.
The cost does not choose, the three orders tried standing within 0.04 % of each other's worst
callback on the M4F, the M55 and the host (`table4.py`). `accuracy4 3` prints the median over nine
responses of the RMS error of the output, in dB re the output, `float`; the last column adds
every input's partitions but the first, oldest first, and then each input's partition 0:

| Hop, taps, inputs | Input, response | Partition 0 first | Oldest first | Partitions 0 last |
|---|---|---|---|---|
| 128, 24,000, 1 | noise, falling 60 dB | -131.4 | -134.1 | -134.1 |
| 64, 96,000, 1 | noise, falling 60 dB | -124.9 | -132.7 | -132.7 |
| 128, 24,000, 2 | noise, falling 60 dB | -130.3 | -132.2 | -132.5 |
| 128, 24,000, 2 | a constant, falling 60 dB | -135.9 | -128.8 | -135.9 |
| 128, 24,000, 1 | noise then 78 dB less, falling 60 dB | -132.5 | -132.2 | -132.2 |
| 64, 96,000, 1 | noise, uniform | -127.1 | -127.1 | -127.1 |

With one input to an output the last two are one order. With two, the chosen order gives up 0.3 dB
on noise and 7.1 dB on a constant into both inputs, for one loop that reads an output's part of the
table once.

**The bits do not depend on how the input is split.** Calls of 1, 7, 64, `Hop`, `Hop` + 1 and 3
`Hop` frames and three random runs to 6 `Hop` move no value of the matrix above, at the three hops
in both types (`stage4 1`). Section 5.1 has the same with designs set.

### 3.3 The history, a backing of bins

The ring is a backing (V5) of `complex<storage_t<S>>`. Partition p reads the spectrum of 3 p hops
ago, so a ring bound for B partitions holds 3 (B - 1) + 1 spectra an input, every hop's and not one
in three. B is the spec's `longest_taps` in whole partitions, rounded up, and at least 1 (section
4.5). An input's spectra are contiguous.

The history belongs to no design. Every hop writes each input's newest spectrum whatever the design
reads, and so a new design applies exactly with no wait for a tail (section 5.1).

The reset binds the ring, brings the ring and the state to rest, and in a stage that fades takes the
configuration's design's view as the last hop's, so nothing is faded from a design the state held
before (`stage4 2`). It costs the ring's length once, off the audio path. It writes the state's
members in place and makes no temporary state, which would stand on the caller's stack and grows
with the hop (N8). The audit level checks that the state is bound and that its count, its place and
its newest spectrum are in range, each `check::invariant`.

It is the first backing whose value is not a scalar. The traits, the chain, `named`, `steady` and
the generic harness take it as they stand (first 6 and 7, and `stage4 5` over this stage); the C ABI
and the notebooks' bridge do not (section 10.3). It is not D72's `line`: a line interleaves its
channels and counts its time in frames, where this ring keeps one spectrum a hop and each input's
apart (N9). A ring written over a `line` of spectra was not counted.

### 3.4 Hops, and the back ends

The hops are the even ones whose 4 `Hop` the format's constant plan takes (`accuracy4 1`):

| Engine | Hops |
|---|---|
| the library's own, `float` and `double`, powers of two | 2 to 16,384 |
| the same, D60's lengths | 6, 10, 12, 20, 24, 30, 40, 48, 60, 80, 96, 120, 160, 192, 240, 320, 384, 480, 640, 768, 960, 1,280, 1,536, 1,920, 2,560, 3,072 and 3,840 |
| CMSIS-DSP, `float` | powers of two, 8 to 1,024 |
| vDSP, `float` and `double` | powers of two, 2 to 16,384 |

16,384 is the longest because its segment, 65,536 frames, is the longest a constant plan takes. A
hop of 480 frames, 10 ms at 48 kHz, is one, where `fft_fir` takes powers of two alone. The back
ends' rows are read from the ranges `fft.h` states, not run.

The transforms are `fft_plan<S>`'s, chosen for the sample type when the library is built (D28), and
the accepted hops and the bits are then the back end's. Where a transform takes scratch the
workspace carries it, and `from_spec()` takes it as a third argument; the form without it does not
compile there, and its message says what to pass. The stage and the designer compile over
configuration headers that name CMSIS-DSP and vDSP, by GCC 13 and Clang 18 (`backends.sh`). Neither
engine was built or run under it.

### 3.5 Latency, tail and residue

**The latency is {0, 0} and not exact** (V21). The stage adds no delay beyond the waiting for a hop,
and a response's own delay, a room's first arrival or a linear-phase filter's half length, is not
the stage's to know. `latency()`, `latency_before<T>()` and `parallel` therefore do not hear of it,
and the card says so as a Limit. In `steady` the stage is `Hop` - 1 frames later.

An input frame is in the segments of its own hop and the next three, and partition P - 1 reads a
segment 3 (P - 1) hops late. The stage states two tails:

- **`tail_frames()`, the exact one, is (3 B + 1) `Hop` - 1.** After it every spectrum that a later
  hop reads is silence, so the output is 0 whatever design is set, before the flush, inside it or
  after it. The ring itself need not be all zeros: its oldest spectrum can still hold the stream's
  end, and the next hop writes over it before any sum. It is the rule of `delay_line`, whose tail is
  its longest time's.
- **`practical_tail_frames()`, what a chain's flush feeds unless it is asked for the other, is
  (3 P + 1) `Hop` - 1.** The output is 0 after it for the design that stands, or for one set no
  later than the flush's first frame. A stage that fades and has no path still has one hop to write,
  the fade to silence, which `Hop` zeros complete, so there it is `Hop`.

There is no residue: a segment of zeros transforms to zeros. In `steady` each tail is `Hop` - 1
frames more, by `steady`'s own rule.

A flush has to complete the hop that fades, so a tail is not where the last frame that is not zero
falls. `stage4 5` flushes `gain | stage`, bound for 4 partitions at Hop 16, over 1,500 random
flushes a cell. After the exact tail nothing is left in any cell, stepping, fading, or fading in
`steady`. After the practical one nothing is left where the design was set ahead of the flush. Two
cases remain, and are Limits:

- **A longer design set after a finished practical flush** reads what the ring still holds, and the
  old stream's end is heard again: 82 of 294 flushes with a design of 2 partitions, 127 of 291 with
  3 and 230 of 321 with 4, whether the stage steps or fades. After a default flush a host resets
  before it sets a longer response, or it asks for the exact tail.
- **A shorter design set late in a practical flush of a stage that fades**, one of no path among
  them, can leave its faded hop unmade. The flush then ends by the shorter design's own tail. Where
  the set comes after that many zeros, or too near them for another hop to complete, the state still
  reads the old table, `settled()` is false, and the next hop to complete fades from the old stream.
  At Hop 64, with a design set at one of five places inside the flush, the output is not zero for up
  to 20 frames past the later of the set and the practical tail where the design has one partition,
  and for up to 63 where it has none; a stage that steps leaves none (`stage4 3`). `stage4 5` sets
  its design after the flush's first piece, too early to show it for a design with a path; for one
  of no path all 260 of that cell's flushes are left so. The remedy is the same, the exact tail or a
  reset.

The stage has only its configuration to state a tail from, so B in the exact tail is the design's
own number. It is the binding's where every design carries the binding's bound (section 4.5), and
another where one does not: the default spec's silence states 4 `Hop` - 1.

Output frames ahead of an input's first frame within its hop, which a direct FIR leaves exactly 0,
hold the transforms' rounding, as `fft_fir`'s do. The card states it and the battery measures it.

### 3.6 The kernel

All of a hop's work falls in the call that completes it: `In` forward transforms, the terms, `Out`
inverse transforms and the writing; in a faded hop, both designs' terms and inverses.

The term's loop and the fade's are compiled in the core, in one unit, with contraction off, and kept
scalar under GCC as `src/fft_fir.cpp` keeps its product (V11), so that the output's bits are to be
one on every target on the library's own engines. Three show it so far, each built by GCC: the host
and the M4F print one checksum for each of 118 counted workloads, faded ones among them, and the M55
the same for the 117 it holds (`counts_<key>.json`). The M33 was not counted.

A term is 22.1 instructions a bin at Hop 128 and 22.0 at 512 on the M4F, 21.1 and 21.0 on the M55
and 19.1 and 19.0 on the host (`table4.py`).

A vectorized kernel is a later change that moves no bit (V11). The first sketch's stage, whose term
is this one, counted it: with each term in two loops, the products' parts into locals of 32 bins and
the locals then added, a frame of true stereo at 0.5 s on the M55 was 0.389 and 0.403 of the scalar
kernel's at Hop 128 and 512, the checksum the same and no fused instruction in the object; on the
M4F and the M33, which have no vector unit, it was 1.31 and 1.29 times it (first 22). Those are that
structure's ratios. This one's were not measured.

### 3.7 A value that is not finite

A NaN or an infinity in input i spoils, in every output o the input has a path to, the 3 P_io + 1
hops from its own on, every value of each, and no output it has no path to. Its spectra stay in the
ring while the ring holds them, so a longer design set later reads them again. At Hop 64 a NaN in
hop 20 spoiled hops 20 to 29 through a path of 3 partitions, and 60 to 62 after a longer design was
set (`stage4 4`). A reset clears them. The card states it as a Limit; a host that cannot keep such
values out puts `sanitize` ahead of the stage.

### 3.8 In a chain, under a name, and in `steady`

A chain, `named` and `steady` hold the stage and carry its backing. The generic harness passes over
it bare and behind a gain, and in `steady` where the two ports are alike, at hops of 16, 30, 60 and
64, 1 by 1 to 2 by 2, in `float` and `double` (`stage4 5`). What refuses any stage with a backing
refuses this one (D67).

Three things a caller needs of `steady` and the chain are the note on `steady`'s, a change of its
own that lands ahead of the stage (R4 to R6; section 15): a stage whose port types differ, a room
from one input to two outputs, runs in `steady`; the stage and its design are reached inside
`steady` by the stage's own type or its name; and a holder's name binds the ring. A stage bare in a
chain needs none of them: its type or its own name finds it and binds its ring.

A fourth comes with the exchange (V23): a `steady` has `settled(state)` where the stage it holds has
one, asked of the `steady`'s own state, and its answer is the held stage's. The call that hands a
design over is then one text, whether the stage is bare or in `steady` (section 7.4).

What the stage costs in a chain and in `steady`, and what they add to its bytes, were not measured
for this structure.

### 3.9 What it costs

The M4F, `float`, callbacks of 64 frames, no design set: the worst callback / the mean, in
instructions (`table4.py`). Four paths are 2 by 2, every path there.

| | Hop 128, 1 path | Hop 128, 4 paths | Hop 512, 1 path | Hop 512, 4 paths |
|---|---|---|---|---|
| 0.04 s | 64,486 / 32,341 | 185,806 / 93,070 | 220,663 / 27,757 | 531,680 / 66,750 |
| 0.5 s | 393,984 / 197,090 | 1,503,798 / 752,066 | 536,755 / 67,268 | 1,796,048 / 224,796 |
| 2 s | 1,456,331 / 728,264 | 5,753,186 / 2,876,760 | 1,597,921 / 199,914 | 6,040,712 / 755,380 |

The worst callback is one that completes a hop. It is a fixed part, the transforms with the
gathering and the writing, and a term a partition a path:

| | Hop 128, 1 path | Hop 128, 4 paths | Hop 512, 1 path | Hop 512, 4 paths |
|---|---|---|---|---|
| the fixed part of a hop | 36,081 | 72,186 | 175,507 | 351,056 |
| a term | 5,681 | 5,681 | 22,578 | 22,578 |
| the taps a path whose terms cost the fixed part | 2,439 | 1,220 | 11,940 | 5,971 |
| the terms' part of that callback at 2 s | 97.5 % | 98.7 % | 89.0 % | 94.2 % |

- The M55's worst callbacks in the same rows are 0.96 to 0.99 of these (`table4.py m55`).
- A hop's work does not depend on where in it a callback begins. A callback that holds several
  hops' ends does several hops' work.
- A matrix shares its transforms, which is what V1 settled: by the table, four paths in one stage
  have a fixed part of 72,186 at Hop 128 where four stages of one path have four times 36,081, and
  the one stage holds two rings where the four hold four.
- Beside partitions of one hop, which the first sketches had, this structure's worst callback is
  0.67 to 0.88 of theirs at 0.5 s and 2 s on the M4F and the M55. It is dearer for a short response
  at a long hop, whose transforms are twice as long: on the M4F 1.13 of theirs at 0.2 s and 1.74 at
  0.04 s, at Hop 512 and a stereo pair's two paths (`structures/table.py`).
- What a fade costs is section 7.3's, and what `fft_fir` costs section 8.1's.

### 3.10 What it holds in memory

- **The configuration** is the design alone: 24 bytes at one path and 32 at 2 by 2 where a pointer
  is 64 bits (`stage4 6`). The stage counts nothing of its own (section 5.3).
- **The state**, in `float` where the stage steps, is 2,072 bytes at Hop 128 with one input and
  4,120 with two, and 8,216 and 16,408 at Hop 512. Where it fades it is 16 bytes more at one path
  and 24 at four (`stage4 6`).
- **The workspace** is 2,056 bytes at Hop 128 and 8,200 at 512, on the library's own engines
  (`stage4 6`).
- **The ring and the table**, in bytes, `float` (`stage4 6`):

| | Ring | Table | Ring and two tables |
|---|---|---|---|
| 0.5 s, 1 path, Hop 128 | 384,472 | 129,528 | 643,528 |
| 0.5 s, 1 path, Hop 512 | 377,200 | 131,200 | 639,600 |
| 0.5 s, 4 paths, Hop 128 | 768,944 | 518,112 | 1,805,168 |
| 2 s, 1 path, Hop 128 | 1,537,888 | 514,000 | 2,565,888 |
| 2 s, 1 path, Hop 512 | 1,533,400 | 516,600 | 2,566,600 |
| 2 s, 4 paths, Hop 128 | 3,075,776 | 2,056,000 | 7,187,776 |
| 2 s, 4 paths, Hop 512 | 3,066,800 | 2,066,400 | 7,199,600 |

  The ring is about three tables of one path an input, since it keeps every hop's spectrum and a
  partition reads one in three. It follows the inputs and the bound; the table follows the paths'
  own lengths. A stage that fades needs two tables, and one that steps needs one more only while it
  is replaced (section 5.3).
- **The stack**: on the M4F at `-Os` the largest frame of a call's own functions is 72 bytes and the
  designer's is 88 (`forms.sh`).

A response is large beside a board's data; section 10.2 says which rows the boards hold.

### 3.11 The limits its card states

Each is a requirement of kind Limit, pinned by a test (section 10.1).

| Limit | Section |
|---|---|
| A value that is not finite spoils 3 P + 1 hops, and a longer design reads it again until a reset | 3.7 |
| The error in `float`, which follows the signal, the hop and the response. The battery measures it at one tap as well as at a long response, and the card states the worse with its hop and its reference (N10) | 3.2 |
| A hop's rounding fills the hop, ahead of an input's first frame too | 3.5 |
| After a practical flush, a longer design brings the old stream's end back; and in a stage that fades a shorter design set late in such a flush can leave its faded hop unmade, the old stream then heard in the next hop | 3.5 |
| A response's own delay is not in the latency | 3.5 |
| A design made for another bound than the binding's: a longer response is cut to the binding, nothing said at the boundary level | 4.5 |
| A design set inside a hop is heard on output whose input began up to `Hop` - 1 frames before the set | 5.2 |
| A step is as large as the two outputs differ | 5.1 |
| A linear fade dips between unlike responses | 7.2 |
| A table written in place under the stage that views it is the next hop's, whole and not faded to | 5.3 |

The design's own card has three more: a refused call that found a bin past the format leaves the
table's contents unspecified, and taps near the format's largest value are refused (section 4.4);
and a constant design over a long table meets a compiler's limit (section 4.6). The exchange's are
in sections 6 and 7.4.

## 4. The design and the designer

### 4.1 The design, a view of a packed table

`partitioned_fir_design<S, In, Out, Hop>` is a pointer to a table of bins in the caller's storage,
each path's count of partitions, the longest of them, and the partitions a ring is bound for. It
holds no bin, so it is small whatever the response's length (section 3.10). `holds_view` is true of
it and of the stage, so a mailbox refuses both, and section 6 is how one crosses threads.

**The spectra are a table that the design views, not a second backing** (Q12), where
the issue words them as a backing beside the history. A backing is bound at a reset and belongs to
one state, so a response held in one would change only by a reset. A table changes with the design,
and one table serves any number of states.

The table is packed in the order the sum's paths are read (N7): output after output, an output's
inputs ascending, a path's partitions ascending, each partition 2 `Hop` + 1 bins. A path's place is
the counts already walked, so the design holds no offsets. A path of N taps takes ceil(N / (3
`Hop`)) (2 `Hop` + 1) bins and an absent one none, so a short cross path costs its own length and
not the longest's.

Its public members (N4):

| Member | |
|---|---|
| `from_spec(spec, table, scratch)`, `from_spec(spec, table)` | the designer (section 4.3) |
| `from_table(table, counts, longest_taps = 0)` | a design over a table already written (section 4.6) |
| `silence(longest_taps)` | the design of no path for that bound, over no table; a constant expression (N14) |
| `partitions_for(taps)` | the partitions a response of so many taps is cut into |
| `table_size_for(taps)` | the bins a table holds, from each path's count of taps |
| `backing_size_for(longest_taps)` | the bins a ring for responses of up to that many taps holds |
| `scratch_size`, `scratch_type` | what `from_spec()` takes beside the table; 0 entries on the library's own engines |
| `hop`, `partition`, `segment`, `bins`, `paths` | `Hop`, 3 `Hop`, 4 `Hop`, 2 `Hop` + 1 and `In` x `Out` |
| `partitions(i, o)`, `counts()`, `longest_partitions()` | each path's count, all of them, and the longest |
| `most_partitions()`, `backing_size()` | the partitions its ring is bound for, and that ring's bins |
| `table()` | the table, its own length |

A host asks for sizes in taps, before it has storage and off the audio path. Both size functions
count bins, and give the largest `std::size_t` where the bytes of so many do not fit one.

### 4.2 `sized_table_view<T>`, and D37's clause

`table_view<T, N>`'s length is its type's, and a loaded response's table has a length the host
learns when it reads a file. `sized_table_view<T>` (V6), beside it in `catenae/table_view.h`, is a
pointer and a count:

```cpp
template <typename T>
class sized_table_view {
  public:
    template <std::size_t N> constexpr sized_table_view(const std::array<T, N>& table) noexcept;
    template <std::size_t N> constexpr sized_table_view(const T (&table)[N]) noexcept;
    // a temporary of either: deleted
    explicit constexpr sized_table_view(span<T> written) noexcept;
    static constexpr sized_table_view over(const T* values, std::size_t count) noexcept;

    constexpr const T*      data() const noexcept;
    constexpr std::size_t   size() const noexcept;
    constexpr const T&      operator[](std::size_t i) const noexcept; // checked at audit
    constexpr span<const T> values() const noexcept;
};
```

It is no `span<const T>`, for the reason `table_view.h` gives: a span of constants binds a temporary
array, and a design that took one could not refuse a table that ends before it does. `over()` is the
way in for constants whose count is known only when the program runs, a mapped file or a `const`
vector: by its name the caller says that they outlive the view. `holds_view` is true of it. The
sketch has it as written here.

**D37 gains a clause** (R1). The row lets a table design be built into storage the caller supplies,
and then makes a design that fixes a size a type; D67 excepts a backing. The exception now reads for
both: a size that the caller's storage holds, a backing's or a table's, is a number of the design
and not a type.

### 4.3 The spec and the designer

`partitioned_fir_spec<S, In, Out>` is an aggregate of two members:

| Member | |
|---|---|
| `responses` | each path's taps, a `span<const storage_t<S>>` of any length, path (i, o) at i `Out` + o; empty for a path that is absent |
| `longest_taps` | the longest response its states' rings are bound for, in taps, a `std::size_t`; 0 for the longest path here (N12) |

It has `with_responses()` and `with_longest_taps()`, and `with_response(i, o, taps)`, which sets one
path (N17). `partitioned_fir_spec{}` is silence (V22): the designer makes it from no storage
(`stage4 7`).

**A spec holds views, and says so** (Q8). It is the library's first that does. The taps are read
during the designer's call and not after it, so they have to stand until it returns, an assumption
of use. `holds_view` is true of the spec, so a mailbox refuses it. `with_response()` refuses a
temporary array of either kind. `with_responses()` takes spans already made and cannot see what they
were made from, and the card says that.

`from_spec(spec, table, scratch)` writes each partition's taps into its place in the table,
transforms them there with `fft_plan<S>` and divides by 2 `Hop`, all in the stage's own type (V7).
It is a template in the header, over the hop's constant plan, as `fft_fir_design`'s is (Q9), so the
kernel is the stage's one compiled unit. The third argument is the transform's scratch and is named
so; the designer needs no other workspace (N11).

It makes the work of several of its own stage's hops: 1,683,719 instructions at 0.5 s, one path and
Hop 128 on the M4F, 4.27 of that stage's hops, and 1,962,005 at Hop 512, 3.66 of them. Over 1, 2 and
4 paths it is 3.6 to 4.5 hops on the M4F and the M55 and 3.9 to 5.2 on the host (`table4.py`). It
runs on a control thread. Longer responses' designs were not counted.

What the own type buys is an image with no software double. One that makes two `float` designs as it
runs and fades from one to the other passes `scripts/link_gate.py` on the M4F, at 25,360 bytes of
text (`f4_image`). What it costs is the table's accuracy, and less of the output's (`accuracy4 2`,
ten responses of several hops and lengths, seven falling and three uniform, `float`, against the
same taps through the transform in `double` and rounded once):

| | The own type's | The `double` transform's |
|---|---|---|
| the table's largest error, dB re its largest value | -134.6 to -140.2 | -145.7 to -150.3 |
| the output's, dB re its peak | -127.9 to -133.1 | -126.8 to -136.3 |

In those ten the table is 7.8 to 14.4 dB the less accurate; the output is the farther in nine, by
0.4 to 3.5 dB, and the nearer in one, by 1.1. In `double` the two tables are one, and the output's
largest error is -302.4 to -309.7 dB. A host that wants the other table writes it itself and calls
`from_table()`; the library offers one designer.

### 4.4 What the designer refuses

In this order (`accuracy4 5`):

| What | Status | Written |
|---|---|---|
| a tap that is not finite | `invalid_argument` | nothing |
| a `longest_taps` that is not 0 and is below the longest path's taps; a table or a ring whose bytes do not fit a `std::size_t`; a count of partitions or of spectra past 32 bits | `out_of_range` | nothing |
| a table shorter than `table_size_for()` its taps | `size_mismatch` | nothing |
| a bin that does not fit the format | `out_of_range` | the table, its contents then unspecified (N19) |

- **A longer table is taken**, and the design views its first bins, so a slot for the longest
  response takes any (N15).
- **`size_mismatch`** is the library's word for storage below its size, as CAT-FFT-004 has it.
- **The last is the transform's own**, made in S: at Hop 64, 192 taps of a 192nd of `float`'s
  largest value are made and 192 of a 128th are refused. A host that designs into the table of a
  design in use has broken section 5.3's rule whether or not the call is refused.
- **Sizes count bytes.** Where a size is 32 bits, a ring at Hop 128 and one input is taken to
  696,331 partitions, 267,391,104 taps, and refused at one tap more (`backends.sh`).
- **A partition's bins are those of its own taps designed alone**, and `longest_taps` moves none (0
  parts differ). So a host may design a long response a partition at a time, each into its place,
  and make the design over the whole by `from_table()`; no entry of its own is offered (N16).

### 4.5 The longest response is the binding's

The ring is bound at the reset, for the `longest_taps` of the design the stage has then, rounded up
to whole partitions. A host binds for the longest response it will ever load and pays that ring from
the start. **Every design given to that stage carries the same `longest_taps`, silence too.** The
stage holds no count of taps, only the partitions, so two bounds inside one partition ask one ring
and are one bound.

The designer refuses a response longer than the spec's bound, off the audio path. Nothing refuses a
spec that leaves the bound out, since 0 is a bound of its own, the longest path there. What a design
made for another bound then meets (V10, the precedent of `delay_line`'s `longest_frames`):

- **At the boundary level nothing is said.** `set_design()` checks nothing and cannot fail. A
  response the ring holds runs as itself. A longer one runs as its taps cut to the ring's
  partitions, each later path still read from its own place, and no term reads past the ring
  (`stage4 2`: 0 values unlike the cut response's). The card states it as a Limit.
- **At the audit level a chain stops at the next call**, `check::backing_changed`, code 73, where
  the ring the design asks for is another, a longer response's, a shorter one's and silence's alike.
  A stage outside a chain has no such check.
- **A configuration copied or assigned goes the same way** as one set, and is C's way.

In a chain, mono at Hop 128, each design set over another (`bound4`):

| The first design; then | At the boundary level |
|---|---|
| 11 partitions, no bound given; then 16, none given | 4,608 of 4,608 values wrong |
| 11, none given; then 6, none given | none wrong |
| the default spec's silence; then 6, none given | 4,608 of 4,608 wrong |
| silence bound for 20 partitions; then 16, bound for 20 | none wrong, at either level |
| 11, bound for 20; then silence, bound for 20 | none wrong, at either level |

At the audit level the first three stop.

The third row is a trap that the card, the page and the example each name. A stage made from
`partitioned_fir_spec{}` is bound for one partition, and nothing longer can be heard through it. A
stage with nothing loaded yet is made from `silence(longest_taps)`, or from
`partitioned_fir_spec{}.with_longest_taps(n)` and no table, which make the same design; so is the
design that unloads a response. As a constant it is one line, and one whose ring does not fit a size
does not compile:

```cpp
constexpr design silence = *design::silence(24000);
```

A longer response than the binding is a reset, over a longer ring (section 8.3). The page says to
bind for the longest. A host that would rather cut a response than refuse it cuts the taps before
the designer.

### 4.6 A design from a table

`from_table(table, counts, longest_taps)` makes the design over a table that the designer, a
generator or the host has written, a `sized_table_view`, and returns the design or a status (Q13,
D21). `counts` is each path's partitions, path (i, o) at i `Out` + o. It refuses, in this order
(`accuracy4 5`):

| What | Status |
|---|---|
| a `longest_taps` that is not 0 and is of fewer partitions than the longest path; a size that does not fit | `out_of_range` |
| a table of another length than the counts ask, longer or shorter | `size_mismatch` |
| a part that is not finite; a partition whose bin at DC or at Nyquist is not real | `invalid_argument` |

A zero of either sign passes as real. The length is exact here, where `from_spec()` takes a longer
table: a host that views a slot longer than its design passes the design's `table().size()` and not
the slot's (N15). A table says how many partitions a path has and not how many taps, so `counts` are
partitions, for which `partitions_for(taps)` is public, and the bound is compared in partitions here
and in taps in `from_spec()` (N13): at Hop 64 a response of 400 taps refuses a bound of 399 by its
spec, and its table refuses 384 and takes 385 (`accuracy4 5`).

It is `constexpr`, so a table in ROM is a constant design; a table it refuses initialises none. Its
comparisons are written in line, with no call in the loop, because each call counts against a
compiler's limit on a constant expression. At their default limits GCC 13 makes one of 1,494
partitions at Hop 128 and Clang 18 one of 2,020, which are 573,696 and 775,680 taps (`rom4.sh`). The
card states the limit, and the flags that raise it, `-fconstexpr-ops-limit` and `-fconstexpr-steps`
(N18).
Past it the same call makes the design when the program runs, where no such limit is met. MSVC and
AppleClang were not tried, and what the check costs at run time was not measured.

## 5. A design set between calls

### 5.1 Exact, and a step

`set_design()`, on the thread that runs the stage and between calls, writes the configuration and
nothing else, and it cannot fail. A new design needs no wait for a tail. The ring holds the input's
spectra and belongs to no design, so the hop that takes a design up is, bit for bit, the hop of a
stage that ran that design from its reset. Where the stage fades, that is so from the hop after.

`takeup4` holds this against the rule of section 5.2 written as words, in a model with no ring,
state or table. Eight designs with paths of no taps to 24,000 are set some fifty times in the last
110 hops of a run, after enough that the longest is heard whole: at a hop's first frame, a frame in,
a frame before its end, several in one hop and at random. The calls are of eight lengths, to six
hops. At Hop 64, 256 and 480, from 1 by 1 to 2 by 2, stepping and fading, in `float` and `double`, 0
of 56,303,616 values differ from the model's; half of them are by this rule and half by the one the
sketch compared it with. Every table that the words say is read no more was filled with NaN before
each call.

The output steps, which is the stage's default (V15). How far is the difference of the two designs'
outputs at a hop's edge, a property of the responses and not of the partition. The second sketch
measured it for responses of 0.5 s under noise falling 3 dB an octave, mono in `float` at Hop 256,
in dB re the old output's RMS; it was not measured again here (second 39):

| The second response | The step, RMS | At most |
|---|---|---|
| unlike the first | +4.00 dB | +15.14 dB |
| the first with 1 % of noise added | -40.17 dB | |
| the first times 1.1 | -20.34 dB | |

The output itself moves by -4.79 dB RMS from one frame to the next there, and by +8.04 dB at most.

### 5.2 Taken up by the hop that completes next (V9)

Hop h is made of input frames h `Hop` to (h + 1) `Hop` - 1. **A design set between calls is taken up
by the hop that completes next, whatever is gathered of it.** It is `fft_fir`'s rule
(CAT-FFT-FIR-005), so the two stages take a design up at the same hop.

- A design set at frame s, s frames having arrived since the reset, is of hop floor(s / `Hop`). Its
  first output comes `Hop` - (s mod `Hop`) frames later.
- A stage that steps writes that hop with the new design, whole. A stage that fades writes it as
  the fade from the design the last hop was written with, and the hop after it is the new design's.
- Of several designs set before one hop completes, the last is heard and the others never are.
- The design a hop was last written with, set again, starts no fade; nor does another set and then
  the first set back before a hop completes. What tells two designs apart is the table's address and
  each path's count of partitions (N22). The same table with fewer partitions is another design.
- A call that completes several hops runs them all by the design set before it. With 20 frames of
  hop 10 gathered and then a call of nine hops, a step is whole from hop 10 and a fade from hop 11.
- A reset with a design waiting takes the configuration's design up from rest, and nothing fades.
- A design set after the reset and before the first call is hop 0's (N23). A stage that steps writes
  hop 0 with it, whole. A stage that fades fades hop 0 to it from the design the state was reset
  with; a host that wants no fade there sets the design first and resets after.
- In a flush the hop that takes a design up still has to be completed, which is what the stage's
  tails count (section 3.5).

The first four are in `takeup4`'s schedule, but for the same table with fewer partitions, which is
in `stage4 2` with the next three. A split of the calls moves no bit where the frames at which
designs are set stay the same.

What the rule gives, in the sketches' counts:

- **A stage that steps holds no design in its state**, and reads its old table no more from the set.
  A stage that fades holds the last hop's view and nothing else (sections 7.1, 7.3).
- **A design costs a step nothing in the call that takes it up.** With a design set before every
  hop, at 0.5 s a path, the worst callback of a stage that steps is the one at rest to 0.01 %, on
  the M4F, the M55 and the host (`table4.py`). A fade's is section 7.3's.
- **For the record, by the rule not taken**, which takes a design up only at a hop's first frame,
  the worst callback is the same to 0.02 % (`table4.py`), and a stage that fades passes one design
  in two hops through two tables where this rule passes one a hop (`turns4 1`).

What it costs, each on the card:

- **A design set inside a hop is heard on output whose input began to arrive before the set**, up to
  `Hop` - 1 frames before it. Nothing already written changes. A host that places a change at an
  exact frame sets it where no frame of a hop is gathered, `frames_needed(state, 1) == Hop`.
- **The rule holds because a hop is summed whole in one call.** Were a hop's sums ever spread over
  its calls, those made before the set would be the old design's, and this rule would have to be
  decided again. The requirement therefore says whole hops.
- **A stage that steps hides a caller's mistakes that a fade shows** (section 7.4). The card's rules
  are for both, and a host's own test runs the stage that fades.

### 5.3 The rule with no exchange

The card's sentence is the exchange's rule, for a host that has none:

> The storage a design views is not written while a stage may still read it: from the moment the
> design is given to the stage until a later design has been given and `settled(state)` is true of
> every state that runs through it.

For a stage that steps that is the moment the later design is set. For one that fades it is when the
hop faded to the later design is out, so it needs two tables. It speaks of the stage that runs
(N20): a copy of the configuration made before the set still views the old table and reads it.

A table is never written in place under the stage that views it, and the card makes no exception for
a write between calls. What a host that does so gets, on one thread: the hop that completes next is
the new values', whole, and no hop is made of two designs, since a hop's sum is made in one call
(`stage4 2`). It is not faded to, because the view is the one the state holds and no state can see
that the values moved. The card states that as a Limit and the battery pins it (N21). Between two
threads the same write is a race.

A table written again by the rule is safe under its own view. Once a stage that fades has settled,
the state holds the other table's view, so the first table's, set again with other values in it, is
heard and faded to (`stage4 2`). The configuration therefore needs no count of its sets, and holds
the design alone (N22).

## 6. The exchange

### 6.1 The rule and the type

`PLAN.md` 6.3 has the rule: a table design is replaced at run time only with an acknowledgement. As
a rule over storage:

> The storage a design posted as generation g views may be written again only once a design posted
> after g has been taken and every state that runs through the stage has settled on it.

The type is `exchange<T>`, in `catenae/exchange.h`, with a contract page of its own (V12), for a
trivially copyable `T` that holds a view. A `T` that holds none does not compile, and a mailbox
refuses one that does, so each design has one way across and the compiler names it. It is an object
with a constant constructor, as a mailbox is (V14): trivially destructible, all zero at rest, in
`.bss` when static. At rest the design the stage was made with is generation 0 and nothing is
posted.

```cpp
template <typename T>
class exchange {
  public:
    using generation = std::uint64_t;
    constexpr exchange() noexcept;

    generation post(const T& design) noexcept;  // the control thread: the newest wins
    bool       retired(generation g) noexcept;  // the control thread: may g's storage be written?

    template <typename Stage, typename... State> // the audio thread, between runs
    bool take_into(Stage& stage, const State&... states) noexcept;

    void reset() noexcept;                       // neither thread running; slots have their own
};
```

It is a fourth place where two threads meet (R7): one thread is on each side, an interrupt handler
counting as a thread, and no call waits.

- **`post()`** hands a design over and returns its generation, the first 1. A design not yet taken
  is replaced and never read.
- **`take_into()`** is the audio thread's whole part (V16). It asks every state named whether it has
  settled; where all have, it retires every design posted before the one the stage holds. Then, if a
  design waits, it sets it on the stage, asks again, and returns true (N29). The second question
  matters to a stage that steps, whose old table is free in the call that set the new design:
  without it, 1,000 designs through two tables take 1,999 callbacks in place of 1,000 (`schedule4`).
- **`retired(g)`** answers the one question a control thread has. There is no public call that
  retires a design, none that takes one without setting it, and none that gives a generation back,
  so an audio thread cannot retire a table too soon by the calls it has (Q11).

What `take_into()` asks of a stage is `set_design(T)` and `settled(state)`. The second is the
exchange's requirement and not the stage contract's (R8). A stage no state of which holds a design
answers true always, in one line:

```cpp
static constexpr bool settled(const state&) noexcept { return true; }
```

`fft_fir` is such a stage and gains that member with the exchange. By an adapter of it, 10,000
designs of `fft_fir_any<float, 2, 33, 64>` crossed two threads through two tables with the bits of a
replay on one thread, and no report from the thread sanitizer (`served4`, `served4_tsan`). `fir` and
`mix` over a table hold no view in their states either; they were not run and gain nothing here
(N33). `steady` is asked as the stage it holds is, by the `settled(state)` it passes on (V23).

Each of these does not compile, with one message of the library's by GCC 13 and Clang 18: a constant
stage, no state named, a stage with no `settled(state)`, and a `T` that holds no view (`refused.sh`
of `exchange4/`; N30).

**Generations are 64 bits**, compared as numbers, and none wraps. A generation is an ordinary value
in the buffer's slot and needs no 64-bit atomic. In 32 bits, compared by the half range, a table
left alone while 2^31 designs that view no table go by is never given back (`facts4`); at four bits
the model finds that stuck state in 8 steps, and a table given out while it is read in 13
(`model4 5`). The wider count is up to 6 instructions a call and 48 bytes on the M4F
(`count4.py m4f`, `facts4`).

### 6.2 The slots, the control thread's record

Which table may be written is the control thread's bookkeeping, and the library writes it once
(V17). A *slot* here is one of N tables the caller holds.

```cpp
template <std::size_t N> // N at least 2
class exchange_slots {
  public:
    static constexpr std::size_t none = N, elsewhere = N + 1;
    constexpr exchange_slots() noexcept;

    template <typename T> std::size_t writable_slot(exchange<T>& designs) noexcept;
    template <typename T> void post(exchange<T>& designs, std::size_t slot, const T&) noexcept;
    template <typename T> void reset(exchange<T>& designs, std::size_t slot) noexcept;
};
```

The control thread's whole part. `silence` is `*design::silence(bound)`, by the rule of
section 4.5:

```cpp
const std::size_t slot = slots.writable_slot(designs);
if (slot != slots.none) {
    const auto made = design::from_spec(spec.with_longest_taps(bound), tables[slot]);
    if (made) {
        slots.post(designs, slot, *made);
    }
}
slots.post(designs, slots.elsewhere, silence); // a design that views no slot: an unload
```

- **`writable_slot()`** gives the lowest slot that no design in use views, or `none`. The slot stays
  writable until it is posted, so a host may fill a table over several turns; it keeps the number,
  since asked again the call may give a lower slot that has come free (`facts4`).
- **Every post goes through the slots.** A design the host still holds, posted again with no
  `writable_slot()` before it, keeps its table, provided the table has not been written since
  (`facts4`). Posted by the exchange's own `post()` it is recorded nowhere, and its table is handed
  out while the stage reads it, in 6 steps of the model (`model4 4`). The exchange cannot refuse
  that, so the card says it. The exchange's own `post()` is for a host that keeps its own record by
  `retired(g)`, and its own `reset()` too (section 6.4; N25).
- **A held design keeps its table only while it is the one in use.** Once a later one has settled
  its slot is handed out, so a host that switches between two loaded responses and wants to load a
  third needs a third slot, or its own record of which it keeps.
- **`post()` to a slot that is not one**, `none` among them, is `check::argument_out_of_range`, code
  14, at the boundary level (`facts4`; N26).
- **At rest slot 0 holds the first design's table.** A host whose first design views another slot,
  or none, says so by `slots.reset(designs, slot)` or `slots.reset(designs, slots.elsewhere)`,
  before the audio thread runs. Nothing refuses a host that does not (N27).

**Two slots are enough.** Neither side waits: held up means that `writable_slot()` answers `none`,
and once the states have settled the control thread has a slot (`model4`). With two slots, once both
have been posted, no table's design is replaced before it is taken, because a slot is given only
when the design before has settled. Where the first design views no slot both are free at the start,
and the first of two posts can be replaced; so can any design by a held one or by one of no slot.
With three, a design may be replaced at any time, and how many are is the timing of the two threads,
not a figure of the exchange. What the count of slots does to the rate is section 7.4's.

Designs of no slot posted ahead of every callback do not keep a table from coming back: at four
callbacks a hop, a stage that fades returns the table before them in 4 callbacks and one that steps
at once (`schedule4`).

### 6.3 What it is made of (V13)

The exchange holds two of the mailbox's triple buffers, a design with its generation one way and a
generation the other. The buffer is factored out of `mailbox.h` into
`catenae/detail/triple_buffer.h`, which `mailbox<T>` then holds and forwards to. `mailbox<T>` keeps
every member and each of its refusals, the one of a view among them. No lock-free code is new.

It was built as a patch over a copy of `include/`. At -O1, -Os, -O2 and -O3 no instruction of
`mailbox<T>` moves, by GCC 13 and Clang 18 on the host and by GCC on the M4F, the M33 and the M55:
428 of a file's by GCC 13 at -O3, 389 on the M4F (`mailbox_moves.sh`). The library's own
`tests/test_mailbox.cpp` passes over it, and so do the scripts that read the header
(`mailbox_tests.sh`). What names `mailbox.h` as the home of the placement new changes with it:
DEV-013's row, CAT-MAILBOX-003's text and `scripts/check_slots.py`'s opening.

The orders that carry the tables are the buffer's own two. The post of a design releases what the
control thread wrote in the table, and its take acquires it. The post of the notice that comes back
releases the audio thread's reads of the old table, and its take acquires them before the table is
written. CAT-MAILBOX-002 speaks of the value in the buffer alone, so `exchange.sdoc` states these
two as a requirement of its own (N31).

| Design | The exchange | Of them for 64 bits, M4F | `exchange_slots<2>` | `<3>` |
|---|---|---|---|---|
| 24 bytes, one path | 184 | 48 | 24 | 32 |
| 32 bytes, 2 by 2 | 208 | 48 | 24 | 32 |

The bytes are the same on the host and the M4F (`facts4`). Instructions a call on the M4F, a design
of 32 bytes, over a fixture whose `settled()` is one compare, the mean and the most
(`count4.py m4f`):

| Call | Mean | Most |
|---|---|---|
| `exchange::post()` | 30 | 30 |
| `exchange_slots<2>::post()` | 44 | 44 |
| `exchange_slots<2>::writable_slot()`, a notice waiting | 48.8 | 59 |
| `take_into()`, nothing waits | 15 | 15 |
| `take_into()`, a design waits, the stage steps | 73 | 75 |
| `take_into()`, a design waits, the stage fades | 55 | 57 |

### 6.4 `reset()`

`slots.reset(designs, slot)` empties both directions and names what the stage holds as generation 0,
its table in `slot` or `elsewhere`. It is for **neither thread running, and every state settled or
reset with it** (N28). With a fade in progress it frees the table the state still fades from, which
the model reads being written after 10 steps; a stage that steps is not harmed (`model4 4`). A
design that was waiting is lost.

**Where there are slots, the reset is theirs.** `exchange::reset()` alone starts the generations
again at 1 while the slots still hold the old numbers. No slot then comes back until as many designs
have been posted again, which a host that waits for a slot never does. The exchange's own `reset()`
is for a host that keeps its own record, which it clears at the same time (N25).

It is made at the start where the first design does not view slot 0, and wherever a host changes the
stage's design by another road while the stream is stopped. A host that makes its chain again from
its first design resets the states, the exchange and the slots together. While the audio thread does
not run nothing is retired, and the control thread is left without a slot once each has been posted.

### 6.5 What was shown, and what was not

- **Every interleaving, over the code itself** (`model4`, sections 1 to 3). A step is one operation
  of a buffer, one write of a table, or a run of none, one or five frames, hops being two. In every
  row the search closes: no table is read after it was written, the newest design is not lost, and
  the control thread is not left without a slot. The largest row is 1,791,988 states. For stages
  that step and that fade, with one state and two and the first design in slot 0 and elsewhere, it
  ran 2 slots and 3 with held designs, designs of no slot and resets, and 4 slots with a fresh table
  a design.
- **Two threads, the exchange over a fixture**: eleven rows of 10,000 tables, no wrong value and no
  report (`threads4`, `threads4_tsan`).
- **Two threads, the exchange over the stage**: 2 by 2 at Hop 128, the stage bare, in `steady`
  behind a gain and over two states whose calls differ, 2 slots and 3, a step and a fade, calls of 0
  to 2.5 hops, a design held or of no slot among the posts. Twelve rows of 10,000 designs by this
  rule, and twelve by the rule it was compared with: 0 values differ from a replay on one thread
  with no exchange, and the thread sanitizer reports nothing (`two_threads4`, `two_threads4_tsan`).
- **What the checks catch.** Of 37 changes, a line each, to the buffer and the exchange, 31 are
  caught. The other six break no promise, and each is listed with its reason (`mutants.py`).
- **Not shown.** A memory order weaker than x86-64's: no arm64 thread ran. An interrupt on either
  side: the first sketch's exchange, written over two public mailboxes, ran under SysTick on the
  M4F, the M33 and the M55 (exchange 12), and this one has not. A host that keeps its own record by
  `post()` and `retired(g)`, with no slots. A chain's flush while designs arrive. MSVC, AppleClang
  and Hexagon. The library's battery over the patch, but for `test_mailbox.cpp`. The two halves of
  a buffer's take, which the model's opening comment argues and the search does not step through.

## 7. The fade, and the stage through the exchange

### 7.1 `settled(state)`

`settled(state)` says whether a state reads no design but the one the stage holds.

- **A stage that steps** always answers true, and is not asked anything of its state. It holds no
  design there.
- **A stage that fades** answers whether the last hop's view is the configuration's. It is false
  from a set until the next hop to complete is out, and true when the call that completes that hop
  returns. A design set back before a hop completes has settled at once, and after a reset it is
  true.

For two states through one stage, with 0 and 40 of 64 frames gathered, asked at the set and after
each call of 16 frames, a stage that fades answers `00 00 01 01 11` and one that steps `11` from the
first (`stage4 2`). It is the words' answer at each of `takeup4`'s 2,336,592 calls, over both rules.

It is asked of a state that has been reset. In a stage that fades, the audit level checks that, as
the run does (N24); the sketch does not have the check.

### 7.2 The law (V15, Q4)

A stage whose type says `fade` writes the hop that takes a design up as

```
out[n] = a[n] + g (b[n] - a[n]),   g = (n + 1) (1 / Hop),   n from 0 to Hop - 2
out[Hop - 1] = b[Hop - 1]
```

a the old design's output over the same ring and b the new one's, 1 / `Hop` rounded once in the
stage's type, and g, the difference, its product and the sum each rounded, in the compiled kernel.
It is `delay_line`'s form. The length is one hop and no other is offered. Every value before the
faded hop is the old design's stage's, every value from its last frame on the new design's, and
within it every value is the formula's (`takeup4`).

- At a hop that is a power of two g has the bits of the division (n + 1) / `Hop`. At 480 in `float`
  314 of the 479 weights differ, and the largest error is -134.8 dB re 1 against the division's
  -139.1; at 960, -134.3 against -138.9. In `double` at 480 it is -313.1 against -314.3
  (`accuracy4 4`). The form spares a division a frame.
- A fade between equal outputs is that output in value, a zero's sign apart: between two outputs of
  -0 it writes +0 but on the last frame, by the arithmetic of the formula.
- A design set while a hop fades is not a case. The fade is made whole in one call, so the next hop
  to complete fades from the last completed hop's design.

**A Limit: the linear law dips between unlike responses.** The second sketch measured the hop's
middle quarter re the mean of the two outputs' powers, on the signal of section 5.1; it was not
measured again (second 39):

| The second response | Linear | Equal power |
|---|---|---|
| unlike the first | -3.02 dB | -0.10 dB |
| the first with 1 % of noise added | -0.00 dB | +2.95 dB |
| the first times 1.1 | -0.01 dB | +2.95 dB |

The 3 dB is the law's own, for two uncorrelated outputs of one power at half weight. No fade was
measured at another hop, in `double` or over a matrix.

### 7.3 What a fade costs

The faded hop makes both designs' sums and two inverse transforms an output; the input's transforms
are made once. With a design set before every hop, 0.5 s a path, the worst callback of 64 frames and
the mean, each over the same stage's at rest (`table4.py`):

| Key | Hop 128, 1 path | Hop 128, 2 by 2 | Hop 512, 1 path | Hop 512, 2 by 2 |
|---|---|---|---|---|
| M4F, worst / mean | 1.96 / 1.95 | 1.98 / 1.98 | 1.84 / 1.84 | 1.91 / 1.90 |
| M55, worst / mean | 1.96 / 1.96 | 1.98 / 1.98 | 1.84 / 1.84 | 1.90 / 1.90 |
| host, worst / mean | 1.95 / 1.95 | 1.97 / 1.97 | 1.82 / 1.82 | 1.89 / 1.88 |

Each is under twice, the input's transforms being shared. The state of a stage that fades is 16
bytes more at one path and 24 at 2 by 2, the last hop's view. Two tables stand beside the ring
(section 3.10). What a stage that can fade costs over one that cannot, while no design is set, was
not counted.

### 7.4 The audio thread's call, and what a caller can get wrong (V16)

The call is made once a callback, before the run:

```cpp
designs.take_into(stage, state);
return stage.run(state, workspace, in, out);
```

It is the same text for a stage that steps and one that fades. In a chain the two arguments are
found by the stage's type or its name, and the text is one whether the stage is bare or in `steady`:

```cpp
designs.take_into(chain.stage<convolver>(), chain.stage_state<convolver>(state));
```

Bare, it is the stage and its state that are found, as `served4` finds them. In `steady` it is the
`steady` and its own state, by the note on `steady`. The call needs two members of it:
`set_design()`, which is that note's, and `settled(state)`, which comes with the exchange (V23).
**That form was not built.** At `1cad1908` a `steady` has neither, and does not compile in the call
(`refused.sh` of `together4/`). The sketches that run the stage in one reach it by two lines more,
through `inner()` and `inner_state()` (`page4`).

Over the stage itself it costs 18 instructions on the M4F where nothing waits and at most 78 where a
design does (`take4.py m4f`). The callback that completes a hop, at Hop 128, one path and 0.5 s, is
393,984 (`table4.py`).

**The rate at which designs pass.** 1,000 designs at Hop 256, the control thread ready before every
callback (`turns4 2`). A stage that steps takes them in 1,000 callbacks in every cell. A stage that
fades takes, in callbacks:

| A callback, frames | 640 | 512 | 256 | 192 | 128 | 64 | 32 |
|---|---|---|---|---|---|---|---|
| the call before the run, two tables | 1,999 | 1,999 | 1,999 | 2,000 | 2,000 | 4,000 | 8,000 |
| the call before and after, two tables | 1,000 | 1,000 | 1,000 | 1,334 | 2,000 | 4,000 | 8,000 |
| the call before the run, three tables | 1,000 | 1,000 | 1,000 | 1,334 | 1,334 | 2,000 | 4,000 |

- Where a hop is two callbacks or more, one call and two tables give every hop a design, and all
  1,000 are heard. A third table passes more there and lets no more be heard: at 64 frames 500 of
  the 1,000 are.
- Where a callback is a hop or longer, one call gives a design every second callback, since the old
  one is retired a callback after its last hop is out. A second call after the run gives one a
  callback. Between the two, as at 192 frames, the second call helps too.

So the page shows one call and two tables, and the card states the rate and names the second call
for a callback of a hop or longer. Calling twice is safe at any length, and so is calling only after
the run (`mistakes4.py`, forms 2 to 4).

A stage that steps holds its control thread back in nothing. At four callbacks a hop it takes four
designs for each one heard (`turns4 1`), so a host that minds the work paces itself. Making a design
is some four hops of its own stage's work at 0.5 s (section 4.3). How fast a control thread can have
one ready is the host's, and was not measured.

**What a caller must keep**, each an assumption of use, and none refused by either object (N32):

1. Every state that runs through the stage is named in the call, and runs on the thread that makes
   it. A host that runs voices on several threads gives each thread a stage and an exchange of its
   own.
2. No other state is: one that is parked is left out, and reset before it runs again.
3. The stage named is the one that runs, not a copy.
4. Nothing but the exchange sets the stage's design while the stream runs.
5. Every post and every reset goes through the slots, where there are slots (sections 6.2 and 6.4).

Beside them stand three made while nothing runs: a state is reset before it is named (section 7.1),
the first design's slot is said where it is not slot 0 (section 6.2), and the exchange is reset only
with every state settled or reset (section 6.4).

What breaking each does, two tables, 300 designs at Hop 128 (`mistakes4.py`):

| What a host writes | The stage steps | The stage fades |
|---|---|---|
| a state that runs is left out of the call | no harm | torn |
| a state named that stops, or never runs | no harm | no table free again, after one design or two |
| the same state left out, and reset when it runs again | no harm | no harm |
| a copy of the stage named (`auto` for `auto&`) | the design never runs; torn | the same |
| a design the caller sets besides | torn | torn |
| a held design posted past the slots | torn | torn |

*Torn* is a hop made from a table being written. Each form that tears is seen by the output's bits
on one thread and on two, and by the thread sanitizer. The audit level sees none of them. Two older
mistakes, a table retired between the take and the run and a question asked before the take and
believed after it, cannot be written with the public call (`refused.sh` of `together4/`).

Two more came of checking this revision, and no program of the sketch has them. A state named in the
call but run on another thread races with it, whether the stage steps or fades: the call sets the
configuration that thread is running, and in a stage that fades it reads the state too. And the
exchange's own `reset()` beside slots tears nothing and leaves the control thread without a slot
(section 6.4). The battery gets both (section 10.1).

The requirement on the call is worded on what a test can hold: no design is retired on an answer
asked before the last design was set (N29).

There is no form of the call over an array of states (N32). A host whose count of states is a number
hands it an object of its own whose `set_design()` sets the stage and whose `settled()` asks them
all; that was not built, and section 8.2 has the same object for two stages.

## 8. What a caller composes, and beside `fft_fir`

### 8.1 Beside `fft_fir`

A response of at most `Hop` + 1 taps, at a hop the host already has, is `fft_fir`'s. There it costs
0.46 to 0.48 of this stage, worst callback and mean, on the host, the M4F and the M55, and it has no
backing (`table4.py`). For a longer response `fft_fir` needs a longer hop. Its worst callback and
its waiting grow with the hop, and its mean far less, 1.8 times over this table. One path, the M4F,
worst callback and mean (`table4.py`):

| Taps | `fft_fir`, at its shortest hop | This stage at that hop | This stage at a shorter hop |
|---|---|---|---|
| 129 | 128: 19,533 / 9,862 | 41,762 / 20,979 | 64: 19,407 / 19,407 |
| 1,025 | 1,024: 200,181 / 12,690 | 428,418 / 26,963 | 128: 53,124 / 26,660 |
| 4,800 | 8,192: 1,979,354 / 15,653 | 4,172,485 / 32,795 | 512: 265,819 / 33,402 |
| 24,000 | 32,768: 8,916,194 / 17,605 | past the longest hop | 512: 536,755 / 67,268 |

What this stage buys is a short hop. At 1,025 taps and Hop 128 its worst callback is 0.27 of
`fft_fir`'s at 1,024 and its wait an eighth, for 2.1 times the mean. It also takes a length known
only at run time and a matrix of paths, where `fft_fir`'s count of taps is in its type and it runs
one response over every channel. Both cards and the page say this with the counts.

### 8.2 Zero latency

The stage's output is `Hop` - 1 frames late in `steady`. A caller who wants none runs the
response's first `Hop` - 1 taps directly and gives this stage the rest, from tap `Hop` - 1 on, so
the stage's lateness is the rest's own place in the response:

```
mix<S, 1, 2> | parallel<fir<S, 1, Hop - 1, fir_phase::any>, steady<stage>, align::by_caller>
             | mix<S, 2, 1>
```

The arithmetic is the split of the response's sum at one tap. The composition was built with the
draft's stage and not with this one, whose lateness in `steady` is the same; its error is not
measured here. Three things a caller meets:

- **The chain's latency is `Hop` - 1** though the sound's is 0, since the caller aligned the
  branches and the chain cannot know.
- **In `double` at Hop 64 it does not form.** `fir<double, 1, 63, fir_phase::any>` is 512 bytes by
  itself (`audit/`'s `lead sizes`), the whole of what a configuration may be (D54), so nothing holds
  it beside another stage. That is a stated limit (R2).
- **A response replaced there is mixed for part of a hop.** The direct head changes at the frame the
  designs are set, s. The rest changes with the hop in progress, which leaves `steady` from that
  hop's last frame on. So for `Hop - 1 - (s mod Hop)` frames the sum is neither whole response's,
  and for `Hop` - 1 more where the stage fades. This is reasoned from section 5.2's rule and not
  run; under the draft's rule the same runs gave 90 frames, and 153 with a fade, at Hop 64 set 37
  frames in (`audit/`'s `lead zero`), a hop more than this rule's 26 and 89.

Replacing both designs from another thread needs one `T` that carries the two, and an object whose
`set_design()` sets both and whose `settled(state)` answers for the partitioned one. The exchange
takes such an object by its form. None is built.

### 8.3 A response longer than the binding

It needs a longer ring (section 4.5), so it needs a reset or a second stage. A reset empties the
history, so it is heard, and in a chain it is the whole chain's; a host mutes around it. Or it runs
a second stage beside the first and crossfades between the two. Both are composed from what is
public, and neither is built.

### 8.4 A port of tap.convolve~

What such a port does itself, by reading the engine and this design; none was written:

- It compiles a stage for each partition length it offers, and chooses at the stream's start.
- It names its capacity as `longest_taps` in every spec, the empty start's too, and cuts a longer
  response before the designer, which refuses one.
- Its `clear()` is the chain's reset, called on the audio thread.
- Its output is `Hop` - 1 frames late in `steady` where the object's is a whole partition, so a port
  that must match it to the frame adds a delay of one frame.
- A new response lands where the engine's does, at the next hop to complete. By the draft's rule it
  was a hop later (the audit's note 47); by this one it was not run beside the engine.
- One response sent to both sides is two paths, each with its own spectra in the table.
- The scale, the mix, the gain, the pre-delay, the bypass and the mute are the host's or other
  stages', the dry signal needing the stage's `Hop` - 1 frames of delay beside it.

## 9. Fixed point, a later part

It waits for a model, in the order `feedback_delay` and `multitap` took, and for the maintainer's
reading of it. There is no sketch and no number. What the model has to answer:

- **The formats.** q31 and Q4.27, as `fft_fir` has them, and whether q15 is one.
- **The history's exponents.** Each forward transform gives its spectrum its own exponent, and one
  sum reads spectra of many hops. Either each is taken to one scale when written, or the sum reads
  an exponent a spectrum.
- **The sum's growth.** A path at 2 s and Hop 128 sums 250 products a bin (`table4.py`), and a
  matrix sums that for each input.
- **The table's scale.** One for every partition, or one each, and the headroom a loud first
  partition asks.
- **The transform's growth over a segment of 4 `Hop`**, twice `fft_fir`'s at the same hop.
- **The rest.** Whether each rounding lets the output come to exact zeros after the tail.

Fixed point has no hop that is not a power of two, since D60's lengths are the floating engines'
alone. On CMSIS-DSP's q15 and q31 engines a hop is at most 2,048, whose segment is 8,192, by the
back end's lengths as read and not run.

## 10. The harness, the C ABI and the pages

### 10.1 The batteries

**The stage**, in an image of its own, `catenae_tests_partitioned_fir`:

- The generic harness with its backing, mono, 1 by 2, 2 by 2 and 3 by 2, stepping and fading, at
  powers of two and at D60's hops; bare, under a name, in a chain and in `steady`, unlike port types
  included.
- The output against a direct sum in long double: a short response, one tap, and a long one under a
  steady signal and under a loud one that turns quiet, the case the order of the sum is for.
- Every split of the input gives the same bits. The pins are "[ pin ]" lines, the same under GCC 13
  and Clang 18.
- The designer: each refusal of section 4.4 and its status, that nothing past the table it was asked
  for is written, the sizes that saturate, and a table in ROM through `from_table()`, short enough
  for each compiler.
- A design set at every place in a hop, against section 5's words, each table that must not be read
  filled with values that are not numbers (`takeup4` is the form).
- Flushes to both tails, a design set before, inside and after them, a shorter one with a path set
  late in a practical flush among them (section 3.5): after the exact tail every frame is 0. No test
  asks that the ring be all zeros there.
- Each Limit of section 3.11 and the design card's three, a test each (`stage4`, `accuracy4`,
  `bound4` and `rom4.sh` are the forms), the design for another bound at both levels.
- `settled(state)` of a state never reset stops at the audit level (N24).
- The stage compiled over a back end that takes scratch (`backends.sh`).
- Mutants: the sketch's 23, each failing its test (`mutants4.sh`), are the list to begin from.

**The exchange**, in `catenae_tests_exchange`:

- A model that visits every interleaving of the two sides' operations, as `model4` does.
- Two threads, plain and under the thread sanitizer, on x86-64 and on arm64, each row replayed on
  one thread by bits, and each with a check that both sides went on moving. A timer interrupt as the
  audio side on the Cortex-M legs.
- `fft_fir` through the exchange, as `served4` runs it, but for its pacing: on a busy machine that
  program can end in FAIL with no value differing, and the battery's test must not.
- `steady`'s `settled(state)`: `fft_fir` bare and in `steady` through one text of the call, found by
  its type and by its name, and a `steady` over a stage that has no `settled(state)`, which has
  none.
- A host that keeps its own record by `post()` and `retired(g)`, with no slots: a row of the
  two-thread test.
- On one thread, `facts4` having the form of each but the last: a number that is no slot given to
  the slots' `post()` and to their `reset()` stops at the boundary level, code 14; the exchange and
  its slots are all zero at rest and constant-initialised; the slots' `reset()` puts both back, and
  the exchange's own does for a host with its own record.
- The two mistakes of section 7.4 that no sketch has: the exchange's own `reset()` beside slots,
  after which no slot is given; and a state named that runs on another thread, by a check that
  passes only on the thread sanitizer's report, as `racy_level.cpp`'s does.
- What the draft's rig left out (the audit's note 28): a call of no frames, a call longer than a
  hop, a design of no slot posted between slotted ones, a first design in no slot.
- The mutants of `mutants.py` that its programs catch, 31, of which 30 break a promise and one costs
  a callback.

**The two together** join the stage's image with the fade: `two_threads4`'s twelve rows by this
rule, those in `steady` through its own `settled(state)`, and `mistakes4.py`'s forms that name a
wrong state.

**Compile-fail cases:** a hop the transform has not; more than 124 paths; a design, and a spec, in a
mailbox; a temporary's taps; a control or a key given to the stage; and for the exchange a constant
stage, no state named, a stage with no `settled(state)`, a `T` that holds no view, fewer than two
slots, and the private notice called from outside. For the view, a temporary given to
`sized_table_view`. For the designer, `from_spec()` without its scratch where the back end takes
some (N11).

**Requirements** (N37): `requirements/partitioned_fir.sdoc` (CAT-PARTITIONED-FIR-),
`partitioned_fir_design.sdoc` (CAT-PARTITIONED-FIR-DESIGN-) and `exchange.sdoc` (CAT-EXCHANGE-),
with rows in `table_view.sdoc`, `mailbox.sdoc`, `fft_fir.sdoc`, `steady.sdoc` and `c_abi.sdoc`. The
exchange's two memory orders are a requirement of their own (section 6.3).

**Assumptions of use** (N32), seven, numbered when they land; the last today is AOU-025.

- The stage's two: the storage rule of section 5.3, and that the taps a spec views stand until the
  designer returns.
- The exchange's five: every state that runs is named and runs on the thread that makes the call, no
  other is named, and each has been reset; the stage named is the one that runs, and nothing else
  sets its design while the stream runs; with slots, every post goes through them, and a table is
  written only between `writable_slot()` giving its slot and that slot's post; the exchange and its
  slots are reset together, by the slots' `reset()`, only while neither side runs and with every
  state settled or reset; and the first design's slot is said where it is not slot 0. Section 7.4
  has what breaking each does.

Three that exist change: AOU-001, one thread a side, names the exchange; AOU-004, a posted value
owns what it refers to, names it as the exception; AOU-018, on a copied state, gains the design's
table that a fading state views.

### 10.2 The ratchet, the probes and the link gate

- **Rows** (`bench/icount/partitioned_fir_main.cpp`; N39), at Hop 128 and 512, one path and 2 by 2,
  all at 0.5 s, each landing with what it calls, so that no row's workload changes later:

  | Pull request | Rows |
  |---|---|
  | The stage | at rest; stepped every hop by `set_design()` alone; `callmax_design_partitioned_fir` |
  | The exchange | its calls, over a small stage as `count4.py` counts them |
  | The fade | stepped and faded every hop through `take_into()` |

  The stepped and faded rows make the set, the call and `settled()` inside the counted region, which
  no sketch's stage rows do (the audit's note 56).
- **What a board holds.** At 0.5 s, 2 by 2 and Hop 128 the ring and two tables (section 3.10) fit
  the data of every board, the M55's 2 MB the least (`platform/`'s linker scripts). At 2 s they pass
  the 4 MB of the largest, so no row is 2 s of 2 by 2.
- **Probe sets**, two (N37): `partitioned_fir`, the stage with its designer, held by
  `link_gate.PartitionedFirImageHasNoSoftwareDouble`; and `partitioned_fir_exchange`, a stage that
  fades behind an exchange, held by `link_gate.PartitionedFirExchangeImageHasNoSoftwareDouble`.
- Baselines and ceilings are copied from the Bench run that first measures them.

### 10.3 The C ABI, the example, the notebook and the page

- **The example**, `examples/room.h` and `room.cpp` (N38): a stereo room, 2 by 2, in `steady`, a
  control thread that loads responses into two tables while the audio thread runs. The sketch's form
  is 6 lines for the audio thread, 15 for the control thread and 17 of set-up (`page4.cpp`). Two of
  the audio thread's 6 reach the stage through `inner()` and `inner_state()`. The example finds it
  by its type, as section 7.4 has it, which no sketch compiles.
- **The C ABI**, `capi/room.cpp` (N40). The stage is a row of the ninth kind, its backing's value a
  bin. Its design is made by a row of the thirteenth kind,

  ```
  L(name, maker, scratch capacity, alignment, (parameter declarations), (parameter names))
  ```

  which exports `catenae_c_<name>_<maker>_layout` and `catenae_c_<name>_<maker>`. The parameters are
  each path's taps, a pointer and a count, and the bound in taps. The layout call gives the table's
  size for them, so a caller allocates before it designs. A table too small is
  `CATENAE_C_WRONG_SIZE`, a null pointer `CATENAE_C_NULL`, storage not aligned
  `CATENAE_C_MISALIGNED`, and the designer's other refusals are its statuses. The manifest's word
  for a binding is `loaded <name> <maker>`. No exchange crosses the C ABI: a C host sets designs
  between calls on one thread.
- **What that row needs besides** (the audit's note 37): a struct of two scalars for a bin in
  `catenae_c_abi.h`, its mapping, a type in the bridge (numpy's `complex64` and `complex128`), and a
  recorded deviation for the pointer's conversion. Every manifest's sections take one more argument;
  catedyn's and cat-af's take it when they next move their pin.
- **The notebook**, `notebooks/room.ipynb`: the stage against numpy's convolution, a step beside a
  fade, the table's error, and the costs of section 8.1's table from the ratchet's record.
- **The guide's page**, "A response loaded at run time", `guide/src/room.md`, after Long filters,
  written by an agent on the Fable model over the compiled example and the contract pages (D53). It
  says that every design carries the binding's longest response; that a control thread asks whether
  a slot is free apart from asking whether a response was refused; that the audio thread's call
  names every state that runs and no other; and when `fft_fir` is the stage to use. Threads and
  clocks gains the exchange in its list, and Long filters a sentence that points here.
- **The contract page**, `docs/contracts/exchange.md`, lands with the exchange.

### 10.4 The files the work touches besides

| Pull request | Files |
|---|---|
| The stage | New: `include/catenae/partitioned_fir_design.h`, `partitioned_fir.h`, `detail/partitioned_fir_kernel.h`, `src/partitioned_fir.cpp`, the one compiled unit. Changed: `table_view.h`, the umbrella `catenae.h`, `CMakeLists.txt`, `tests/CMakeLists.txt`, `bench/CMakeLists.txt`, `bench/baselines.json`, `bench/ceilings.json`, `workshop.toml`'s `[ceilings]`, `docs/assumptions.md`, the glossary, `PLAN.md`, `CLAUDE.md`. |
| The exchange | New: `include/catenae/exchange.h`, `detail/triple_buffer.h`, `docs/contracts/exchange.md`. Changed: `mailbox.h`; `scripts/check_slots.py`, which follows the member `m_slots` and, not finding it, reports no use and passes; `docs/deviations.md`'s DEV-013; CAT-MAILBOX-002, 003 and 004; `docs/contracts/mailbox.md`; `check.h`'s comment on code 14 and `requirements/check.sdoc`; `fft_fir.h`; `steady.h`, its `settled(state)`, card and requirement; the one sentence of `guide/src/threads_and_clocks.md`; `tests/bare_metal/`; the build's list, `tests/` and `bench/` as above. |
| The fade | The stage's header, kernel, battery and requirements, the glossary, the ratchet's rows and the second probe set. |
| The pages | `capi/`'s macros, entries, manifest, header and `exports.txt`; `tests/capi/`; `docs/contracts/c_abi.md`; `tests/consumer/`'s manifest; `notebooks/catenae_py.py`; `examples/CMakeLists.txt`; `guide/src/SUMMARY.md`. |

## 11. What this decision rewords

Places are named as they stand at `1cad1908`. What the note on `steady` rewords is that note's, in
its section 7: D67's rule on a backing's name, CAT-CHAIN-026, CAT-MULTITAP-011 and the `steady`
card among them. Three rows below land with this decision's record, ahead of the stage. Each of the
others keeps its place's words until the pull request it names.

| Place | What changes | With |
|---|---|---|
| `PLAN.md` section 1 | The decision's own row, D74. | the record |
| D37 | "A design that fixes a size (a tap count) is a type" gains: unless the size is of a table the caller supplies, which may be a number of the design (R1). | the stage |
| D37, D39 | A design "stores its latency"; here a response's own delay is content, and the stage reports {0, 0} and not exact, as a multitap's times are (V21). | the stage |
| D34, and the glossary's *state* | A state may also view the table of a design it is fading from. | the fade |
| D19 | "only through a junction, a mailbox, or a queue and its frame clock" gains the exchange (R7). | the exchange |
| D44 | "A posted value owns everything it refers to" excepts the exchange's (R7). The third sentence, "A change takes effect at the next call after it is collected", goes (V9): a change is set at that call, and when it is heard is the stage's matter, as whether it is smoothed is. | the exchange |
| D45 and `PLAN.md` 7.5 | The thirteenth kind of row, and a design made from arrays and not from numbers alone. | the pages |
| `PLAN.md` 3.3 | A table design whose length is a number, beside those of the type's. | the stage |
| `PLAN.md` 3.3's "A table is checked too", and D37's last sentence | A bad table "met at run time reaches the handler", and "only `make()` and a checked `from_table()` produce" a design. Here `from_table()` returns a status (Q13), and `silence()` makes the design over no table (N14). | the stage |
| `PLAN.md` 3.4 | Its list of the headers that open the FFT namespace gains `partitioned_fir.h` and `partitioned_fir_design.h`. | the stage |
| CAT-CHECK-002, `check.h`'s comment on code 14, and D27's list of where a boundary check stands | Code 14 is worded for an argument to a stage's own function, and D27's checks stand where a caller's buffers enter. Both gain a slot number given to `exchange_slots`, which is no stage (N26). | the exchange |
| `PLAN.md` 6.3 and `docs/contracts/mailbox.md`, "A table design" | The acknowledgement in prose, with a second mailbox, becomes the exchange, by name. | the exchange |
| `mailbox.h`, `table_view.h`, CAT-MAILBOX-004's reason | "Through an acknowledgement" names the exchange. The refusal's message keeps its opening, which `mailbox_holds_view.cpp` pins. | the exchange |
| `requirements/mailbox.sdoc`, CAT-MAILBOX-002 | "exchanges it into the middle" and "a take that exchanges it out" say "swaps", as the mailbox's page does. | the exchange |
| `PLAN.md`, each list of what threads meet through | The charter; section 6's title, its list of cores and its assumptions; section 7.3's sanitizer lines; section 8's assumption, its placement `new` and its memory orders; 11.2's rule 6; 11.3's table. | the exchange |
| `guide/src/threads_and_clocks.md` | "Two threads meet in three places only" becomes four, the exchange named, so that the published page is not false until the pages land. What the page shows of it comes with the pages. | the exchange |
| `README.md` and `CLAUDE.md` | The opening line, and `CLAUDE.md`'s rule that two threads meet only through what it lists. | the exchange |
| `PLAN.md` section 10 | CV's row. | the record |
| `PLAN.md` section 13 | A row for R2: a `fir_design` that views a table it would hold by value. | the record |
| `steady.h`'s card and `requirements/steady.sdoc` | `settled(state)`, where the stage it holds has one (V23). | the exchange |
| `fft_fir.h`'s card, and the page Long filters | `settled(state)`; the cheaper stage at `Hop` + 1 taps or fewer. The page's sentence comes with the pages. | the exchange |
| `CLAUDE.md` | The milestone's paragraph, as its parts land. | each |

The glossary's new rows (N41), each apart from the word's other uses:

| Word | Its row |
|---|---|
| *partition* | 3 `Hop` consecutive taps of a response, and their spectrum of 2 `Hop` + 1 bins. |
| *path* | One input's response to one output, in a matrix of them. A half-band's two paths and a chain's signal path are other senses. |
| *term* | Of a partitioned FIR's hop, one partition's product with the spectrum it reads, 2 `Hop` + 1 bins multiplied and added to an output's sum. |
| *ring* | Of a partitioned FIR, the input spectra it keeps on its backing, one an input a hop, the newest written over the oldest. A junction's ring holds frames and a queue's items; a `line` keeps frames of the signal itself. |
| *exchange* | The type through which a design that holds a view is handed over and given back. The mailbox's atomic operation is a swap. |
| *generation* | The number of a post, 64 bits. |
| *slot* | One of the tables a control thread designs into in turn. The mailbox's, the queue's and the frame clock's slots are other senses, and the row lists them. |
| *settled* | Said of a state that will read no design but its configuration's. |
| *taken up* | Said of a design from the first hop that is made with it. |
| *retired* | Said of a generation whose table no state will read again. |

Four rows gain a sense: *segment*, an overlap-save filter's two hops, has four in this stage;
*fade*, one hop from one response to the next; *state*, as above; *tap*, whose sense of a filter's
coefficients gains the count a response is loaded with. *History* gets no row: the library's
headers use it, in its plain sense, of what a filter keeps of its past, and this document does too.

`docs/contracts/stage.md` keeps its sentence that `design()` and `set_design()` cannot fail, and
V10's answer asks nothing of D27, `PLAN.md` 3.4 or CAT-CHECK-002: what changes there is for a slot's
number and for the headers, by the rows above.

## 12. Questions

None is open. The draft's, its audit's and the owners' are answered in section 1, and so is the one
the revision raised:

**V23. Does `steady` pass on `settled(state)` too, where the stage it holds has it?** R5's answer
names `design()` and `set_design()`. The audio thread's call needs a third thing of the stage it is
given, and through a `steady` that lacks it the call does not compile (`refused.sh` of
`together4/`).

- **(a) It does. The maintainer's answer of 2026-12-25, as recommended.** In a chain the call is one
  text, bare and in `steady` (section 7.4). It costs `steady` one member, present where the held
  stage has it. It was not built.
- **(b) It does not.** The two lines through `inner()` and `inner_state()` would have stayed in the
  example and on the page, as `page4` compiles them.

The answer does not say when the member lands, and it is read so: with the exchange, and not with
the change that the note on `steady` makes. No stage of the library has a `settled(state)` before
this work, nothing asks for one before the exchange does, and what the member must answer is the
exchange's requirement (R8).

## 13. What this revision decides that no answer covers

The maintainer accepted them on 2026-12-25, each as written. The numbers are this document's; the
draft's N numbers are the audit's.

The stage:

- **N1.** The arguments are `S, In, Out, Hop, Change`, the last with a default, and the headers
  split as `svf`'s: a caller who only designs includes no stage.
- **N2.** `Hop` is even and at most 16,384. The segment of 4 `Hop` makes it so: the constant
  transform's longest is 65,536 (section 3.4).
- **N3.** At most 124 paths, refused by the count: the bytes would give another number where a
  pointer is 32 bits.
- **N4.** The public members are those of the tables of sections 3.1 and 4.1, and with
  `partitioned_fir_spec`, `partitioned_fir_change`, `sized_table_view`, `exchange`, `exchange_slots`
  and the `settled` of `fft_fir` and `steady` they are what C9 freezes. The sketch's `data()` is
  left out, `table()` having it, and so is its size from counts of partitions. The kernel and the
  triple buffer are private.
- **N5.** A sum's first term overwrites, which saves zeroing the sum first.
- **N6.** An output with no path is written as zeros with no transform, and is exactly silent. An
  input with no path is transformed all the same, or a later design would find its history missing.
- **N7.** The table is packed output by output in the order the sum reads it, and the design holds
  no offsets, which are the counts' sums.
- **N8.** The reset writes the state in place, since a temporary would stand on the caller's stack,
  and the audit level checks what a state must hold.
- **N9.** The ring is the stage's own and not a `line` of spectra, whose frames and channels are
  another shape. The other was not counted.
- **N10.** The card's floor in `float` is the worse of a one-tap response's and a long one's, with
  its hop and its reference, since the error follows all three.

The design and the designer:

- **N11.** `from_spec()`'s third argument is named `scratch`: it is the transform's alone, where
  `fir_design`'s `workspace` is the designer's. The form without it does not compile where the back
  end takes some.
- **N12.** `longest_taps` is a `std::size_t`, as `span`'s length is, and 0 means the longest path's
  own, so a stage whose response never changes needs no word of it.
- **N13.** `from_table()`'s `counts` and its comparison with the bound are in partitions, because a
  table does not say how many taps its last one had. `partitions_for()` is public for it.
- **N14.** `silence(longest_taps)` is a named factory, since every host needs it for its first
  design and its unload, and a default spec's is bound for one partition. It returns an `expected`,
  a bound being able to be too large.
- **N15.** `from_spec()` takes a longer table, for slots made for the longest response.
  `from_table()` takes the exact length, where another is a mistake in the counts.
- **N16.** No entry designs one partition. A one-path design of one partition and `from_table()` do
  it.
- **N17.** The spec has `with_response(i, o, taps)` beside its members' setters, so that a host does
  not count i `Out` + o. It refuses a temporary; `with_responses()` cannot, and its card says so.
- **N18.** The design's card names the two compilers' limits and flags for a constant table,
  measured and not removable from here.
- **N19.** `from_spec()` that finds a bin past the format leaves the table's contents unspecified:
  asking first would transform everything twice.

A design set between calls:

- **N20.** Section 5.3's rule speaks of every state and of the stage that runs, a copy still viewing
  the old table.
- **N21.** What a table written in place gives is pinned as a Limit while the card forbids it, since
  a host will do it.
- **N22.** Two designs are told apart by the table's address and the counts, with no count of sets.
  By section 5.3's rule no more is needed, and the configuration stays the design alone.
- **N23.** A design set after the reset and before the first call is hop 0's, faded to where the
  stage fades. The rule needs no exception for it, and a host has the other order.
- **N24.** `settled(state)` is asked of a reset state, checked at the audit level as the run's own
  check is.

The exchange:

- **N25.** `exchange::post()` and `exchange::reset()` stay public, for a host that keeps its own
  record. With slots, the slots' are the ones to call.
- **N26.** A slot number that is no slot stops at the boundary level, code 14: it is a caller's
  argument and costs a compare off the audio path. It widens that code's words, and D27's, past a
  stage and a buffer (section 11).
- **N27.** All-zero slots mean that slot 0 holds the first design. There is no constructor that
  takes another, `reset(designs, slot)` saying it.
- **N28.** The exchange's `reset()` asks that every state be settled or reset, beside neither thread
  running: the model finds the harm where one is not.
- **N29.** `take_into()` asks the states again after it sets, for a step's rate, and its requirement
  is worded on when the answer was asked, which a test can hold.
- **N30.** A constant stage, no state, a stage with no `settled` and a `T` with no view each have a
  message of their own.
- **N31.** The exchange's two memory orders are a requirement of `exchange.sdoc`, the mailbox's
  speaking of its value alone.
- **N32.** Seven assumptions of use are new and three change (section 10.1). One asks that every
  state named run on the thread that makes the call. There is no form of the call over an array of
  states, which nothing here needs.
- **N33.** Of the library's stages with a design, `fft_fir` alone gains `settled(state)`. `fir` and
  `mix` over a table would need the same one line, and neither was run.

The scope, the harness and the pages:

- **N34.** Section 2.1's list of what is not in the work.
- **N35.** The proposal of 2026-12-10 is superseded, and its branch stays unmerged.
- **N36.** Section 2.2 names four patents, and its last paragraph holds the code. The maintainer
  kept both.
- **N37.** The names of section 10: two test images, two probe sets, the ratchet's source and three
  requirement prefixes.
- **N38.** The example is `room`, its page `guide/src/room.md` after Long filters. Its chain is an
  object its thread owns, not a constant, since the exchange sets its design.
- **N39.** The ratchet's stepped and faded rows count the set, the call and `settled()` with the
  run, as a host pays them; each row lands with what it calls (section 10.2); and no row is 2 s of
  2 by 2.
- **N40.** The C ABI's statuses for a loaded design, and that no exchange crosses it (section 10.3).
- **N41.** The glossary's ten rows, four senses and "swap" for the mailbox's atomic operation, with
  no row for *history* (section 11).

## 14. For other contracts' owners

R1 to R9 are answered (section 1), and three change something of another owner's by this work: D37
(R1, section 4.2), the mailbox's header (R3, section 6.3), and D19 and D44 (R7, section 11). R4 to
R6 are one change to `steady` and the chain's rule for a holder's name, by the note on `steady`. R2
puts a row in `PLAN.md` section 13. R8 and R9 change nothing. V23 gives `steady` one member more,
with the exchange (section 12).

What no question asked, for the owner of each:

| Whose | What |
|---|---|
| The C ABI | A bin in C: the struct, the mapping and the deviation of section 10.3, proposed with the pages. Nothing is owed for a configuration made for another bound: `docs/contracts/c_abi.md` and CAT-CAPI-005 already say that such a call reaches the handler at the audit level, for every kind of row. |
| The guide | `guide/src/figures/two_meetings.svg` is titled "Two threads meet in two places only", which the queue's work left as it was. |
| `fft_fir` | `fft_fir.h`, and the page Long filters, cite Stockham 1966 for overlap-save. The paper, read for this work, describes overlap-add; Oppenheim and Schafer's section 8.7.3 is the source this design uses. |

## 15. Pull requests

No code of the stage is written before what section 2.2's last paragraph asks. Two pull requests are
not held by it: the first, `steady`'s own change, whose note is decided and which is written; and the
third, the exchange, which waited with the rest until 2026-12-30, when the maintainer had it built
ahead of the stage. It is written: `include/catenae/exchange.h`, its contract page
`docs/contracts/exchange.md` and its battery `catenae_tests_exchange`, over `fft_fir` and a fixture
that fades. What sections 6 and 7 say of the exchange as it was sketched stands, but for one refusal
more, of a stage that has no `set_design()` of the design it is given. `fft_fir`'s card says nothing
yet of which of the two stages is the cheaper, there being one: that sentence comes with the stage.

1. **`steady`**, by its note: R4, R5 and R6. The stage's battery and the example stand on it.
2. **The stage in `float` and `double`, stepping.** `sized_table_view` and D37's clause; the design
   and its designer; the kernel, scalar; the stage with its backing and its `settled(state)`, which
   is always true while it steps; its battery, requirements, ratchet rows and first probe set.
3. **The exchange.** The triple buffer factored out of `mailbox.h`, no instruction of the mailbox
   moving at -O1 or above (`mailbox_moves.sh`); `exchange<T>` and `exchange_slots<N>`; `fft_fir`'s
   `settled(state)` and its card's sentence; `steady`'s `settled(state)`; the contract page, the
   battery, the rewordings of D19 and D44.
4. **The fade**, and the stage through the exchange: `Change`, the state's view, the two together
   between threads, the second probe set.
5. **The pages.** The example, the C ABI's thirteenth kind of row, the notebook, the guide's
   page.
6. **Fixed point**, after its model and the maintainer's reading of it (section 9).

A kernel in two loops is a later change of its own, which moves no bit and is taken or left by its
counts (V11).

## 16. What would stop the work

Each goes to the maintainer before the pull request that finds it lands.

- What section 2.2's last paragraph asks has not been said, or the maintainer says that the work does
  not go on.
- The bits: a split of the input that moves one; a checksum that differs between two keys; a flush
  to the exact tail that leaves a frame that is not zero.
- The costs: a step's worst callback past the stage's at rest by the ratchet's gate; a fade's past
  twice it, which the sketch measured at 1.82 to 1.98 (section 7.3); a row more than 5 % above the
  same workload in `fourth/counts_<key>.json`.
- The rest of the library: a row or a probe of `fft_fir`, the mailbox or `steady` past its gate; an
  instruction of `mailbox<T>` that moves at -O1 or above.
- An image in `float` that links software double.
- The exchange: a report from the thread sanitizer, a table torn, or a control side that waits
  forever, on any leg. The arm64 legs will be the first machine with weak ordering to run it.
- A compiler of CI's that refuses the backing of bins, the view of run-time length, or a constant
  design over a table of the battery's length.
- A back end whose transform cannot take a segment of 4 `Hop` that `fft_accepts_constant` allows, or
  whose floor is above the card's.

## 17. What this design has not done

- **Targets.** The stage was counted on the host, the M4F and the M55, not on the M33, the M4
  without a floating-point unit or Hexagon. Every count is GCC's, at C++17, and every program ran
  at C++17; at C++20 and 23 the headers and the kernel were compiled, under the library's warnings,
  and nothing was run (`forms.sh`, `headers.sh`). Nothing was built by MSVC or AppleClang.
  CMSIS-DSP's and vDSP's engines were not run: the stage was compiled over their headers. No cache
  miss is counted, and a sum that reads the history three hops apart walks memory as no ratchet row
  does.
- **Threads.** Section 6.5 has what was not shown, and section 7.4 two mistakes no sketch runs. No
  voice was added while the stream ran.
- **The stage in what holds it.** Its cost in a chain and in `steady`, a chain of two such stages,
  and two such stages behind one exchange. The three orders of the sum were compared at rest and not
  with a design being set. `fft_fir` was counted at one channel.
- **The calls between callbacks.** `take_into()` was counted by itself (section 7.4) and not with
  the run. Its form through a `steady` that passes on `settled(state)` was not built.
- **Section 8.** The zero-latency composition with this stage, a response replaced in it, the second
  stage beside the first, and any port of tap.convolve~.
- **The designer** at 2 s, and `from_table()`'s cost at run time.
- **Fixed point**, and a kernel in two loops for this structure.
- **The C ABI's row, the bridge's type and the example** as section 10.3 words them.
- **Spread of the figures.** Each accuracy figure is of the draws its program names, and is a
  measurement and not a bound.
- Nobody has listened to a step or a fade.
