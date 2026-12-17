# Glossary {#glossary}

<!-- Copyright 2026 Timothy Place -->

The one glossary (PLAN.md section 11.2, rule 6). Every page uses these words in these senses,
and the guide prints the same rows. The contracts the words belong to are @ref stage_contract,
@ref chain_contract, @ref control_contract, @ref generator_contract, @ref analyzer_contract,
@ref junction_contract, @ref mailbox_contract and @ref queue_contract.

<!-- ANCHOR: words -->
## A signal

| Word | Meaning |
|---|---|
| **sample** | One value of one channel. A length or a time is counted in frames, never in samples: 64 stereo frames are 128 samples. |
| **frame** | One sample of each channel, at one instant: `Ch` values of an audio port, `Ch` x `Bins` of a spectrum, `Ch` samples' bytes of a wire port. |
| **buffer** | The frames one call passes, the caller's storage that holds them. A buffer's length is any count of frames unless it is a *fixed extent*. |
| **fixed extent** | A buffer whose count of frames is in its type (`std::array`, a span of static extent), so the compiler checks it against the chain. |
| **chunk** | The most frames a chain hands its stages at a time, `Chunk` in its type (`with_chunk<N>(chain)`, 64 by default): a call's buffer is run a chunk at a time, through workspaces sized by it. |
| **split** | How a caller cuts its input into calls. A stage gives the same bits under any split (`splitting_is_bit_exact`); a split is the caller's, where a chunk is the chain's own. |
| **segmented stage** | A stage that takes its input a group of frames at a time, its input group more than one frame (an FFT FIR, an STFT, a decimator), and so may write nothing on a call until a group is whole. |
| **port** | The type of what a stage reads or writes: its kind (audio, spectrum, wire, control), sample format, channel count and layout, all compile-time. A *plain port* is an audio port, `port<S, Ch, Layout>`, told apart from a control port of one channel. |
| **control** | A signal a stage reads beside its audio, through a *control port*: one channel, one value a frame, which drives every channel of its stage, in a stated *unit* (D61). Apart from this sense, a compile-fail case's *control* is the case without its defect, and a *control thread* is the thread that posts a design, as `filter_sweep`'s does. |
| **unit** | What a control's number means, a type of `catenae::unit`: a frequency, a fraction of Nyquist; octaves about Nyquist; a level, a linear factor; a phase, in half-cycles. |
| **event** | What a design, being a value, cannot say: that something happened, a trigger or a note that begins. A member of a stage that acts on its state between calls, on the thread that runs the chain. |
| **key** | A second audio signal a stage reads and does not output, a ducker's voice or a gate's kick: its `key_port`, `port<S, K>`, given at the chain's call as `key<Stage>(values)`, K values a frame, and silent in a flush (D65). Apart from this sense, the bench's *keys* are the six targets `bench.yml` counts on, which the design documents call cores. |
| **held form** | A stage's `run_held`, beside its `run`: the work with each control held at the value its last frame had, or at its rest value before any frame, and a key silent. A flush runs it, and a holder that carries a control or a key calls it in a `run_held` of its own. |
| **format** | The type a sample is held in, and its scale: `float`, `double`, or a fixed-point tag over an integer (`q15`, `q31`, `q4_27`, and `q7_24`, a control of octaves). Also *sample format*. A control's format is its stage's in `float` and `double`, and its unit's own in fixed point. |
| **wire format** | How samples sit in bytes outside a chain: their width, their packing and their byte order (`catenae::wire`). Only `unpack` reads one and only `pack` writes one (D8). |
| **native format** | The sample format a wire format unpacks to and packs from: `q15` for 16-bit, `q31` for 24- and 32-bit (D29). |
| **full scale** | The level 1.0, in every format: the edge of q15's and q31's range, -1 to +1 less an LSB, and a sixteenth of Q4.27's, which holds -16 to +16 less an LSB, its four integer bits headroom above full scale. *dBFS* is a level in decibels against it. |
| **level** | A signal's magnitude, or a gain's: linear, 1.0 being full scale, unless dB is written. The build's *check level* is always written with both words. |
| **word** | A value as a stage holds it: in a fixed format, the integer a sample, a coefficient or a joint is stored in, and that integer's range. A value *past its word* is one its integer cannot hold, and wraps or is clamped there. A wire format's samples, integers in bytes, are words too. |
| **rail** | A fixed format's largest or smallest word, +1 less an LSB and -1 in a fractional format: where an output past full scale saturates, never wrapping to the other sign. |
| **wrap** | A fixed-point value past its word read modulo the word, as two's complement does: past the largest it comes back near the smallest, its sign inverted. A fixed-point recursion's joint past its word wraps unless the stage is asked to saturate (`biquad_overflow`). |
| **crest factor** | A signal's peak over its RMS, in dB: 3.01 for a sine, 4.77 for uniform noise, and whatever a `pink_noise`'s design sets from 3 to 12. |

