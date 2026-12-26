<!-- Copyright 2026 Timothy Place -->

# Audit of the design of the partitioned FIR and its exchange

2026-12-23. The design that answers issue 131, *A partitioned convolution with an impulse response
loaded at run time*, is `docs/design/partitioned_fir.md`: a draft, written today over the
maintainer's two answers of the day and three rounds of throwaway sketches. Only its section 1 is
settled: V1, a matrix of paths, `In` by `Out`, and V2, the stage first and then the exchange as a
library type. Everything else in it is a recommendation the maintainer has not seen. By the method
of the earlier design audits it is audited before he decides it. This is that audit, of the
document and its sketches under `docs/sketches/partitioned_fir/` (the directory itself,
`exchange/`, `second/`, `together/`, `check/`, `third/` and `third/check/`), over the library at
`e4824f3`. The draft itself is not in the repository's history, the branch it was on having been
written again on 2026-12-25: the document is as the audit's answers revised it, and the lines quoted
from it here are the draft's.

Five independent reviewers each read it through one lens:
- the stage, the design and the exchange as C++ (below, the C++ reviewer);
- the arithmetic and the design as numbers (the arithmetic reviewer);
- the behaviour: two threads, a host and its mistakes, TapTools' tap.convolve~ and CatTools' need,
  and the sources (the behaviour reviewer);
- conformance with the plan, the contracts and the house (the conformance reviewer);
- the evidence and the counts (the evidence reviewer).

Each was told that the sketches and their checks were the author's and proved little by agreeing
with the author. Each was required to verify a claim, by a program of its own, the library's own
code or the cited source, before reporting it; what had no evidence went under "not checked". The
lead then ran again what stands behind every major finding, and behind the minor ones a program
could reach.

The lead's programs are in `docs/sketches/partitioned_fir/audit/`, written new, with a `README.md`
that says what each prints. A line quoted below as *lead (name):* is their output, the name a file
of that directory's `out/`. The reviewers' programs and reports were under the session's scratch
directory and do not survive it; a line quoted from a reviewer is copied from its report.

| Written | The command |
|---|---|
| *lead (`states`)*, (`repost`), (`v10`), (`tail`), (`zero`), (`sizes`), (`steady`), (`align`) | `docs/sketches/partitioned_fir/audit/checks.sh WORK [OUT]`, from the checkout's root, over the Release library at `boundary`: `lead.cpp` over the third sketch's stage and exchange and a kernel of the lead's own that counts each term (`lead_kernel.cpp`), run as `lead NAME`, on the host, on one thread |
| *lead (`count`)* | the same script: `lead_count.cpp` built as the sketches' counted workloads are, over the third sketch's stage and the second sketch's kernel, then `python3 lead_count.py rows WORK`, a callback at a time under callgrind |
| *lead (`fade`)* | the same script: `lead_fade`, section 7.2's law three ways against the second sketch's own kernel |
| *lead (`cases`)* | the same script: `g++-13 ... -DLEAD_CASE=n -c lead_cases.cpp` for seven cases, the first under `clang++-18 -Wdangling` and the address sanitizer too |
| *lead (`rom`)* | the same script: `g++-13` and `clang++-18`, `-fsyntax-only`, over `lead_rom.cpp` and a table `lead_rom_gen.py` writes |
| *lead (`plan`)* | the same script: `nm -uC` over `lead_plan.cpp`'s object, built with `-DLEAD_PLAN=0` and `1` |
| *lead (`contract`)* | the same script: `lead_contract.cpp` built twice with `-mfma`, at `-ffp-contract=fast` and at `off`, each table's bytes hashed |
| *lead (`threads`)* | the same script: the third sketch's own `two_threads3 10000 1000`, built from its sources, a first run for the rows' names, then three runs and one held to one core by `taskset -c 0` |
| *lead (`library`)* | the same script: `grep` over the checkout, each command written out in it |

Besides the programs the lead read the issue (`gh api repos/tap/catenae/issues/131 --jq .body`) and
fetched Google Patents' pages for US 5,502,747 and US 6,625,629, the requests naming the patent
numbers alone. The pages' text is kept nowhere: what finding 18 lists of the two patents is from
that fetch, and two later readers' fetches of the same pages agree with it.

Every file of `out/` is the same from one run of the script to the next but `threads.txt`, whose
counts follow the two threads' timing; its lines quoted here are those of the run that wrote
`out/`. A quotation of the design is its words: its bold marks and code fences are not carried.

