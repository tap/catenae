<!-- Copyright 2026 Timothy Place -->

# The key: a side port of audio

This is a proposal for the decision D61 left to a design document of its own (S4, S42; control 8.1): a
*key*, a second signal of audio that a stage reads beside its input, so that a compressor can duck
under a voice, a leveler can follow another bus, and a vocoder can take its modulator apart from its
carrier. `PLAN.md` says what is decided, and where this document and `PLAN.md` disagree, `PLAN.md`
is right. *The control design* below is `docs/design/control.md`, cited as "control 3.6" and by its
rows S1 to S82.

**As proposed, 2026-12-10.** Nothing of it is decided. It was written on a question from outside the
library: CatTools, which carries TapTools' objects onto catenae's contracts, has a vocoder whose
modulator rides as channel 0 of a two-channel port, which is the trial's T2 in another form, and asked
whether the modulator should be a port of its own. It has not been audited. It has no sketch yet, and
so it quotes no measured number: section 9 says what is measured before it is decided.

Contents: 1 scope; 2 what a key is; 3 the port and what a stage declares; 4 the call; 5 where a key
may enter, and its alignment; 6 a flush; 7 the holders; 8 the first stages; 9 the evidence; 10 what
the decision rewords; 11 the requirements and the battery; 12 the pull requests, as a candidate; 13
questions for the maintainer.


## 1. Scope

**In.** A key port on a frame-synchronous stage: a signal of the stage's own sample format and of a
channel count of its own, given at the chain's call beside the input, found by the stage it drives,
read and never written. The dynamics stages keyed by it: `compressor`, `expander` and `agc`. What the
holders, the generic harness and the C ABI do with one.

**Out.** A key on a stage that works in blocks or changes the rate (5). A key in a transform region:
a spectral stage keyed by another spectrum (cross-synthesis, a spectral duck) needs the key through
its own `stft`, which is a region with two inputs and not a side port. Two keys on one stage. A key
at another rate than its stage's input. A key made inside the chain from its own audio: that is the
holder of control 8.5, which forks the audio, and its document says whether it takes the case
(control 8.5, first bullet). A `limiter` keyed by another signal: a limiter guards its own output's
peak, which a key does not see.

**Sources.** The side chain of a dynamics processor is the classic one: Giannoulis, Massberg and
Reiss, "Digital Dynamic Range Compressor Design: A Tutorial and Analysis", JAES 60(6), 2012, section
2 (the side chain and its detector), which `compressor.h` already cites for the gain computer.
Ducking and de-essing as uses of an external side chain are in Reiss and McPherson, *Audio Effects:
Theory, Implementation and Application*, CRC Press, 2015, in its chapter on dynamics processing.
The channel vocoder, whose analysis bank reads the modulator and whose synthesis bank filters the
carrier, is Dudley, "Remaking speech", JASA 11(2), 1939.


## 2. What a key is

A key is audio (S4): a signal of `Ch` channels in the stage's format, sampled at the stage's rate,
frame for frame with the stage's input. It is not a control. A control is one channel, in a unit, an
absolute parameter (S5, S6); a key has no unit and is not a parameter. A stage derives something from
its key (a level, an envelope per band) by its own detector, and that something shapes what the stage
does to its input.

A key is read beside the input and never passed through. Nothing in a type can hold a stage to
reading a key only through a detector, and this design does not try: a stage's card says what it
derives from its key. A stage whose output is a product of its input and its key (a ring modulator)
is a stage with two audio inputs as the charter means it, and stays out (13, K2).

A key does not make the chain a graph. It is a buffer the caller gives at the call, as a control is
(control 3.5); the chain is still a line, and its type still proves every joint inside it.

**Why not one more channel of the input.** That is today's way, and the trial's T2 measured what it
costs; each cost holds for a key too:

1. the stage is not in place, since its input has more channels than its output;
2. a host whose key is a vector of its own interleaves it with the audio first, a copy a frame;
3. every stage ahead of the keyed one carries the key's channels, and a filter ahead of a compressor
   filters the key too unless it is split around it with `parallel`;
4. the key's channel count is a part of the audio's, so a stereo strip keyed by a mono voice is a
   three-channel port whose channels mean two different things.

A key port removes all four. It does not remove a compressor's own reading of its input: a stage that
takes a key and is given none is refused (4), so the unkeyed stage stays its own type with its own
bits (8).


## 3. The port and what a stage declares

A key is declared as a plain port, `port<S, KeyCh, L>`, the stage's own `S` (control 8.1), its own
channel count, and a layout as any plain port has. It needs no new signal kind: what makes it a key is
where the stage declares it, not its type.