## A stage

| Word | Meaning |
|---|---|
| **stage** | A unit of processing, read through `stage_traits`: a configuration, with a state and a workspace beside it. The object a caller writes is the configuration. |
| **configuration** | A stage's parameters: a small, trivially copyable constant, at most 512 bytes (D34, D54). |
| **state** | What one instance of a stage remembers between calls: plain storage, apart from the configuration, or a view of its backing. All zero is "not yet reset". |
| **backing** | Storage the caller supplies for one state, whose size its stage's design gives, a delay's line: `backing_size()` values of its `backing_value`, given at the chain's reset as `backing<Stage>(values)` (D67). Apart from this sense, a setter *backs* the member it sets (`with.h`), and an FFT's *back end* is the engine a build chooses for it. |
| **read** | Of a delay line, where its output is taken from: a time of whole frames and a fraction, by its read between frames, truncated, linear or Hermite, a fixed filter of 1, 2 or 4 weights its designer computes once (D67). |
| **fade** | Of a delay line, its way from one read to a new one over `fade_frames`, linear, frame k of L writing `a + k (1/L) (b - a)` and the new read itself on the last (D67). A fade moves the output between two reads; a ramp (`svf`, `ramped_biquad`) moves a stage's numbers to a new design's. |
| **workspace** | What one call needs and nothing keeps: plain storage, never reset (D50). |
| **reset** | Bringing a state to rest, in place: zeroed when the stage rests at zero, by its `reset` otherwise (D49), and with its backing where it takes one (D67). |
| **design** | What a stage is configured by: the value of its `design_type`, which it is made from, `design()` returns and `set_design()` replaces. Where the parameters are themselves what the stage runs on, the design is those (`gain_design`: a level and a ramp). Where they are computed, it is the coefficients a designer made. |
| **spec** | What a caller asks a designer for, in the caller's units: a cutoff in Hz, a threshold in dB. An aggregate, with a `with_<member>()` for each member. |
| **designer** | What makes a design from a spec: a static `from_spec()`, run once, outside the audio path, which returns the design or a `status`. Given a range too, it makes a design that holds over every value of a control in the range (`svf_controlled_design`), or refuses the range. |
| **profile** | Two things, told apart by the word before it. A *format's* profile (the `float` profile, a fixed-point profile) is the arithmetic a stage does in that format: what it stores, what it accumulates in and where it rounds. `float` is the default one, and each fixed-point one is a design of its own (D24, D36, D47). A converter's *quality* profile is its named tier, a type: `economy` or `transparent` for `rational` and `bridge` (a stopband and a passband edge), `async_fast` or `async_transparent` for `async` (a bank). |
| **golden model** | The `double` profile: nothing in it rounds, and the other profiles are measured against it (D24). |
| **half-band**, **third-band** | A lowpass filter that serves a change of rate by 2 or by 3: its response turns at the lower rate's Nyquist frequency, 1/4 or 1/6 of the higher rate, and its stopband is what the change folds onto its passband. The recursive ones are two or three allpass paths (`iir_halfband`, `iir_thirdband`). A third-band's stopband is the band about 1/3 of the higher rate alone, and its card states what it leaves above that. |
| **kernel** | Two things. The inner loop a stage runs, written once and shared by the stages over it: the biquad kernel, the FIR kernel. And an oscillator's *kernel*, what band-limits its edges, a value of `oscillator_kernel`: the two-point polynomial, the only one so far, the shape convolved with a triangle two frames wide. |
| **row** | Two things, told apart by the filter. A biquad section's *row* is its five coefficients, b0, b1, b2, a1 and a2, its poles those of 1 + a1 z^-1 + a2 z^-2: what `biquad_design` holds a section as, in Q2.30 in fixed point, and what `ramped_biquad`'s ramp moves. A state-variable filter section's *row* is its five numbers, `g`, `k` and its three mixes: what `svf_design` holds a section as, and what a ramp moves. Never the seven words that stage holds, which add `a1` and `a2` derived from the row. |
| **gain shift** | A fixed-point biquad design's k, 0 to 3: the least power of two `from_spec()` takes out of the last section's numerator to put it in Q2.30, which the kernel puts back, the output being the last joint times 2^k. A ramp between designs of two gain shifts runs at the larger (`ramped_biquad`). |
| **mix** | One of a state-variable filter section's three weights, `m0`, `m1` and `m2`, of its input, its band-pass node and its low-pass node, whose sum is its output. Written as code, `mix` is the stage that mixes channels. |
| **damping** | What a frame of a state-variable filter section takes from the determinant of its transition: `2 k a2` for its row, `2 (1 - a1 - g a2)` for the words a stage holds, which both makers check against it. |
| **morph** | The state-variable filter's response that walks five *stops* by its `position`, blending the mixes of two neighbours between them. |
| **stop** | One of the morph's five responses, a quarter apart: low-pass, band-pass, high-pass, notch, low-pass. A filter's *corner* is a frequency, never a stop. |
| **latency** | How long after a frame enters a stage the output that answers it leaves, in output frames: *exact*, a ratio, when every frequency is delayed alike, and otherwise *nominal* with a stated deviation. |
| **input group** | The smallest number of input frames after which a stage's output keeps pace exactly; 1 for a frame-synchronous stage. |
| **frame-synchronous** | Of a stage or a chain whose input group is 1: every call writes all the output its input gives, so at 1:1 n frames in are n frames out. |
| **shortfall** | How far a stage's output trails the input times its ratio, at most `max_shortfall`. |
| **lead** | How far it runs ahead, at most `max_lead`. |
| **tail** | The frames of silent input after which a stage's own output is silence within its residue, for a stage whose output responds to its input. |
| **residue** | The largest magnitude an output sample of a stage whose output responds to its input can take, on any channel and in every frame after its tail, whatever input within full scale came before: linear, full scale being 1, under the build's flush-to-zero setting, at the designs its battery tries. `flush_residue()` states it or, where it is below what a float holds, that there is one. It is 0 where that output is exactly silent, as for a finite impulse response and the fixed-point recursions the battery tries; otherwise it bounds what rounding keeps alive, subnormals that decay or a limit cycle that never does. Where a design that `from_spec()` accepts leaves more, its stage states it as a limit. It is one stage's, at its own output: a chain reports the largest of its stages' and carries none through a later gain. |
| **leveler** | A stage that brings a signal's level toward a target slowly, over seconds, and holds its gain while there is no signal: `agc`. It has no threshold and no ratio: every level its gate admits is moved toward the one target, within the gain's limits. |
| **weighting** | The stage a leveler holds and runs over a copy of its input, its level then taken of what the copy writes (K-weighting, for a level that follows loudness): what it writes is the level's alone, never the audio's. A channel's *weight* is apart from it: the number that channel's power is multiplied by in the sum. |
| **detector** | What a dynamics stage takes its level of, its `Detect`: `detect::input<>`, the input itself, or `detect::input<F>`, a copy of the input that a stage F the dynamics stage holds has filtered, a chunk at a time; the audio never passes through F. A leveler's weighting is written the same way. Never the smooth peak detector of Giannoulis, Massberg and Reiss that smooths a reduction, nor the leveler's `detector_port`, the port its weighting reads and writes, nor a canceller's *howl detector* (*howl*). |
| **envelope** | A one-pole mean of a signal's power, which follows it at the time its stage names: a leveler's, over `gate_frames`, says whether there is signal now. Its *mean*, over `integration_frames`, is the level it levels. |
| **gate** | A level below which something is not counted, told apart by what. A leveler's gate is the power below which its gain does not move: its envelope and its mean both at or above it, the gain *moves* on that frame, and holds its bits on any other. The loudness meter's *gating* is BS.1770's, of blocks; an expander at a ratio of infinity *is* a gate, a stage that cuts below its threshold, and the transform domain's spectral gate is one bin by bin; and the link-stage gate and the ratchet's are the harness's, a check a build must pass. |
| **gain asked for** | Where a leveler's gain is going: the target less its mean's level, held within the design's limits. The gain moves toward it by the attack's step when it falls and the release's when it rises, and never passes it. |
| **carry** | What rounding took from the last step of a leveler's gain, added back into the next, so that a step smaller than the gain's last bit still arrives. In `float` and `double` it is Kahan's compensated sum, which holds only while the compiler does not reassociate floating-point arithmetic; in fixed point it is the 32 bits a step's floor took, a word of its own beside the mean or the gain whose step it is. |
| **canceller** | A stage that learns the paths from its references to its microphones and takes each microphone's echo of them away: `canceller`, an adaptive filter, a segmented stage. |
| **reference** | What a canceller is told reaches its microphones, the far end or what its loudspeaker plays: its first channels in, passed through unchanged. |
| **path** | How a reference reaches a microphone, as a filter: the room's, and the canceller's *estimate* of it, its taps `path<Mic, Ref>()` writes, `Partitions` hops of them. Its *misalignment* is the power of the estimated path less the true one over the true one's, in dB. |
| **estimate** | The part of a microphone's signal a canceller's filter explains: each reference through its path, summed. The *residual* is the microphone less it, what the canceller leaves. |
| **explained ratio** | A canceller's estimate power over its microphone's in a hop: near 1 once it has learned the path, above it when the path it learned is gone. |
| **latch** | The point at which a canceller certifies it has converged: its explained ratio above the design's for a hold of hops in a row. A latched canceller stays latched until reset. A howl guard's *latched* microphone is another thing: one held at its floor after its strikes, until a `clear` event. |
| **rescue** | A lift of a latched canceller's uncertainty to its prior, once, so that it learns again: when its estimate holds more than its microphone for a hold of hops (the *drop* rescue), or when its *shadow*, a short filter beside it that learns faster, cancels better for a hold (the *shadow* rescue). |
| **core** | A canceller's update rule, a type it is formed with: `kalman`, whose gain is each bin's own from its uncertainty; `coupled_kalman`, the same over two references coupled; or `nlms`, a normalized step. |
| **coupled** | Of a canceller's two references, updated together: its *coupled* core holds, in each bin of each partition, the covariance between the two references' filter values beside their variances, so that what one reference's filter has learned moves the other's gain. The *diagonal* form, the `kalman` core's over several references, holds the variances alone and takes the references' partitions as more partitions of one filter. |
| **decorrelator** | A stage that adds to each of a canceller's references a part of its own, so that references one far end feeds are no longer alike and a canceller of them can find each path: `half_wave_decorrelator`, Benesty, Morgan and Sondhi's half-wave nonlinearity, the positive half on the even channels and the negative on the odd. Whether what it adds is heard is a measurement, the battery's masking model's. |
| **IPC** | NLMS's reading of how much of its error the references still explain: the error's smoothed coherence with them, corrected for the coherence independent signals show by chance, from 0 to 1. Near 1 while the filter is far from its path; near 0 once it has learned it, or while a near end talks over it. |
| **transient gate** | NLMS's hold of a hop whose error power is past a ratio of its smoothed power before it, a near end's burst that the IPC's smoothing has not yet seen. |
| **near end** | What a microphone hears that no reference explains: the talker in the room, or what a feedback loop's forward path amplifies. A canceller's residual is its estimate of it. |
| **far end** | The other party of a call: what the loudspeaker plays, a canceller's reference. Told from the *near end*, what the microphone hears that is not its echo. |
| **send** | What a call returns to its far end: a residual suppressor's output, one channel a microphone, the near end without the far end's echo. |
| **double talk** | The time both ends of a call talk, when a microphone holds the far end's echo and the near end together. |
| **residual suppressor** | A stage behind a canceller that takes down what its residual still holds of the echo, by a gain in each bin from the canceller's estimate: `residual_suppressor`, a segmented stage, whose output is the send. |
| **comfort noise** | Noise a residual suppressor writes into a bin its gains cut below the noise floor it tracks in the residual, at that floor, so that the send's noise does not come and go with the far end. |
| **return loss** | How far below the far end's signal its echo comes back, in dB: a room's, at the microphone, or a canceller's or a path's, at its residual or its send. |
| **prewhitening** | A canceller's model of its near end, fitted each hop by linear prediction of its residual's last window, by which its references and its microphone are filtered before its core adapts on them, so that a coloured near end correlated with the references through a loop does not bias what the core learns. The canceller cancels with the raw pair. |
| **speech cascade** | `speech_prewhitening`: a prewhitening whose model is a linear predictor and, behind it, a pitch tap at the lag its search finds, for a voice. The *warped predictor*, `warped_prewhitening`, is a predictor over allpass sections, its resolution in the bass, for music. |
| **transient floor** | The Kalman core's hold against a jump in the near end, a ratio in its spec, 0 for off: a bin whose error passes that many times its noise estimate takes the error as its noise, so its gain falls. The feedback preset leaves it off; it costs stable gain on steady tones. |
| **room's limit** | The gain of a feedback loop's forward path at which the loop's gain reaches 1 at the frequency where the room's path is loudest: the reciprocal of that path's largest response. With no canceller the loop howls past it. The *bound* of *stable gain*. |
| **stable gain** | How far a feedback loop's gain can rise, in dB over the bound its open loop's largest response sets, before the loop howls; a canceller's *added* stable gain is that with it in the loop. |
| **howl** | A tone that a feedback loop's gain at or past 1 sustains, rising each time round the loop. A *howl detector* says each hop whether a microphone's signal holds one: a band whose level rises by about the same each loop period, or a hop's power at a ceiling or over the programme's level. |
| **howl guard** | A canceller's policy that holds a gain on each microphone's residual, set by how far the canceller has converged and by a howl detector over the residual: *arming*, low, from reset until the canceller's verdict holds, then *open*; on a *trip*, the detector's catch, *ducked* under that gain by a set depth, held, then *released* by a ramp. A trip soon after opening is a *strike*, each lowering the gain it opens to, and enough of them *latch* the microphone. The deepest duck among the microphones is the *bus gain* a feedback loop applies to its feeds. |
| **soundcheck** | A howl guard's collection, between two events, of its canceller's two statistics in the room as it stands, from which it suggests each microphone's thresholds. |
| **feed** | What a feedback loop sends to its loudspeakers: its forward chain's output, its auxiliary inputs mixed in, which comes back round the room to the microphones and, a delay later, is the canceller's references. |
| **loop period** | The frames a feed takes to come back round a feedback loop as part of a microphone's signal: the canceller's hop, the loop's delay and its forward chain's latency. A howl detector counts a howl's rise per loop period. |

