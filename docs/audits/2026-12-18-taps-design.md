<!-- Copyright 2026 Timothy Place -->

# Audit of the design of the line and the multitap

2026-12-18. The design that answers issue 130, `docs/design/taps.md`, was drafted today over a
throwaway sketch, from the maintainer's answers of the same day (its H1 to H8). It makes the read
over a backing a public type, `line<S, Ch>`, moves `delay_line` and `feedback_delay` onto it, and
builds a multitap on it. It is audited before the maintainer decides it, by the method of the
earlier design audits. This is that audit, of the document and its sketch `docs/sketches/taps/` at
`130985f`.

Five independent reviewers each read it through one lens:
- the line as C++;
- the multitap's arithmetic and its design as numbers;
- the behaviour, the sketch tried against the design's words, against TapTools' `multitap` and
  against CatTools;
- conformance with the library, the plan, the answers and the sources;
- the evidence and the counts.

Each was told that the sketch and its checks were the author's and proved little by agreeing with
the author. Each was required to verify a claim before reporting it. The lead, who wrote the design,
then re-ran what stands behind every major finding.

The lead's programs are in `docs/sketches/taps/audit/`. A line quoted below as *lead:* is their
output, and its section is named. The reviewers' programs were under the session's scratch directory
and do not survive it.

| Written | The command |
|---|---|
| *lead (`pan`)*, (`bound`), (`fraction`), (`forward`), (`pin`), (`park`), (`sigma`), (`wrap`), (`sizes`), (`outside`), (`overflow`), (`cattools`) | `checks.sh PATCHED OUT CATTOOLS`: `lead.cpp` built against a checkout with `line.patch` applied, on the host; `outside` and `overflow` under the address and undefined-behaviour sanitizers; `cattools` reads CatTools at `70105a4` |
| *lead (`probe`)*, (`counts`) | `counts.sh PLAIN PATCHED PLUGIN.so OUT`: the `delay_line` probe set at MinSizeRel on the M4F before the patch and after it, measured by `scripts/ceilings.py`'s own functions (`probe.py`); and the sketch's `taps_main.cpp` built as `CMakeLists.txt` beside it says, counted by the sketch's `count.py` on the M4F and Hexagon |

Two findings are of the library and not of the design. Finding 3 is of `feedback_delay` in fixed
point, which pull request 146 holds and `main` does not yet. Finding 18 is of `feedback_delay` in
`float` and `double`, which is on `main`. Neither is changed here. Every other finding is of the
design or its sketch. The document is not revised in this change: the choices in the last section
are the maintainer's, and it is revised by them.

## Result

46 findings, 8 of them major. The mechanism held where it was tried hardest.

**The line.** The stage reviewer drove every read of every line of 1 to 17 frames, from every frame
a time can be counted from, in five formats: 8,864,475 reads against a history with no ring, 0
failed, under both sanitizers and under GCC and Clang at C++17, 20 and 23. Near 2^32 frames, 60,075
checks, 0 failed. The type is an aggregate, trivial and trivially copyable; all zeros it views
nothing. Every member compiles under both warning sets.

**No bit moves.** Both stages' batteries pass over the patch, 56 and 76 tests. The 25 counted rows
print the checksums they printed before on six keys, and the reviewers' own workloads (140 and 7
checksums) are equal before the patch and after it.

**A stage outside can be written over it.** The stage reviewer wrote the stage 3.6 says is not
written: a line that freezes and a read point that moves at any rate, either way, naming nothing of
`catenae::detail`, through the library's chain, in five formats. The behaviour reviewer moved
CatTools' `scrub.h` onto the line over its public surface alone.

**The multitap.** The arithmetic reviewer wrote a model in `long double` again from sections 4.1 to
4.5, with the whole input kept and no ring. Over 6,696 scenarios, each run four ways (frame by
frame and tap by tap, in one call and split), every value and every end state agree. Every glide
ends, from 1 to 2^24 frames. Taps given one length do not disturb each other. A tap at rest is
`delay_line`'s read bit for bit wherever both designers accept its time, and a gliding tap's read
point is `feedback_delay`'s after every call. A fixed-point tap composed from the two stages'
arithmetic is each of them, bit for bit.

**The evidence.** All 16 counted workloads reproduced to the instruction on five keys, and the two
stages' 25 rows before the patch and after it on six. Every derived number of 4.8 follows from the
records.

What does not stand is in five places.

**The pan.** `mix` after the taps is not tap.multitap~'s pan. A ramped pan through `mix` dips by
3 dB, and one tap's ramp is re-timed by another tap's change. H5 was answered on cost and on `mix`
ramping already.

**The glide across taps.** One `glide_frames` for every tap means a design that changes one tap's
time with a new glide length re-tunes every glide that is running. A tap sent to 1,000 frames then
reads at its least time for over a second. In fixed point the same change multiplies a running
glide's speed by a power of two, which section 5 does not see, and which the library's own
fixed-point `feedback_delay` does (finding 3).

**The bound.** The sketch holds a tap to its design's longest time and not to the line its state
holds, so a design with a longer longest reads outside the backing. The bound 3.4 names,
`longest<Read>()`, is `Chunk - 1` frames too long for a tap read a chunk at a time.

**The sources.** Of the "three copies" in CatTools the design says the line replaces, one is as
described. One has no backing, one has no Hermite read, and the two stages on a backing that fit
the line least are not named.

**The evidence around the numbers.** The patch takes a probe's stack past its ceiling, a gate the
sketch never ran. Section 4.8 is counted with fp contraction off, which the ratchet does not use;
in the ratchet's build the Hexagon cost H5 was chosen at is different. And the order of the loop,
"a measured choice", was measured for one read.

## Major

### The pan

**1. `mix` after the multitap is not tap.multitap~'s pan: a ramped pan dips 3 dB, and one tap's
ramp is re-timed by another's change.**
- **What the design says.** H5 and 2.1: "each tap's gain and pan are `mix`'s, after it". 8.1:
  "`mix` ramps its coefficients in every format already". 2.2 records that TapTools' taps have "a
  linear gain and an equal-power pan, each ramped linearly frame by frame". 6.3's example is "a
  pattern of taps panned across two channels, `multitap | mix`".
- **What is so.** TapTools ramps the pan's value and takes its cosine and sine every frame, so the
  power is constant through a move. `mix` ramps each coefficient linearly, and has one
  `ramp_frames` and one count of frames left for its whole matrix: a change to any coefficient
  starts every coefficient's ramp again. The library took the opposite care in `feedback_delay`,
  whose mix ramps an angle.
- **Found by** the behaviour reviewer, with TapTools' `multitap` beside the sketch's multitap into
  the library's `mix`: "pan -1.00 to 1.00: TapTools' power 1.0000 to 1.0000; mix's 0.5000 to 1.0000
  (lowest -3.01 dB); the outputs differ by up to 0.2105"; "tap 0's pan ramp of 960 frames, tap 1's
  gain set at frame 480: TapTools' tap 0 arrives at frame 960, mix's at frame 1440".
- *Lead (`pan`):* "pan -1.00 to +1.00 over 960 frames through mix<double, 1, 2>: the power from
  0.5000 to 1.0000, its lowest -3.01 dB; an angle ramped holds 1.0000; the two apart by up to
  0.2105"; "pan +0.00 to +1.00 ...: its lowest -0.69 dB ...; apart by up to 0.0704"; "input 0's gain
  1 to 0 over 960 frames, input 1's gain changed at frame 480: input 0's gain is 0.5000 at frame 480
  and arrives at frame 1439".
- **What a host can do with `mix` as it is.** The behaviour reviewer measured it: a new matrix every
  64 frames, ramped over 64 along the equal-power path, holds the power within -0.012 dB; every 256
  frames, within -0.192 dB.
- **Correction.** The maintainer's (Q1). Whichever way, 2.1 and the multitap's page say that `mix`
  ramps coefficients and not a pan, with these numbers, and that a change to any coefficient starts
  every ramp again.

### The glide across taps

