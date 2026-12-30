# Glossary {#glossary}

<!-- Copyright 2026 Timothy Place -->

The one glossary (PLAN.md section 11.2, rule 6). Every page uses these words in these senses,
and the guide prints the same rows. The contracts the words belong to are @ref stage_contract,
@ref chain_contract, @ref control_contract, @ref generator_contract, @ref analyzer_contract,
@ref junction_contract, @ref mailbox_contract, @ref exchange_contract and @ref queue_contract.

<!-- ANCHOR: words -->
## A signal

| Word | Meaning |
|---|---|
| **sample** | One value of one channel. A length or a time is counted in frames, never in samples: 64 stereo frames are 128 samples. |
| **frame** | One sample of each channel, at one instant: `Ch` values of an audio port, `Ch` x `Bins` of a spectrum, `Ch` samples' bytes of a wire port. |
| **buffer** | The frames one call passes, the caller's storage that holds them. A buffer's length is any count of frames unless it is a *fixed extent*. |
| **fixed extent** | A buffer whose count of frames is in its type (`std::array`, a span of static extent), so the compiler checks it against the chain. |
| **chunk** | The most frames a chain hands its stages at a time, `Chunk` in its type (`with_chunk<N>(chain)`, 64 by default): a call's buffer is run a chunk at a time, through workspaces sized by it. Besides a chain's, the frames a stage runs a stage it holds at a time: a detector's filter, and a feedback delay's loop stage, `Chunk` in the holder's type. And a multitap's, the most frames it writes into its line before its taps read them, `Chunk` in its type. |
| **split** | How a caller cuts its input into calls. A stage gives the same bits under any split (`splitting_is_bit_exact`); a split is the caller's, where a chunk is the chain's own. Apart from this sense, a crossover's *split* is its two-way division of a signal at one frequency, into a low side and a high side that sum to an all-pass. |
| **segmented stage** | A stage that takes its input a group of frames at a time, its input group more than one frame (an FFT FIR, an STFT, a decimator), and so may write nothing on a call until a group is whole. |
| **port** | The type of what a stage reads or writes: its kind (audio, spectrum, wire, control), sample format, channel count and layout, all compile-time. A *plain port* is an audio port, `port<S, Ch, Layout>`, told apart from a control port of one channel. |
| **control** | A signal a stage reads beside its audio, through a *control port*: one channel, one value a frame, which drives every channel of its stage, in a stated *unit* (D61). Apart from this sense, a compile-fail case's *control* is the case without its defect, and a *control thread* is the thread that posts a design, as `filter_sweep`'s does. |
| **unit** | What a control's number means, a type of `catenae::unit`: a frequency, a fraction of Nyquist; octaves about Nyquist; a level, a linear factor; a phase, in half-cycles; frames, a time in frames, fractional, needing no rate. |
| **cycles per sample**, **fraction of Nyquist** | The two units a frequency is written in. A design and a spec take cycles per sample, hertz over the sample rate, 1/2 at Nyquist; a control of `unit::frequency` takes a fraction of Nyquist, hertz over half the rate, 1 at Nyquist. Either number compiles where the other is meant, an octave off, so each is made from hertz by the function of its name: `cycles_per_sample(hertz, rate)` and `fraction_of_nyquist(hertz, rate)` (`catenae/frequency.h`). |
| **event** | What a design, being a value, cannot say: that something happened, a trigger or a note that begins. A member of a stage that acts on its state between calls, on the thread that runs the chain. |
| **key** | A second audio signal a stage reads and does not output, a ducker's voice or a gate's kick: its `key_port`, `port<S, K>`, given at the chain's call as `key<Stage>(values)`, K values a frame, and silent in a flush (D65). Apart from this sense, the bench's *keys* are the six targets `bench.yml` counts on, which the design documents call cores. |
| **held form** | A stage's `run_held`, beside its `run`: the work with each control held at the value its last frame had, or at its rest value before any frame, and a key silent. A flush runs it, and a holder that carries a control or a key calls it in a `run_held` of its own. |
| **format** | The type a sample is held in, and its scale: `float`, `double`, or a fixed-point tag over an integer (`q15`, `q31`, `q4_27`, and `q7_24` and `q23_8`, controls of octaves and of frames). Also *sample format*. A control's format is its stage's in `float` and `double`, and its unit's own in fixed point. |
| **wire format** | How samples sit in bytes outside a chain: their width, their packing and their byte order (`catenae::wire`). Only `unpack` reads one and only `pack` writes one (D8). |
| **native format** | The sample format a wire format unpacks to and packs from: `q15` for 16-bit, `q31` for 24- and 32-bit (D29). |
| **full scale** | The level 1.0, in every format: the edge of q15's and q31's range, -1 to +1 less an LSB, and a sixteenth of Q4.27's, which holds -16 to +16 less an LSB, its four integer bits headroom above full scale. *dBFS* is a level in decibels against it. |
| **level** | A signal's magnitude, or a gain's: linear, 1.0 being full scale, unless dB is written. Apart from this sense, a band meter's *level* is a mean square, a power. The build's *check level* is always written with both words. |
| **word** | A value as a stage holds it: in a fixed format, the integer a sample, a coefficient or a joint is stored in, and that integer's range. A value *past its word* is one its integer cannot hold, and wraps or is clamped there. A wire format's samples, integers in bytes, are words too. |
| **rail** | A fixed format's largest or smallest word, +1 less an LSB and -1 in a fractional format: where an output past full scale saturates, never wrapping to the other sign. |
| **wrap** | A fixed-point value past its word read modulo the word, as two's complement does: past the largest it comes back near the smallest, its sign inverted. A fixed-point recursion's joint past its word wraps unless the stage is asked to saturate (`biquad_overflow`). |
| **crest factor** | A signal's peak over its RMS, in dB: 3.01 for a sine, 4.77 for uniform noise, and whatever a `pink_noise`'s design sets from 3 to 12. |