## A chain, and what stands beside one

| Word | Meaning |
|---|---|
| **chain** | Stages composed with `a \| b \| c` into one stage, its joints proven when its type is formed. |
| **joint** | Two things, told apart by what is joined. A chain's *joint* is where one stage's output port meets the next stage's input port, proven when the chain's type is formed: the two ports are one type, or a control port and a plain port of one channel in its format. A fixed-point recursion's *joint* is the value one of its sections hands the next, the last section's being the output before its gain shift. It is held wider than a sample, in `biquad` as Q2.29 in q15 and Q2.60 in q31 and Q4.27, so its word is 4 full scales in q15 and 8 in q31, and in Q4.27 eight times its largest value. |
| **channel strip** | A chain that is one signal path from an input to an output, after a mixing desk's channel strip: the guide's example. A word of the guide's; the library has no type of that name. |
| **generator** | What writes a signal and reads no audio: a configuration and a state with an output port and no input port (D55), which may take controls (D62). `emit` and `overlay` put one in a chain and carry its controls. |
| **edge** | Where an oscillator's shape steps or its slope turns: a saw's step at the end of its cycle, a pulse's two steps, a triangle's two corners. Its kernel corrects the two samples either side, at the edge's fraction of a frame. |
| **sync source** | The signal whose cycle restarts another oscillator: a phase of `unit::phase`, such as a `phasor` writes. |
| **synced oscillator** | An oscillator whose sync control is a sync source's phase, and which restarts where that phase rises through 0. |
| **restart** | A synced oscillator's phase set back to its design's, where its sync source rises through 0, at that rise's fraction of a frame: its step and the turn of its slope there are corrected as an edge's. |
| **analyzer** | What reads a signal and writes none: a configuration and a state with an input port, and results read between calls (D11). `tap` puts one in a chain. |
| **tap** | The stage that holds an analyzer and passes its input through unchanged. Apart from that stage, a filter's *taps* are its coefficients. |
| **holder** | A stage that holds other stages and runs them: a chain, `steady`, `parallel`, `planar_section`, `oversample`, `named`, `emit` and `overlay` of a generator, an `agc` of its weighting. A holder that *carries* a control, a key or a backing publishes those of what it holds; one that does not refuses a stage with one. |
| **junction** | Where two call sites meet, one thread each side, their clocks shared or independent. |
| **mailbox** | A value carried from one thread to another, the latest replacing the last (D44). |
| **queue** | Every item carried, in order, from one thread to another, an item that arrives when it is full dropped and counted (D69). |
| **frame clock** | The queue's companion: the audio side publishes each buffer's first frame and a counter's reading when it began, and any number of producers turn a reading into its frame (D69). |
| **stamp** | The frame an item arrived in, as the frame clock gives it from the counter's reading. |
| **packet** | A Universal MIDI Packet, one to four 32-bit words, its message type and its group in the first word's top byte. |
| **group** | Of a packet, one of its sixteen groups, bits 24 to 27 of its first word; not a stage's *input group*. |