```cpp
using key = port<S, KeyCh>; // one, or none: a stage declares at most one key

std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                span<const value_type> key) const noexcept;                 // KeyCh values a frame
std::size_t run_held(state& st, workspace& ws, span<const value_type> in,
                     span<value_type> out) const noexcept;                  // the key silent (6)
```

The form follows the control design's (S35, control 3.2), for its reason: a keyed stage has no `run`
of four arguments, so a holder that was never taught about keys does not compile around one. A stage
with a key and controls takes the key first and then its controls in their list's order, and its
`run_held` holds the controls and silences the key.

`key` is optional. `stage_traits<T>` reads a stage without the member as taking none, which is the
same stated exception to D10 that `controls` makes (control 3.2, S35), for the same reason. The traits
refuse, each with its message, a stage that declares a key and:

- has no `run` taking it, no `run_held`, or a `run` of four arguments;
- is a stage that runs and is not frame-synchronous at a ratio of 1 (5);
- declares a key whose sample type is not its input's.

A holder publishes the keys inside it as it publishes controls (control 3.3): an entry of its list is
a stage and its key port, `key_at<Stage, Port>`, in the same list as the control entries and in its
members' order. Control 3.3's rule of one type or name in the whole chain (S73) holds for a keyed
stage as for a controlled one, by the same check.


## 4. The call

```cpp
using duck = named<struct duck_name, compressor<float, 2, 1>>; // a stereo bus keyed by a mono voice
auto bus   = biquad<float, 2, 1>{eq} | duck{design} | gain<float, 2>{trim, 0};

count = bus.process(memory, music, out, key<duck>(voice));
```

`key<T>(k)` is a view of `k`, any container a span views, with the stage it drives in its type. It is
looked for in the outermost chain's list by control 3.3's lookup. It may stand anywhere among the
controls after `out`. Control 3.5's table of refusals gains three rows, asked in its order after the
first two:

| | The call | Its message |
|---|---|---|
| a | gives a key to a chain that takes none | `catenae: this chain takes no key` |
| b | gives a key whose stage is not exactly one keyed stage of the chain | `catenae: a key names no one keyed stage of this chain` |
| c | gives no key for a keyed stage of the chain | `catenae: a stage of this chain takes a key the call does not give` |

A key given twice is control 3.5's row 5, and a container of another value type its row 7; a fixed
block whose key's length is in its type and is not the block's is its row 8 with the key's words.

**The boundary check.** A key whose length is in no type is checked where the caller's buffers enter:
exactly `KeyCh` values for each frame of the input, or `check_failed(check::key_length)`, a new
boundary code, after `control_length`. A planar key is `KeyCh` containers of the input's frames, in
the caller's own containers as CAT-CHAIN-019 has a planar input.

**Overlap.** A key does not overlap `out`, for control 3.5's reason, and the audit level checks it
with `check::buffers_overlap`. A key may be the buffer `in` is where `in` is not `out`: both are only
read. A key that *is* the input, with `KeyCh` the input's channels, gives the unkeyed stage's bits (8),
and the battery pins it.

**What a chain without a key pays.** Nothing, on the condition control 3.5 states for controls: the
bodies that take a key are apart from today's. The ceilings of the probes that hold no key are the
record (9).


## 5. Where a key may enter, and its alignment

Control 3.6's rule places a key as it places a control: a keyed stage follows only frame-synchronous
stages of ratio 1, checked when the chain's type is formed, with that rule's walk and its message
reworded to name both: `catenae: a stage that takes a control or a key follows only frame-synchronous
stages of ratio 1`. A key at another rate cannot be written.

A keyed stage is itself frame-synchronous at a ratio of 1 (3). A stage that works in blocks has no
frames of the call to line a key up with, and `steady` around it would need a FIFO of key frames in
its state (control 8.5, last bullet), which is a design and a cost of its own; the first keyed stages
need neither (8).

**Alignment** is control 3.8's: a key lines up with the call's frames and not with the audio as the
stages ahead of its stage delayed it, and `latency_before<T>()` gives the caller the number. For the
use the key is mostly for, ducking a programme under a voice that the caller holds as it arrives, that
is what is wanted: the voice is the call's own. A caller whose key should line up with audio a `fir`
ahead of the stage delayed delays the key itself.

A key and the look-ahead: `limiter` looks ahead by delaying its audio, and takes no key (1). A keyed
stage that delayed its audio and not its key would look ahead by the delay; none of the first stages
does.


## 6. A flush