**2. One `glide_frames` for every tap, with "at the speed it has", parks a moving tap at its least
time for over a second.**
- **What the design says.** 4.4: "Each tap glides alone, on its own state ... One `glide_frames`
  serves every tap of a design." 4.7: "a glide asked past either end stops there." Section 9, item
  5. Section 12: "a length for each tap is not weighed."
- **What the sketch does.** The glide's two words are the design's. A new length set for one tap's
  sake re-tunes every glide that is running: a tap's speed, right for the short glide, is carried
  into the long one, and its read point runs far past the line's end. The point is held, so the tap
  reads at its least time, 0 frames or 1, which is the input itself, until the point returns.
- **Found by** the arithmetic reviewer (tap A from 9,000 to 1,000 frames at a glide of 480; 72
  frames in, a design that changes tap B alone, with a glide of 48,000: "A's point goes to -102956.2
  frames, its read is held at the least time for 55538 frames") and the behaviour reviewer.
- *Lead (`park`):* "tap 0 from 9000 to 1000 frames at glide_frames 480 (alone it ends after 1892
  frames); 72 frames in, tap 1's time changes with glide_frames 48000: tap 0's point reaches
  -102956.2 frames, it reads at its least time for 55538 frames, and its glide ends 207963 frames
  after"; with 4800 in place of 48000, "-5737.6 frames ... 3131 frames ... 19585 frames after"; at
  4800 then 48000, "31320 frames ... 189085 frames after".
- **Why it is major.** At 48 kHz, 55,538 frames are 1.16 s in which a tap sent to 1,000 frames plays
  the input a frame late at most. In `feedback_delay` a length changed in the middle of a glide is a
  corner, stated (CAT-FEEDBACK-DELAY-008). In a multitap whose example moves times between calls, it
  is what a glide-length knob does to every tap that is moving.
- **Correction.** The maintainer's (Q2). A design whose `glide_frames` is 0 also jumps every tap
  that is gliding, not only the tap whose time is new; whichever way is chosen says which.

**3. Section 5's "no numeric design of its own" is false at one point: the scale of the fixed-point
speed word is the design's. The library's fixed-point `feedback_delay` has the defect.**
- **What the design says.** Section 5: "A tap's glide is `feedback_delay`'s in fixed point: the
  read point Q32.32, its speed one `int64` (E27)". Section 12: "composed with nothing between".
- **What is so.** The speed is an `int64` of 32 + sigma bits of fraction, sigma = floor(log2 G) - 4
  from the design's `glide_frames`. Where a design is taken up the speed word is not rescaled. A new
  length whose sigma differs multiplies a running glide's speed by 2^(sigma before - sigma after).
  This is in `include/catenae/feedback_delay.h` as pull request 146 holds it, and it contradicts
  CAT-FEEDBACK-DELAY-027, "a new time set while a glide runs is glided to from where P is, at the
  speed it has". That stage's battery changes a running glide's length only to 0.
- **Found by** the arithmetic reviewer, on the library's `feedback_delay<q31>`: 2^20 then 16 gives a
  factor of 65,536, and the q31 point is then up to 7,106 frames from `double`'s.
- *Lead (`sigma`):* "feedback_delay<q31>, 9000 to 3000 frames at glide_frames 4800; after 723
  frames glide_frames 48000: the point's step -3.0526 frames, then -0.3816, a factor of 0.125";
  "48000; after 7231 frames glide_frames 4800: ... -0.3053 frames, then -2.4421, a factor of 8";
  "48000 ... 480: ... then -39.0738, a factor of 128"; "4800 ... 5000: ... a factor of 1".
- **Two more things stand between the two stages.** "Its longest time is bounded as the feedback
  delay's is in fixed point" imports 8,388,607 frames, whose only reason is Q23.8, the format of
  the time control, which the multitap does not have. And the fixed-point glide's words are 12
  bytes, not 8 (finding 21).
- **Correction.** Section 5 names the decision: the speed word is rescaled by the difference of the
  sigmas where a design is taken up, or each tap's glide keeps its own sigma (Q2's first way gives
  that for a tap whose time is not new). It states the multitap's own longest time in fixed point
  with its reason (Q5). The library's stage is Q3.

### The bound

**4. The multitap's hold is to the design's `longest_frames`, not the line its state holds, and
`longest<Read>()` is the wrong bound for a tap read a chunk at a time.**
- **What the design says.** 3.4: "a stage holds a time to its line ... and `longest<Read>()` is the
  bound it holds it to." 3.2 defines it "counted from the frame last pushed". 4.4: "held to the
  least time and the longest". 4.3 does not say what a tap is held to.
- **What the sketch does, first.** It takes its bound from the design. A state bound for one longest
  time and then given a design with a longer one reads outside its backing, at the boundary level.
  `delay_line` and `feedback_delay` hold to the line the state holds, and `delay_line`'s card has a
  row for "a longest not the one bound". Section 4 has none.
- **What is so, second.** A tap read a chunk at a time is read from a frame pushed up to `Chunk - 1`
  frames before the last. Held to `longest<Read>()`, its read is inside the backing, so 3.4's audit
  check cannot see it, and it takes frames written later in the same chunk.