The record was then checked twice against its sources, the five reports, `out/`, the design and
the library, each time by a reader who ran the lead's script again and programs of its own. What
the two found is corrected here: a cost in one choice that no program had run and that, run, was
wrong (callbacks of 480 frames, finding 2 and Q2); the design's own sentence that every spec
carries the bound, which finding 3 had left out, and with it the first reason for that finding's
grade; two costs misstated and one requirement misquoted in the choices; a choice that was none
(a constant design's limit, finding 8); and a list of what no one checked that was shorter than
the reviewers' own. Where a check asked for a number no program had printed, the lead's script
gained a section that prints it.

No reviewer graded a finding major. The lead grades three major, and says so at each: the
maintainer may read them as the reviewers did, minor. Nothing of the design is built, so nothing
here is a defect of the library. The document is not revised in this change: the choices in the
last section are the maintainer's, and it is revised by them.

## Result

66 findings, 3 of them major, 21 minor and 42 notes. Between them the reviewers reported 0 major,
26 minor and 47 notes; merged, none was dropped, and none failed when the lead ran it again. Where
the lead's numbers differ from a reviewer's the kind is the same: a host's count beside the M4F's,
one run's timing beside another's. The design's core held where it was tried hardest.

**The arithmetic.** The arithmetic reviewer wrote a reference from the document's sections, the
direct sum in `long double` over the whole input and the whole response, and a model of section
5.2's rule and 7.2's law, and drove the third sketch's stage against them: "31 rows; 82416 runs;
163894336 values compared by bits; 15322607 answers of settled()", 0 values differing and 0
answers wrong. The bits are a function of the input and the designs alone, at every split and
every `Spread`. An engine and a designer written again from 3.2's and 4.3's words give the
sketch's bits in 15 rows. One partition is `fft_fir` bit for bit with the double designer's table.

**The protocol.** The behaviour reviewer wrote a breadth-first model of sections 6 and 7.4 from
the document's words: 48, 40 and 6 rows that all close, with no stale read, no design lost where
the document says none is, no state where the control side is left without a slot, through the
wrap. A simulator of its own prints every figure of 7.4's table. Between real threads the author's
program and the reviewer's own rig over the author's headers (44 rows a run) print no differing
value and no report from the thread sanitizer in the legal forms.

**The counts.** The evidence reviewer recounted 124 workloads on the host and the M4F, every field
of every record: 0 differ. Every program the design cites as passing passes, and each cited as
failing fails as its README says. The contraction policy of the counted workloads is the
ratchet's: the defect the taps audit found is not repeated.

**The types as C++.** The third sketch's header is clean under the library's warning sets as
errors in twelve builds, at C++17, 20 and 23 and at both check levels; it passes the generic
harness, 52 of 52, at both levels under the address and undefined-behaviour sanitizers; and every
composition sections 3.9 and 8 name forms and runs. The C++ reviewer built the factoring R3 asks
for, which the design did not: no instruction of `mailbox<T>` moves at `-O1` and above under three
compilers.

What does not stand is in three places, each graded major by the lead, and none reverses the
design's direction.

**The exchange's call.** `take_into(stage, state)` is sound only while the stage asked holds the
design last taken and the state asked is the only one that reads through that stage. The design
states neither, and its own section 4.1 says one table serves any number of states. Four ways to
break the two conditions compile clean, and each hands the control side a table still being read.

**The share.** Every figure for what `Spread` buys is for callbacks that begin on a hop's first
frame. At Hop 512 in callbacks of 64 frames begun inside a hop, the worst callback with no design
set is up to 1.84 times the share, and a faded hop's up to 3.39 of it, where section 7.3 says two
at most. At D60's Hop 480 in callbacks of 64, where every second hop is completed inside a
callback, that callback is 1.27 to 1.51 times the worst of the others. And a callback near the
hop's length, 480 frames at Hop 512, is 0.97 to 1.003 of the hop of the stage that does not
spread, at every `Spread` tried, as 3.6's own sentence on a callback of half the hop implies.

**V10.** The check as recommended compares `most_partitions`, a number that is not what is bound,
so it refuses pairs the binding holds; and a spec that leaves out the bound the design tells every
spec to carry stops the audio thread, where the precedent runs it exact or cuts it. It does not
close the route to the cut it is there to stop, and CAT-CHECK-002's own last sentence already
gives the case to the audit level.

## Major

### The exchange's call

**1. `take_into(stage, state)` is sound only while the stage asked holds the design last taken and
the state asked is the only one that reads through that stage; the design states neither, its own
text invites the second to be broken, and four ways to break them compile clean.**
- **What the design says.** 6.1: `release()` "says the generation taken is the only one still
  read"; `take_into(stage, state)` "releases if the stage has settled, then takes into the stage".
  7.1: `settled(state)` is "false ... while the state may still read a design that is not the
  configuration's". 7.4: "What takes those two orders out of the caller's hands is one call that
  knows both objects"; "Five other things a caller might write beside the call all pass"; "A
  caller's own `take()` whose callable does not set the design is not built"; and the card's
  sentence, "a caller of `take_into` writes no `release()` that does not ask the stage first". And
  4.1: "a table the design views changes with the design, and one table serves any number of
  states"; section 2: a copied state "views the same tables, as AOU-018 says of a backing".
- **What is so.** `settled(state)` answers for one state and one configuration; `release()` speaks
  for a generation. The call joins them, and the join is true only if (a) the configuration asked
  holds the design of generation `taken()`, and (b) no other state reads through it. Neither
  object can check either, and each breaks without the caller writing a `release()`. One
  configuration over several states is the library's own way to a second instance (AOU-018), and
  4.1 says one table serves any number of them. The design names only the third mistake below
  ("not built", with no verdict) and is silent on the others; 6.4's `reset()` speaks of a direct
  set "while the stream is stopped" alone. The reviewer names a fifth road to the fourth row's
  break, which nothing models: a host that "makes its chain again from the first design at a
  restart without resetting the exchange and the helper".
- **Found by** the behaviour reviewer (its finding 1, graded minor), in its model and between two
  threads over the author's headers:

  | What the host writes | Compiles | The model's first stale read | Two threads over the author's headers |
  |---|---|---|---|
  | `auto stage = ...; designs.take_into(stage, state);` where `auto&` was meant: a copy takes the design and the stage that runs keeps the old one | no warning | 12 steps, every configuration | "plain `my1 400 0`: 0 PASS, 8 FAIL, 99,584 to 136,448 values differ a row; `my1_tsan 150 0`: 43 reports" |
  | one configuration, two states not at the same frame of a hop, `take_into(stage, state_a)` | no warning | 12 steps (step), 24 (fade), 4 callbacks a hop | "`my2_tsan 150 0`: 22 reports, the designer's write against the kernel's read in `advance`" |
  | the caller's own `take()` whose callable looks and does not set, then `take_into` | no warning | 9 steps, every configuration | "`my3_tsan 150 0`: 6 reports; plain `my3 400 0`: 4 PASS, 4 FAIL, 255 to 766 values" |
  | `stage.set_design(first)` directly, on the audio thread, while the stream runs, the first design's slot long since handed out | no warning | not modelled | "plain `my4 400 0`: 0 PASS, 8 FAIL, 4,096 to 18,411 values; `my4_tsan 150 0`: 20 reports" |

  The first report of each sanitizer run is one pair: "Write of size 8 ...
  `partitioned_fir_design::from_spec`" on the control thread against "Previous read of size 4 ...
  `add_of<float>` `partitioned_fir_kernel2.cpp:52`" on the audio thread. In the second row the
  plain run prints 8 PASS: the first state's output is the one compared, and the second state's is
  the one that reads the table.
- *Lead (`states`)*, on one thread, each side's calls in a legal order, values that are not
  numbers written into the table the helper hands out: "step, section 7.4's callback as written:
  before callback 2 the helper hands out slot 0; still viewed by nothing; written not a number
  there, 0 of the next 192 values out are not numbers (sound)"; "step, one configuration, two
  states 24 frames apart, take_into asked of the first state: before callback 2 the helper hands
  out slot 0; still viewed by the second state; written not a number there, 64 of the next 192
  values out are not numbers", and where the stage fades the same "before callback 5"; "step,
  take_into on a copy of the stage ('auto stage = ...' where 'auto&' was meant): before callback 2
  the helper hands out slot 0; still viewed by the state asked; written not a number there, 192 of
  the next 192 values out are not numbers", a fade the same; "step, the caller's own take() whose
  callable looks and does not set, then take_into: before callback 1 the helper hands out slot 0;
  still viewed by the state asked; ... 192 of the next 192 values out are not numbers"; "step,
  stage.set_design(first design) written directly once the second has settled, beside take_into:
  before callback 10 the helper hands out slot 0; still viewed by the state asked; ... 192 of the
  next 192 values out are not numbers", a fade "before callback 13". All four reproduce, and the
  callback as written is sound in the same program, a step and a fade. So is the second row's use
  with the call written out over both states from the exchange's own `release()` and `take()`:
  "step, one configuration, two states 24 frames apart, the call written out over both: release()
  only when both have settled, then take() into the stage: before callback 4 the helper hands out
  slot 0; still viewed by nothing; written not a number there, 0 of the next 384 values out are
  not numbers (sound)", a fade the same "before callback 8". That is one thread; no one ran it
  between two.
- **Why it is major** (the lead's grade). The recommended call (V16) is presented as taking the
  orders out of the caller's hands. In a use the design's own 4.1 endorses, one table and several
  states, it hands the control side a table another state is reading, with no warning and nothing
  to check it.
- **Correction.** 7.4, the card and N24 state the two conditions, and that everything that sets the
  design of a stage an exchange serves goes through that exchange. The caller's own `take()` whose
  callable does not set the design gets its verdict, a stale read, in place of "not built". A
  restart that makes the chain again resets the exchange and the helper. 10.1's battery gains, on
  the sanitizer leg, at least the row of two states. Both conditions are new assumptions of use
  (finding 21). What refuses any of it is the maintainer's (Q1).

### The share

**2. The share is measured only where every callback begins on a hop's first frame; at Hop 512 in
callbacks of 64 frames begun inside a hop the worst callback is up to 1.84 times it with no design
set, and a faded hop's up to 3.39 of it, where the design says 1.000 and "two shares a callback at
most"; and a callback near the hop's length sums the whole hop.**
- **What the design says.** 3.6: "the ratio to the stage that does not spread settles near call /
  (Hop - call), 0.139 at 2 s for one path and 0.140 for true stereo"; "Every count here is in
  callbacks of 64 frames. A host whose callback varies in length does not know it either, and no
  sketch ran one". 5.2: "The worst callback is 1.000 shares for a step, and for a fade 1.635 and
  1.654 shares for one path and 1.999 for true stereo". 7.3: "Spread, a faded hop is two shares a
  callback at most, wherever in the hop before it the design was set". V8: "it buys a worst
  callback of 0.139 of the hop's at 2 s, Hop 512 in callbacks of 64 (first 17)". Section 17 lists
  "a callback whose length varies"; it does not list a callback of constant length that begins
  inside a hop.
- **What is so.** In every counted workload of the three sketches a callback of 64 frames begins
  on a multiple of 64 frames from the reset (`third/pfir3_main.cpp`), so one callback holds the
  hop's last 64 frames and nothing of the next hop. A callback that straddles a hop's boundary
  completes hop h, the transforms and partition 0, and in the same call sums the first share of
  hop h + 1. That is every second hop at D60's Hop 480 in callbacks of 64 (480 = 7.5 x 64), and
  some hop of any callback that does not divide the hop, such as 48 or 441 frames. A callback
  near the hop's length is a case apart, and 3.6 has its sentence for it, "nothing where the
  callback is half the hop": a callback that holds a hop's first `Spread` frames sums all of that
  hop's older terms, and 3.6's own ratio, call / (Hop - call), passes 1 once a callback is longer
  than half the hop. At Hop 512 in callbacks of 480 frames nearly every callback completes a hop
  and sums most or all of the next, at every `Spread`.
- **Found by** the evidence reviewer (its M1, graded minor), with the author's workload and one
  uncounted call of some frames ahead of the first counted callback; at 0 frames each of the 16
  workloads reproduces the sketch's record to the instruction. Hop 512, 0.5 s a path, `Spread`
  448, callbacks of 64, in brackets over the aligned worst callback with no design set, which is
  the design's share:

  | Worst callback, no design set (a stage that steps) | aligned (the record) | 16 in | 32 in | 48 in | 63 in |
  |---|---:|---:|---:|---:|---:|
  | host, one path | 104,546 | 123,224 (1.179) | 142,817 (1.366) | 152,654 (1.460) | 172,267 (1.648) |
  | host, true stereo | 264,022 | 299,808 (1.136) | 368,480 (1.396) | 427,299 (1.618) | 486,149 (1.841) |
  | M4F, one path | 96,018 | 116,227 (1.210) | 138,891 (1.447) | 150,223 (1.565) | 172,884 (1.801) |
  | M4F, true stereo | 303,789 | 306,391 (1.009) | 372,777 (1.227) | 440,775 (1.451) | 508,785 (1.675) |

  | Worst callback, a design faded to every hop | aligned (the record) | 16 in | 32 in | 48 in | 63 in |
  |---|---:|---:|---:|---:|---:|
  | host, one path | 171,391 (1.635 shares) | 208,715 (1.991) | 247,922 (2.365) | 267,566 (2.553) | 306,794 (2.927) |
  | host, true stereo | 527,870 (1.999) | 529,950 (2.007) | 659,694 (2.498) | 777,373 (2.944) | 895,081 (3.390) |
  | M4F, one path | 158,869 (1.654) | 196,366 (2.045) | 241,700 (2.517) | 264,367 (2.753) | 309,697 (3.225) |
  | M4F, true stereo | 607,237 (1.999) | 612,433 (2.016) | 672,585 (2.214) | 808,581 (2.662) | 944,589 (3.109) |

  Against the stage not spread, on the M4F for one path at 0.5 s: "0.156 of the hop not spread
  when aligned (96,018 / 613,900) and 0.282 begun 63 frames in (172,884 / 613,900); true stereo
  0.132 and 0.222". At 2 s on the host: "aligned 264,954 and 1,049,579, which is 0.137 and 0.139
  of the hop not spread as V8 says; begun 63 frames in, 368,467 and 1,270,709, which is 0.191 and
  0.168". A stage stepped every hop counts what the stage with no design set counts at each
  alignment, to within 2 instructions.
- *Lead (`count`)*, the lead's own workload and taps over the third sketch's stage, under
  callgrind on the host: "one path, step, no design set, begun 0 frames in: 104888 instructions
  (1.000); 0.189 of the hop not spread (553596)" and "begun 63 frames in: 172579 instructions
  (1.645); 0.312 of the hop not spread (553596)"; "one path, fade, a design before every hop,
  begun 0 frames in: 171471 instructions (1.635)" and "begun 63 frames in: 306880 instructions
  (2.925)"; "true stereo, step, no design set, begun 63 frames in: 486099 instructions (1.841);
  0.239 of the hop not spread (2030017)"; "true stereo, fade, a design before every hop, begun 63
  frames in: 894950 instructions (3.390); 0.441 of the hop not spread (2030017)". At 2 s: "begun 0
  frames in: 264909 instructions, 0.137 of the hop not spread (1932153)" and "begun 63 frames in:
  368719 instructions, 0.191 of the hop not spread (1932153)". Callbacks of 48 frames at a
  `Spread` of 464, nothing set: "109 callbacks: the worst 143163 instructions, the median 49155
  (2.91 times it); 0.259 of the hop not spread".
- *Lead (`count`)*, the two cases no reviewer counted. D60's Hop 480, 0.5 s a path, `Spread` 416,
  callbacks of 64, where a callback completes a hop on its last frame every second hop and inside
  it, 32 frames from its end, every other; in brackets the last over the worst of the other
  callbacks: "one path, step, no design set: 84 callbacks; completes no hop 73663, completes one
  on its last frame 131965, completes one inside it 167857 instructions (1.272); the worst 0.289
  of the hop not spread (580165)"; "true stereo, step, no design set: 84 callbacks; completes no
  hop 284233, completes one on its last frame 284802, completes one inside it 430998 instructions
  (1.513); the worst 0.207 of the hop not spread (2080522)"; faded, with a design before every
  hop, "completes one inside it 283039 instructions (1.340)" for one path and "756086 instructions
  (1.330)" for true stereo. And callbacks of 480 frames at Hop 512, one path, nothing set: "0.5 s,
  Spread 32: 32 callbacks, 30 of them complete a hop: the worst 555269 instructions, 1.003 of the
  hop not spread (553596); the least 105065"; "0.5 s, Spread 448: 32 callbacks, 30 of them
  complete a hop: the worst 555250 instructions, 1.003 of the hop not spread (553596)"; "0.5 s,
  Spread 512: 32 callbacks, 30 of them complete a hop: the worst 535684 instructions, 0.968 of the
  hop not spread (553596)"; "2 s, Spread 32: 32 callbacks, 30 of them complete a hop: the worst
  1938056 instructions, 1.003 of the hop not spread (1932153)". Both readers of this record
  counted the 480 frames too, with the lead's workload, and printed 555269.
- *Lead (`align`)*, in terms: aligned, one path, "a callback sums 7 terms at most; one that
  completes a hop (1 forward and 1 inverse transforms) 1 at most"; begun 63 frames in, "a callback
  sums 8 terms at most; one that completes a hop (1 forward and 1 inverse transforms) 8 at most".
  True stereo: 27 and 4 against 30 and 30; faded, 54 and 8 against 60 and 60. In callbacks of 48
  frames the completing callback sums 5 of 5, faded 10 of 10.
- **What still holds.** The design's aligned figures reproduce: 1.635, 1.999, 0.137. Taken over
  the share at the same alignment a faded hop stays under two: 306,880 / 172,579 = 1.778 and
  894,950 / 486,099 = 1.841 on the lead's counts, and the evidence reviewer's 1.791 and 1.856 on
  the M4F. In terms, by the lead's `align`, a callback of a faded hop sums twice what one of a
  stepped hop sums at the same alignment: 16 against 8 begun 63 frames in, and 60 against 30 for
  true stereo. So V9's reason survives where "steady" is read at the host's own alignment.
- **Why it is major** (the lead's grade). A card Limit written from 7.3, "two shares at most", or
  from V8's 0.139 would be false for the design's own D60 hops in the measured callback, and for
  every host whose callback does not divide the hop. At Hop 480 the faded callback that completes
  a hop inside it is 283,039 instructions against the 131,965 of the worst callback of a stepped
  hop that does not, 2.14 times; and 0.289 of the hop not spread stands where V8 has 0.139. V8's
  direction does not change.
- **Correction.** 3.6, 5.2, 7.3 and V8 say their figures are for callbacks begun on a hop's first
  frame. The worst callback in general is the completing call's fixed part plus one share of sums,
  plus one term a path. 3.6's "nothing where the callback is half the hop" goes onto the card as
  a Limit: a callback of half the hop or more gains nothing from `Spread`. Section 17 lists the
  case, and the ratchet gets a row whose callbacks begin inside a hop. Whether more is done is
  the maintainer's (Q2).

### V10

**3. V10's check, as recommended, compares `most_partitions` and not what is bound, so it refuses
pairs the binding holds, and a spec that leaves out the bound the design tells every spec to carry
stops the audio thread where the precedent runs it exact or cuts it; it does not close the route
the design itself uses to give a state a design for another bound; and CAT-CHECK-002's own last
sentence already assigns the case to the audit level.**
- **What the design says.** 4.5: "`set_design()` checks, at the boundary level, that the new
  design's `most_partitions` is the configuration's ... It is a compare of two numbers"; "it
  reaches the bare stage, which the chain's check does not"; "`check::argument_out_of_range` (code
  14), which CAT-CHECK-002 words for an argument to a function of a stage's own besides its run";
  and its last bullet, "A stage made from `partitioned_fir_spec{}` is bound for no partition, and
  every response given to it stops here". The same section has the bound in every spec, "the
  control thread writes that bound into every spec, though it moves no bit of the table (together
  68)", and names the stop among the check's costs: "It can stop the audio thread for the control
  thread's mistake." 4.1: "`most_partitions`, where 0 means the longest path's own count", and of
  `partitioned_fir_spec{}.with_most_partitions(bound)`, "The card, the page and the example spell
  it so". 6.2: "A design that unloads carries the bound as every spec does". 3.12: "A design made
  for another bound is cut to the bound with nothing said
  at the boundary level, if V10 is answered with the precedent". 10.3: "A C maker writes a
  configuration anew and calls no `set_design()`, so V10's check is not reached from C". Section
  11 names D27, `PLAN.md` 3.4, `docs/contracts/stage.md`'s row and CAT-CHECK-002.
- **What is so**, in four parts.
  - (a) The design has every spec carry the bound, and with it written no two designs differ and
    the compare passes each. Nothing refuses a spec that leaves it out, and the designer cannot:
    a bound of 0 means the longest path's own count (N12). Three specs written by
    `with_response()` alone have a `most_partitions` of 2, 6 and 2. Under V10 the second, taken
    through the exchange, is `check_failed(14)` in the callback, and nothing where the spec was
    written, off the audio thread, says the omission was the mistake. Under the precedent the
    same omission is code 73 at audit in a chain, and at the boundary level a cut where the
    design is longer than the binding and nothing at all where it is shorter. 4.5 names the stop
    as a cost; it does not say that nothing ahead of the callback can catch the omission.
  - (b) The number compared is not what is bound. The default spec's design has `most_partitions`
    0 and a design of one partition 1, and both ask the same ring, so the compare refuses a pair
    the binding holds. A design of 2 partitions whose spec leaves the bound out, on a state bound
    for 6, is exact, and the compare refuses it.
  - (c) A configuration is a trivially copyable value that serves any state (D34, D54).
    `stage = stage_t(design of 6)` over a state reset for 2 passes no `set_design()`, is cut, and
    nothing is said. It is the C maker's route. So under either answer the cut still exists at the
    boundary level, the card still needs the Limit and the stage's clamp in `run` stays; 3.12's
    "if V10 is answered with the precedent" is wrong.
  - (d) CAT-CHECK-002 ends "A design that asks a backing of another size than its state was bound
    with is an audit check, `check::backing_changed`, code 73". Besides the three places section
    11 names, the sentence that a setter cannot fail stands in D37's row (`PLAN.md:68`), in 3.2
    (`PLAN.md:215`) and 9.2 (`PLAN.md:1217`), in CAT-CHAIN-028's rationale
    (`requirements/chain.sdoc:441`), in `guide/src/audio_callback.md:84`, in
    `requirements/biquad.sdoc:37` and in the setters' comments of `biquad.h`, `fft_fir.h`,
    `fir.h`, `ramped_biquad.h` and `svf.h`. D21, "only outside the audio path", is not cited,
    though V10 itself says the check "stops the audio thread".
- **Found by** the C++ reviewer (its finding 5, parts a and b; graded minor): "most_partitions of
  the three designs: 2, 6, 2; backing_size 130, 390, 130", and of the default spec at 2 by 2, Hop
  64, "most_partitions 0, longest 0, backing_size 130". And by the conformance reviewer (its m1,
  part c, and m2, part d; each graded minor), whose program resets a stage for 2 partitions and
  assigns one made from a design of 6: "stage trivially copyable 1, copy assignable 1"; "bound at
  reset: backing 130 bins; a design of 6 partitions asks 390"; "frames written 640; the response's
  six impulses are at input frames 0, 64, ..., 320", of which the output holds the first two.
- *Lead (`v10`):* "a spec written by with_response() alone, 2 partitions: most_partitions 2,
  backing_size 130 bins", "6 partitions: most_partitions 6, backing_size 390 bins", "2 partitions:
  most_partitions 2, backing_size 130 bins"; with the bound written, "the same three, each spec
  with_most_partitions(6) as section 4.5 has every spec carry the bound: most_partitions 6,
  backing_size 390 bins", three times, and "partitioned_fir_spec{}.with_most_partitions(6):
  most_partitions 6, backing_size 390 bins"; "partitioned_fir_spec{}: most_partitions 0,
  backing_size 65; a design of one partition: most_partitions 1, backing_size 65: the compare of
  most_partitions refuses the pair, the sizes are equal"; "bound for 6 partitions, then a design
  of 2 whose most_partitions is 2 (the compare's 2 != 6): from its first hop on, 0 of 896 values
  differ from a stage that ran the 2 partitions alone, a ring of its own"; "reset for 2
  partitions, then 'stage = stage_t(design of 6)', no set_design(): no check at the boundary
  level; 0 of 1536 values differ from the response cut to 2 partitions".
- *Lead (`library`)*, CAT-CHECK-002's last sentence, on two lines of the requirement: "43-that
  asks a backing of another size than its state was bound with is an audit check," and
  "44-``check::backing_changed``, code 73."; and where a setter is said not to fail, among fifteen
  lines: "requirements/chain.sdoc:441:A configuration serves every state it is given and
  ``set_design`` cannot fail, so a design that"; "guide/src/audio_callback.md:84:slow, so it
  happens off the audio path. Applying one cannot fail and is a copy. The";
  "requirements/biquad.sdoc:37:Setting a design cannot fail, and it keeps the history"; the five
  headers' seven comments, each ending "it cannot fail."; and D37's row, "68:a stage is built from
  a design and cannot." D21 is "42:Whatever can fail returns a `status` or an `expected<T,
  status>`, and only outside the audio path."
- **What held of 4.5.** By the C++ reviewer: the check passes and fails in a constant expression
  as reasoned, under both compilers at three standards; no `set_design()` in the library checks;
  code 14's two uses are `chain.h:2139` and `2146`; and in a chain `apply_design` of a design for
  another bound is `check_failed(73)` at audit and returns at boundary. The lead ran parts (a) to
  (c) and read part (d); it did not run the check in a constant expression or the chain's code 73.
- **Why it is major** (the lead's grade). The recommended check is of a number that is not what
  is bound, so it refuses pairs the binding holds and a shorter design that is exact; the cut it
  is there to stop stays reachable by assignment, which is the C maker's route, so its benefit is
  the `set_design()` route alone and 3.12's sentence is wrong under either answer; and the
  requirement it cites for code 14 gives the case to code 73 in its next sentence. The lead's
  first reason did not survive the check of this record: it was that the check stops the audio
  thread on the exchange's ordinary use, a stream of rooms of unlike length with each spec
  written by name, and the design has every such spec carry the bound, with which the compare
  passes (lead, `v10`). What is left of that reason is part (a): the stop falls on an omission
  that nothing ahead of the callback can refuse. The maintainer may well read the finding as its
  reviewers did, minor.
- **Correction.** State the Limit, a design for another bound is cut, under either answer, and
  that the clamp stays. Say in V10 what the check buys, the `set_design()` route alone, against
  what it costs, and that the designer cannot refuse a spec that leaves the bound out. Quote
  CAT-CHECK-002 whole. Complete section 11's list of the sentences V10 would make false, and name
  D21. The choice is the maintainer's (Q3).

## Minor

### The exchange and the helper

**4. A design the host still holds, posted again through the exchange's own `post()`, makes the
helper hand out the table the stage is reading.**
- **What the design says.** 6.1 lists `post(design)` as the control side's call. 6.2: the helper's
  `post(exchange, slot, design)` "posts and records the slot against the generation"; "A design
  that views no slot (a constant, or none, to unload a response) is posted through the exchange
  itself and recorded nowhere".
- **What is so.** A host with two rooms loaded, in slots 0 and 1, that switches back to the first
  (an A/B button, an undo) holds the design value already and has nothing to design. Posting it
  with the exchange's own `post()` compiles and is recorded nowhere, so once it is taken and
  released the helper calls slot 0 free while the stage reads it.
- **Found by** the behaviour reviewer (its finding 2), on one thread over the author's exchange,
  helper and stage: "A posted again as generation 2; released 2; the stage is settled 1 on a
  design whose table is slot 0; a slot to write: 0"; "the helper hands out the table the stage
  reads"; "by slots.post(designs, 0, a) with no acquire: a slot to write: 1 (slot 1 is B's, no
  longer read)".
- *Lead (`repost`):* "A, held, posted again by the exchange's own post(a) as generation 2; 12
  callbacks on, released 2, the stage settled 1 on the table of slot 0; acquire() gives slot 0 (2
  is none): the table the stage reads"; "A, held, posted again by the helper's post(exchange, 0,
  a), no acquire before it as generation 2; 12 callbacks on, released 2, the stage settled 1 on
  the table of slot 0; acquire() gives slot 1 (2 is none): not the table the stage reads".
- **Correction.** 6.2 and the card: a design that views a slot's storage is posted by the helper
  alone, whether or not the slot was just acquired; the exchange's own `post()` is for a design
  that views no slot; and a row in 10.1's battery. One sentence more for the page: once B has
  settled, A's slot is handed out, so a host that wants both rooms kept needs a third slot or its
  own bookkeeping. If V17's alternative is taken, the exchange's `post()` can leave the surface of
  a host that uses the helper.

**5. The count of designs a third slot loses between real threads is one run's, and is quoted as a
range.**
- **What the design says.** 6.2: "between two real threads a third slot lets the control thread
  post over a design not yet taken, 49 to 132 of 10,000 in the README's run, whose rows of two
  slots lost none (third T11)."
- **What is so.** The count follows the threads' timing, as the same paragraph says of another
  row, and moves from tens to half of what is posted on one host.
- **Found by** the behaviour reviewer (its finding 4), with the document's own command twice
  within twenty minutes: the four rows of three slots lost 4,441, 3,760, 4,424 and 4,318 of 10,000
  in the first run and 63, 63, 175 and 96 in the second. And by the evidence reviewer (its N11,
  item 7): "three slots lost 172 to 320 of 10,000 plain and 214 to 1,912 under the thread
  sanitizer".
- *Lead (`threads`)*, the author's program built from its sources, the lines of the run that wrote
  `out/`: "run 1: 18 PASS, 0 FAIL; never taken of 10000, rows 1 to 10: 0 106 0 76 0 210 0 82 1
  62"; "run 3: 18 PASS, 0 FAIL; never taken of 10000, rows 1 to 10: 0 127 0 87 0 219 0 78 1 79";
  "run one-core: 18 PASS, 0 FAIL; never taken of 10000, rows 1 to 10: 0 5000 0 4999 0 5000 0 4999
  1 5000". Two slots with the first design in slot 0 lose none in any run; a "1" in row 9 is the
  first design in no slot, as 6.2 says. In four runs of the script while this record was written
  and checked, the rows of three slots lost 45 to 498 of 10,000 on four cores, and 4,999 or 5,000
  on one.
- **Correction.** Say of the three-slot rows that the count is the timing's. N16's choice of two
  slots is the stronger for it; the figure as quoted reads as about 1 %.

**6. Unanswered, R3 defaults to library code that works around the mailbox's refusal.**
- **What the design says.** R3: "until that is answered the second pull request is built over the
  sketch's wrapper, which uses CAT-MAILBOX-005's Limit on purpose". Section 15, the second pull
  request: "R3, or it is built over the sketch's wrapper". 6.3: "a wrapper for which `holds_view`
  is false".
- **What is so.** `include/catenae/mailbox.h:46` asserts `!holds_view<T>`; CAT-MAILBOX-004 is the
  promise that a mailbox of a view does not compile, and CAT-MAILBOX-005 the Limit for a `T` that
  does not say so. A wrapper in `include/catenae/` that carries a view and says it does not is the
  library defeating its own refusal, and D44's "A posted value owns everything it refers to", by
  default and without the owner's answer.
- **Found by** the conformance reviewer (its m6), by reading. The C++ reviewer built the factoring
  R3 asks for: `post`, `take` and `reset` of `mailbox<T>` disassemble "identical under g++-13 at
  `-O1`, `-Os`, `-O2`, `-O3`, clang++-18 at `-O2` and `-Os`, and arm-none-eabi-g++ for the M4F at
  `-Os` and `-O2` and the M33 at `-Os`".
- *Lead (`cases`)* shows the assertion: "case 4, g++-13: refused: error: static assertion failed:
  catenae: a mailbox carries a value that owns what it refers to, not one that holds a view". The
  lead did not build the factoring again.
- **Correction.** The maintainer's (Q6).

**7. R7 is one question where D44 has three sentences at stake.**
- **What the design says.** R7: "Is the exchange a fourth place where two threads meet, one thread
  a side, and how does the rule read?" Section 11 itself says D44 "says besides that a posted
  value owns everything it refers to, which the exchange is the one way past; and that a change
  takes effect at the next call after it is collected, which V9, answered as recommended, makes
  the next hop's first frame".
- **What is so.** The second pull request "needs R7". As worded, R7 can be answered yes with
  neither of the other two sentences settled.
- **Found by** the conformance reviewer (its m12), by reading; the lead read `PLAN.md:76`.
- **Correction.** Three questions under R7, each with the sentence quoted.

### The design, the spec and the view as C++

**8. A constant design over a long table does not pass the compilers' default limits, and through
the house's helpers Clang 18 refuses one path of 2 s.**
- **What the design says.** 4.6: the factory "checks by comparisons, none an equality of floating
  point, through the private helpers `fft_fir_design::from_table()` checks by"; "whether a long
  table in ROM passes a compiler's limits on a constant expression is not tried".
- **Found by** the C++ reviewer (its finding 1), with a table written as a generator would write
  it and each form at `-std=c++17 -fsyntax-only`:

  | table | bins | in line, g++-13 | in line, clang++-18 | through the helpers, g++-13 | through the helpers, clang++-18 |
  |---|---|---|---|---|---|
  | one path, 0.5 s, Hop 512 | 24,111 | passes | passes | passes | passes |
  | one path, 2 s, Hop 512 | 96,444 | passes | passes | passes | refused |
  | one path, 2 s, Hop 128 | 96,750 | passes | passes | passes | refused |
  | 2 by 2, 2 s, Hop 512 | 385,776 | passes | passes | passes | refused |
  | 2 by 2, 3 s, Hop 512 | 578,664 | refused | refused | not run | not run |

  By bisection of `-fconstexpr-ops-limit` GCC 13 spends 83.2 operations a bin, so its default
  holds about 403,000 bins of the in-line form; with `-fconstexpr-ops-limit=100000000` the 578,664
  bins pass.
- *Lead (`rom`):* "one path of 2 s at Hop 512, the comparisons in line, 96444 bins, clang++-18: a
  constant"; "one path of 2 s at Hop 512, through fir_finite and fir_same, 96444 bins, clang++-18:
  refused: evaluation hit maximum step limit"; "2 by 2 of 3 s at Hop 512, the comparisons in line,
  578664 bins, g++-13: refused: evaluation operation count exceeds limit of 33554432"; clang++-18
  refuses the last too. MSVC and AppleClang were tried by no one.
- **Correction.** The factory checks in line, not through function calls. The card states the
  bound as a Limit with the flags that lift it (`-fconstexpr-steps`, `-fconstexpr-ops-limit`),
  since a library cannot set a consumer's, or CI's Clang legs carry the flag for a table of the
  library's own. The battery's and the example's constant tables stay well under 96,000 bins. A
  table past the limit is made a design when the program runs, by the same factory: a limit on
  constant expressions meets no call made at run time. There is no choice in it: the second
  factory the sketches have is not N26's alternative, which is a status (Q13), and N26 declines
  it.

**9. The spec holds views of the taps, is the library's first spec that does, and neither refuses a
temporary nor says `holds_view`.**
- **What the design says.** 4.1: "Its spec, `partitioned_fir_spec<S, In, Out>`, is each path's
  taps as a span ... The taps are read during the designer's call and not after it". 4.2 refuses a
  span for the table because "a span of const values binds a temporary array".
- **What is so.** No spec of the library holds a span (the C++ reviewer's `grep` for one in the
  spec structs of `include/catenae/*.h` prints 0). The
  library's `span<const T>` refuses an rvalue `std::vector` and binds an rvalue `std::array`. So
  the house's way of writing a spec by name, `with_response(0, 0, load())` with `load()` returning
  a `std::array` by value, compiles with no warning, and the designer then reads a dead array. And
  `holds_view` is false for the spec, so a `mailbox` of it compiles: a host that posts a spec from
  its UI thread to its designing thread carries the spans and not the taps, which is
  CAT-MAILBOX-005's Limit met by a library type.
- **Found by** the C++ reviewer (its finding 2).
- *Lead (`cases`):* "case 1, g++-13 -Wall -Wextra: compiles, 0 warnings"; "case 1, clang++-18
  -Wall -Wextra -Wdangling: compiles, 0 warnings"; "case 1 under the address sanitizer:
  AddressSanitizer: stack-use-after-scope"; "case 3, g++-13 -Wall -Wextra: compiles, 0 warnings",
  a `catenae::mailbox` of the spec. *Lead (`sizes`):* "partitioned_fir_spec<float, 2, 2>: 72
  bytes; holds_view 0; trivially copyable 1".
- **Correction.** Whether a spec should hold a view at all is Q8. If it does: `holds_view` is true
  for the spec, so a mailbox refuses it; `with_response()` and `with_responses()` delete their
  overloads for an rvalue array and `std::array`, as `table_view` deletes its own; and the card
  says the spec is a view.

**10. A compiled designer is not what was measured, and cannot use the hop's constant plan.**
- **What the design says.** 10.4: "the two compiled units, `src/partitioned_fir.cpp` (the kernel)
  and `src/partitioned_fir_design.cpp` (the designer)". 4.3: "A `float` design made at run time
  then links no software double: a Cortex-M4F image ... passes `scripts/link_gate.py`, at 23,168
  bytes of text".
- **What is so.** The designer that was measured is a header template over `Hop` that takes
  `fft_plan<S>::of<2 Hop>()`, the hop's constant plan, as `fft_fir_design::from_taps` is in the
  library. A function in a compiled unit has no `Hop` in its type, so it reaches the transform
  through a plan of any length, which references both paths (`fft.h:559`, CAT-FFT-012).
- **Found by** the C++ reviewer (its finding 3), on the M4F with the author's own image: the
  designer as it stands is 23,168 bytes of text, the design's number; through a plan of any length
  from a function that is no template over the hop it is 28,224, 5,056 more, and holds four
  symbols of the mixed path at a power-of-two hop. Neither image holds an `__aeabi_` routine.
- *Lead (`plan`):* "LEAD_PLAN 0 references: fft_plan<float>::run_forward"; "LEAD_PLAN 1
  references: fft_plan<float>::run_forward fft_plan<float>::run_forward_mixed". The mechanism
  stands; the 5,056 bytes are the reviewer's and were not counted again.
- *Lead (`contract`)*, on what a header template costs, which is that it is compiled under its
  caller's flags and not the core's. The own-type designer's arithmetic outside the compiled
  transform is one division a value (`second/partitioned_fir_sketch2.h:408`), nothing a compiler
  can fuse. Built with `-mfma` both ways: "-O2 -mfma -ffp-contract=fast: 0 fused instructions in
  the image"; five tables in `float` and `double` at hops of 64, 480 and 512, as "float, Hop 480,
  3 partitions: taps 815129aa9b3d3395, table of 1443 bins 94a5f75300875f34"; and "the two builds
  print the same lines". On the host with GCC 13 alone.
- **Correction.** Where the designer lives is Q9. If it is a header template, as measured and as
  `fft_fir`'s is, it is in `partitioned_fir_design.h`, and 10.4 and the pull requests' lists name
  one compiled unit, the kernel.

**11. The view of run-time length has no way in for storage that is read-only.**
- **What the design says.** 4.2: "`sized_table_view<T>`: a pointer and a count, made implicitly
  from an lvalue array or `std::array`, explicitly from a `span<T>`, refusing a temporary of
  either". 4.6: "`from_table()` makes the design over a table already written, by the designer or
  by the host".
- **What is so.** An array's length is its type's, so the only way in for a table whose length is
  a number is `span<T>`, writable. A table a host holds const, a read-only mapping of a file or a
  `const std::vector<bin>&`, has no constructor, and a `const_cast` is an error under the strict
  set's `-Wcast-qual`. The view has no `operator[]` either, which `table_view` has.
- **Found by** the C++ reviewer (its finding 4).
- *Lead (`cases`):* case 5, a `span` of const bins, and case 6, a pointer to const and a count,
  are each "refused: error: no matching function for call to" the view's constructor; "case 7,
  g++-13 -Wall -Wextra: compiles, 0 warnings", a writable span.
- **Correction.** One explicit, named way in for const storage of a length that is a number, such
  as a static `over(const T*, n)`, so that the promise of lifetime is the caller's and visible;
  and `operator[]` as `table_view`'s. Both go with V6 (Q10).

**12. The design's public surface is not written down.**
- **What the design says.** 3.1: "The stage has `from_spec(spec, table, scratch)` ... `design()`
  and `set_design()`, and `settled(state)`". N26: "one `constexpr from_table()`". V17: "`post()`
  does not post, and says so".
- **What is so.** The sketches have `table_size_for(taps)`, `ring_size_for(most_partitions)`,
  `backing_size_for(most_partitions)` and `from_table(table, counts, ...)`. None is named in the
  design, in section 13 or in N30, and a host cannot allocate a slot without the first; the
  example's `table_of(slot)` hides it. `PLAN.md` 3.3 has a table design built "with `constexpr`
  size functions", and `taps.md` 3.8 listed the surface the freeze takes in.
- **Found by** the conformance reviewer (its m9).
- *Lead (`library`):* "the design's lines that name a size function or a chunk: 0 and 0".
- **Correction.** A list of the public names and signatures, as `taps.md` 3.8, before V20 is
  answered.

**13. The designer's status for a table too small is not the house's, and 10.3's status for it
from C contradicts the C ABI's own check.**
- **What the design says.** 4.4: "a table one bin short: `out_of_range`". 10.3: "No status is new:
  a table too small for its arguments is the designer's own `CATENAE_C_OUT_OF_RANGE`". N29: "The
  designer's statuses are the sketches'".
- **What is so.** The library's one designer over run-time storage returns another status:
  CAT-FFT-004 has `status::size_mismatch` for a workspace below its size. At the C ABI every
  maker's table goes through `storage_for`, which returns `CATENAE_C_WRONG_SIZE`.
- **Found by** the conformance reviewer (its m7).
- *Lead (`library`):* "requirements/fft.sdoc:82:``status::out_of_range`` otherwise and
  ``status::size_mismatch`` for a workspace below"; "src/fft_plan.h:146: return
  unexpected(status::size_mismatch);"; "include/catenae/expected.h:50: size_mismatch = 4, ///<
  storage of the wrong size or alignment (the C ABI)"; "93: return CATENAE_C_WRONG_SIZE;".
- **Correction.** `size_mismatch` for a table or scratch below its size, and
  `CATENAE_C_WRONG_SIZE` in 10.3. N29, by which the statuses are the sketches', is one of the
  items of section 13 that Q13 moves to the questions.

### The arithmetic

**14. A response of a few tens of partitions is several hops' work of the stage that runs it to
design, not "within one hop's work".**
- **What the design says.** 7.4 (V16): "A partition of the designer is 0.0063 and 0.0279 of a hop
  of the stage that runs the design (second 61), so the design of a response of some hundreds of
  partitions is more than a hop's work and its control side is not ready every hop. But by the
  same figures a response of a few tens of partitions is designed within one hop's work".
- **What is so.** 0.0063 and 0.0279 are fractions of a hop of the stage that runs the 2 s
  response. A response of a few tens of partitions is run by a stage whose hop is some twenty
  times lighter.
- **Found by** the arithmetic reviewer (its M1), from the design's own figures: "Hop 128: P 10:
  designer 135780 instructions, a hop of the stage that runs it 45437: 2.99 hops' work" and "Hop
  128: P 30: designer 407340 instructions, a hop of the stage that runs it 102728: 3.97 hops' work".
  And by the evidence reviewer (its N10, a note), counted on the M4F at Hop 512, one path: one
  `from_spec()` is "1.16, 1.92, 3.14, 4.43 and 4.71 hops of the stage that runs the design" at 2, 4,
  10, 32 and 47 partitions.
- *Lead (`count`)*, on the host, Hop 512, one path: "P 1: the designer 65567 instructions, 65567 a
  partition; a hop 104042; 0.63 hops' work"; "P 2: the designer 131062 instructions, 65531 a
  partition; a hop 113832; 1.15 hops' work"; "P 30: the designer 1964922 instructions, 65497 a
  partition; a hop 387578; 5.07 hops' work"; "P 188: the designer 12313132 instructions, 65495 a
  partition; a hop 1932344; 6.37 hops' work". The host's ratio is higher than the M4F's; the kind
  is the same.
- **Correction.** Reword: designing any response of more than one partition is more than a hop of
  its own stage's work, about four to five hops at thirty partitions; whether a design is ready
  every hop is the host's cores' and is not measured. V16's recommendation does not depend on it.
  The second half of its "two ways" should not go to the maintainer as a figure.

**15. The fade's law as 7.2 words it does not fix the bits at D60's hops, and the precedent it
cites computes the gain another way.**
- **What the design says.** 7.2: "`out[n] = old[n] + (new[n] - old[n]) (n + 1) / Hop`, n from 0 to
  Hop - 1 ... the difference, its product and the sum each rounded, in the compiled kernel", and
  "It is the form D67's M24 gave `delay_line`'s crossfade, `a + g (b - a)` and exactly `b` on the
  last frame."
- **What is so.** Three roundings are named and there are four where `Hop` is no power of two: the
  weight is itself rounded. The sketch's kernel divides every frame, `w = (n + 1) / length`. The
  formula as printed reads as well as the product divided by `Hop`. And `delay_line`, the
  precedent cited, makes its gain a third way, `g = k (1/L)`. At a power of two all three are the
  same bits; at D60's hops they are not.
- **Found by** the arithmetic reviewer (its M2): "float Hop 480: 448 of 480 weights (n + 1) / Hop
  are not exact; 314 differ from (n + 1) (1 / Hop); the last weight is 1: yes and yes".
- *Lead (`fade`)*, against the author's kernel: "float Hop 480: 448 of 480 weights (n + 1) / Hop
  are not exact, 314 differ from (n + 1)(1 / Hop); of 96000 faded values the kernel's differ from
  old + (new - old) w in 0, from old + ((new - old)(n + 1)) / Hop in 19366, from old + (new - old)
  g, g = (n + 1)(1 / Hop), in 33735"; at Hop 64 and 256, 0 in all three. *Lead (`library`)*,
  `delay_line.h`: "12:/// calls whose time differs is faded to: frame `k` of a fade of `L` writes
  `a + g (b - a)`, `g = k (1/L)` from the".
- **Correction.** Say which. The maintainer's (Q4).

**16. N10 and V15 leave out the house's own form of a change's length, a number of the design
whose 0 jumps.**
- **What the design says.** 7.2: "It is one hop long and no other length is offered (N10)." V15:
  "`Change`, a template argument: a step, the default, or a linear fade of one hop", its
  alternatives an equal-power law and "a fade always".
- **What is so.** Every other stage of the library that changes over time carries the length in
  its design, 0 for none: `gain.h:72`, `mix.h:88`, `ramped_biquad.h:82`, `svf_design.h:206`,
  `delay_line.h:241`, `feedback_delay.h` and `multitap.h:195`. A fade of whole hops in the design,
  0 a step, is the alternative the house's precedent suggests, and V15 does not name it.
- **Found by** the conformance reviewer (its m11), by reading. The lead read it and ran nothing.
- **Correction.** Add it to V15 with its cost: both designs summed over every faded hop, the
  second set of partial sums in every state, the tail. Move N10 there (Q5).

### Section 8

**17. A response replaced in the zero-latency composition is of two responses for `Hop` - 1 to 2
`Hop` - 2 frames, not "up to a hop", and for a hop more where the stage fades.**
- **What the design says.** Section 8: "One thing more is reasoned and not run: a response
  replaced in that composition is replaced in two stages, the head `fir` taking its design at the
  next call and the partitioned part at the next hop's first frame, so for up to a hop the two
  halves are of different responses."
- **What is so.** The reasoning leaves out `steady`'s `Hop` - 1 frames. The head changes at the
  frame the design is set; the partitioned part takes the design up at the next hop's first frame,
  and what it then makes leaves `steady` `Hop` - 1 frames later.
- **Found by** the behaviour reviewer (its finding 3), with the composition in one chain over the
  third sketch's stage: "Hop 64, step, set 37 frames into a hop (frame 1317): the output is
  neither response's in 90 frames, frame 1317 to 1406 (the set + 0 to + 89), which is 1.41 hops".
- *Lead (`zero`)*, the lead's own program, the direct sum in `long double`: "Hop 64, step, both
  designs set 37 frames into a hop (frame 1317): the sum is neither whole response's in 90 frames,
  1317 to 1406 (the set + 0 to + 89), 1.41 hops; 0 frames past them are not the new response's";
  "Hop 256, step, ... in 474 frames, 5157 to 5630 (the set + 0 to + 473), 1.85 hops"; "Hop 64,
  fade, ... in 153 frames, 1317 to 1469 (the set + 0 to + 152), 2.39 hops". 90 is (64 - 37) + 63.
  It stands, to the frame.
- **Correction.** Reword the sentence with the two bounds and say it was run. One sentence more:
  through an exchange this composition has two stages that take a design, so the caller carries
  both designs as one `T` and gives `take_into` an object of his own that sets both and answers
  `settled` for the partitioned one. Nobody built that.

### The sources

**18. A search the design says it did not make finds two patents, both listed as expired; and
Gardner's paper is the source of section 8's composition.**
- **What the design says.** 2.2: "What is not done: W. G. Gardner, 'Efficient Convolution without
  Input-Output Delay', Journal of the Audio Engineering Society 43(3), 1995." 17: "It made no
  search for patents ... The non-uniform form, which it does not build, would need a search in a
  design of its own."
- **What is so.**
  - Gardner's abstract, as the AES E-Library gives it, proposes a hybrid of a direct form and FFT
    convolution with no delay. Section 8's composition, the first `Hop` - 1 taps direct and the
    rest in an FFT stage behind `Hop` - 1 frames, summed, is that hybrid at its smallest, with one
    FFT size.
  - US 5,502,747, "Method and apparatus for filtering an electronic environment with improved
    accuracy and efficiency and short flow-through delay", granted 1996-03-26, listed "Expired -
    Lifetime" by Google Patents.
  - US 6,625,629 B1, "System and method for signal processing using an improved convolution
    technique", granted 2003-09-23, listed "Expired - Lifetime" there.
- **Found by** the behaviour reviewer (its finding 5); the lead fetched the two pages by number.
  It stands as a listing.
- **Correction.** Cite Gardner in 2.2 for section 8's composition. Record the two patents with
  their dates, as `caller_storage.md:120` records US 5,781,461. Reword 17, which says no search was
  made. What reading they need is the maintainer's (Q7).
- **Cut on 2026-12-25**, by the maintainer's answer of the 24th that the repository names a patent
  by its number, title, date and listed status alone: what this finding had said besides of the
  two. Nothing else of this record has changed but the three sentences elsewhere that spoke of it.

**19. Five works are cited and none was read; the house's practice is the other way, and the draft
makes the reading a step of the first pull request and not a question.**
- **What the design says.** 2.2: "None of the five works cited above was read for this draft: each
  is cited from its bibliographic record". Section 15: "The five works of section 2.2 are read
  before its code is written". Section 17: "It made no search for patents."
- **What is so.** `docs/design/key.md:128`: "Each source was read before it is cited, and one that
  was not read is not cited." `docs/design/oscillator.md:130` marks each entry whose text was not
  read. The draft is candid, and section 16 has a stop for it; but a design decided and numbered
  would rest on five unread works and no search, which is the maintainer's to accept.
- **Found by** the conformance reviewer (its m13), by reading. The behaviour reviewer confirmed
  four of the five bibliographic records (Stockham 1966, AFIPS vol. 28, pp. 229 to 233; Kulp, AES
  85th Convention, paper 2694; Wefers, Logos 2015; Gardner, JAES 43(3), pp. 127 to 136) and could
  not confirm that Kulp's paper holds a uniform partition over a history of input spectra: it is
  behind the AES E-Library's wall.
- **Correction.** The maintainer's (Q7).

### The plan, the contracts and the words

**20. Section 11's list of what the fourth place rewords stops at three sentences of `PLAN.md`.**
- **What the design says.** Section 11: "The three sentences of `PLAN.md` that list a junction, a
  mailbox and a queue follow: the cores that need lock-free atomics, the assumptions of use, and
  the summary of AOU-001."
- **What is so.** `grep -n 'mailbox' PLAN.md | grep -i queue` gives, besides D19 (73), D44 (76)
  and those three (672, 743, 1044): the charter's "In:" list (143), section 6's title (603), the
  sanitizers (927 and 933), the memory orders (1063), 11.2's rule 6 (1660) and 11.3's table
  (1691). Outside `PLAN.md`, by the reviewer's reading: the opening line of `README.md:10` and of
  `CLAUDE.md`, `table_view.h:13` and `:44`, and `mailbox.h:46-48`'s message, whose opening
  `tests/compile_fail/mailbox_holds_view.cpp` pins. `midi.md` section 8 named every such place for
  the queue, each with its pull request; this section names no pull request for any rewording.
- **Found by** the conformance reviewer (its m3).
- *Lead (`library`)*, among the lines: "143:and the test signals among them (D55); junctions;
  mailboxes; queues and their frame clock, with MIDI's"; "603:## 6. Junctions, analyzers,
  mailboxes, queues and generators"; "1691:| Threads and clocks | Two call sites that cannot share
  a lock | Junctions, mailboxes and queues |".
- **Correction.** Complete the list, and give each rewording its pull request.

**21. The new assumptions of use are under-listed.**
- **What the design says.** 10.1: "section 5.4's rule is an assumption of use, numbered when it
  lands, and AOU-001 and AOU-004 name the exchange". Section 11 adds AOU-018.
- **What is so.** The draft's own text has at least five more promises that nothing refuses: N17,
  where the first design is; V16, no `release()` of the caller's ahead of the run; N18, `reset()`
  with neither side running; 3.12, generations fewer than 2^31 posts apart; N33, `settled(state)`
  of a reset state alone; and 4.1, the taps live through the designer's call. `docs/assumptions.md`
  has a row for each promise of this kind the library already asks (AOU-013, AOU-019, AOU-021 and
  AOU-023), and `midi.md` section 8 named each new one.
- **Found by** the conformance reviewer (its m4), by reading. The audit adds three: from finding
  1, that the stage asked holds the design last taken, which a restart that makes the chain again
  must keep by resetting the exchange and the helper, and that a configuration an exchange serves
  has one state or every state of it is asked; from finding 4, that a design of a slot is posted
  by the helper alone.
- **Correction.** List each as a new assumption in 10.1 and section 11, with whether anything
  checks it.

**22. R6 asks to reverse a rule D67's design decided and a compile-fail case pins, and cites
neither.**
- **What the design says.** R6: "`backing<Name>(values)` is refused where the name is the holder's
  (together 65). Should a holder's name bind the backing of the stage it holds? CAT-NAMED-002 has
  a name hide what its stage holds, and this asks the other direction of it."
- **What is so.** The refusal is not a gap the sketch found; it is D67's decided rule, one rule
  for backings and controls.
- **Found by** the conformance reviewer (its m5).
- *Lead (`library`)*, `docs/design/caller_storage.md`: "302:A name on a holder does not name the
  backings inside it: `backing<A>` over"; `requirements/chain.sdoc`: "403:it names the stage by
  its type or its own name, not a holder's"; and "tests/compile_fail/backing_names_holder.cpp" is
  there.
- **Correction.** Word R6 as a request to reopen that rule, citing `caller_storage.md` 3.6 and
  CAT-CHAIN-026, and say that a control would have to follow or the one rule becomes two.

**23. The new words collide with senses the pages already have, and the proposed glossary rows do
not tell them apart.**
- **What the design says.** Section 11's rows: *partition*, *path*, *term*, *spread*, *exchange*,
  *generation*, *slot*, *settled*, *taken up*, *release*, *share*; N30's names `release`,
  `acquire`, `take`, `taken`.
- **What is so.**
  - *release* and *acquire* are the memory orders' names on the lock-free types' pages
    (`docs/contracts/queue.md:33-34` and `78-83`, `requirements/mailbox.sdoc:32-34`), and
    *acquire* has no proposed row.
  - *exchange* is what a post does to the middle slot (`mailbox.sdoc:32`, `mailbox.h:63` and
    `74`). V12 admits the event's sense only.
  - *slot* is also the queue's and the frame clock's.
  - *share* has two senses in the draft itself: the terms due on a call (lines 392 to 429) and the
    worst callback of a spread hop (line 856). It is a manifest argument in `c_abi.md` besides.
  - *taken*, by `take()`, stands beside *taken up*, by the stage at a hop's first frame.
  - *frame* is used for one channel's bins, where the glossary's frame of a spectrum is every
    channel's.
  - *ring* and *history* have no row; the glossary's word for frames kept on a backing is *line*.
  - *core* has three senses: a processor, the compiled core, and the exchange's "core of its own".
  - *chunk* is never used, though 3.6's "64 at most a call" is `default_chunk` and bears on what a
    callback means for `Spread` inside a chain.
- **Found by** the conformance reviewer (its m8). The behaviour reviewer (its N4) adds that
  `release()` and `released()` invite the reading "g is released, so g's table is free", which
  reads a table being written after 5 steps of its model.
- *Lead (`library`):* "the design's lines that name a size function or a chunk: 0 and 0"; the rest
  by reading.
- **Correction.** Rows that tell each pair apart, or other names where a row cannot (Q11).

**24. The issue asks for the partitions' spectra as backings; the draft departs in a body
paragraph and puts no question or note for it.**
- **What the design says.** 4.1: "The issue words the partitions' spectra as backings, beside the
  history. They are not one here."
- **What is so.** The issue's body, by `gh api repos/tap/catenae/issues/131 --jq .body`: "whose
  partitions' spectra and history are backings (D67)". The departure is argued, a backing changing
  only by a reset, and it is what makes R1, V6, 5.4's rule and the whole exchange necessary. It is
  in neither section 12 nor section 13.
- **Found by** the conformance reviewer (its m10); the lead read the issue.
- **Correction.** A V question, with the alternative and its cost (Q12).

## Notes

### The exchange

25. **The guard of 6.2, as worded, stops the stale read and leaves a slot that is never freed**
(the behaviour reviewer's N1). In its model, with generations modulo 8 and the guard at half the
range, slot 0 recorded at generation 0 and four designs of no slot posted, taken and released with
no `acquire()` between, `generation_after` answers "not yet" for ever: "first stuck state: posted
5, released as the control side saw it 4, slots [0: busy gen 0] [1: busy gen 5]". At 2^32 that is
2^31 such posts in a row, which no host reaches and a model at a small modulus will. A helper that
sweeps its slots in `post()` too, or V17's alternative, removes it. Not run again by the lead.

26. **`released()` should carry the sentence that the generation it returns is the one whose
storage is still in use** (the behaviour reviewer's N4; with finding 23). Not run again.

27. **The exchange's argument is about storage outside the mailbox's slots, and CAT-MAILBOX-002 is
worded on the value in the slot** (the behaviour reviewer's N5). The orders suffice
(`mailbox.h:63`, `71` and `74`), but `exchange.sdoc` should state as its own requirement that the
same two release-to-acquire edges order writes and reads of the viewed storage, both ways. Read,
not run.

28. **What the author's two-thread rig does not run** (the behaviour reviewer's N6): a stepping
stage not spread; a stepping stage with the first design in no slot; a design of no slot posted
between slotted ones; callbacks of 0 frames or of more than a hop. The reviewer's rig ran them, 44
PASS in three runs and under the thread sanitizer; 10.1's battery should.

29. **A host that posts designs of no slot faster than a stage settles holds every slotted table**
(the behaviour reviewer's N7). Safe: the slots are held, not handed out. One sentence in 6.2. By
reasoning; no row shows the starvation itself.

30. **In a chain, a name on the bare stage is enough for the call** (the behaviour reviewer's N8).
7.4's "three lines ahead of the call" is true of a stage inside `steady`; bare in a chain it is
one expression. Compiled, not run.

31. **`take_into` over a constant stage fails inside the library's lambda** (the C++ reviewer's
N7), with "discards qualifiers". A `static_assert` in N21's words reads better.

32. **Three things R3's answer should carry** (the C++ reviewer's N5). `scripts/check_slots.py`
follows the slots by the name `m_slots`, and prints "0 use(s)" with exit 0 if the member is
renamed. At `-O0` the factored `mailbox<T>` forwards through three calls that are not inlined,
5,578 bytes of text against 4,957. And the exchange still holds a design with its generation in
one struct, so 6.3's "need not have the wrapper" wants a clause.

### The stage as C++

33. **`steady` already runs a stage of unlike ports; only the traits refuse it, and R4 is not a
first sighting** (the C++ reviewer's N1; the conformance reviewer's n2: CAT-MULTITAP-011 states
the same limit on a stage's card). The two do not contradict: `steady` writes the inner stage's
burst into its own FIFO, and also says `is_in_place = true` whatever it holds. *Lead (`steady`):*
"steady<stage of 1 by 2>, run bare in calls of 37, 1, 64 and 129 frames: 0 of 3736 values differ
from the bare stage's 63 frames later; steady<...>::is_in_place is 1". So R4's answer may be one
constant in `steady.h`, and R4 should cite CAT-MULTITAP-011.

34. **The reset's `st = state{}` is a temporary of the whole state under Clang at `-O0`** (the C++
reviewer's N2): 24,920 bytes of frame for the 2 by 2 stage at Hop 512, faded and spread over 448.
A state here grows with the hop, so the library's stage should bring its members to rest in place.
Not run again.

35. **The configuration with no serial is measured, and more paths fit; the count depends on the
pointer's width** (the C++ reviewer's N3, the evidence reviewer's N7, the arithmetic reviewer's
N-i). 3.11: "not measured; no fewer paths fit". *Lead (`sizes`):* "the configuration, no serial, a
pointer of 8 bytes: 1 by 1 24, 2 by 2 32, 4 by 4 80, 11 by 11 504, 1 by 124 512, 1 by 125 520
bytes". So 124 paths fit where a pointer is 64 bits; the reviewers' 125 where it is 32, on the
M4F, was not run again. The stage's own refusal should be by the count of paths, one number on
every target.

36. **Section 8's 544 bytes is the second sketch's stage** (the C++ reviewer's N4). *Lead
(`sizes`):* "section 8 in double at Hop 64: fir<double, 1, 63, any> 512 bytes; parallel<fir,
steady<stage>, by_caller> 536, the stage with no serial". Still refused; the number moves.

37. **C sees a bin only through a mapping the manifest does not have** (the C++ reviewer's N6): a
struct in `catenae_c_abi.h`, a `c_value` for `complex<float>` and `complex<double>`, the bridge's
`TYPES`, and a conversion of the C struct's pointer for which the header has no deviation today.
Read, not built.

38. **The alternative of V6 builds** (the C++ reviewer's N9): `table_view<T, N = dynamic_extent>`
with a partial specialisation compiles over a copy of `include/` under both compilers at three
standards, and nothing in the library deduces `table_view` without its N. Not run again.

### The arithmetic

39. **A fade to a design of no path ends one frame sooner than (max(P, 1) + 1) Hop - 1** (the
arithmetic reviewer's N-a). *Lead (`tail`):* "fade, Hop 64, the input's last frame frame 0 of its
hop: 6 partitions, then 0 set 0 frames after it: the last frame not zero is 126 after the input's
last; section 3.5's tail of the new configuration is 127, of the old 447"; to 2 partitions, 191 of
a stated 191. The bound holds; if the battery pins it as reached, the number a fade to nothing
reaches is 2 Hop - 2.

40. **Both tails hold for a design set no later than the flush's first frame; one set while the
tail runs out is heard past the new configuration's tail** (the arithmetic reviewer's N-b). *Lead
(`tail`):* "step, Hop 64, the input's last frame frame 3 of its hop: 6 partitions, then 0 set 197
frames after it: the last frame not zero is 252 after the input's last; section 3.5's tail of the
new configuration is 63, of the old 447"; "fade, ... 6 partitions, then 1 set 197 frames after it:
the last frame not zero is 315 after the input's last; section 3.5's tail of the new configuration
is 127, of the old 447". The card's Tail row gains its condition. It is a Limit and not a mend:
the stage cannot cover a running change without state.

41. **A fade between equal outputs is not that output bit for bit where it holds a zero of
negative sign** (the arithmetic reviewer's N-c). *Lead (`fade`):* "a fade of 4 frames between two
outputs that are each -0: the sign bits written are 0 0 0 0". The card says "equal in value, a
zero's sign apart".

42. **Four figures are one draw's and are worded as bounds** (the arithmetic reviewer's N-d). The
own-type table "8 to 13 dB" less accurate is 4 to 14 dB by the taps in the reviewer's draws. The
output "within 3 dB either way" is 0.0 to 3.4 dB worse with the own table and never better. The
bound "by 256 units of the last place at most" is 1,024 in another draw. And the dip of "3.02 dB" is
the law's 3.01 dB at the middle frame between uncorrelated outputs of one power; the measured value
follows their correlation. Not run again.

43. **The `float` floor re the output's peak is highest at one tap and rises with the hop** (the
arithmetic reviewer's N-e): -126.4 dB at one tap, Hop 960. The card states the floor with its
reference and its hop, and the battery measures it at one tap as well as at a long response. Not
run again.

44. **D60's hops end at 7,680 frames, and narrower on a back end or in fixed point** (the
arithmetic reviewer's N-f, the conformance reviewer's n4). 3.1: "`Hop` is even, at most 32,768 ...
the powers of two, and D60's lengths". *Lead (`sizes`):* "fft_accepts_constant<float>(2 Hop): Hop
480 1, 7680 1, 9600 0, 15360 0, 32768 1, 65536 0; fft_accepts_constant<q31>(960) 0". The card's
Hops row says so; N3 and V19 say fixed point cannot take D60's hops. CMSIS-DSP's and vDSP's limits
were read, not run.

45. **The designer's bound on `most_partitions` counts bins, so it admits backings no span on that
core can hold** (the arithmetic reviewer's N-g, by arithmetic: 33,038,209 x 130 values of 8
bytes). Harmless. The card says "a count of values that does not wrap".

46. **What 3.2 says no program prints, a program now prints** (the arithmetic reviewer's N-h): the
design's order is better than newest first in ten of twelve rows, by 0.6 to 6.1 dB, and worse in
two. No recommendation rests on it. And one wording of 3.2, "With one input the two orders are the
same": they are the same sums wherever no input after the first has a second partition (the
reviewer's 2 by 2 with a cross path of one partition: 0 of 10,240 values differ). Not run again.

### The port

47. **A port's swap is heard one hop later than tap.convolve~'s** (the behaviour reviewer's N2).
The engine reads which response is live when a partition completes; the design takes one up at a
hop's first frame. Exactly one hop of 256 frames differs, with agreement to 5.3e-7 either side. It
belongs in section 8's paragraph on what a port does itself. Not run again.

48. **What tap.convolve~ has that 2.2 and section 8 leave unnamed** (the behaviour reviewer's N3):
`clear()`, which is the reset, carried to the audio thread by the port; the wrapper's `mix`,
`gain`, `predelay`, `bypass` and `mute`, composed, the dry arm needing the stage's latency beside
it, and not built; and the topology chosen by the buffer's channels, a 2 by 2 with absent paths,
where one response to both sides is two tables' worth of bins. Read against the clone; not run
again.

### The evidence

49. **"22.1 to 22.2 instructions a bin on the M4F and the M33": the low end is 22.05** (the
evidence reviewer's N1). "22.0 to 22.2".

50. **"Two shares a callback at most" against the design's own "2.000 to 2.001 shares"** (the
evidence reviewer's N2). A Limit worded "twice at most" in instructions fails by 0.1 % even
aligned.

51. **Two denominators are called a share** (the evidence reviewer's N3): second 57 divides by the
step stage's row, third T8 by the fade stage's own.

52. **second 54's "to the instruction" is the worst callback's on four keys and the total's on
three** (the evidence reviewer's N4).

53. **One shape, two figures: 0.999 (first 17) and 0.996 (second 59)** (the evidence reviewer's
N5). Name the header beside each, or quote one.

54. **V8's "96.3 % to 99.6 %" is the M4F's** (the evidence reviewer's N6); the host's is 95.1 % to
99.5 %.

55. **The third sketch counted no stage that is not spread; counted, nothing changes** (the
evidence reviewer's N8): within 6 instructions of the second sketch's, a step set every hop to the
instruction, a fade 1.931 to 1.968. Section 17's item can be struck for Hop 512 at 0.5 s on two
keys. *Lead (`count`):* the third header not spread with nothing set, 553,596 and 2,030,017 on the
lead's workload, beside the reviewer's 553,259 and 2,029,912.

56. **`set_design()`, `take_into()` and `settled()` are outside every counted region** (the
evidence reviewer's N9). The sentence that a design costs "the same wherever in the hop it is
set" is a statement about `run()`, and by the reviewer's reading partly by construction: a design
set before callback 4 or the last is set one hop early, so every counted hop takes one up. A
ratchet row with the three calls inside settles it. Measured by no one.

57. **Section 17's list is nearly complete** (the evidence reviewer's N11). Beyond findings 2, 5
and 14 and notes 55 and 56: the counts at C++20 and 23, which the reviewer measured, 16 of 16 the
same; and the counts under Clang, not measured, where "no compiler but GCC 13 and Clang 18" reads
as if both counted.

### The plan and the words

58. **Section 13 holds items that are the maintainer's by the draft's own test** (the conformance
reviewer's n1): N10 (finding 16); N26, where a table a host filled that fails `from_table()` goes
to the handler and D21 has what can fail return a status; N14, a public type refusing every `T`
that holds no view; N17 and N18 (finding 21); N23, a card that forbids what every measured row
passes; N29 (finding 13); N3, D60's lengths in a second stage. N31 over-reads CAT-STAGE-015, which
does not say "and no other". Of the eight, N10 is Q5's, N17 and N18 become assumptions of use by
finding 21, which the decision accepts or does not, and the other five are Q13's.

59. **R9 raises what the contracts answer** (the conformance reviewer's n3):
`catenae::test_support` carries GoogleTest, and each image linking a handler is `PLAN.md` 3.4's
rule.

60. **The draft never relates its ring to D72's public line** (the conformance reviewer's n5).
`line<float, In * 2 * (Hop + 1)>` over spectra binds and reads; V5 does not mention it, or say why
the ring is laid out an input at a time. Its cost was not measured.

61. **N8's nearer precedent is in the library** (the conformance reviewer's n6):
`fir_design::from_spec(spec, table, workspace)`. The house's name for the third argument is
`workspace`, where the draft writes `scratch`.

62. **The milestone's label and its being a milestone are asserted** (the conformance reviewer's
n7): "the milestone CV". `taps.md`'s H8 had the maintainer choose both. `CV` is free (Q14). The
requirements' prefixes are implied by the file names of 10.1 and not stated.

63. **The card's Limits row (3.1) lists five of 3.12's nine** (the conformance reviewer's n8).

64. **10.3 and CAT-CAPI-005** (the conformance reviewer's n9): "meets the chain's check 73 at
`audit`, as today" against "A wrong call is a status, never the handler". For the C ABI's owner,
section 14. Not run.

65. **V20's last sentence can be filled from `CLAUDE.md`** (the conformance reviewer's n10): CN is
before C9, and CH is inside its freeze.

66. **A `mailbox` refuses the design and the stage, as 4.1 says** (the C++ reviewer's N8; a note
that confirms). *Lead (`cases`):* "case 4, g++-13: refused: error: static assertion failed:
catenae: a mailbox carries a value that owns what it refers to, not one that holds a view". It is
what makes finding 9's spec the odd one.

## What held

- **The linear convolution, the split, `Spread`, 5.2's rule, 7.2's law and `settled()`** (the
  arithmetic reviewer). 31 shapes against the direct sum in `long double`, `float` and `double`,
  1 by 1 to 3 by 2, hops of 2 to 960: "31 rows; 82416 runs; 163894336 values compared by bits;
  15322607 answers of settled()", 0 differing and 0 wrong. A design set before the first call is
  hop 0's; of two in a hop the last alone is heard; the same design set again neither fades nor
  unsettles; and acting on `settled()` is safe on one thread. An engine and a designer written
  from 3.2's and 4.3's words give the sketch's bits in 15 rows. One partition is `fft_fir` bit for
  bit with the double designer's table. A value not finite spoils exactly the hops 3.8 says. The
  tails hold as bounds over 16,900 rows. `share_due` agrees with the closed form over 43,017,429
  triples. *Lead:* `tail` reaches the stated 191 exactly and never passes a bound for a design set
  no later than the input's last frame; `v10` and `states` compare by bits against stages of their
  own.
- **The protocol as worded** (the behaviour reviewer). Its own model: 48, 40 and 6 rows PASS, no
  stale read, no state where the control side is left without a slot, through the wrap; what the
  document says fails does. Every figure of 7.4's table from a simulator of its own. The author's
  `two_threads3` 18 PASS plain and under the thread sanitizer. Its own rig over the author's
  headers, 44 PASS in three runs and under the sanitizer. The sketch's exchange is what the
  document describes, member for member. *Lead (`threads`):* 18 PASS, 0 FAIL in four runs; *lead
  (`states`):* 7.4's callback is sound on one thread, a step and a fade.
- **The counts** (the evidence reviewer). The third sketch's 16 workloads and 46 of the second's,
  on the host and the M4F, 0 fields differing from the records. The exchange's table on the M4F
  digit for digit. The contraction policy is the ratchet's. Every ratio is within one header.
  Every program cited as passing passes and each cited as failing fails as its README says. 397 of
  449 numbers were found verbatim in outputs, the rest traced or noted. *Lead (`count`):* the
  lead's own workload gives the aligned figures, 1.635 and 1.999 shares faded and 0.137 at 2 s.
- **The types as C++** (the C++ reviewer). Twelve builds under the library's warning sets as
  errors, at C++17, 20 and 23 and both levels. The generic harness, 52 of 52 at both levels under
  the address and undefined-behaviour sanitizers. Every composition 3.9 and 8 name. A complex as a
  `backing_value`; checks 12 and 73 where the design says. The factoring of 6.3 built, no
  instruction of `mailbox<T>` differing, and the exchange over it byte for byte the wrapper's.
  V14's reason. *Lead:* `cases` 2 and 4, an rvalue vector of taps and a mailbox of the design, are
  refused; `zero`, section 8's composition forms and runs; `steady`.
- **Conformance** (the conformance reviewer). Every `CAT-`, D, AOU and DEV the draft cites exists.
  The form, the banner and the budgets pass. The C ABI's `L` is free. `steady` forwards no design,
  which is R5's premise. V3 to V22 each give a recommendation and an alternative with a cost. The
  issue's six asks are each addressed, but the one in finding 24.
- **Section 8's zero-latency composition** holds to -134 dB of the whole response (the behaviour
  reviewer), and the port: `steady{stage} | delay<float, 2, 1>` is tap.convolve~'s own engine to
  5.34e-07.

## Not checked

- **By anyone**, the reviewers' own lists joined:
  - MSVC and AppleClang in every respect; Hexagon; the M33 and the M55 beyond reading their
    records; waf and the amalgamation; Clang's sanitizers (every sanitizer run is g++-13's);
  - a back end that takes scratch (CMSIS-DSP, vDSP); fixed point, which has no sketch;
  - memory orders weaker than x86-64's, and the Cortex-M interrupt rig for `take_into`; two
    control threads, or two callers on the audio side; the function form of `take_into`;
  - the exchange's `reset()` in mid-fade; V13's second course, and an exchange as a configuration
    and a state over plain words;
  - three options of the choices below, as built things: the call over every state as an overload
    and between two threads (the lead wrote it out on one thread, finding 1); a generation carried
    in the design; a boundary check of what is bound; a fade of several hops;
  - the cost of `set_design()`, `take_into()` and `settled()` inside a counted callback;
  - a callback whose length varies; callbacks of 441 frames; a callback begun inside a hop on the
    second sketch's header, at Hop 128, or on the M33 and the M55; Hop 480 on the M4F; counts
    under Clang;
  - the stage's own refusal of a matrix past 512 bytes and V10's check inside the stage, which no
    sketch builds; `planar_section`, `oversample`, `feeding` and `fed_by` refusing the stage's
    backing, and a generator's refusal; `stage_state<Stage>` through `steady`;
  - the source checks and the trace over headers in the library's form, which the sketches' are
    not in;
  - the tails through a chain's `flush`: the arithmetic reviewer's are of the bare stage fed
    zeros; hops past 1,024 in the stage, responses past 200 partitions against the direct sum,
    `In` or `Out` past 3, and every `Spread` between 0 and the hop past Hop 20; the designer's
    statuses beyond three refusals, what a refused call has written, and the wrap where a size is
    32 bits; the step's and the fade's levels in `double`, over a matrix, or on a signal other
    than pink noise; `from_table()` over the very table `fft_fir_design::from_taps` wrote;
  - the zero-latency composition through an exchange, in `double` and over a matrix; the wet and
    dry composition of a port, and the Max object's wrapper, known from TapTools' book alone;
  - the C ABI's `L` row and a `B` row of bins, built; today's C ABI at the audit level (note 64);
  - 80 of the second sketch's 126 workloads and the first sketch's 90, whose records were read
    and not recounted; `second/mutants.sh`, the exchange's threaded mutants and the first
    sketch's build at the audit level; check 4's accuracy figures and check 2's model, read and
    not run again; the bytes of tables and backings in 3.11, traced to the READMEs and to no
    board;
  - what Kulp's paper contains; Oppenheim and Schafer's section number; the two patents
    themselves, any other patent, any other jurisdiction;
  - N11's last frame written as `new[n]`, which is not built.
- **The lead did not run again:**
  - any count on the M4F: the evidence reviewer's figures there for callbacks begun inside a hop,
    the C++ reviewer's 28,224 bytes and the sizes where a pointer is 32 bits;
  - the behaviour reviewer's model and its thread-sanitizer runs of the four mistakes, which the
    lead ran on one thread;
  - the guard's stuck state (note 25);
  - the C++ reviewer's warning-set builds, harness runs, factoring, `-O0` frames, V6's alternative
    and V10 in a constant expression;
  - the conformance reviewer's readings beyond the `grep`s of `library`;
  - the arithmetic reviewer's 82,416 runs and its notes N-d, N-e, N-g and N-h;
  - the port against TapTools' engine;
  - the evidence reviewer's recount of the records and its notes N1 to N6.
- The lead's counts are of its own workload on the host under callgrind, not the ratchet's. Each
  ratio is within 0.003 of the evidence reviewer's host figure for it.

## What is the maintainer's

Each choice comes with its options, what each costs on the evidence, and the audit's
recommendation. None is acted on in this change. The draft's own questions are V3 to V22 and R1 to
R9, so these are numbered from Q1.

| | Choice | Options and what each costs | Recommended |
|---|---|---|---|
| Q1 | **What refuses a `take_into` whose conditions do not hold** (1). It amends V16's call and N24. | (a) Words alone: two assumptions of use and a battery row on the sanitizer leg; costs nothing and refuses nothing. (b) `take_into(stage, state...)` over every state through the configuration, releasing only when all have settled; one overload, and it closes the one case that is a legitimate use. Written out from the exchange's own `release()` and `take()` it is sound on one thread, a step and a fade (lead, `states`); the overload itself, and two threads, are built by no one. (c) A generation carried in the design, compared with `taken()` at audit, which section 17 lists as not examined; no byte of a design at 1 by 1 and 8 at 2 by 2 where a pointer is 64 bits (lead, `sizes`: "the mirror with a generation of 32 bits 24 and 40" against 24 and 32), and it makes the copy and the direct set an audit failure; built by no one. | (a) and (b). (c) only if the audit level is to see the copy and the direct set. |
| Q2 | **What the card promises of the worst callback** (2). It rewords what V8 buys. | (a) Word it: the figures are for callbacks begun on a hop's first frame. With no design set, a host at Hop 512 whose callbacks of 64 frames begin 63 frames into a hop gets 0.19 to 0.31 of the hop where the page says 0.14 to 0.19; one at Hop 480 in callbacks of 64 gets 0.21 to 0.29 at 0.5 s; one at Hop 512 in callbacks of 480 frames gets 0.97 to 1.003, the whole hop (lead, `count`). Costs nothing and promises nothing. (b) Weigh the completing call's fixed part in the share, which 3.6 names as "not built; a later change could do it and move no bit"; unmeasured, and it may need the callback's length told. (c) State the Limit over every alignment, the completing call plus one share of sums, and nothing where a callback is half the hop or more; costs the headline figure. | (c), with (a)'s wording and a ratchet row begun inside a hop; (b) left as the later change 3.6 already names. |
| Q3 | **V10** (3). | (a) The precedent: no check at the boundary level, code 73 at audit as CAT-CHECK-002 already words it, the clamp and the Limit on the card; a bare stage at boundary is cut with nothing said, and a spec that leaves the bound out runs exact where it is shorter than the binding. (b) A boundary check that compares what is bound, with the spec's bound a number a host must write wherever designs are replaced: no 0 that means "the longest path's own", so N12 goes, V22's `partitioned_fir_spec{}` is still made and is silence bound for no partition, and the designer refuses the omission off the audio thread. It is the first setter that can fail, so D37's row, `PLAN.md` 3.2 and 9.2, `stage.md`, CAT-CHAIN-028's rationale and the guide's sentence are reworded and V10 answers to D21; the route by assignment stays open; built by no one. (c) The check as drafted; it refuses pairs the binding holds, and stops the callback for a spec that left the bound out. | (a). Not (c). The draft already has every spec carry the bound; under (a) the card says what leaving it out does. |
| Q4 | **The fade's weight** (15). | (a) `w = (n + 1) / Hop` rounded, the sketch's bits; `Hop` divisions a faded hop an output. (b) `g = (n + 1)(1 / Hop)`, `delay_line`'s form, a multiply; other bits at D60's hops (33,735 of 96,000 values at Hop 480 in `float`) and the same at a power of two. | (b): one form across the library and no division a frame; the sketch's bits are throwaway. |
| Q5 | **The fade's length** (16), with V15 and N10. | (a) One hop, `Change` a template argument, as V15 recommends. (b) A count of hops in the design, 0 a step, the house's form. `Change` leaves the stage's type; every state then holds the design faded from, and every state that spreads the second set of partial sums: 1,112 against 1,080 bytes not spread and 3,256 against 2,160 spread over 48 frames, at 2 by 2, Hop 64 (lead, `sizes`, and the draft's 3.11). Both designs are summed over every faded hop. Built and measured by no one. | (a), with (b) named in V15 and N10 moved there. |
| Q6 | **R3 unanswered** (6). | (a) R3 is a need of the second pull request, as R7 is, and nothing lands over the wrapper; the C++ reviewer built the factoring, and no instruction of `mailbox<T>` moves. (b) The wrapper as an accepted interim, with a recorded deviation. | (a). |
| Q7 | **The sources** (18, 19). | (a) Decide with the five works unread and section 16's stop: a decision numbered over works no one read, where `key.md` has "one that was not read is not cited". (b) Have them read before the design is decided and numbered, as `key.md` did; Kulp's paper is behind the AES E-Library's wall. Either way: cite Gardner for section 8, and record US 5,502,747 and US 6,625,629 with their dates. What reading they need is his. | (b), and the two patents recorded now. |
| Q8 | **A spec that holds views** (9). | (a) Keep the spec a view: `holds_view` true, the rvalue overloads deleted, the card says so. (b) No spec holds a view: the taps pass beside the spec, as the table does, `from_spec(spec, taps, table, scratch)`; N31's `with_response(i, o, taps)` goes and V22's `partitioned_fir_spec{}` stays silence. It departs from no requirement and no decision: CAT-STAGE-017 has `from_spec()` take "the designer's arguments", and D64's own example takes a spec and a workspace (lead, `library`). | (a). |
| Q9 | **Where the designer lives** (10). It replaces 10.4's two units and section 15's "the kernel and the designer in the compiled core". | (a) A header template, as measured and as `fft_fir`'s; one compiled unit. It is compiled under each consumer's flags, and its tables are the same bits at either contraction (lead, `contract`). (b) A compiled designer; 5,056 bytes more on the M4F in an image of one hop (the C++ reviewer's count), and the mixed path linked at a power-of-two hop. | (a). |
| Q10 | **A way in for read-only storage**, with V6 (11). | A named explicit entry (`over(const T*, n)` or the like) and `operator[]`; or none, and a host with const storage cannot make the view. | The entry. |
| Q11 | **The exchange's names** (23, note 26), which are N30's. | (a) Keep `release`, `released` and `acquire`, with glossary rows that tell them from the memory orders. (b) Other names for those three before C9 freezes them; `retire()` would pair with the `retired(g)` the type already has (the lead's suggestion, measured by nothing). | (b) for the three that share a page with the memory orders; rows for the rest. |
| Q12 | **Spectra as a table the design views, not a backing** (24). | (a) As drafted, and recorded as a departure from the issue's words; it needs R1, V6, 5.4's rule and the exchange. (b) As the issue words it, a second backing: no clause of D37 and no run-time view, and a response then changes only by a reset, which 4.5 measures as heard. It reopens V2, which is settled: V2 has the stage's "design replaced by `set_design()` between calls" and the exchange "first used here", and a response that is a backing is no design's to carry. | (a), recorded as a V. |
| Q13 | **Section 13's items that are choices** (note 58). | Move N26 (the handler or a status for a table a host filled that fails), N14, N23, N3 and N29 (the designer's statuses, finding 13) to section 12 with their alternatives; or leave them as the draft's. | Move them; on N26 a status, by D21. A `constexpr` factory can return one: `delay_line_design::from_spec()` does, and a test holds one in a constant (lead, `library`). |
| Q14 | **The milestone and its label** (note 62). | `CV`, or another; a milestone, or pull requests under one that exists. | His; `CV` is free. |

The rest are corrections the design document owes without a choice:
- the helper's post of a held design (4), the three-slot count (5) and R7's three questions (7);
- a constant design's limit (8), the public surface (12) and the statuses (13);
- the designer's work against its own stage's hop (14);
- section 8's two bounds (17);
- section 11's list (20), the assumptions (21) and R6's wording (22);
- the rewordings in findings 1, 2 and 3 that hold under any answer;
- every note's rewording (25 to 66).

## What this does to the plan

Nothing in V1 or V2 moves by any answer the audit recommends, and the five pull requests of
section 15 stand in their order; Q12's other answer would reopen V2. What each waits on, after
this audit:

- **The decision itself** waits on Q7, the sources, and takes Q12 as a V of its own, Q13's items
  moved to section 12, and Q14.
- **The first, the run-time view and the stage,** needs Q3, Q8 to Q10 and Q12 answered, and of Q5
  whether `Change` is an argument, as section 15 asks of V15; Q1 too if its third option is
  taken, which puts a member in the design. It needs the surface of finding 12 written down
  before its card is written, and finding 8's Limit is of the same pull request's factory (4.6).
  Its card's figures for `Spread` are worded by Q2, and its ratchet needs a row
  whose callbacks begin inside a hop. The tail's condition (notes 39 and 40), the hops (note 44)
  and the statuses (13) go into the same card.
- **The second, the exchange,** needs Q1, Q6 and Q11, the three questions of finding 7 and the
  assumptions of finding 21; the helper's rule for a held design (4) and the count's wording (5)
  go into its page, and the rows note 28 lists into its battery. Under Q6's first answer it waits
  on R3 and is not built over the wrapper.
- **The third, the fade and the stage through the exchange,** needs Q4 and the rest of Q5, and
  carries Q1's answer into the call and the row of two states into its battery.
- **The fourth, the pages,** takes section 8's sentence as run (17), Gardner's citation and the
  two patents (18), what a port meets (notes 47 and 48) and the C ABI's mapping of a bin (note
  37).
- **The fifth, fixed point,** is as V19 leaves it, with note 44's sentence that it cannot take
  D60's hops.

No finding is of the library as it stands, and nothing here touches `main`.