`flush` feeds the chain zeros to push its tails out, and runs a keyed stage by `run_held`, its key
silent: every frame of the key zero. A key is audio, and in a flush the audio is silence, so the key
is too. The control design holds a control at its last value instead (S27, control 3.7), because a
control is a parameter whose last value is the stage's steady setting; a key's last frame is not a
setting, and holding it would be a DC of an arbitrary level.

`run_held` is defined by `run`: it gives the bits `run` gives with every frame of the key zero, and
the harness checks exactly that, as control 3.11 checks a held control. A keyed stage's tail is
reported for a silent key. For a keyed compressor the input is silent too, so its output in a flush is
silence whatever its gain does; for a stage with memory of its input (a vocoder's band filters) the
tail is what that memory gives while the key's detector decays (13, K5).


## 7. The holders

Each row is control 3.10's, read for a key; the messages name a key where they named a control.

| | A keyed stage inside it | The message, or the test |
|---|---|---|
| `named`, a chain inside a chain, `with_block<N>(...)` | carried, by the list | the chain's battery |
| `steady` | carried to a stage ahead of its block stage | `steady`'s battery |
| `oversample`, an STFT region | refused by 5's rule | 5's message |
| `parallel`, `planar_section` | refused | `catenae: parallel<> carries no key` and the like |
| `agc`'s weighting | refused: the weighting is a stage over the detector's copy, and takes nothing but it | `catenae: agc<>'s weighting takes no key` |
| `feeding`, `fed_by` | refused, for control 3.10's reasons | their messages |
| `emit`, `inject` | refused: a generator reads no audio (D55 as D61 amends it) | `catenae: a generator takes no key` |
| a wrapper of the reader's own | does not compile until it is written for keys | a compile-fail case that makes a call |

The cancellers' `feedback_loop` (D62, `docs/design/cancellers.md` 7.3) refuses a `Forward` that takes
a key as it refuses one that takes a control; its row is added by whichever design lands second.


## 8. The first stages

Each keyed stage is a template argument of the stage that exists, defaulted so that today's type,
bits and cost do not move, as `svf_control::none` keeps today's `svf` (D61).

**`compressor<S, Ch, KeyCh = 0>` and `expander<S, Ch, KeyCh = 0>`.** 0 is no key: the detector reads
the input, as now. Above 0 the stage declares `key = port<S, KeyCh>` and its detector reads each key
frame's largest magnitude in place of the input's, so its gain, one for all `Ch` channels as now, is
computed from the key. Nothing else moves: the gain computer, the ballistics and the fixed-point
log domain are the same code over another span. A key of one channel is enough for every use the
compressor has: its detector takes a frame's largest magnitude, so a host with a stereo key may give
max(|L|, |R|) and get the stereo key's gain (control 8.1). The stage takes any `KeyCh` all the same,
since giving the key's own channels costs the host nothing and saves it a loop.

**`agc<S, Ch, Weighting, Block, KeyCh = 0>`.** 0 is no key, as now. Above 0 the detector's copy is a
copy of the key, `Weighting` runs over it at `KeyCh` channels, and the weights of the design are the
key's channels' (`agc_design` gains its count from the key's channels where the stage has a key, and
`make()` refuses a weight vector of another length). The leveler needs the key's channels, unlike the
compressor: it weights and filters each channel before its mean square (control 8.1). Its gate reads
the key's level too, so a leveler keyed by a voice moves only while the voice is there: that is the
use (a programme leveled toward a presenter), and the card says it.

**A vocoder.** Not the library's. CatTools' vocoder would be a stage of a reader's own with a key, its
carrier `port<S, Ch>` and its modulator a key of one channel, and the guide's chapter on writing a
stage gains a paragraph on declaring a key, over a fixture with one (11).

The first stages' fixed point is their own fixed point unchanged: the detector reads q15, q31 or Q4.27
from the key as it reads them from the input, and the leveler's detector copy is Q4.27 in fixed point
as D59 has it.


## 9. The evidence

Before the decision, a sketch under `docs/sketches/key/`, throwaway as control's is, over the
library's own headers and the prototype of control's entries (`docs/sketches/control/audit2/`),
measures:

- that a chain without a key gives the library's object code, in the seven builds control 3.5's
  prototype was compared in, MSVC added;
- the cost of a keyed compressor's call against the unkeyed one's, in `float` and q31 on the M4F and
  the M33, at a key of one channel and of two; the reading that motivates it is that the detector's
  loop is the same over another span, so the difference should be the span's slicing alone;
- the cost of T2's form against the key port for the same ducking strip: a three-channel port and a
  `parallel` around the equaliser, against the key, over the same frames.

Each number is printed by the sketch's script and quoted with its command.


## 10. What the decision rewords

Control 8.1 lists what the key's decision has to reword, which the control design's audit found it
passing over (its finding 8):

- **The charter.** "dynamics without a side chain" in, and "Stages with two audio inputs" out. The
  proposal: in, "dynamics, keyed by a side port of audio or by their input"; out, "Stages with two
  audio inputs, a key apart. Two signals meet only as channels of one wider port (`mix`,
  cross-correlation), as groups of channels (`parallel`), or as a stage's input and its key".
- **D43**, whose last sentence keeps a stage with two audio inputs out: the same exception.
- **`PLAN.md` 3.5 and D59**, "a gain keyed by a second signal is not decided here": decided, as 8.
- **Section 13**, whose control input names "a key" and "a compressor's key", which D61's pull
  request rewords for controls: the key's words move to the charter's.
- **The compressor's and the expander's cards**, "there is no side chain": no side chain *of their
  own*; a key with `KeyCh` above 0.
- **The glossary**, a row for *key* (control 10, step 5).

It amends D6 nowhere: a key is a plain port, joined to nothing, and no joint in a chain changes. It
amends D10 by the same stated exception `controls` does, and D27 by one boundary check of the key's
length, as D61 does for a control's.


## 11. The requirements and the battery

The stage contract's page gains the key beside the control, and `requirements/stage.sdoc` its
requirements: a keyed stage has no `run` of four arguments; its `run_held` is its `run` with the key
silent; a key is read and not written; a key the input itself gives the unkeyed bits. The chain's:
the lookup, the three refusals, the length check, the overlap check, 5's placement. Each refusal has a
compile-fail case with its control.

The generic harness drives a keyed stage with a key its test gives, a function from a frame's index
to a frame of the key, and checks the stage contract's promises under it: the same bits however the
input is cut into calls, the key cut with it; `run_held` against `run` with a silent key; a tail and a
residue under a silent key. The fixture stage with a key (`tests/fixtures/`) is the reader's own stage
of the guide.

Each first stage's battery adds: the keyed stage given its own input as the key, against the unkeyed
stage, bit for bit, in every format; a ducking scenario whose gain follows the key and not the input,
against a model; the agc gated by its key; and the stage under a key that is not finite, whose card
states what it does (the detector's, as for an input that is not finite today).

The C ABI gains a keyed entry where an example uses one, and the leveling notebook a keyed leveler.


## 12. The pull requests, as a candidate

1. The contract: the key in `stage_traits`, the holders' lists, the call, the length and overlap
   checks, the refusals and their compile-fail cases, the harness and the fixture. It follows D61's
   first step (control 10, step 1), on which it builds: the list, the lookup and the call's form are
   that step's.
2. The dynamics keyed: `compressor`, `expander` and `agc` with `KeyCh`, their requirements, their
   batteries, their ratchet rows (a keyed compressor and a keyed leveler in `float` and q31) and their
   probes; the dynamics example gains a ducked bus, its C ABI rows and notebook section, and the guide
   its paragraph (D53).


## 13. Questions for the maintainer

Each with its recommendation.

| | The question | The recommendation |
|---|---|---|
| K1 | A key as a plain port in a stage's `key` member, or a port kind of its own (`key_port`) | A plain port: a key has no unit, and nothing joins to it in a chain, so no joint needs telling it apart |
| K2 | Whether a stage may compute anything from its key, a ring modulator's product included, or only what a detector derives | Nothing in the types; the card states what is derived. A product of two signals stays out by the charter's words (10) and not by a check |
| K3 | One key a stage, or a list | One. None of the first stages or the vocoder wants two |
| K4 | The key's format: the stage's own, or any of the stage's family | The stage's own (control 8.1): a host that holds the key in another format puts a `convert` in the chain that makes it |
| K5 | A key in a flush: silent, or held at its last frame as a control is | Silent (6) |
| K6 | The first keyed stages: `compressor`, `expander` and `agc`, with `KeyCh` defaulted to 0 | As proposed; `limiter` takes none (1) |
| K7 | Whether `steady` carries a key to a stage ahead of its block stage, as it carries a control | Yes, by the same slicing (7); a key at or after the block stage is refused |
| K8 | Where the key's work falls against CC's order: after D61's first step and before the MIDI queue, or after the generators' amendment | After the first step: the dynamics keyed are wanted by an outside user now, and the step's list and lookup are all it needs |