- **Found by** the arithmetic and behaviour reviewers, each under the address sanitizer and each
  with a line of their own ("a tap at 163 frames: 3874 of 4000 frames are not the input 163 frames
  back").
- *Lead (`outside`):* "bound for a longest of 100 frames: a backing of 166 values; then a design
  with a longest of 5000 and a tap at 4000" and "ERROR: AddressSanitizer: SEGV". *Lead (`bound`):*
  "hermite the line holds 166 frames, length - 1 - before = 163; a tap at 163 frames, chunk 64: 3605
  of 3837 frames are not the input that far back; a tap at 100: 0"; truncated 3759, linear 3682.
- **Correction.** 3.3 states the rule for any frame a time is counted from (finding 10). 4.3 and 4.4
  say that the multitap holds every time to `length - before - Chunk` of the line its state holds,
  where a design is taken up and on each gliding frame. Its card and its battery gain `delay_line`'s
  row for a design whose longest is not the one bound.

### The sources

**5. The design's account of CatTools is wrong: one stage, not three, writes a Hermite read over a
catenae backing, and the stages on a backing that fit the line least are not named.**
- **What the design says.** 2.2: at `70105a4`, "`scrub.h`, `diffuseur.h` and `stammer.h` each write
  their own Hermite read over a catenae backing, with their own wrap. They are the three copies the
  public line replaces outside the library". 2.3: "CatTools has three more ... each of those five is
  a stage's own arithmetic over it."
- **What is so**, by reading that commit:
  - `scrub.h`: as described. One line of `Ch` channels; it writes and then reads; a freeze skips the
    write; up to six grains read at positions that count forward and cross the seam.
  - `stammer.h`: no Hermite read. Its header says "a slice's frame is read as it was written, where
    TapTools reads it through its Hermite read at a fraction of 0". It writes a computed value.
  - `diffuseur.h`: not on a backing. Its loops are `std::array<S, capacity>` in its state, sized by
    its type. A line cannot view storage inside the state that holds it, since a copied state would
    view the old one; the stage would have to take a backing first.
  - Not named: `plate_reverb.h`, many lines of power-of-two lengths carved from one backing, with a
    type of its own called `line` (an offset and a mask), whole-frame taps and a linear read in
    another order of operations; and `airport.h`, lanes on a backing read at whole frames.
  - There is no `pitchaccum` stage in CatTools at that commit; TapTools has `grm_pitchaccum.h`,
    which 2.2 does not describe.
- **Found by** the behaviour and conformance reviewers, independently.
- *Lead (`cattools`):* "scrub.h at 70105a4: lines that name backing_value 1 ..."; "diffuseur.h ...:
  lines that name backing_value 0, lines that name Hermite 5, a loop held in its state 1";
  "plate_reverb.h ...: lines that name backing_value 1, lines that name Hermite 0"; "stammer.h: ...
  a slice's frame is read as it was written, where TapTools reads it through its Hermite read at a
  fraction of 0".
- **What the port shows.** The behaviour reviewer wrote `scrub.h` over the line, with `bind`,
  `push`, `after`, `read`, `delay_weights`, `length` and `write` and the stage's own modulo. It
  runs, one modulo in place of four. Its bits move: up to 4.4e-16 in `double` and 2.4e-7 in `float`,
  since the line's weights are not TapTools' order of operations. CatTools pins each `double` object
  against TapTools at 1e-12, so the port stays inside CatTools' gate and loses the bits.
- **Why it is major.** H1 and H2 make the read public for authors outside, and this was the
  evidence that outside stages wait for it. The line still serves what is there (the port, and the
  stage reviewer's own stage, finding 13), but for one stage, not three.
- **Correction.** 2.2 and 2.3 are written again from the files: one Hermite read over a backing
  (`scrub.h`), three whole-frame users of a backing (`stammer.h`, `airport.h`, `plate_reverb.h`),
  and the diffuser's loops in a state, which the line does not serve. For each, whether
  `line<S, Ch>` can hold it and whether its bits move. 2.1's list of CatTools' stages follows.

### The evidence

**6. The patch takes the `delay_line` probe's reset past its stack ceiling on two keys, and the
sketch never measured the probes.**
- **What the design says.** 3.5 and 6.2 speak of the ratchet's rows only: "The two stages' rows
  stay and are gated as they are". Section 11 lists what would stop the work and names no ceiling.
- **What is so.** With the patch, `delay_line`'s reset takes 8 bytes more stack:

  | Key | `stack.reset`, static and measured, before | after | ceiling | |
  |---|---:|---:|---:|---|
  | m4f | 116 | 124 | 120 | above: the gate fails |
  | m4-softfp | 116 | 124 | 120 | above: the gate fails |
  | m33 | 120 | 128 | 128 | at the ceiling |
  | m55 | 120 | 128 | 128 | at the ceiling |

  The other figures that move (8 to 11 of 72 a key) are 4 to 64 bytes of code and stay under their
  ceilings.
- **Found by** the evidence reviewer, on four keys, whose figures before the patch equal the
  recorded ones on each.
- *Lead (`probe`):* "m4f plain stack.reset.static 116 recorded 116 ceiling 120 under"; "m4f patched
  stack.reset.measured 124 recorded 116 ceiling 120 ABOVE"; "m4f patched stack.reset.static 124
  recorded 116 ceiling 120 ABOVE". The other four stack figures are the recorded ones in both
  trees.
- **Correction.** The sketch measures the three probe sets of the two stages, and 3.5 says what it
  found. Section 11 gains the ceilings beside the rows: the first pull request brings the reset's
  frame back, or re-records `delay_line`'s `stack.reset` with its reason. Hexagon's ceilings and the
  link gate over the patch were not measured by anyone.

**7. Section 4.8 is counted with fp contraction off, which the ratchet does not use; in the
ratchet's build the Hexagon cost behind H5 is different.**
- **What the design says.** 4.8: "on Hexagon the mix is 60.8 packets and the sum inside 37.0 ...
  That is the cost H5 was chosen at"; 8.1 repeats it. 4.3: "Tap by tap the eight cost 231.2".
- **What is so.** The sketch's `CMakeLists.txt` gives every workload `-ffp-contract=off`, and
  neither the design nor the README says so. The ratchet builds a header stage's workload at the
  compiler's default, and `bench/README.md` records that `delay_line`'s and `feedback_delay`'s rows
  fuse a multiply-add on the M4F, the M33, the M55 and Hexagon.

  | A frame | m4f, as the sketch | m4f, default | hexagon, as the sketch | hexagon, default |
  |---|---:|---:|---:|---:|
  | 8 taps at rest, frame by frame | 318.8 | 294.8 | 131.8 | 111.8 |
  | 8 taps at rest, tap by tap | 231.2 | 207.2 | 123.1 | 111.1 |
  | 8 `delay_line` | 257.4 | 233.4 | 121.3 | 108.4 |
  | 8 gliding, frame by frame | 1154.8 | 1098.8 | 458.0 | 395.0 |
  | 8 gliding, tap by tap | 1143.4 | 1087.4 | 478.6 | 422.6 |
  | the mix after, tap by tap | 50.0 | 36.0 | 60.8 | 55.8 |
  | summing inside, frame by frame | 54.0 | 38.0 | 37.0 | 13.0 |
  | summing inside, tap by tap | 83.1 | 67.1 | 52.3 | 20.4 |

  On Hexagon as the ratchet would build it the mix costs 55.8 packets against 13.0 to 20.4 for the
  sum inside, tap by tap gains nothing at rest and costs 7 % more gliding, and eight `delay_line`
  cost 2.4 % less than the multitap tap by tap. On the M4F the mix stays the cheaper.
- **Found by** the evidence reviewer; the last row is that reviewer's own workload.
- *Lead (`counts`)*, a call of 64 frames, at the default: m4f "lines8_default 14940.5 a call",
  "taps8_rest_default 18869.4", "taps8_rest_bytap_default 13259.6", "taps8_mix_bytap_default
  15565.6", "taps8_summed_default 21299.6", "taps8_glide_default 70323.1",
  "taps8_glide_bytap_default 69596.3"; hexagon "lines8_default 6940.0", "taps8_rest_default
  7155.8", "taps8_rest_bytap_default 7112.0", "taps8_mix_bytap_default 10683.0",
  "taps8_summed_default 7990.8", "taps8_glide_default 25281.5", "taps8_glide_bytap_default
  27048.5". Over 64 they are the table's seven rows the lead counted. Each pair of orders prints
  one checksum.
- **Correction.** 4.8 is counted in the build the ratchet will use, on five keys, and says which.
  4.3, 4.8 and 8.1 are reworded for Hexagon. H5 has reasons besides cost, but it was answered on a
  stated cost that is not the shipping build's (Q1).

**8. "The order is a measured choice" was measured for Hermite, one channel, at rest. For a
truncated read on every key, and a linear one on four of five, tap by tap costs more.**
- **What the design says.** 4.3: "The order is a measured choice". Section 9, item 7, fixes tap by
  tap for every read. Section 12 admits "stereo taps and the other reads tap by tap are not
  counted".
- **What is so**, in the sketch's build, every pair printing one checksum:

  | Tap by tap over frame by frame | m4-softfp | m4f | m33 | m55 | hexagon |
  |---|---:|---:|---:|---:|---:|
  | 8 at rest, truncated | +22.2 % | +14.4 % | +19.1 % | +22.2 % | +125.1 % |
  | 8 at rest, linear | +3.4 % | +8.7 % | +9.3 % | +11.5 % | -12.6 % |
  | 8 at rest, stereo in | -1.7 % | -28.1 % | -28.1 % | -29.0 % | -1.5 % |
  | 8 taps, 1 gliding | -1.9 % | -20.1 % | -18.6 % | -18.5 % | -9.4 % |
  | 1 tap gliding | +0.7 % | +3.5 % | +3.5 % | +3.4 % | +9.9 % |
  | 8 gliding | +0.3 % | -1.0 % | -2.1 % | -1.6 % | +4.5 % |

  The memory paragraph's "11 % more instructions than the tap-by-tap multitap" holds on the M4F,
  the M33 and the M55. On Hexagon and on the M4 without an FPU eight `delay_line` cost less than
  the multitap tap by tap (-1.46 % and -0.03 %).
- **Found by** the evidence reviewer, with 14 workloads of that reviewer's own on five keys.
- *Lead (`counts`):* m4f "taps8_rest_trunc 6591.0 a call" against "taps8_rest_trunc_bytap 7543.1"
  (+14.4 %), "taps8_rest_linear 11236.3" against "taps8_rest_linear_bytap 12209.5" (+8.7 %);
  hexagon "taps8_rest_trunc 908.0" against "taps8_rest_trunc_bytap 2044.0" (+125.1 %),
  "taps8_rest_linear 4907.1" against "taps8_rest_linear_bytap 4289.0" (-12.6 %); one checksum a
  pair.
- **Correction.** The maintainer's (Q7). The two orders write the same bits, so the order is no
  part of the contract; 4.3 and section 9 say what it is chosen on, read by read. The 11 % is said
  of its keys. Section 12's list gains one tap, one of eight gliding and the worst calls.

## Minor

### The line

**9. Section 3.3's recipe for a position that counts forward fails at a fraction of 0, for a
truncated read, and for Hermite is outside the document's own bound.**
- **What the design says.** 3.3: "the read at frame p and a fraction g past it is the read at
  `from = after(p)`, 0 whole frames and the fraction 1 - g."
- **What is so.** For g above 0 it holds in every format, linear and Hermite. At g = 0 the fraction
  is 1, outside the [0, 1) `delay_weights` documents; in `float` and `double` the weights happen to
  be (0, 1, 0, 0), and in fixed point a Q0.32 fraction cannot be 1, so the read returns frame
  p + 1. A truncated read returns frame `after(p)`. A Hermite read there has 0 whole frames, under
  its `after` of 1, so by 3.3's own rule it is not "in the line", though its four frames are held.
- **Found by** the stage, behaviour and conformance reviewers.
- *Lead (`forward`):* "double frame 7 holds 8000 and frame 8 9000. By the recipe ...: g = 1/2 reads
  8500.0, g = 0 reads 8000.0"; "q31 ...: g = 1/2 reads 8500.0, g = 0 reads 9000.0".
- **Correction.** "For g in (0, 1): `from = after(p)`, 0 frames, the fraction 1 - g. For g = 0 and
  for a truncated read: `from = p`, 0 frames, the fraction 0." The rule of what a read may take is
  finding 10's.

**10. 3.3 names two frames a time is counted from; both stages and the multitap count from a
third.**
- **What is so.** `feedback_delay` reads frame f of its chunk from `write` stepped f frames on, a
  frame not yet written. The multitap, tap by tap, reads from frames up to `Chunk - 1` older than
  the frame last pushed. 3.3's two bounds are exactly necessary and sufficient for the two frames
  it names, and no more.
- **The rule**, which the stage reviewer checked for every `from` of every line of 1 to 17 frames:
  with h the frames `from` stands after the newest frame held (0 the frame pushed, 1 `write`,
  negative for an older one), a read is of held frames if and only if `frames >= after + h` and
  `frames + before <= length - 1 + h`; and the arithmetic stays in the backing if and only if
  `frames + before <= length`.
- **Correction.** 3.3 states it. 4.3's "`Chunk - 1` frames longer" and `feedback_delay`'s least
  time of `Chunk + after` are both instances. 3.4's audit check is the second half, the memory's
  bound, and 3.3's is the first; the document says they are two things. `test_line.cpp` counts from
  every frame, not from two.

**11. `frames_for` wraps silently to 0 or 1, where `values_for` is guarded.**
- **What is so.** A `backing_size()` of 0 then passes the chain's check with an empty span, and the
  first `push` writes outside it. `delay_line`'s designer refuses such a longest time and its
  `backing_size()` computes in `std::size_t`; an author outside who composes the two functions, as
  the sketch's multitap does, has no such guard.
- *Lead (`wrap`):* "frames_for<truncated>(2^32 - 1) = 0, frames_for<linear>(2^32 - 2) = 0,
  frames_for<hermite>(2^32 - 3) = 0, frames_for<hermite>(2^32 - 2) = 1; values_for of the first 0".
- **Correction.** One of: it returns `std::size_t`, so that `values_for` saturates as
  `delay_line::backing_size()` does today; or its precondition, `longest <= 2^32 - 2 - before`, is
  stated, is a public constant a designer refuses by, and is an audit check where a stage binds.
  The design says which; the lead would take the second, since `bind` takes 32 bits.

**12. The audit checks 3.4 lists cover reads only.**
- **What is so.** Four other members write or index outside the backing unchecked: `push` into a
  line not bound or with `write` at `length`, `bind` with more frames than the backing or with
  none, and `after` and `frame` of an index not in the line. The stage reviewer added checks for
  each, built both stages, the sketch's multitap and an outside stage at the audit level, and none
  failed them. Two misuses are inside the memory and no check can see them: a read across the write
  point of a line that is frozen, and a read of `frames + before == length` counted from the frame
  pushed, which returns the frame just written. The line does not know which frame `from` is.
- **Correction.** 3.4 lists the four members with the reads, and says that a read whose frames
  cross the write point is the stage's to prevent at either level.

**13. The surface 3.2 shows, the patch's, and what a stage needs differ in six places.**
1. The document says `feedback_delay` "writes through `frame` and steps with `after`". The patch
   writes through `values` and never calls `frame`. Written as the document says, the bits are the
   same and the machine code is not (the stage reviewer: 7 checksums equal), so 3.5's
   `feedback_delay` rows count a form the document does not describe.
2. `oldest_in` and `oldest` are public members in the patch and absent from 3.2.
3. The private numbers are aliased in the patch (`delay_read_points` is defined as
   `detail::k_delay_taps`), where section 9, item 9, says "replaced, not aliased".
4. `longest<Read>()` is in 3.2 and not in the patch. As defined it wraps for a line not bound or
   shorter than the read, and by finding 4 it is not the bound a chunked stage needs.
5. No member gives the frame last pushed, or steps back. A stage that freezes loses `push`'s return
   across calls, and writes `write == 0 ? length - 1 : write - 1` by hand, which is the wrap H2
   puts inside the line. The behaviour reviewer found the same in every CatTools stage on a
   backing: each hand-writes a wrap of a signed or forward index (note 42).
6. A stage that writes through `frame` stores `write` itself, so `write < length` is its author's
   to keep, with no member that commits it.
- **Found by** the stage reviewer, whose outside stage met items 4 to 6, with the conformance and
  evidence reviewers.
- **Correction.** Each is settled before the first pull request, and the form that lands is the
  form counted.

**14. Every read in a stage's template needs `.template`, though `Read` can be deduced.** The patch
adds 10 to `delay_line.h` and 1 to `feedback_delay.h`, which have none today. `l.read(r, from, c)`
and `l.sum(r, from, c)` compile with `Read` deduced from `r` under GCC and Clang. `frames_for`
cannot deduce it, and depends on neither `S` nor `Ch`. The maintainer's choice of 2026-12-04 took
this keyword away from callers elsewhere. **Correction.** 3.2 and the stages write the reads with
no `<Read>`, and `frames_for` is a free function template beside the three numbers.

**15. "A stage over the line gets it without knowing" is true inside one read only.**
- **What the design says.** 3.5: "The line's read takes that copy now (`oldest_in`), and a stage
  over the line gets it without knowing."
- **What is so.** `sum` loads `length` once a call. A loop over taps written as the patch, the
  sketch and any author would write it loads it again for every read wherever the output's store
  may alias it, which is q31 and Q4.27. The stage reviewer read the load in the M4F's code, and on
  the host counted -15 % to +5 % between reading through the state and through a local copy of the
  line.
- **Correction.** The sentence goes. The line's card and its page say that a kernel copies the
  line to a local and stores `write` back; it is 12 or 16 bytes. The fixed-point multitap is where
  it will show.

**16. `delay_weights`' stated domain leaves out a fraction the library passes, and a read's public
weights can overflow the exact sum.** A Q0.32 fraction of 0xFFFFFFC0 or more is 1.0f as a `float`,
so `feedback_delay`'s `float` glide and the sketch call the weights at exactly 1; they are exact
there, (0, 1, 0, 0). `delay_line_read` is an aggregate, and with weights not from `delay_weights`
the sum overflows its `int64` (the stage reviewer, under the sanitizer). **Correction.** The domain
is [0, 1] in `float` and `double`; the card states the bound on a read's weights, their magnitudes
summing to at most 4 in Q1.30 for a 32-bit value.

**17. Whether the line is inside C9's freeze is written twice, and what the freeze then takes in is
not stated.**
- **What the design says.** H8: "the line is public surface the freeze takes in". Section 9, headed
  "What the draft decides that no answer covers", item 2: "The line is public surface inside C9's
  freeze".
- **What is so.** The answer the maintainer chose read "since the line is public surface the freeze
  would otherwise have to leave out", so H8 covers it and item 2 is not the draft's to list. What
  being inside freezes is more than any stage's surface has been: an aggregate whose members
  `values`, `length` and `write` a stage reads and assigns, its layout (16 bytes on the host, 12 on
  the Cortex-M keys), the exact sum's format, and four names. No other state's fields are documented
  surface.
- **Found by** the conformance reviewer.
- **Correction.** Item 2 goes from section 9. What the frozen surface is, is Q8.

**18. The read point's `int64` overflows when a fast glide's speed is carried into a very long one:
undefined behaviour, in the sketch and in the library.**
- **What the design says.** 4.4: "The read point is held to the least time and the longest while it
  moves".
- **What is so.** The read is held; the Q32.32 word is not. A glide of a frame or two followed by
  one of 2^20 frames or more carries a speed that walks the word off its end. The read stays held,
  so no memory is touched, but it is a signed overflow on the audio path for designs `from_spec()`
  accepts. It is in `include/catenae/feedback_delay.h` on `main`, in `float` and `double`, and the
  sketch copied it.
- **Found by** the arithmetic reviewer, in the sketch and in the library's `feedback_delay<float>`.
- *Lead (`overflow`):* "include/catenae/feedback_delay.h:995:80: runtime error: signed integer
  overflow: 9223337394948800512 + 74147510091776 cannot be represented in type 'std::int64_t'";
  "feedback_delay<float>: a jump of 48000 frames at glide_frames 1, then glide_frames 2^20 a frame
  later: the point went from 2.14716e+09 frames to -2.07818e+09 by frame 73729"; `double` the same
  frame.
- **Correction.** The step into the point saturates, the word held to [-2^31, 2^31) frames, in the
  glide's shared header, and the battery runs the case under the sanitizer. The library's stage is
  Q4.

### The multitap

**19. A `glide_frames` changed in the middle of a glide pins the tap at its least time; "stops
there" misdescribes it.**
- **What the design says.** 4.7: "a glide asked past either end stops there."
- **What is so.** The glide does not stop. The point runs far past the end, the tap reads at its
  least time until the point returns, and then leaves with a kink of pitch. This is one tap's own
  doing, finding 2's without the second tap, and is `feedback_delay`'s corner.
- *Lead (`pin`):* "9000 to 3000 frames, glide_frames 1000, changed to 48000 after 142 frames: the
  read point reaches -32607.6 frames, the tap reads at its least time for 36678 frames, and the
  glide ends 200104 frames after the change"; 480 to 4800, "1492 frames"; 4800 to 480000, "436950
  frames ... 1919195 frames after".
- **Correction.** The card states it with these numbers, whichever way Q2 goes.

**20. 4.2's refusals are not "the status `delay_line`'s designer gives", and the list is not the
right set.**
- **What the design says.** 4.2: "refuses a time under the read's least ... or over
  `longest_frames`, a fraction outside [0, 1), a fraction at the longest time, and a
  `longest_frames` the line's count of frames cannot hold, each with the status `delay_line`'s
  designer gives it". 4.1: "a tap at rest is `delay_line`'s read at that time, bit for bit".
- **What is so.**
  - A fraction at the longest time: `delay_line` accepts it, `feedback_delay` refuses it with
    `out_of_range`. The sketch drops it silently.
  - A truncated read's fraction: `delay_line` refuses it with `invalid_argument`, `feedback_delay`
    accepts and drops it. The list is silent.
  - The multitap glides on a signed Q32.32 point, so it needs `feedback_delay`'s bounds, which the
    list leaves out: `glide_frames` at most 2^24, and a longest time the point holds, 2^31 - 1 less
    the read's `before`. `delay_line`'s bound is the line's count of frames.
  - The sketch's `make` refuses nothing.
  - So "a tap at rest is `delay_line`'s read" holds where both designers accept the time.
- **Found by** the arithmetic, behaviour and conformance reviewers.
- *Lead (`fraction`):* "the sketch's tap at 1000 + 0.37 frames, the longest: 30000 of 30000 values
  are the tap's at 1000 + 0; delay_line's designer accepts that time, feedback_delay's refuses it".
- **Correction.** The refusals are listed as the multitap's own, each with its status. The two
  where the stages differ, and the longest time in fixed point, are Q5.

**21. "62 taps" is true only of the sketch's struct, and not in fixed point.**
- **What the design says.** 4.2: "`float`, the times alone ... 62 (512 bytes)"; "the library's holds
  what its card reports besides, a word or two"; "8 bytes in `float` and in fixed point".
- **What is so.** The `float` design is 512 bytes at 62 taps, with no byte to spare, so the
  sentence that allows a word or two contradicts the table beside it. In fixed point the glide's
  words are 12 bytes, so the same layout holds 61. By the arithmetic reviewer's table, with one
  more word: `float` 61, `double` 30, fixed point 61.
- *Lead (`sizes`):* "the most taps a design of 512 bytes holds: float 62 as the sketch's, 61 with
  one more word, 61 with two".
- **Correction.** What the design holds is fixed first, then the count is stated for each format,
  with a fixed-point row, and the message of H3 follows. H3's point, that 100 taps do not fit,
  stands. If Q2 gives each tap its glide's words, a tap's state is 56 bytes in `float` and 96 in
  `double`, not 48 and 80.

**22. H5's cost in memory is not stated.**
- **What the design says.** 4.3: "It has no workspace." 4.2: "`mix_design<float, 62, 2>` is 500
  bytes and by value, so the mix that follows the largest `float` multitap fits too".
- **What is so.** The 500 bytes held. But a chain's joint between two stages at a chunk of 64 is
  workspace: 516 bytes at 1 channel, 2,308 at 8 and 16,132 at 62; and `mix<float, 62, 2>`'s state
  is 1,492 bytes, its ramp holding three matrices. A sum inside would have neither. With a stereo
  input the joint is `Taps x 2` channels, and `mix_design<float, 64, 2>` is held by view, so "fits"
  is true of one channel in.
- **Found by** the conformance reviewer, on the unpatched library.
- **Correction.** 4.8 states the joint's workspace and `mix`'s state beside the line's bytes, for
  8, 16 and the most taps, at one channel in and at two. The card and the page carry it.

**23. The comparison with `feedback_delay` is blind under that stage's least time, and `measure 3`
never sees a glide end.**
- **What the design says.** 4.4: a gliding tap "is `feedback_delay`'s output at no feedback and a
  mix of all repeats, every value equal". 6.1: "each gliding tap against `feedback_delay`'s read
  point, bit for bit". Section 11 stops the work if it is not.
- **What is so.** The read point's state is `feedback_delay`'s after every call in every case the
  reviewers ran. The outputs are equal only where the point is at or above that stage's own least
  time, `Chunk` or `Chunk + 1` frames; under it the two hold at different times by construction
  (the behaviour reviewer: 138,088 of 600,000 values differ there). The comparison also cannot see
  the multitap's own least time, a value not finite, the sign of a zero, or anything in fixed
  point. `measure 3` ends with its tap still gliding, tries no truncated read and no time under
  1,000 frames, and compares with `==`. The evidence reviewer carried it to rest, widened it, and
  it held by bits.
- **Correction.** 4.4, 6.1 and 11 say: the read point's state is `feedback_delay`'s everywhere;
  the output is that stage's where the point is at or above its least time; under it and at the
  ends the battery uses a model of the weights, as the behaviour reviewer's did and held.
  `measure 3` runs to rest and compares bits.

**24. 4.7's statement of the fold is wrong on both sides, and is not what the feedback delay's card
says.** The card says "A read moving at speed s folds what the line holds above 0.5/s", s the speed
at which the read crosses the line, |1 - v| for a time moving at v frames a frame. A time that
shrinks at any speed folds some of the band; a time that grows faster than a frame a frame reads
backward, and folds only past 2 (the behaviour reviewer: a tone of 0.38 lands at 0.43 with the time
shrinking at 0.5, and at 0.19, not folded, with it growing at 1.5). **Correction.** The card's
sentence, with s defined.

**25. What a tap.multitap~ patch hears under the glide in place of TapTools' linear ramp is not
stated.** H4 is the maintainer's, and this is what the document owes it. TapTools holds one
transposition for the whole ramp and arrives exactly; the glide's fastest speed is 2.4421 times
the linear ramp's, and it eases in. By the behaviour reviewer's run (20 ms to 25 ms, a tone of
480 Hz): TapTools at a smoothing of 20 ms bends by -498 cents; the multitap at a `glide_frames` of
960 by -1370 cents; at 2,344 by -494. Matching TapTools' deepest bend takes a glide 2.44 times its
smoothing time. TapTools has one smoothing time for time, gain and pan; the design has two lengths
in two stages. **Correction.** A paragraph in 4.4 or 4.7 with these numbers.

**26. 4.7's limits leave out a moving read's error, reading backward, and how long a tap stays
gliding.**
- `delay_line` never moves a read, so a moving read's error is `feedback_delay`'s limit, not
  `delay_line`'s: for a tap gliding from 2,000 to 4,000 frames, signal to error at a tone of 0.01
  is 28.8 dB truncated, 68.9 linear and 110.9 Hermite, the numbers of `feedback_delay.md` 4.4. A
  truncated tap is tap.multitap~'s older mode.
- A glide lengthening by more than `glide_frames` / 2.44 reads backward for part of it.
- A glide is within 1 % of its goal at `glide_frames + 1` but stays gliding, and costs as such, 2.2
  to 4.3 times `glide_frames` (the behaviour reviewer); the counted glide ends at 3.08 (the
  evidence reviewer).
- **Correction.** 4.7 gains the three, and 4.8's cost of a gliding tap its duration.

### The evidence

**27. The soft-float M4's column averages over a line still filling.** The taps sit 560 to 4,480
frames back and the 12,800 counted frames start from an empty line, so a tap reads zeros for 4 to
35 % of them, which software `float` does faster. With 10,048 frames run first, eight taps at rest
tap by tap cost 2,761.7 a frame, not 2,543.1, and with the mix 4,106.0, not 3,754.4. The other
keys do not move, and the ratios hold. **Correction.** The workloads run the line full first, or
the column says it includes the fill.

**28. The two stages have 29 gated rows, not 25, and the shared glide is not in the sketch.**
- 3.5 says "each of the ratchet's 25 rows of the two stages". On each QEMU key there are four
  more, the designers' `callmax_design_*` rows. The evidence reviewer counted them before the
  patch and after: unchanged, with the same checksums, on five keys.
- Section 11's "The sketch holds both" is true of a tap's bits and not of the sharing. The patch
  does not move the glide: the sketch copies the step and calls `detail`. The second pull request's
  first sentence, the glide in a header and a unit of its own with `feedback_delay` over it, is
  the change that could move that stage's rows and its state's layout, and it is not prototyped.
- **Correction.** 3.5 says 29, with the four that do not move. Section 12 lists the shared glide
  as not done, and section 11 gives the second pull request the stop the first has.

**29. Only Hexagon's counts before the patch are said to be CI's baselines; on the other keys they
are not, and the gate compares with baselines.** By the evidence reviewer's comparison, 17 to 21
of 25 rows a key equal `bench/baselines.json`, the rest inside the tolerance. Against the
baselines, after the patch, the host's `delay_line_hermite_fade_f32` stands at -2.65 % and
Hexagon's `feedback_delay_svf_f32` at -2.63 %, each a third of a point from a gate that fails a
fall too. Section 11 speaks of rises and of the one fall. **Correction.** Each row's place against
its baseline is quoted, on every key, beside its move.

**30. The first form's 39.80 % cannot be reproduced, and the cause 3.5 gives did not reproduce.**
The record holds the count; the first form is not committed. The evidence reviewer undid the copy
of the length in a copy of the patched tree and counted `delay_line`'s rows on Hexagon: all 12
equal the final patch's to the packet. The first form was something else. **Correction.** The
first form is committed as a diff beside its record, or the explanation goes and the record stays
as a number.

**31. The worst-call table is of the order the design did not choose, and is not the worst a
caller meets.** `table.py` prints the frame-by-frame worsts. Tap by tap they are 231.7 and 1,146.4
a frame on the M4F. With new times for all eight taps before every call the worst call is 1,186.9
a frame on the M4F and 499.1 on Hexagon, 3.5 to 4 % above (the evidence reviewer).
**Correction.** The table prints the chosen order, and a workload takes up a design every call.

### The words and the plan

**32. Section 9 is not complete.** In the body and in neither the H rows nor the eleven items:
- the public names `delay_read_points`, `delay_read_before`, `delay_read_after` and
  `delay_weights`, the line's members' names and `sum_type`;
- that the exact sum and its rounding are public, which fixes Q1.30 weights and an `int64` sum as
  surface;
- `multitap_spec<S, Taps>`, whose members are listed nowhere, and how its `with_<member>()`
  setters are written for `Taps` times;
- whether `catenae/stage.h` brings `line.h`; it brings no line header today;
- the `check::` code of the line's audit checks. A new code is a change to a contract header,
  which 2.3 says the work does not make;
- `has_exact_latency` and the deviation published beside H7's latency of 0;
- findings 11, 13, 17 and 20.

**Correction.** Each is added with what the draft chose, so the maintainer sees it as a choice.

**33. Section 7 describes a glossary that is not the one on disk.** *Tap* has a row already, the
stage that holds an analyzer, with a filter's taps beside it, so this is a third sense. There is
no *line* row to gain anything. *Chunk* has two senses, and the multitap's is a third. After the
work one number has three public words: "reach" on `delay_line`'s card, `feedback_delay_design::
span`, and `delay_read_before`. The document, its sketch and the stage are "taps" beside
`catenae/tap.h`, `requirements/tap.sdoc` and CAT-TAP-nnn; nothing the conformance reviewer could
compile collides, and it is a hazard of reading. **Correction.** Section 7 is written from the
file: *tap*'s row at three senses, a *line* row, *chunk* amended, rows for the line's words or a
reason for none, and what becomes of `span`, `least_frames` and "reach".

**34. Sections 6, 7 and 10 leave out files the last two milestones had to touch, and the fourth
pull request skips the step the two before it took.**
- Not named: `docs/contracts/outside.md` and `requirements/outside.sdoc`, which say the outside
  project has one stage; `docs/assumptions.md`, where 3.4's promise is an assumption of use with
  no number; `bench/README.md`, `bench/CMakeLists.txt` and `scripts/ceilings.py`;
  `tests/CMakeLists.txt`; `capi/exports.txt`; `notebooks/catenae_py.py`; `wscript`;
  `examples/CMakeLists.txt`; `guide/src/SUMMARY.md`; `NOTICE.md`; the umbrella for `multitap.h`.
- Whether the reads' requirements (CAT-DELAY-LINE-003 to 005 and 025, with their limits) move to
  `requirements/line.sdoc` or are cited from both.
- The C ABI has rows named `line_truncated`, `line_linear` and `line_hermite` already, the delay
  line alone; a section for the line needs other names.
- 6.3 puts the line example's battery in the main image, which has passed the M55's 2 MB of code
  once.
- Fixed point: `delay_line`'s and `feedback_delay`'s each followed a model and the maintainer's
  choices on it. Section 5 has neither (Q9).
- **Correction.** The files are added. The four pull requests are workable in their order; the
  second is the heavy one, and its first sentence is the part not prototyped (finding 28).

## Notes

35. `Chunk - 1` is exactly right. With the line a frame shorter only a truncated read fails on
finite input (277 scenarios in each format); with a NaN and an infinity in the input all three
reads fail. It is never a frame too few. The tail of 4.5, "exact", is a bound one or two frames
long: at a longest of 300 the last live frame on finite input is 300, 300 and 301 for the three
reads against tails of 301, 302 and 303 (the arithmetic reviewer).

36. "The same bits" between the two orders does not reach a NaN's sign or payload: at `-O2`,
10,017 values are NaN in both orders with different bits, all Hermite, and none at `-O1`. 4.3 and
6.1 treat two NaNs as equal.

37. A tap "gliding" over no distance reads one frame at the point's weights, not the design's. A
design taken up by a call of no frames and then set back changes one frame's last bits in `double`
and none in `float`, as it would in `feedback_delay`: the Q32.32 goal truncates a `double`'s
fraction. One sentence where 4.3 says a call takes up the design.

38. What a clamp inside the read costs, which 3.4 and section 11 left to the audit. On the host,
holding the time is 2 instructions a read: +3.8 % on `delay_line`'s shape at rest, past the gate's
3 %; +12.7 % on eight truncated taps; +6.1 % on eight Hermite taps. On the M4F, by reading the
code, a truncated tap's loop goes from 11 instructions to 14. A clamp of the time alone does not
make the read safe: `from`, the channel and a line not bound remain (finding 12). The stage
reviewer's judgement: what the author must hold is the same kind of promise as any index, given a
bound to hold it to and finding 12's checks; a clamp in the shared read would move the library's
own rows past the gate; if more is wanted for authors outside, it is a second, held entry and not
a clamp in `read` (Q6).

39. "16 bytes in every format" is the host's. The line is 12 bytes on the four Cortex-M keys.

40. `line<S, Ch> line;` inside catenae's namespace is an error under GCC ("changes meaning of
'line'") and compiles under Clang. Qualified or through an alias it compiles on both. The patch
does it both ways, and `delay_line::reset`'s parameter is also named `line`. 8.2 says "does not
compile under GCC unless qualified or aliased", and the two stages use one form. And 2.3's "a
source that includes either compiles as it did" is not so of a source with `using namespace
catenae;` and a `line` of its own, which becomes ambiguous; none in the tree or in CatTools is
written so.

41. H5's "no saturation of its own" means no sum of taps: a Hermite tap's read does saturate in
fixed point. Of the requirements section 5 cites, CAT-DELAY-LINE-026 is the fade's, which the
multitap does not use.

42. The line offers no wrap of a signed or forward index, which every CatTools stage on a backing
writes by hand (`((i % n) + n) % n`, or a mask). 3.2 offers `after(index)` alone. A member that
gives the frame k before or after an index would cover it, with finding 13's item 5; the
maintainer may not want it.

43. TapTools' `multitap`, statement by statement: each of 2.2's is so. What 2.1 does not say: its
read is switched at run time (`set_interp`), where the design has it in the type; its count of
taps in use is set at run time (`set_taps`), which bears on section 9, item 6; it reads before it
writes, so its floors are 1 frame and 2.5, and the multitap reaches lower. A truncated tap at rest
is TapTools' bit for bit, and a Hermite one within 9.4e-13.

44. 4.6's list of what refuses the multitap is short by one: `feedback_delay`'s loop stage refuses
a backing too. 6.1's compile-fail cases, "each holder that refuses a backing", would repeat for the
multitap the cases a fixture already has, which `delay_line` did not do.

45. H3's message "that says how many taps its format holds" needs an assert of its own ahead of
the library's general one on a configuration's 512 bytes, and its compile-fail case expects that
one. And section 11's patent bullet rests on the search `caller_storage.md` made for a crossfaded
read; no search for a multitap whose taps glide is described. The design says none was made, or
makes one.

46. The evidence's smaller things. "27.7 ... against 32.2 for a `delay_line`" sets a marginal tap
against an average line; like for like it is 28.9 against 32.2. The README's "at `5983f48`" holds
no sketch: its commands work at `130985f`. It does not say how the records before the patch are
made. Numbers with no program: 8 bytes a tap's time in fixed point, 9,666 and 9,603, 32.2, and
the tail. Of the 76 tests, 11 are the DC blocker's and touch no line. `line_table.py`'s "largest
fall" on the M33 names a row that did not move. `count.py` starts four QEMUs at once whatever
`-j` is.

## What held

- **The line's arithmetic**, as above: 8,864,475 reads, 0 failed, and 60,075 checks near 2^32.
  `sum` bit for bit against the same weights over a history with no ring; `read` and `rounded`
  against half up by 30 bits and saturation written again; the value against the read's definition
  in `long double`. `delay_weights` links no maths library on the host, the M4F or the M4 without
  an FPU.
- **3.3's numbers.** `points`, `before + 1` and `after` are the private numbers, and
  `frames_for<Read>(L)` is the size both stages bind today; 98 lines of `backing_size()` and tails
  are the same before the patch and after it.
- **The two stages.** 56 and 76 tests; 38 compile-fail cases; the 25 rows and the four designer
  rows on six keys; both states' sizes unchanged on Arm and on the host. The examples and the C
  ABI's sources that use `line` as a local name still compile.
- **An outside stage** (the stage reviewer's): against a model with no ring over six phases, five
  formats and three reads; bit for bit `delay_line` where it keeps pace with the write; the generic
  harness's checks on five designs, frozen ones among them; both warning sets at C++17, 20 and 23.
- **The multitap against a model**: 3,780 and 2,916 scenarios, four ways each, 0 failures, under
  both sanitizers; chunks from 1 to 4,096; `float`'s worst against the model 2.2e-7. The test has
  power: the shortened line fails it (note 35).
- **A tap at rest.** `delay_line`'s read, bit for bit: 42 cases (the behaviour reviewer) and 432
  (the evidence reviewer), over the reads, both formats, 1 to 5 channels, 4 to 62 taps, six chunks,
  fractions to the last below 1. The one exception is finding 20's.
- **A gliding tap.** Its read point's state is `feedback_delay`'s after every call (36 cases, 0
  off); where that stage cannot be compared, the tap is its weights' read against a model. New
  times alone never carry the point outside the span of its times (900 runs), so 4.4's sentence
  that only a changed `glide_frames` asks for the hold is right. No step where a glide ends.
- **Every glide ends**, from 1 to 2^24 frames, in both formats; and `float` past 2^24 whole frames
  stays within 1.9e-7 of the model.
- **Fixed point composes.** One tap written from `line::read`, `delay_weights` and
  `feedback_delay`'s step: at rest against `delay_line` in q15, q31 and Q4.27, 0 of 180,000 values
  differ in each of 8 rows; gliding against `feedback_delay`, 0 of 120,000 in 9 rows. Apart from
  finding 3, section 5's claim is so.
- **Against TapTools.** Eight taps through `mix`, at rest, are within 1.5e-12 of its two outputs.
  The pitch bends down as the time grows and up as it shrinks.
- **The counts.** All 16 workloads' means, worst calls, checksums and code sizes on five keys, and
  every line `table.py` and `line_table.py` print but one label. The glide workloads glide in every
  one of their 200 calls. The derived numbers: 32.2, "about 110", 281.2, "about a fifth", "about
  half", "about ten times", 0.99 to 0.80, and eight times the memory.
- **The record.** H1 to H8 are each in the design. D71 and CH are free. The 512 bytes and how they
  are checked, `mix_design<float, 62, 2>` at 500 bytes by value, the C ABI's ninth and tenth kinds,
  the holders that carry a backing, and the citations of Keys, Laakso and others, Dattorro and the
  patent, as the earlier designs cite them. The design carries no licence text, writes "the
  maintainer" and counts in frames. Nothing in sections 3 or 4 breaks a row of `PLAN.md` section 1
  that the conformance reviewer could find.

## Not checked

- MSVC and AppleClang. A run on a 32-bit target of the line's index arithmetic.
- The audit level: the line's checks are not in the patch, and no reviewer built the two stages'
  batteries at that level over it. The stage reviewer's checks were a prototype.
- The multitap through a chain, its holders, ports and traits; a whole fixed-point multitap; the
  summed form.
- Hexagon's ceilings and the link gate over the patch; the patched rows at C++20 and 23; the C
  ABI's battery, the examples' tests and the notebooks over the patch.
- The papers themselves (Moorer, Smith, Keys, Laakso and others, Dattorro): none is on disk. The
  patent's legal status.
- Ports of `stammer.h`, `plate_reverb.h` and `airport.h`: by reading only.
- The lead did not re-run:
  - the stage reviewer's exhaustive reads, the outside stage and the costs of note 38;
  - the arithmetic reviewer's model and the fixed-point tap;
  - the behaviour reviewer's runs against TapTools beyond the pan, and the port of `scrub.h`;
  - the evidence reviewer's rows on six keys, the probe on keys other than the M4F, the counts at
    the default contraction on keys other than the M4F and Hexagon, and the summed form tap by
    tap;
  - the minor findings but 9, 11, 18 to 21, and the notes.

## What is the maintainer's

Each choice comes with the lead's recommendation. None is acted on in this change. The draft's own
four questions are answered (H5 to H8), so these are numbered from Q1.

| | Choice | Recommended |
|---|---|---|
| Q1 | **H5 after what the audit found** (1, 7, 22). `mix` is not tap.multitap~'s pan, the Hexagon cost H5 was chosen at is not the shipping build's (55.8 packets a frame for the mix against 13.0 to 20.4 for a sum inside), and the joint is workspace. | H5 stands. Its reasons besides cost hold: one stage that ramps and saturates by pinned rules, and a fixed point that composes. The multitap's card and page state that `mix` ramps coefficients, with the dip and the host's remedy (a new matrix every 64 frames along the equal-power path holds -0.012 dB), the cost on each key in the ratchet's build, and the memory. A pan stage, an angle ramped for each input as `feedback_delay`'s mix ramps its own, is an issue of its own after CH: with the taps as channels it follows the multitap and changes nothing in it. The other ways are that stage inside CH, or the sum inside by a gain and a pan a tap, which H5 turned down. |
| Q2 | **The glide's length across taps** (2, 19, and 3 for a tap whose time is not new). | Each tap keeps the two words its glide started with, and its sigma in fixed point. A design's `glide_frames` reaches a tap in the design that gives that tap a new time, and a `glide_frames` of 0 jumps the taps whose time is new. "Each tap glides alone" then holds for the length too. The state grows by the two words a tap (56 and 96 bytes a tap in place of 48 and 80, in `float` and `double`). What remains is one tap's own: a new time with a new length in the middle of its glide, `feedback_delay`'s corner, stated on the card with finding 19's numbers. The other ways are to scale a carried speed by the ratio of the new word to the old at every change of length, which holds the point in range at the price of a step of pitch and is no longer `feedback_delay`'s glide whole; or to keep one length for all and state the limit. |
| Q3 | **The library's fixed-point `feedback_delay`: a running glide's speed at a new `glide_frames`** (3). | Fixed in pull request 146, before it merges: the stage is not on `main`, and CAT-FEEDBACK-DELAY-027 as it would land is false. Where a design is taken up with a glide running, the speed word is shifted by the difference of the two sigmas, toward zero where it narrows and saturated where it widens; the requirement says so, the model follows, and the battery changes a running glide's length across sigmas both ways. It is outside the frame's loop, so no counted row should move. The other ways are a pull request of its own after 146 merges, or an issue fixed with CH's second pull request, where the glide moves to its shared header. |
| Q4 | **The library's `feedback_delay` in `float` and `double`: the read point's overflow** (18). | A pull request of its own after 146 merges and before CH's first: the step into the point saturates, the battery runs the case under the sanitizer, and the rows it moves are recorded again from its Bench run. It is on `main` today, it is undefined behaviour, and it touches the frame's loop in every format, so it should not ride in 146. The other ways are in 146, or with CH's second pull request. |
| Q5 | **The multitap's refusals where the two stages differ, and its longest time** (20, 3). | The multitap's designer refuses what `feedback_delay`'s refuses, since it is that stage's glide it takes: a fraction at the longest time is `out_of_range`, a truncated read's fraction is accepted and dropped, `glide_frames` is at most 2^24, and the longest time is what the Q32.32 point holds, in every format: 2^31 - 1 less the read's `before`, `feedback_delay`'s bound in `float`. The 8,388,607 frames of fixed point are Q23.8's, the control's, and are not carried. 4.1 then says "at any time both designers accept". The other way follows `delay_line` where it can: a truncated read's fraction refused. |
| Q6 | **What the line checks** (12, note 38; section 9, item 1, and section 11's third stop). | The audit level only, with finding 12's fuller set, and no clamp in the read: a clamp costs 2 instructions a read, takes `delay_line`'s own rows past the gate, and does not make a read safe alone. The line gives the author the bound to hold a time to, for a frame it names (finding 10), and the page shows the hold. The other way is a second entry that holds its time, beside the plain one, for an author who wants it. |
| Q7 | **The order of the multitap's loop** (8). | The order is not contract: both write the same bits, and the line is `Chunk - 1` frames longer for every read, so `backing_size()` does not depend on it. The stage chooses by its read: a truncated read frame by frame, a Hermite read tap by tap, and a linear read by the revision's count in the ratchet's build on five keys. The other ways are tap by tap for every read, as drafted, with the costs stated; or frame by frame for every read, with no `Chunk`. |
| Q8 | **What the freeze takes in** (13, 17). | The line as designed, an aggregate with its three members public, inside the freeze, once finding 13's six points are settled: a stage that computes what it writes needs the members, the stage reviewer's outside stage and the port of `scrub.h` were written over it, and H8 chose a milestone before C9 for this reason. The frozen surface is listed in the design: the members, the three numbers, `delay_weights`, the sum's format and the layout's two sizes. The other ways are the members private and reached through functions, which is not the plain aggregate the other states are and is not counted; or public and provisional, as `docs/contracts/outside.md`'s offers are, until a stage outside the library ships over it. |
| Q9 | **A model before the fixed-point pull request** (3, 34). | Yes: a model of the fixed-point multitap and the maintainer's reading of what it measures before the fourth pull request, as `delay_line`'s and `feedback_delay`'s fixed point each had. The glide's arithmetic read a chunk at a time, the sigma each tap keeps and the longest time are where it is needed. The other way is section 5 as drafted, by composition alone. |

The rest are corrections the design document owes without a choice:
- the multitap's hold and its bound (4), and the rule for any frame a time is counted from (10);
- the account of CatTools (5);
- the probes measured, and the ceilings in section 11 (6);
- the counts in the ratchet's build (7), the line full first (27), the rows and the baselines (28,
  29), the first form (30) and the worst calls (31);
- the forward recipe (9), `frames_for` (11), the reads without `template` (14), the local copy
  (15), the weights' domain (16);
- the count of taps (21), the memory (22), the comparison's reach (23), the fold (24), TapTools'
  ramp beside the glide (25) and the limits left out (26);
- section 9 (32), the glossary (33), the files and the pull requests (34);
- the notes (35 to 46).

## What this does to the plan

The four pull requests of section 10 stand in their order.

The first, the line, cannot start from sections 3.2 to 3.5 as written:
- the surface is settled (13, 14, Q8) and the form that lands is counted, the four designer rows
  and the three probe sets with it (6, 28);
- `frames_for`, the rule of a read's frames and the audit checks are as corrected (10, 11, 12, Q6);
- 2.2 and 2.3 are written from CatTools' files (5).

The second, the multitap in `float` and `double`, waits on Q1, Q2, Q5 and Q7, and on the sketch
revised by them: a hold to the line (4), each tap's own glide words if Q2 is taken so, refusals in
`from_spec()`, the glide shared and counted (28), and 4.8 counted again in the ratchet's build (7).
The read point's saturation (18, Q4) lands in the library before the glide is shared.

The fourth, fixed point, has a model before it if Q9 is taken so.

Outside the design, two things touch the library as it stands: pull request 146's fixed-point
`feedback_delay` (Q3) and `main`'s `feedback_delay` in `float` and `double` (Q4). Nothing here
touches `delay_line`'s contract, D67's backing, the key, the MIDI queue or CN.