## A stage

| Word | Meaning |
|---|---|
| **stage** | A unit of processing, read through `stage_traits`: a configuration, with a state and a workspace beside it. The object a caller writes is the configuration. |
| **configuration** | A stage's parameters: a small, trivially copyable constant, at most 512 bytes, or the stages it holds, each at most that (D34, D54). |
| **state** | What one instance of a stage remembers between calls: plain storage, apart from the configuration, or a view of its backing. All zero is "not yet reset". |
| **backing** | Storage the caller supplies for one state, whose size its stage's design gives, a delay's line: `backing_size()` values of its `backing_value`, given at the chain's reset as `backing<Stage>(values)` (D67). Apart from this sense, a setter *backs* the member it sets (`with.h`), and an FFT's *back end* is the engine a build chooses for it. |
| **line** | The frames a stage keeps on its backing, the newest written over the oldest: `line<S, Ch>` is the type that views them, with their count and its write point, and reads any time it holds through a fixed filter of weights. `delay_line`, `feedback_delay` and `multitap` are stages that read one; *delay line* names the first. A read takes `delay_read_points<Read>` frames, `delay_read_before<Read>` of them before the time and the rest after. |
| **read** | Of a delay line or a multitap's tap, where its output is taken from: a time of whole frames and a fraction, by its read between frames, truncated, linear or Hermite, a fixed filter of 1, 2 or 4 weights its designer computes once (D67). |
| **fade** | Of a delay line, its way from one read to a new one over `fade_frames`, linear, frame k of L writing `a + k (1/L) (b - a)` and the new read itself on the last (D67). A fade moves the output between two reads; a ramp (`svf`, `ramped_biquad`) moves a stage's numbers to a new design's. |
| **glide** | Of a feedback delay's read point or a multitap's tap, its way to a new time: a critically damped second-order motion, its position and its speed continuous, so the pitch of what it reads bends and returns as a tape loop's does, within 1 % of the new time after `glide_frames` (D68). A glide moves the read point; a fade moves the output between two reads. |
| **loop stage** | The stage a feedback delay runs over what it reads before writing it back, `Loop` in its type, a DC blocker by default: it shapes the repeats that follow, not the one heard (D68). |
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
| **mix** | One of a state-variable filter section's three weights, `m0`, `m1` and `m2`, of its input, its band-pass node and its low-pass node, whose sum is its output. Written as code, `mix` is the stage that mixes channels. A feedback delay's *mix* is one value from 0, its input, to 1, its repeats, at equal power. |
| **damping** | What a frame of a state-variable filter section takes from the determinant of its transition: `2 k a2` for its row, `2 (1 - a1 - g a2)` for the words a stage holds, which both makers check against it. |
| **morph** | The state-variable filter's response that walks five *stops* by its `position`, blending the mixes of two neighbours between them. |
| **stop** | One of the morph's five responses, a quarter apart: low-pass, band-pass, high-pass, notch, low-pass. A filter's *corner* is a frequency, never a stop. |
| **band** | A stretch of frequency about a *band centre*, one of the N a crossover divides a signal into or a filter bank passes. A `bands` list is N of them, each a centre and a Q. Apart from this sense, a converter's *passband* and *stopband* are its filter's, and a *guard band* what lies between a signal and the frequencies that fold onto it. |
| **band centre** | The frequency a band is named by and a bank's band-pass is tuned to, the geometric mean of an octave or a third-octave band's two edges. The standard's exact ones are 1000 times 10^(n/10) Hz for third-octaves (IEC 61260-1). |
| **nominal label** | The rounded number a standard band is called by, one of ISO 266's preferred frequencies: 31.5 names the octave band whose exact centre is 31.62 Hz. |
| **crossover** | A frequency where two neighbouring bands meet, from a list of bands the geometric mean of their centres; and the stage, `crossover`, that divides a signal into bands at such frequencies and writes them side by side as channels, the lowest first. |
| **all-pass** | A filter that changes a signal's phase and leaves its level: its magnitude is 1 at every frequency. A crossover's bands sum to its input through one, and a recursive half-band or third-band is made of *allpass paths*, the same filter. |
| **band sum** | The bands a crossover wrote side by side added back into one signal, from the lowest up and with no gain: the stage `band_sum`. With the bands left alone it is the crossover's input through an all-pass, whose magnitude is flat and whose phase is not the input's. |
| **filter bank** | A band-pass at each band of a list, the outputs side by side as channels, the lowest first: the stage `filter_bank`. Its bands overlap and do not sum to its input, where a crossover's do. *Bank* alone is this, but for the asynchronous converter's *banks*, its filters at every fraction of a sample. |
| **fit** | How a band's centre and Q are read by a filter bank's designer, a value of `band_fit`: by its *edges*, which stand where the list puts them, or by its *centre*, which the peak stands on. An upper edge that would pass 0.49 of the rate is held there, and the band is a *held* one. |
| **band meter** | The level in each band of a filter bank, a mean square under a time weighting: the analyzer `band_meter`, which runs the static bank's own bands and writes none of them. |
| **time weighting** | How a level follows a square: an exponential mean that moves toward each frame's square by `1 - exp(-1 / T)`, T its *time constant* in frames. *F* and *S* are the two a sound level meter names, T an eighth of a second and a second. |
| **lane** | One of a band's levels in a band meter's result: a channel's, or the one its channels sum to. A result has `lanes` of them for each band. |
| **multiband** | A crossover, a stage for each of its bands, and the bands' sum, as one chain: the type `multiband<Crossover, Stages...>`, which `multiband_of(crossover, stages...)` makes. `each_band` is the holder in its middle, which runs each stage on its own band's channels and holds each back to the latest. With its bands left alone it is its crossover's input through an all-pass. |
| **redesign** | A new design set on a stage that runs, by `set_design()` between two calls. A stage written both ways takes `redesign` as a template argument: `steps`, its static form, runs the new design from the next frame, and `ramps`, its moving form, reaches it over the frames its design holds. |
| **latency** | How long after a frame enters a stage the output that answers it leaves, in output frames: *exact*, a ratio, when every frequency is delayed alike, and otherwise *nominal* with a stated deviation. Apart from this sense, a frame clock's *latency* is its `latency_frames`: the frames after its stamp an item is applied, a number the caller states, at least the longest call's frames and from 1 to 2^31 - 1. It is the clock's and no stage's, and a chain's latency does not count it. |
| **input group** | The smallest number of input frames after which a stage's output keeps pace exactly; 1 for a frame-synchronous stage. |
| **frame-synchronous** | Of a stage or a chain whose input group is 1: every call writes all the output its input gives, so at 1:1 n frames in are n frames out. |
| **shortfall** | How far a stage's output trails the input times its ratio, at most `max_shortfall`. |
| **lead** | How far it runs ahead, at most `max_lead`. |
| **tail** | The frames of silent input after which a stage's own output is silence within its residue, for a stage whose output responds to its input. |
| **residue** | The largest magnitude an output sample of a stage whose output responds to its input can take, on any channel and in every frame after its tail, whatever input within full scale came before: linear, full scale being 1, under the build's flush-to-zero setting, at the designs its battery tries. `flush_residue()` states it or, where it is below what a float holds, that there is one. It is 0 where that output is exactly silent, as for a finite impulse response and the fixed-point recursions the battery tries; otherwise it bounds what rounding keeps alive, subnormals that decay or a limit cycle that never does. Where a design that `from_spec()` accepts leaves more, its stage states it as a limit. It is one stage's, at its own output: a chain reports the largest of its stages' and carries none through a later gain. |
| **gate** | A level below which something is not counted, told apart by what. The loudness meter's *gating* is BS.1770's, of blocks; the transform domain's spectral gate is one bin by bin; and the link-stage gate and the ratchet's are the harness's, a check a build must pass. |
| **VCA** | An amplifier whose level is a control of `unit::level`, one value a frame: what a synthesiser calls a voltage-controlled amplifier. catenae has none, `gain` taking its level from its design; Getting started's last page has the reader write one (`tutorial/vca.h`), the guide's amplifier with less said (D70). |