## The transform domain

| Word | Meaning |
|---|---|
| **bin** | One complex coefficient of a spectrum: N/2 + 1 of them a channel for a real transform of N. |
| **segment** | The N consecutive frames of input that one transform reads: an STFT's, which becomes one frame of its spectrum, N being the STFT's length, and an overlap-save filter's, two of its hops. |
| **hop** | The frames from one segment's start to the next: an STFT writes a frame of its spectrum each hop. An analyzer's hop (`hop_frames`) is the frames from one result to the next. |
| **window** | The N weights a segment is multiplied by before its transform, and again after its inverse (`catenae::window`). An analyzer's `window_frames` is not one: it is a count, the frames one result is taken over. |
| **the set** | The FFT's lengths that are not powers of two: 2^k times 3, 5 or 15, a multiple of 8, from 24 to 2^20, which the own float and double engines take beside the powers of two (`fft_accepts<S>`). 480 and 960 are 10 and 20 ms at 48 kHz, 160 and 320 the same at 16 kHz. |
| **radix-f pass** | A transform's first step at a length of the set, N = 2 f L: an f-point transform (f being 3, 5 or 15) down each of L columns of the frame's N/2 values, each output turned by its twiddle, ahead of the power of two's kernel on each block of L. |
| **cycle leader** | The least index of a cycle of the transpose that ends a transform at a length of the set: from it the cycle's values are moved in place with one temporary, and the length's table lists each leader. |

## A build

| Word | Meaning |
|---|---|
| **check level** | How much the library checks as it runs, chosen when it is built: `boundary`, where a caller's buffers enter, always on; `audit`, the library's own promises as well (D27). |
| **pin** | A value the repository holds and the battery compares the library's own output with: a number, a design's tap count, or a fingerprint (FNV-1a-64 over an output's words) where the promise is of exact bits. A stage that *reproduces its pin* gives those bits. A pin moves only in a change that means to move the numbers. |
<!-- ANCHOR_END: words -->