## A chain, and what stands beside one

| Word | Meaning |
|---|---|
| **chain** | Stages composed with `a \| b \| c` into one stage, its joints proven when its type is formed. |
| **joint** | Two things, told apart by what is joined. A chain's *joint* is where one stage's output port meets the next stage's input port, proven when the chain's type is formed: the two ports are one type, or a control port and a plain port of one channel in its format. A fixed-point recursion's *joint* is the value one of its sections hands the next, the last section's being the output before its gain shift. It is held wider than a sample, in `biquad` as Q2.29 in q15 and Q2.60 in q31 and Q4.27, so its word is 4 full scales in q15 and 8 in q31, and in Q4.27 eight times its largest value. |
| **channel strip** | A chain that is one signal path from an input to an output, after a mixing desk's channel strip: the guide's example. A word of the guide's; the library has no type of that name. |
| **generator** | What writes a signal and reads no audio: a configuration and a state with an output port and no input port (D55), which may take controls (D62). `emit` and `overlay` put one in a chain and carry its controls. |
| **edge** | Where an oscillator's shape steps or its slope turns: a saw's step at the end of its cycle, a pulse's two steps, a triangle's two corners. Its kernel corrects the two samples either side, at the edge's fraction of a frame. Apart from this sense, a *band edge* is the frequency where a band ends and its neighbour begins, about where a band-pass of the list's Q is 3 dB down, and exactly there in a filter bank read by its edges. |
| **sync source** | The signal whose cycle restarts another oscillator: a phase of `unit::phase`, such as a `phasor` writes. |
| **synced oscillator** | An oscillator whose sync control is a sync source's phase, and which restarts where that phase rises through 0. |
| **restart** | A synced oscillator's phase set back to its design's, where its sync source rises through 0, at that rise's fraction of a frame: its step and the turn of its slope there are corrected as an edge's. |
| **analyzer** | What reads a signal and writes none: a configuration and a state with an input port, and results read between calls (D11). `tap` puts one in a chain. Apart from this sense, a *real-time analyzer*, *the analyzer* on its page, is a `tap` of one of these, the band meter. |
| **real-time analyzer** | A `band_meter` in a `tap`: a signal's level in each band of a standard list, read while the signal passes. The third-octave one has 31 bands from 20 Hz to 20 kHz. |
| **tap** | The stage that holds an analyzer and passes its input through unchanged. Apart from that stage, a filter's *taps* are its coefficients, and a multitap's are its reads of one line, each at a time of its own and written to channels of its own (D72). |
| **holder** | A stage that holds other stages and runs them: a chain, `steady`, `parallel`, `each_band`, `planar_section`, `oversample`, `named`, `emit` and `overlay` of a generator, a `tap` of an analyzer, a feedback delay of its loop stage. A holder that *carries* a control, a key or a backing publishes those of what it holds; one that does not refuses a stage with one. An `emit`, an `overlay`, a `steady` or a `tap` with no name is *found by what it holds*: the type of its generator, configuration or analyzer finds it, and a `steady` by the name of the stage it holds. Where a member of the chain has that type or name, a lookup by it is refused; where a call's control of it reaches a stage inside another member, all but `latency_before` are, and where a reset's backing of it does, `latency_before` is too, unless a control or a key of it is found. |
| **junction** | Where two call sites meet, one thread each side, their clocks shared or independent. |
| **mailbox** | A value carried from one thread to another, the latest replacing the last (D44). |
| **exchange** | The type through which a design that views a table is handed from a control thread to the audio thread, and the table given back: `exchange<T>`, with `exchange_slots<N>`, the control thread's record of its tables (D74). The atomic operation by which a mailbox's two sides trade slots is a *swap*, never an exchange. |
| **generation** | The number of a design's post through an exchange, 64 bits, the first 1; the design a stage was made with is generation 0. |
| **slot** | One place of several that are used in turn. Of an `exchange_slots`, one of the N tables a control thread makes its designs in. Apart from this sense, a mailbox's *slots* are the three places of its value, a queue's those of its ring, and a frame clock's the two it publishes buffers in. |
| **settled** | Of a state, that it will read no design but the one its stage holds: at once for a stage that steps, and once the fade is out for one that fades. The stage says so, by `settled(state)`. |
| **retired** | Of a generation, that no state will read its design's table by that design again, so the table may be written unless a later design views it too: once a design posted after it was taken and every state named has settled on that one. |
| **queue** | Every item carried, in order, from one thread to another, an item that arrives when it is full dropped and counted (D69). |
| **frame clock** | The queue's companion: the audio side publishes each buffer's first frame and a counter's reading when it began, and any number of producers turn a reading into its frame (D69). |
| **stamp** | The frame an item arrived in, as the frame clock gives it from the counter's reading: a `std::uint32_t`, which wraps with the count of frames. |
| **packet** | A Universal MIDI Packet, one to four 32-bit words, its message type and its group in the first word's top byte. |
| **group** | Of a packet, one of its sixteen groups, bits 24 to 27 of its first word; not a stage's *input group*. |
| **sources** | Of `play`, what one call drains: the frame clock, its state, the consumer's side of each queue and the count of items applied late (`sources_of<Queues...>`, and `sources<Capacities...>` over MIDI queues). One audio thread runs `play` over a set of sources. Not a *sync source*, which is a signal. |
| **handler** | Of `play`, the caller's function called between the pieces of a chain's call, given an item and its frame; not the check handler, `check_failed`, which a failed check calls. |
| **late** | Of an item, applied after its frame: `play` reached it when its frame had passed, applied it where the call stood and counted it. |

## The transform domain

| Word | Meaning |
|---|---|
| **bin** | One complex coefficient of a spectrum: N/2 + 1 of them a channel for a real transform of N. |
| **segment** | The N consecutive frames of input that one transform reads: an STFT's, which becomes one frame of its spectrum, N being the STFT's length, and an overlap-save filter's, two of its hops. |
| **hop** | The frames from one segment's start to the next: an STFT writes a frame of its spectrum each hop. An analyzer's hop (`hop_frames`) is the frames from one result to the next. Apart from this sense, a lookup's *hop* is one search of one holder, by index, name or type: a band's stage is two hops from its chain, one to the holder of bands and one in it. |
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
