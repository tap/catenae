<!-- Copyright 2026 Timothy Place -->

# The filter bank and the band meter

Throwaway evidence for the multiband design (`docs/sketches/multiband`), part "bank": the band-pass
filter bank and the meter a real-time analyzer reads, on the seam's band lists and state-variable
sections. Nothing here is library code, and nothing is copied from it unread.

| File | What it is |
|---|---|
| `include/sketch/filter_bank.h` | `filter_bank<S, Ch, Bands, Sections = 1, Redesign = redesign::steps>`, its spec, its table, its design and the ramping form's |
| `include/sketch/band_meter.h` | `band_meter<S, Ch, Bands, Sections = 1, Hop = 480, Channels = each>`, an analyzer, with its spec and design |
| `bank/filter_bank_design.cpp` | the compiled designer, in `float` and in `double`, and the meter's coefficient |
| `bank/test_filter_bank.cpp`, `test_filter_bank_ramp.cpp`, `test_held_edge.cpp`, `test_band_meter.cpp`, `bank_support.h` | the tests |
| `bank/refusals/` | the sources that must not compile, each with the words it must be refused in |
| `bank/sizes.cpp`, `shapes.cpp`, `float_probe.cpp`, `host_thread.h` | programs: the bytes, the shapes a workload takes, the image the link-stage gate reads |
| `bank/contracted.cpp` | a program: a band against `svf` where the compiler may fuse a multiply and an add |
| `bank/workload.cpp`, `ramp_workload.cpp`, `cost.py` | the counted rows, a frame of the bank, a table taken on the audio thread and a table made by the designer at three shapes; the ramping form's rows and the ways a new design is noticed; and the script that divides them |
| `bank/motion.cpp`, `motion.sh` | a program: a band that moves under a tone, by the ramp's length, beside the model's rows |
| `bank/between.cpp`, `between.sh` | a program: how loud a band is on the straight way between two designs, over every band the designer accepts, and on the way through designs between |
| `bank/small.sh`, `small.py` | the counts at `MinSizeRel`, with the band's two functions inlined and with them left to the compiler |
| `bank/mailbox_words.patch`, `mailbox_words.sh` | the words catenae's mailbox and its view would say of a table that crosses whole, over a copy of the library, and the script that checks them |
| `bank/list_bits.cpp`, `same_bits.sh` | the words every list and rate is given, and three sharp bands past 0.49 of the rate, against an earlier commit's |
| `bank/prove.sh`, `mutants.py` | the record's two scripts |
| `bank/out/` | what they wrote |

Of `catenae::detail` the two headers name `svf_damped`, `svf_finite`, `k_svf_max_ramp_frames`,
`k_audit_level`, `power_db` and `reading_t`, with the seam's names (`sketch/nodes.h` lists its own). The
library would have to offer these, or the bank be written inside it. `flush_to_zero_as_stated` was among
them, and is `catenae::`'s since, where the two headers name it.

## Commands

Every command is run from `docs/sketches/multiband`. The settings are `build.sh`'s (the sketch's
`README.md`): the trees go under `SKETCH_BUILD` or `-B DIR`, and `GTEST_SOURCE` names a GoogleTest
checkout where none can be fetched.

```sh
./build.sh bank                                   # g++, boundary: build, then the tests, the programs, the refusals
LEVEL=audit CXX=clang++-18 ./build.sh bank        # the other level, the other compiler
KEY=m4f ./build.sh bank                           # a board under qemu-system-arm

bank/prove.sh host                                # both compilers at both levels, recorded: bank/out/proof-host.txt,
                                                  # tests-host-<compiler>-<level>.txt, sizes-host.txt, shapes-host.txt,
                                                  # contracted-host.txt, sanitized.txt, refusals-host.txt; FRESH=1 builds each
                                                  # tree from nothing
BOARD_TESTS=1 bank/prove.sh m4-softfp m4f m33 m55 # each board: bank/out/proof-<board>.txt,
                                                  # tests-<board>-boundary.txt, sizes-<board>.txt, shapes-<board>.txt
LEVEL=audit KEY=m4f RECORD=1 ./build.sh bank      # a board at audit: bank/out/tests-m4f-audit.txt (and m55)
python3 bank/mutants.py                           # every mutant, one at a time: bank/out/mutants.txt
python3 bank/mutants.py [--merge] NAME...         # some of them, printed, and with --merge put into the record

./count.sh bank                                   # the counted rows on the host: bank/out/icount-host.txt, .json
PLUGIN=/path/to/insn_count.so ./count.sh bank m4f # and on a board under QEMU's counting plugin (m4-softfp, m33, m55)
python3 bank/cost.py host                         # what they come to: bank/out/cost-host.txt (and each board)

model/run.sh q9_bank_motion && bank/motion.sh     # a band that moves, model and stage: bank/out/motion.txt
bank/between.sh                                   # the way between two designs: bank/out/between.txt, three quarters of an hour
bank/small.sh host m4-softfp m4f m33 m55          # the counts at MinSizeRel, after ./count.sh's: bank/out/small.txt
bank/mailbox_words.sh                             # the mailbox's words over a copy: bank/out/mailbox_words.txt
bank/same_bits.sh [COMMIT]                        # every design's words beside COMMIT's (07e11a7): bank/out/same_bits.txt
```

Every number below is a line of a file in `bank/out/`, named where it is quoted. The tests' lines
open `[ bank ]` and a word (`response:`, `tail:`, `ballistics:`), and are the same text in all four
host trees (`cmp bank/out/tests-host-g++-boundary.txt bank/out/tests-host-clang++-18-audit.txt`, and
the other two).

What was run: g++ 13.3.0 and clang++ 18.1.3 on x86-64 at `boundary` and `audit`, 237 CTest tests in
each of the four trees (208 of them the image's own), each compiler again under catenae's own
warning sets as errors (`STRICT=1`, built and not run), and the image under g++'s address and
undefined-behaviour sanitizers at `audit` (`bank/out/sanitized.txt`); arm-none-eabi-g++ 13.2.1 under
QEMU for the Cortex-M4 without a floating-point unit, the M4F, the M33 and the M55 at `boundary`, and
the M4F and the M55 at `audit`, 194 of the image's tests; and the counted rows on the host and the
four boards. Not run: Hexagon (there is no Hexagon toolchain on the machine this was written on, and
nothing here estimates it), C++20 and 23, MSVC, AppleClang, and the counts of the bank's and the
meter's own shapes, which are the counts' part.

## What was built

`filter_bank<S, Ch, Bands, Sections, Redesign>` reads `port<S, Ch>` and writes
`port<S, Bands * Ch>`, band b's channel c at `b * Ch + c`. A band is a Butterworth band-pass of
order `2 * Sections` (1 to 4 sections), each section one of the seam's state-variable sections read
at its band node and scaled by a mix of its own, so the band's peak is 0 dB. It is an analysis bank:
the bands overlap as Butterworth skirts do and do not sum to the input. It is in `float` and
`double`; a fixed-point type is refused by name.

A band is a centre and a Q, a row of the seam's list. `band_fit` says how the two are read:

- `edges`, the default, an RTA's. The two -3 dB edges are the two frequencies whose geometric mean
  is the centre and whose difference is the centre over Q, each taken through the tangent, so the
  edges are where they are asked at any rate. They are the list's, what `band_edges()` returns, where
  the list's centres are evenly spaced in their logarithms, as the standard lists' and a spaced one's
  are. A band is a centre and one Q, so its edges are even in ratio about its centre, and an uneven
  list's are not: of centres at 100, 200, 1,000 and 4,000 Hz the list's edges of 200 Hz are 141.4 and
  447.2 Hz and the band is -3 dB at 98.9 and 404.6, as wide as the list has it and to one side
  (`uneven:`, `bank.an_uneven_list_s_bands_do_not_meet_at_its_edges`). Bands that are to meet at an
  uneven list's edges would need a spec that carries edges, which nothing asks for.
- `centre`, a vocoder's. The peak is on the centre and the Q is the prototype's (`g0 = tan(pi fc)`,
  `d = 1 / Q`), at one section the cookbook's band-pass of 0 dB peak.

Either way the sections follow from the Butterworth prototype's poles by the analogue low-pass to
band-pass map, `s -> (s^2 + 1) / (d s)`, and then the bilinear map (Oppenheim and Schafer,
"Discrete-Time Signal Processing", 7.2, has the prototype and the bilinear map; its table of
transformations is the digital filter's, in z, and not this one). Within a band the real pole's
section is first, then each pair's two, the lower corner before the upper, the pairs from the most
damped to the least; a test pins the order.

`Redesign` is the seam's one enum, the argument the crossover takes (MB5). `redesign::steps` is the
default (MB52): the state is the sections' memory and nothing else, rests at zero, and
`set_design()` is an assignment (MB6). `redesign::ramps` is the ramping form, below.

An upper edge past 0.49 of the rate is held there, by `edges` alone (MB57): see "The held edge".

`band_meter<S, Ch, Bands, Sections, Hop, Channels>` is an analyzer. It holds the static bank's
design and memory, runs the bank's own kernel, and keeps for each band and channel a mean square
with exponential time weighting, `m += (y^2 - m) a`, `a = 1 - exp(-1 / T)`, T in frames. Its result
is `std::array<S, Bands * Lanes>`, taken every `Hop` frames; `Channels` is `each` (a level a band
and a channel) or `summed` (a band's levels added over the channels). `catenae::tap` holds it in a
chain.

## The ramping form

`filter_bank<S, Ch, Bands, Sections, redesign::ramps>` is configured by a
`ramped_filter_bank_design<S, Bands, Sections>`: the static form's design as it is, `filter`, and
`ramp_frames`, 0 to 2^24. The length is always written. The forms are

```cpp
using bank_t = sketch::filter_bank<float, 2, 10, 1, sketch::redesign::ramps>;
using wide_t = sketch::filter_bank<float, 2, 31, 3, sketch::redesign::ramps>;
auto bank    = bank_t::from_spec(spec, 480);                         // by value
auto wide    = wide_t::from_spec(spec, table, 480);                  // where the design views a table
auto stored  = bank_t::design_type::from_table(rows, numbers, 480);  // a constant expression
bank->set_design({filter, 480});                                     // and .with_filter(), .with_ramp_frames()
```

and each without its length is refused in words that say what to write, as is a static design alone
given to the ramping stage, and a length or a ramping design given to the static form
(`bank/out/refusals-host.txt`, `bank_ramps_*` and `bank_steps_*`). A length past 2^24 is
`out_of_range`, and leaves a table as it was; one written into a design by hand is refused by nothing
and runs as 2^24. The two things a refusal in words does not reach are the crossover's: a type trait
says a filter alone makes the ramping design, and a length that is no count converts to one
(`crossover/README.md`, choice 3).

**The law.** `catenae::svf`'s: each section's `g`, `k` and `m1` move linearly, each frame's word the
goal less a step times the frames left, never accumulated; `g` and `k` are held to the lower of their
two ends (`ramping_bank.a_word_a_long_ramp_rounds_under_its_lower_end_is_held_there`, `floor:`); `a1`
and `a2` are derived each frame. A ramp starts in the first call of a frame or more
whose design is new, from the words the last frame ran, and one count of frames serves every band. A
design set and replaced before a frame ran is therefore never ramped from, with one exception: the
design the state was reset at, whose words the reset took, is ramped from though no frame ran it
(`ramping_banks/*.a_design_set_after_a_reset_is_ramped_to_from_the_reset_s_words`). A host that sets a
design after its reset and wants no ramp resets again. A
length of 0 jumps, and so does a new design where a word the state holds is not finite. The latency
and the tails are the design's, and a running ramp is in neither.

**How a new design is noticed.** Each call compares three words a section, `g`, `k` and `m1`, with
the state's own copy of its goal. The state must have that copy: a design past 512 bytes views a
table, and a caller may write the table again. So a table written again between two calls is a new
design, ramped to from the words the last frame ran, whether or not `set_design()` was called, and
one table serves every design of a ramping bank
(`ramping_banks/*.a_table_written_again_is_a_new_design_whenever_it_is_written`). The numbers the
bank reports are its design's, so they stay the old ones until the new design is set. No table is
written while a call runs. What else would notice is counted under "What the ramping form costs".

**The bits.** At rest, after a jump, at a ramp's last frame and after it the ramping form is the
static form's bits, outputs and memory, in twelve shapes (1 to 31 bands of one to four sections, one
and two channels, `float` and `double`, by value and by view); every frame of a ramp is the bits of a
static bank whose table holds that frame's words; and any split into calls gives the same bits
(`ramping_banks/*`). The tests are built with contraction off. The loop at rest is out of line in
each form, `detail::bank_rest<Redesign, ...>`, each form's a function of its own, which a compiler
may copy (g++ makes `.constprop` copies on the host), so where a multiply and an add may be fused
nothing holds the two forms' bits together.

**The state.** The static form's memory, eight words a section and a count
(`bank/out/sizes-host.txt`, `ramps:`), bytes at one channel:

| Bands x sections | `float`, static | `float`, ramping | `double`, static | `double`, ramping |
|---|---|---|---|---|
| 10 x 1 | 80 | 404 | 160 | 808 |
| 10 x 3 | 240 | 1204 | 480 | 2408 |
| 24 x 1 | 192 | 964 | 384 | 1928 |
| 24 x 3 | 576 | 2884 | 1152 | 5768 |
| 31 x 1 | 248 | 1244 | 496 | 2488 |
| 31 x 3 | 744 | 3724 | 1488 | 7448 |

A second channel adds the static form's bytes again and nothing else: 31 x 3 in `float` is 1488 and
4468 in stereo. The configuration is 4 bytes more by value in `float` (224 for ten bands, 504 for
24), 8 in `double` (432 for ten) and 40 for 32 where it views.

## The held edge

Read by its edges, a band whose upper edge would pass 0.49 of the rate (`filter_bank_highest_edge`,
the same in both formats) has it held there, and its lower edge where the list puts it. Every band of
a list can be: of four bands of Q 1, 0.5, 0.7 and 4 at 0.01, 0.3, 0.35 and 0.4 of the rate the second
and the third are held (`held:`, `bank/out/tests-host-g++-boundary.txt`). The rule is on the edge, so
one between 0.49 and the format's highest frequency (0.4999 of the rate in `float`, 0.49999 in
`double`), which was taken as asked, is held too. A band whose centre is at or past 0.49 is refused,
`out_of_range`, and `refused_band(spec)` names it as before: the 31 bands at 40.5 kHz are refused at
band 30, whose centre is at 0.4927 of the rate. So the held edge also refuses a band the designer made
before: one so sharp that its centre is past 0.49 and both its edges are under the format's highest
frequency, such as a Q of 87.7 at 0.490245 of the rate or of 55.5 at 0.491018, designed at `07e11a7` in
both formats and refused here (`bank/out/same_bits.txt`, its last twelve lines;
`held_edges_in/*.a_centre_past_the_edge_is_refused_however_sharp_its_band`). Read by its centre nothing
is held, and such a band is made.

By `edges`, what a spec has when nothing is written, the edge is always held, whichever band it is of,
as the maintainer agreed on 2026-12-26 (MB73). No argument asks for the refusal instead, and `centre` is
another band and no way back to the asked one.

The held band is narrower than asked, and its Q and its peak are its own:

| 44.1 kHz, the held band | -3 dB at | Wide, of asked | Q, of asked | Peak | At its list's centre, 1, 2 and 3 sections | Reads pink noise low beside the middle band |
|---|---|---|---|---|---|---|
| 31 third-octave bands, 20 kHz | 17783 and 21609 Hz | 3826 of 4604 Hz | 5.1233 of 4.3334 | 20661 Hz | -0.38, -0.04 and -0.00 dB | 0.75, 0.69 and 0.71 dB |
| 10 octave bands, 16 kHz | 11220 and 21609 Hz | 10389 of 11167 Hz | 1.4988 of 1.4193 | 19620 Hz | -0.75, -0.15 and -0.03 dB | 0.61, 0.34 and 0.27 dB |

How low a held band reads is the rate's, and 44.1 kHz is a mild case. As the band's centre nears 0.49 of
the rate half of the band is left and it reads some 3 dB low. The 20 kHz third-octave band under the
1 kHz band's reading of pink noise, by the model (`../model/out/q5_bank.txt`, D3):

| Rate | Its centre, of the rate | 1 section | 2 | 3 |
|---|---|---|---|---|
| 40.75 kHz | 0.4896 | 2.81 dB | 2.94 | 2.96 |
| 41 kHz | 0.4866 | 2.61 | 2.71 | 2.74 |
| 42 kHz | 0.4751 | 1.88 | 1.93 | 1.96 |
| 43 kHz | 0.4640 | 1.29 | 1.29 | 1.31 |
| 44.1 kHz | 0.4524 | 0.75 | 0.69 | 0.71 |
| 45 kHz | 0.4434 | 0.37 | 0.27 | 0.28 |

The figures at 44.1 kHz are integrals over the design's words, the model's too. The
meter, which holds the static bank's design and changes in nothing else, reads the same band 0.73 and
0.67 dB low at one and three sections over 120 s of pink noise, and the octave band 0.62 and 0.29
(`held: the meter`). At 48 kHz no band of either list is held, the highest edge asked being 0.4664 of
the rate.

Of the two lists nothing else moved: `bank/same_bits.sh` designs both lists at 44.1, 48, 88.2 and 96 kHz,
one to three sections, both formats and both fits, here and at `07e11a7`, and 84 of the 96 are the same
bits; the other 12 are the ones at 44.1 kHz by their edges, refused there (`bank/out/same_bits.txt`).

## The design's size

A stage's configuration is at most 512 bytes (`catenae::max_configuration_bytes`). `bank/sizes.cpp`
prints what a design held by value would be under four layouts, with its 20 bytes of numbers; `*`
is past 512. From `bank/out/sizes-host.txt`, the lines `options:`:

| Format | Bands | Sections | Five words a section | Four | Three | Two words a band |
|---|---|---|---|---|---|---|
| `float` | 10 | 1 | 220 | 180 | 140 | 100 |
| `float` | 10 | 2 | 420 | 340 | 260 | 100 |
| `float` | 10 | 3 | 620* | 500 | 380 | 100 |
| `float` | 24 | 1 | 500 | 404 | 308 | 212 |
| `float` | 24 | 2 | 980* | 788* | 596* | 212 |
| `float` | 24 | 3 | 1460* | 1172* | 884* | 212 |
| `float` | 31 | 1 | 640* | 516* | 392 | 268 |
| `float` | 31 | 2 | 1260* | 1012* | 764* | 268 |
| `float` | 31 | 3 | 1880* | 1508* | 1136* | 268 |
| `double` | 10 | 1 | 424 | 344 | 264 | 184 |
| `double` | 10 | 2 | 824* | 664* | 504 | 184 |
| `double` | 10 | 3 | 1224* | 984* | 744* | 184 |
| `double` | 24 | 1 | 984* | 792* | 600* | 408 |
| `double` | 24 | 2 | 1944* | 1560* | 1176* | 408 |
| `double` | 24 | 3 | 2904* | 2328* | 1752* | 408 |
| `double` | 31 | 1 | 1264* | 1016* | 768* | 520* |
| `double` | 31 | 2 | 2504* | 2008* | 1512* | 520* |
| `double` | 31 | 3 | 3744* | 3000* | 2256* | 520* |

The options:

1. **Five words a section** (`g`, `k`, `m1`, `a1`, `a2`): `catenae::svf`'s seven less its two mixes
   that are zero. A frame divides nothing, and a band is `svf` of the same words: the same values,
   with contraction off, and a zero of either sign (below). The 31 third-octave bands do not fit at
   any count of sections, in either format.
2. **Four** (`a2` derived each call) and **three** (`a1` and `a2` derived each call): a division a
   section a call, and the bits are `svf`'s only if the derivation is its own. Of the 31 bands,
   three words fit one section in `float` and nothing else.
3. **Two words a band** (`g0` and `d`, the sections derived on the audio thread): fits every case
   but 31 bands in `double`, and puts a square root and divisions for every section in every call,
   or a cache in the state, which is the table again.
4. **A view of a table the caller keeps**, as `catenae::fir_design` and `catenae::mix_design` are:
   any size, and a design that views cannot cross a mailbox.

What was built is the first by value where the table is at most 512 bytes and the fourth beyond:
`filter_bank_design<S, Bands, Sections>::holds_by_value` is `sizeof(filter_bank_table) <= 512`, and
the form is the type's, not the caller's choice. `from_spec(spec)` makes a design held by value;
`from_spec(spec, table)` writes the sections into storage the caller keeps and views it;
`from_table(sections, numbers)` takes words made elsewhere, checked, and is a constant expression in
either form (`bank.a_design_from_a_table_is_a_constant_expression`). `from_spec()` is not one: it
calls the maths library, so a table in ROM is a generator's output, and the test's constant tables
are rows derived in a constant expression, not a designer's. Each maker refuses the other
form's type by name (`bank_view_from_spec`, `bank_value_from_spec_and_table` in
`bank/out/refusals-host.txt`). As built (`bank/out/sizes-host.txt`, the lines `built:`): 10 octave
bands in `float` are 220 bytes by value at one section and 420 at two; 24 bands at one section 500;
31 third-octave bands are a view of 32 bytes over a table of 640, 1260 or 1880 bytes at one, two or
three sections. On the M4F the view is 24 bytes (`bank/out/sizes-m4f.txt`).

A design that moves between threads travels as its table: `filter_bank_table` owns its words, says
it holds no view, and crosses a `catenae::mailbox`; the audio thread takes it into storage it keeps
and makes the design over it again
(`bank.a_table_crosses_a_mailbox_and_a_view_does_not`; `mailbox:` in the tests' record: a table of
31 bands at 3 sections in `float` is 1880 bytes and crosses, the design over it is 32 bytes and
views). A mailbox of the design itself does not compile (`bank_mailbox_of_a_view`).

The library's own words deny that way today. `mailbox.h`'s paragraph and its compile error, which is what a
user meets first, `table_view.h`'s two comments, CAT-MAILBOX-004's reason and `docs/contracts/mailbox.md` say
that a table design is replaced through an acknowledgement and by nothing else.
`bank/mailbox_words.patch` is the words with both ways in them, for the design's seventh pull request; it
applies over a copy of the library, catenae's own checks pass on the copy, and the library's case and this
part's are refused in the new message by both compilers, whose opening, the part `mailbox_holds_view.cpp`
pins, is the old one's (`bank/mailbox_words.sh`, `bank/out/mailbox_words.txt`). Where D74's `exchange<T>`
lands first, the second way's sentence names it, as `docs/design/partitioned_fir.md` section 11 has it.

**A table a bank views is written only by a spec that is made.** `from_spec(spec, table)` judges the
spec whole before it writes a word: the compiled designer, given no rows, designs each band into
four rows of its own and keeps none, and only when every band is accepted is it run again into the
caller's table. So a refused spec leaves the table, and a bank that still views it, as they were
(`banks_in/*.a_refused_spec_leaves_the_caller_s_table_as_it_was`, `refused:`: a spec refused at band
30, after thirty bands were designed, leaves 0 of 31 sections changed, a meter's refused specs 0,
and the viewing bank writes the bits it wrote; a spec that is made changes all 31). The price is the
bands designed twice, off the audio path. A spec that is made writes every row, so no bank that
views the table runs during that call: the caller designs into a second table and swaps, or stops
the bank. `refused_band(spec)` takes the same judging pass and puts no table on its caller's stack;
`filter_bank_table::from_spec(spec)` returns its table by value, 1880 bytes for 31 bands at three
sections in `float` and 3744 in `double` (`built:`), which is its caller's stack to find. No stack
was measured.

## What each test shows

`bank/out/tests-host-g++-boundary.txt` holds every line quoted here.

**The stage contract** (`banks/*.the_stage_contract_holds`, twelve configurations: octave, third-octave and
Q-20 lists, one and two channels, one to three sections, `float` and `double`, by value and by view).
`catenae::stage_traits` forms, the state is the sections' memory and nothing else, and the generic harness's
four checks pass (`reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`,
`splitting_is_bit_exact`). `bank.in_a_chain_its_output_port_is_bands_times_channels` joins it to a `mix` of
`Bands * Ch` inputs; a `mix` of another count does not compile, in the chain's own words
(`bank_joint_channels`).

**The responses** (`response:`). Each band's impulse response, transformed at its centre, its two
edges and its neighbours' centres, against the Butterworth band-pass of the spec's own numbers in
`long double`:

| Bank | `float` | `double` |
|---|---|---|
| 31 third-octave bands, 48 kHz, 1, 2 and 3 sections | within 1.78e-03, 1.59e-03 and 3.61e-03 dB | within 3.46e-12, 4.31e-12 and 5.77e-12 dB |
| the same at 96 kHz | within 4.30e-03, 3.57e-03 and 3.72e-03 dB | within 3.78e-12, 7.31e-12 and 1.19e-11 dB |
| 10 octave bands, 48 kHz, 1 to 4 sections | within 1.51e-04, 3.15e-04, 1.13e-03 and 7.22e-04 dB | within 2.55e-12, 6.08e-13, 6.30e-13 and 2.30e-12 dB |
| 24 bands of Q 20 by their centres, 1 and 2 sections | within 4.24e-03 and 2.53e-03 dB | within 5.19e-12 and 3.86e-12 dB |

The 20 Hz and 25 Hz bands in `float`, the case the plan asked for: at 48 kHz and one section the
20 Hz band (0.000416 of the rate) is +0.00178 dB at its centre with its edges at -3.00942 and
-3.00940 dB, and the 25 Hz band -0.00000 dB with edges at -3.01029 dB; at 96 kHz (0.000208 of the
rate) the 20 Hz band is -0.00430 dB with edges at -3.01247 and -3.01245 dB. At three sections the
worst of the four is the 20 Hz band at 96 kHz, -0.00372 dB at its centre. The designer's words
themselves, read in `long double` at 400 frequencies a band, are within 7.68e-14 dB of the closed
form at one to four sections in either fit (`words:`).

**What the designer makes, `from_table()` takes**
(`banks_in/*.a_table_the_designer_makes_is_one_from_table_takes`, `taken:`). Of 50000 lists of eight
bands at random, centres from 1e-5 to 1/2 of the rate and Qs from 1/20 to 200, 31589, 30570, 27218
and 27726 are designed in `float` at one to four sections and 40989, 39836, 35638 and 36183 in
`double`, and the check refuses none of them.

**A band is `svf` of the same words, to the sign of a zero**
(`banks_in/*.a_band_is_svf_of_the_same_words`, `svf:`). Each band's sections given to `catenae::svf`
as a table, over two inputs. Under noise, for the third-octave bank, of 126976 values 126976 are
`svf`'s bits at one to four sections, and for the Q-20 bank of 98304 values 98304 at one and two, in
`float` and in `double`; no output is a zero. Under one frame of 1 and then 65535 of silence, on a
thread that flushes to zero, the outputs reach zero, and there the two differ in a zero's sign and
in nothing else: no value differs, every state is the same bits, and the bank's zero is the negative
one every time.

| Bank, of values | `float`: zeros of the other sign | `double` |
|---|---|---|
| 31 third-octave bands, 2,031,616 values, 1, 2, 3 and 4 sections | 127,127, 166,386, 211,648 and 97,180 | 96,177, 83,749, 84,369 and 30,182 |
| 24 bands of Q 20, 1,572,864 values, 1 and 2 sections | 103,904 and 122,277 | 44,767 and 6,605 |

The reason is the mix. A band-pass section of `svf` sums three products, two of them by mixes that
are 0, so its zero is `+0`; the bank's kernel multiplies by the one mix that is not, and its zero
keeps the product's sign. A value compared as a number is the same; a pin of the output's bits, or
a fingerprint over them, is not, so the bank is not `svf` to a pin ("What the design records", below).

**And only with contraction off.** The comparison above is built as the battery is, the compiler
forbidden to fuse a multiply and an add. `bank/contracted.cpp` is the same comparison under noise built
with `-ffp-contract=fast -mfma` on x86-64 (`bank/out/contracted-host.txt`). Of 126976 values, not
`svf`'s, and the furthest apart:

| | `float`, 1 section | `float`, 2 | `double`, 1 | `double`, 2 |
|---|---|---|---|---|
| g++ | 0 | 90056, 2.09e-07 | 7892, 4.16e-16 | 84983, 4.3e-16 |
| clang++-18 | 0 | 90056, 2.09e-07 | 7750, 5e-16 | 85809, 4.44e-16 |

The two kernels are different expressions, and a compiler free to fuse fuses them differently; where a
consumer's flags allow it, a band is `svf` to a few of the last bits and no closer.

**`set_design()` steps** (`banks_in/*.a_design_set_is_run_from_the_next_frame_over_the_memory_left`,
`a_design_of_the_same_words_changes_nothing`). After a design is set the output is, bit for bit,
the new words run over the memory the old ones left; a design of the same words set between calls
changes no bit. The click is measured under Limits.

**Refusals** (`banks_in/*.a_refusal_says_which_band`, `bank.the_sharpest_band_each_order_holds`,
`bank.a_table_of_words_no_stage_runs_is_rejected`,
`bank.a_table_a_design_views_is_checked_as_one_it_holds`). `from_spec()` returns `invalid_argument`
for a centre or a Q that is not finite or not above 0 and `out_of_range` for an edge or a section's
corner outside the format's frequencies or a damping outside the kernel's 1/100 to 16; and
`filter_bank_table::refused_band(spec)` says which band: tested at bands 0, 3, 7, 12, 29 and 30, and
with two bad bands, where the first is named. `from_table()` reaches the handler
(`check::table_rejected`) for a word that is not a number, a `k` or a `g` outside the kernel's
bounds, held words that are not their row's own, and numbers that are not a stage's. That is
tested for a design held by value (10 bands) and for one that views: a table of 31 bands at three
sections, 93 rows, is taken as it stands, and refused with its last row's `k` 0, with row 61's `a1`
times 1.5, with row 75's `g` not a number, with row 90's `m1` infinite, with row 0's `k` 100, and
with a deviation below 0 in its numbers. In a constant expression the same check stops the build:
`bank_constant_table_rejected` (a viewed table of 31 rows) and `bank_constant_small_table_rejected`
(one held by value) do not compile, the compiler naming `check_failed`
(`bank/out/refusals-host.txt`).

**The rates that hold the third-octave list** (`banks_in/*.the_rates_that_hold_the_third_octave_list`,
`rates:`). The 31 bands from 20 Hz to 20 kHz at nine rates, by each fit, at one and three sections,
under Limits.

**The meter** (`test_band_meter.cpp`):

- `meter.the_analyzer_contract_forms_and_tap_holds_it`: `catenae::analyzer_traits` forms, and
  `tap` over the meter passes the generic harness's four checks, by value (10 bands, 224 bytes) and
  by view (31 bands at three sections, 40 bytes).
- `meter.under_tap_in_a_chain_the_signal_passes_bit_for_bit`: a chain with `tap{meter}` in it writes
  the bits the chain without it writes.
- `meters_in/*.its_levels_are_the_banks_bands_weighted_bit_for_bit`: each result is the bank's own
  output squared and weighted in the test, bit for bit, in stereo, `each` and `summed`, in `float`
  and `double`, over calls of unequal lengths with a new time constant set between two of them.
- `meter.a_tone_at_a_band_s_centre_reads_half_its_amplitude_squared` (`tone:`): a tone of amplitude
  0.5 at 1 kHz reads -9.0305 dB in the 1 kHz band, -9.0309 being half its amplitude squared; the
  bands either side read -7.037 and -7.034 dB below it at one section, -12.422 and -12.400 at two
  and -18.307 and -18.285 at three.
- `meter.white_noise_reads_each_band_s_own_noise_bandwidth` (`white:`): each band reads the noise's
  mean square times its impulse response's energy within 0.271, 0.379 and 0.402 dB at one, two and
  three sections (60 s of noise, time weighting S, the results averaged from 5 s on; 0.149, 0.247
  and 0.265 dB from the 100 Hz band up). The 1 kHz band reads +1.886, +0.448 and +0.193 dB of a brick
  wall between its edges, the Butterworth's noise bandwidth being +1.961, +0.456 and +0.200 dB: a
  band-pass of low order reads white noise high, and by how much is the order's.
- `meter.pink_noise_reads_the_same_in_every_band` (`pink:`): under 120 s of `catenae::pink_noise`
  the 24 bands from 50 Hz to 10 kHz read within 0.269 dB of each other at one section and 0.208 dB at
  three.
- `meter.f_and_s_rise_and_decay_as_an_exponential_does` (`ballistics:`), under Limits.
- `meter.a_time_constant_that_is_none_is_refused`: a time constant under a frame, not a number, or
  past the format's longest (2^20 frames in `float`, 2^49 in `double`) is `out_of_range`, and
  `from_table()` rejects a coefficient under the longest's or over the shortest's, one frame's
  `1 - 1 / e` and four of its last places; the next value past each bound is refused and the bound
  itself is made. The same test holds the two lines that pin
  `time_weighting_fast()` and `time_weighting_slow()` (6000 frames at 48 kHz, 44100 at 44.1 kHz),
  and no other test would miss them: the tone's and the noise's readings are averages a time
  constant barely moves.
- `meter.a_long_time_constant_in_float_is_right_to_its_bound` (`long:`) and
  `meter.a_level_stops_short_of_a_steady_square_by_its_dead_band` (`dead band:`), under Limits.
- `meter.an_input_that_is_not_a_number_stays_in_the_reading_until_a_reset`,
  `a_level_that_would_be_subnormal_reads_zero_where_nothing_flushes` and
  `a_split_changes_no_result_where_nothing_flushes` (x86-64 alone: they
  clear the thread's two bits), `a_table_design_crosses_threads_as_the_bank_s_table_and_a_coefficient`.
- The meter's design is held to 512 bytes by a static assertion of its own. Whether it is held by
  value or views is the bank's table's size and not its own: 24 bands at one section are a bank of
  500 bytes and a meter of 504, both by value (`built:`), and a meter whose table is 512 bytes
  exactly would be 516 and refused. No such shape exists at the sizes above; the design decides by
  which size the form is chosen.

**What does not compile** (`bank/refusals/`, CTest's `compile_fail.bank_*`; each case's control, the
same source without its defect, is built with the part). The words are in
`bank/out/refusals-host.txt`: no bands; five sections; a fixed-point type;
`from_spec(spec)` for a design that views and `from_spec(spec, table)` for one held by value; a
mailbox of a design that views; a joint of another channel count; a meter whose hop is 0; a meter
under a `tap` of another channel count; a constant design over a table that is not a stage's,
viewed and held by value; the ramping form with no length, by each of its makers, its constructor and
`set_design()`, made with a table where it holds its design or without one where it views, and its
viewing design in a mailbox; and the static form given a length or a ramping design.

**On the boards** (`bank/out/proof-<board>.txt`, `tests-<board>-boundary.txt`; `tests-m4f-audit.txt` and
`tests-m55-audit.txt`). The test image runs under QEMU with fourteen tests compiled out, 194 of the host's
208: twelve measurements whose signals or time are more than a board has (`BANK_HOSTED_TEST`) and the two that
clear an x86-64 thread's bits. Where a board runs the same case its line is the host's text (the octave
bands' responses, `nyquist:`, `step:`, `refusals:`, `rates:`, `tone:`, `ballistics:`, `ramp:` and the lists'
`held:`); `range:` is searched there by whole Qs. What differs is the board's: a view is 24 bytes, and 28
with a ramp's length; `long double` is `double` there, so the words are within 1.39e-13 dB; the harness runs
400 frames where the host runs 1000 to 2000, 62 channels of `double` at the host's lengths being past the
M55's 2 MB; and the comparison with `svf` runs 512 frames of noise and 1024 of a ring-down, no value
differing. `float_probe.cpp` makes the 31-band bank at three sections in each form and a meter in `float` at
run time and runs them, and catenae's link-stage gate finds no software double in it on the four boards; the
same image with one design made in `double` is refused where `double` is software
(`bank.link_gate.float_probe`, `bank.link_gate.float_probe_with_double`; the M55 has a `double` unit). The
gate found one thing while this was written: the seam's `butterworth_q<T>(order, i)` casts a `double` table
where it is called, so with an order known only at run time a `float` designer converted from `double` on
the target. The designer here reads a table in its own type made in a constant expression (`pair_q`,
`bank/filter_bank_design.cpp`).

## Limits, each with its measurement

**A design stepped under a signal clicks** (`step:`). A band at 1 kHz under a tone at its centre,
its Q stepped from 20 to 5: the output leaps to +11.96 dB of the tone and is within 0.1 dB of it 432
frames on. The static form has no ramp; MB6 makes the click a stated Limit.

**A ramp takes the click before it takes the loudness** (`bank/out/motion.txt`, whose 84 rows are the
model's, `../model/out/q9_bank_motion.txt`, to 0.00 dB and 0 frames). A band's sections hold the
level their old words left, and lose it in their own time. "Jump" is the largest change of a tone's
envelope from a frame to the next, against the tone, over 51 tones; "peak" the highest the envelope
reaches; "settled" the frames until it is last a hundredth of the tone from the new design's. A band
at 1 kHz, at 48 kHz, one section and three:

| Move | Ramp, frames | Jump, dB | Peak, dB | Settled, frames |
|---|---|---|---|---|
| a third of an octave up | 0 | -29.64; -28.95 | +0.00; +0.75 | 242; 548 |
| | 64 | -34.24; -29.29 | +0.00; +0.74 | 278; 583 |
| | 480 | -47.97; -38.92 | +0.00; +0.81 | 629; 939 |
| | 4,800 | -66.83; -58.45 | +0.00; +0.13 | 4834; 5063 |
| an octave up | 0 | -18.15; -17.23 | +0.02; +0.67 | 152; 347 |
| | 64 | -25.76; -18.31 | +0.00; +0.64 | 198; 391 |
| | 480 | -38.25; -29.12 | +0.00; +0.71 | 585; 776 |
| | 4,800 | -55.66; -46.74 | +0.00; +0.55 | 4835; 4994 |
| to 8 kHz | 0 | -1.91; -0.87 | +0.29; +0.69 | 38; 85 |
| | 64 | -14.45; -7.31 | +0.07; +0.72 | 94; 139 |
| | 480 | -25.52; -17.49 | +0.01; +0.56 | 498; 540 |
| | 4,800 | -40.19; -31.26 | +0.00; +0.12 | 4800; 4827 |
| Q 20 to 5 | 0 | +9.43; +8.78 | +11.96; +11.58 | 436; 916 |
| | 64 | -26.61; -27.27 | +9.51; +11.36 | 469; 950 |
| | 480 | -44.11; -40.93 | +4.23; +7.55 | 723; 1215 |
| | 4,800 | -64.11; -63.04 | +1.02; +2.16 | 4816; 5111 |
| Q 5 to 20 | 0 | -2.53; -2.70 | +0.00; +0.51 | 1322; 2736 |
| | 64 | -37.87; -38.48 | +0.00; +0.51 | 1356; 2769 |
| | 480 | -54.02; -52.49 | +0.00; +0.41 | 1644; 2899 |
| | 4,800 | -67.45; -63.21 | +0.00; +0.15 | 5587; 6696 |

A band that moves also passes what is between its two places: a tone there stands up to 20 dB over
the louder of its two rests, and a slower ramp lets it stand longer. A low band is slow beside any of
these: at 100 Hz a third of an octave up jumps -49.35 dB in a step and -53.10 over 480 frames.

### How loud a band is on the way

Two things make a band that moves louder than the louder of its two ends, and they are met in two ways.
Everything here is `bank/out/between.txt`'s (`bank/between.sh`, three quarters of an hour), in dB over a tone
whose band at rest passes it at 0 dB, but where the model or `bank/out/motion.txt` is named.

**The words between two designs are no design.** The three words move in a straight line. At one section
`k` and `m1` are the same number and move together, so a filter at rest on any words between two designs is a
band whose peak is 0 dB. At two to four sections it is so where the two designs have one damping `d`,
each section's `g` then being the same share of `g0`, and not where their dampings differ. By `centre` one Q
is one damping. By `edges` it is not, since the damping is the warped edges' difference over their mean, and
a held edge gives a band one of its own. The largest gain of a filter at rest on the words between, over
every pair of bands in a domain:

| Domain searched | Fit | 1 section | 2 | 3 | 4 |
|---|---|---|---|---|---|
| Every band `float`'s designer accepts | centre | 0 | +130.05 | +48.26 | +261.42 |
| | edges | 0 | +90.03 | +48.23 | +181.40 |
| Every band `double`'s accepts | centre | 0 | +170.05 | +48.26 | +341.41 |
| | edges | 0 | +110.03 | +48.26 | +221.40 |
| Any centre `float` accepts, Q 1/16 to 100 | centre | 0 | +42.21 | +48.26 | +90.43 |
| | edges | 0 | +62.00 | +48.13 | +125.48 |
| 20 Hz to 20 kHz at 48 kHz, Q 0.35 to 20 | centre | 0 | +14.49 | +21.14 | +34.49 |
| | edges | 0 | +21.80 | +24.21 | +46.30 |

The first four rows are searched past every Q the kernel's bounds allow, so what stops them is the
designer's own refusal. Each figure is the best of 100 and of 200 descents from unlike seeds over the two bands, the part of the way
and the tone; the two agree to 0.02 dB, and a grid of 4,001 parts by 8,001 tones to 0.49999 of the rate over
the pair found adds 0.03 dB at the most. A longer ramp does not help, since the words are what is loud: on
the stage in `float` the last row's four pairs come to -0.00, +21.97, +24.08 and +46.62 dB over 4,800 frames
and -0.00, +21.81, +24.19 and +46.37 over 48,000.

These are the bounds of the domains, and what a listener meets is less. Two lists of one order at 48 kHz,
one ramp, the loudest band's: an octave at 125 Hz to a third at 8 kHz is +3.42, +6.10 and +8.54 dB at two,
three and four sections over 480 frames and +4.46, +7.70 and +10.73 over 7,680.

**The band's own memory.** A band's sections hold the level their old words left and lose it in their own
time, Q over the centre in frames, whatever the words do. Where the Q falls, or the centre does, the old
level rings on through words that pass more of it. This is so at one section too, whose words are never
loud: a Q of 20 to 0.35 at one centre is +4.97 dB at one section where the whole move lasts one such
memory, sharper Q over lower centre, and +3.10 over two, and time alone takes it down (`between.txt`, 6).

**The rule for a host.** The bank makes no designs of its own on the way (MB52, as he answered on
2026-12-26), so a host that moves a band far makes them, on its control thread:

1. Space the designs evenly in the logarithm of the centre and in the logarithm of Q, both at once, one for
   each third of an octave of the larger of the two changes: about sixteen for the five or six octaves a far
   move is. Set each when the one before it has landed.
2. Give each design a ramp of 480 frames or more at 48 kHz, 10 ms, whichever way the move goes. A host whose
   buffers are shorter sets one every few buffers, at 64 frames one in eight: with 64 frames a design, a low
   band whose Q rises comes to +10.58 dB.
3. Where a Q falls or a centre does, let the whole move last at least the memory of the band it leaves, the
   sharper Q over the lower centre in cycles per sample: 960 frames for a Q of 20 at 1 kHz at 48 kHz, 48,000
   at 20 Hz. Two memories where that is still too loud.
4. A band moved by its centre at one Q needs no designs between for its words, however far it goes: they are
   0 dB at every order. What is left of it is the second cause, small beside the first.

What each part of the rule buys, the loudest move found from 20 Hz to 20 kHz at 48 kHz and Q 0.35 to 20,
searched on the stage in `float` (`between.txt`, 5). Each entry is six climbs from drawn moves, and twelve
more from the best of a lattice of moves where the Q does not fall and each design is a third of an octave;
a table whose moves hold another's climbs from that one's ends too, so none is under a row it holds. The
ends are weighed again over finer tones, and the best two scanned over the whole range of each number and
climbed again: they end within 0.06 dB of each other but in one row, the fifth by its edges, where one climb
alone met the loudest at three and four sections. By their edges the worst are the same to 0.03 dB but where
a second figure is given:

| How the move is made | 1 section | 2 | 3 | 4 |
|---|---|---|---|---|
| Any move, one ramp of 480 frames | +26.08 | +35.06 | +42.36 | +50.05 |
| Any, sixteen designs of 480 | +13.43 | +17.00 | +22.05 | +25.13 |
| Any, a design each third of an octave, 480 each | +12.89 | +16.50 | +21.42 | +24.44 |
| Any, the same thirds over one memory, 480 or more each | +4.96 | +7.50 | +10.32 | +12.59 |
| A Q that does not fall, one ramp of 480 | +3.71 | +14.23, edges +21.14 | +20.64, +23.24 | +33.62, +44.06 |
| A Q that does not fall, sixteen of 480 | +1.28 | +3.25 | +4.30 | +4.94 |
| A Q that does not fall, thirds of 480 | +0.72 | +2.56 | +3.83 | +4.82 |
| One Q, one ramp of 480 | +3.71 | +4.48 | +5.48 | +6.22 |
| One Q, thirds of 480 | +0.72 | +2.56 | +3.83 | +4.82 |

And with buffers of 64 frames, a design in each, which the rule does not allow, or no less than 64:

| How the move is made | 1 section | 2 | 3 | 4 |
|---|---|---|---|---|
| A Q that does not fall, thirds of 64 | +2.73 | +7.30 | +9.13 | +10.58 |
| One Q, thirds of 64 | +2.73 | +4.28 | +5.49, edges +5.30 | +6.78, +6.13 |
| A Q that does not fall, thirds over one memory, 64 or more each | +2.73 | +4.03 | +5.49, edges +5.20 | +6.78, +6.11 |
| Any, thirds over one memory, 64 or more each | +4.96 | +7.50 | +10.33 | +12.59 |
| Any, thirds over two, 64 or more each | +3.12 | +4.92 | +7.11 | +9.03 |

So the rule's own measured worst is the first table's fourth row, +4.96 to +12.59 dB, and it is met by a Q of
20 that opens to 0.35; the worst of a Q that rises or stays is +0.72 to +4.82, and the loudest of those moves
are at one Q. A Q that rises is loud where its designs are short: 20 Hz from 0.35 to 0.88 through four designs
of 64 frames, which a rule that asks for the memory of a falling move alone would let by
(`ramping_bank.a_rising_q_is_loud_through_designs_of_64_frames_and_not_of_480`). The pairs of the first three
rows are sharp bands whose Q falls, at 20 Hz in the second and the third, where the memory is a second, and at
up to 390 Hz in the first: no spacing helps them and time does. The searches cover the audio band and Qs from
0.35 to 20 and no more; a band outside them is not claimed.
Two designs a third of an octave apart in both, at rest on their words, are +0.88, +0.92 and +1.86 dB by
centre at two, three and four sections and +1.23, +1.22 and +2.74 by edges over that domain, and +3.55,
+3.72 and +7.14, and +1.70, +1.72 and +3.59, over every band `float` accepts: that is what the rule's
spacing leaves of the first cause, before the second.

The moves a user makes, by the count of designs, a buffer of 480 frames each, the loudest band at one, two,
three and four sections; ten octaves becoming ten thirds is a graphic's or an analyzer's change of list, the
24 bands are a vocoder's:

| Move, at 48 kHz | 1 design | 4 | 16 |
|---|---|---|---|
| an octave at 125 Hz to a third at 8 kHz, edges | 0; +3.42; +6.10; +8.54 | 0; +0.45; +1.01; +1.47 | 0; +0.12; +0.40; +0.73 |
| a third at 8 kHz to an octave at 125 Hz, edges | +0.28; +4.91; +8.37; +11.53 | +0.51; +2.26; +3.24; +3.88 | +0.35; +1.51; +2.46; +3.16 |
| ten octaves' list to ten thirds', edges | 0; +1.85; +3.49; +4.95 | 0; +0.36; +0.71; +1.04 | 0; +0.31; +0.69; +1.02 |
| ten thirds' list to ten octaves', edges | +1.45; +5.10; +8.91; +12.50 | +0.68; +2.36; +3.41; +3.99 | +0.57; +1.90; +2.85; +3.50 |
| 24 bands of Q 10, 100 Hz to 8 kHz, up a fifth, centre | 0; +0.45; +0.91; +1.26 | 0; +0.41; +0.97; +1.49 | 0; +0.41; +0.96; +1.48 |
| the same bands, Q 20 to 5, centre | +10.12; +11.22; +11.53; +12.15 | +6.85; +9.55; +11.10; +11.82 | +2.78; +4.41; +6.31; +7.99 |

A formant shift at one Q is the fifth row: no words of it are loud, and what is there is the memory's and does
not fall with the count. The last is the memory of the vocoder's lowest band, 100 Hz at a Q of 20, whose
9,600 frames sixteen buffers of 480 do not reach.

A band that leaves the top of the range is the memory at its worst, for its warped centre is a long way from
where it goes, and the rule does not reach it: the searches stop at 20 kHz. By its centre at one section,
23,900 Hz at a Q of 4.32 to 1 kHz is +43.44 dB in a step, +40.41 over 64 frames, +14.21 over 480 and 0.00
over 4,800, and +11.00 through fourteen designs of 480; at three sections those are +43.99, +43.94, +32.48,
+2.54 and +26.96. From 20 kHz at one section it is +0.91 over 64 (`between.txt`, 7). So a band read by its
centre is kept under 20 kHz at 48 kHz where it is to move, or moved over some 4,800 frames. By its edges no
band stands up there, one whose centre is past 0.49 being refused, and from 22.9 kHz three sections are
+2.09 over 64.

Earlier figures of the same thing stand in the model and in `bank/out/motion.txt` (B), over 200 pairs drawn
at random and over chosen pairs: +11.60, +18.15 and +28.21 dB at two, three and four sections for both
changed (`../model/out/q9_bank_motion.txt`, B). They are draws and not the largest, which is the table
above. With one Q by the centres the model finds +0.00 dB as this does, and by the edges, with an edge
held, up to +1.61, +1.53 and +3.20 dB at two, three and four sections where the search here finds +2.32,
+2.45 and +4.64 over the audio band. The stage passes near the words where the ramp is slow (`motion.txt`, B),
the most any tone comes out at:

| A ramp of | a step | 480 | 4,800 | 48,000 frames |
|---|---|---|---|---|
| 256 Hz, Q 0.35 to 11.18, one section | -0.55 | -0.02 | -0.00 | -0.00 dB |
| the same, two sections | -0.07 | +1.28 | +2.67 | +3.16 dB |
| the same, three | +0.17 | +1.04 | +3.47 | +4.76 dB |
| 30 Hz, Q 0.45 to 13,545 Hz, Q 7.51, two | -0.05 | +11.11 | +11.47 | +11.52 dB |
| the same, three | +0.18 | +17.26 | +17.96 | +18.06 dB |
| 30 Hz to 13,545 Hz, Q 7.51, three | +0.18 | +0.70 | +0.78 | +0.78 dB |
| edges, Q 0.353, 7,986 to 23,218 Hz, two | +9.75 | +2.75 | +2.75 | +2.76 dB |
| the same, four | +12.80 | +5.51 | +5.52 | +5.52 dB |

An analyzer's two lists at 44.1 kHz are not among them: no move between the held band and another of its
list, one Q for all, is above +0.00 dB at any order.

### The bank's other limits, and the meter's

**With no input a band's first section never grows, and the others rest after it.** `svf`'s argument holds a
section at a time: with `g` and `k` above 0 and `a1` and `a2` the row's own, a frame changes `ic1^2 + ic2^2`
by `4 g (v0 v1 - k v1^2)`, which with no input is not above 0, whatever the words were a frame before. So no
run of designs makes a band's first section louder in silence. The later ones are fed by it and rest after
it, so the band's whole energy, the sum over its sections, can grow while they fill: with one design
throughout, after an impulse at 1 kHz and a third of an octave, by up to 1.06e-02 of itself in a frame at
three sections and 1.52e-02 at four, while the first section's falls every frame. That is one memory. From
the one that makes the most of it, whether or not an input leaves it, the growth in a frame is far larger
the wider the band is, over eight centres from 50 Hz to 20 kHz: at two, three and four sections 1.7, 3.4 and
4.1 times itself at a Q of 4.32, 230, 360 and 410 at 1.41, and 5.1e6, 1.7e5 and 1.3e7 at 0.1, and at two
sections none at a Q of 20 (`bank/out/between.txt`, 8, the largest singular value of a frame's map).
Measured with a new design before every frame, 31 bands' centres and Qs drawn at random, over 40,000 frames
of silence (`bank/out/motion.txt`, C): the first section's energy grows in a frame by at most 1.4e-07 of
itself in `float`, its rounding, and by nothing in `double`, and the output comes to 0 in `float`. With an
input no bound is claimed.

**The top bands near Nyquist** (`nyquist:`, `response:`, `refusals:`). The tangent moves a band's
peak off its centre when its edges are held. The 20 kHz third-octave band at 48 kHz by its edges:
-0.4153 dB at the centre at one section (-0.0044 dB at three), -3.0103 dB at both of the list's
edges, the peak at 20783.5 Hz. By its centre: 0 dB at the centre and the peak at 19952.6 Hz, with
the list's edges at -12.6192 and -19.5139 dB at one section, the upper edge lost to the warp. Over
the 31 bands the centres are within 4.15e-01 dB of 0 at one section, 4.35e-02 at two and 4.38e-03 at
three; the 10 octave bands' within 6.19e-01, 1.01e-01, 1.55e-02 and 2.38e-03 dB at one to four. At
44.1 kHz the 20 kHz band's upper edge is past Nyquist and is held at 0.49 of the rate ("The held
edge", above). Read by their centres there, the top bands are narrow and read low: the 20 kHz band is
477 Hz wide of the 4604 asked and reads pink noise 9.64 dB under what lies in the width asked at three
sections, where the held band reads 0.51 dB under it (`../model/out/q5_bank.txt`, D2).

**The list fails at both ends of the rates** (`rates:`). The 31 bands from 20 Hz to 20 kHz, at one
and three sections:

| Rate | `float`, by edges | `float`, by centre | `double`, either fit |
|---|---|---|---|
| 22.05 and 32 kHz | no list: the seam's `at_rate()` refuses a centre at or past Nyquist | no list | no list |
| 44.1 kHz | designed, the 20 kHz band's upper edge held | designed | designed, that edge held by edges |
| 48, 88.2, 96 and 176.4 kHz | designed | designed | designed |
| 192 kHz | refused at band 0 (20 Hz) | designed at one section, refused at band 0 at three | designed |
| 384 kHz | no list: `at_rate()` refuses the 20 Hz centre in `float` | no list | designed |

The low end is `float`'s: the seam's sections take a corner down to 1e-4 of the rate in `float`
(`sketch/nodes.h`), 19.2 Hz at 192 kHz, and the 20 Hz band's lower edge (17.8 Hz) and the lower of a
pair's two corners fall under it. So a `float` RTA of the standard 31 bands exists at 44.1 to 176.4 kHz
and not at 192 kHz, where the list must start at 25 Hz or the bank be `double`; a vocoder's list by
its centres reaches 192 kHz at one section alone. The top end is held (MB57) and the low end is
refused, `refused_band(spec)` naming the band and the caller shortening the list.

**The range of Q** (`range:`). The kernel takes a damping of 1/100 to 16, and the limit is on a
section's damping, not on the band's Q. By its centre, where the band's `d` is 1 / Q, the sharpest Q
designed at 1 kHz at 48 kHz, searched to a hundredth, is 100.00 at one section, 70.70 at two, 49.99
at three and 38.26 at four, since a pair's sections are sharper than the band, and the same 100.00
at 10 kHz; the widest band is a Q of 0.0625 at one and three sections and 0.0100 at two and four.
By its edges the band's `d` is the warped edges' difference over their mean, so the range moves with
the centre: at 1 kHz the sharpest Q at one section is 100.28 and the widest 0.0741, and at 10 kHz
the sharpest is 135.51, 95.82, 67.75 and 51.85 at one to four sections and the widest 0.2000 at one
and three and 0.0100, the search's own end, at two and four: a wide band's upper edge is held, and
what stops it is its damping.

**The latency is not one number, and its two are a scan's** (`latency:`,
`bank.the_latency_spans_the_bands_group_delays`). The bands' group delays differ a thousandfold, and
a band's greatest delay is not at its centre or at an edge: at one section it is just inside the
lower edge, and at more it is the peak a Butterworth's delay has before each edge. So the designer
takes each band's delay at its centre, its two edges and 63 frequencies between the edges, spaced by
ratio, and states the middle and half the spread of them all. The test reads the same words at 2049
frequencies a band, and the output's own delay (the phase's slope of each band's impulse response,
4,194,304 frames at 48 kHz) at the two extremes it finds:

| 31 third-octave bands | Stated, frames | Stated span | The words' delay across the pass bands | At centres and edges alone |
|---|---|---|---|---|
| 48 kHz, `double`, 1 section | 1665.27 +- 1664.14 | 1.136 to 3329.409 | 1.136 to 3329.464 (band 0 at 19.818 Hz) | 1.136 to 3318.308 |
| 2 sections | 3068.59 +- 3065.38 | 3.214 to 6133.967 | 3.214 to 6133.972 (band 0 at 18.436 Hz) | 3.214 to 5300.337 |
| 3 sections | 5032.57 +- 5026.91 | 5.665 to 10059.479 | 5.664 to 10059.646 (band 0 at 18.112 Hz) | 5.681 to 9369.761 |
| 4 sections | 7232.34 +- 7225.05 | 7.284 to 14457.387 | 7.284 to 14458.124 (band 0 at 17.984 Hz) | 8.398 to 13850.448 |
| 48 kHz, `float`, 1 section | 1665.27 +- 1664.14 | 1.136 to 3329.410 | 1.136 to 3329.464 | 1.136 to 3318.988 |
| `float`, 3 sections | 5032.57 +- 5026.91 | 5.664 to 10059.483 | 5.664 to 10059.648 | 5.681 to 9367.943 |
| 96 kHz, `double`, 1 section | 3331.03 +- 3327.79 | 3.240 to 6658.819 | 3.240 to 6658.928 (band 0 at 19.818 Hz) | 3.240 to 6636.616 |

In `double` the output's own delay at those extremes is the words' to the digits shown (within
2.1e-11 as a fraction at the centres and edges); in `float` it is 3330.141 frames at one section and
10057.525 at three, within 0.00026 of the words'. The stated span is a scan's and not a proof: its
greatest delay is under the finer scan's by 0.055 frames in 3329 at one section and 0.74 in 14458
at four, and the test holds it to a 2000th. Centres and edges alone, which the designer took before
it was verified, missed the greatest delay by 0.3 % at one section, 15.7 % at two, 7.4 % at three
and 4.4 % at four. The 20 Hz band's centre is 3318.3 frames late at one section and the 20 kHz
band's 3.217. A chain that aligns a path with a bank gets a number that is right for no band.

**The lowest band's tail** (`tail:`). The bank's tails are the slowest band's, each band's the sum
of its sections' as `catenae::svf_design` reports them. For the 31 third-octave bands at 48 kHz:

| | Practical tail (120 dB) | Exact tail | The 20 Hz band's impulse response, measured: last within 60 dB of its largest, and within 120 dB |
|---|---|---|---|
| `float`, 1 section | 47437 frames (0.99 s) | 551977 frames (11.5 s) | frame 22949 (0.48 s); frame 45025 (0.94 s) |
| `float`, 2 sections | 134727 frames (2.81 s) | 1568118 frames (32.7 s) | frame 37518 (0.78 s); frame 71513 (1.49 s) |
| `float`, 3 sections | 238235 frames (4.96 s) | 2771764 frames (57.7 s) | frame 50850 (1.06 s); frame 102926 (2.14 s) |
| `double`, 1 section | 47428 frames (0.99 s) | 4677625 frames (97.5 s) | frame 22941 (0.48 s); frame 45024 (0.94 s) |
| `double`, 3 sections | 238250 frames (4.96 s) | 23566064 frames (491.0 s) | frame 50853 (1.06 s); frame 102930 (2.14 s) |

So a 20 Hz third-octave band's practical tail at 48 kHz is a second at one section: the bank states
47437 frames and the band is measured within 120 dB of its largest at frame 45025. At two and three
sections the stated figure is a sum of sections and is a bound, not the band's own: 4.96 s stated
against 2.14 s measured at three. In the sense a chain's flush reads it, a full-scale tone at the
band's centre and then silence, the last output above 1e-6 of full scale is 45715 frames into the
silence at one section, 0.964 of the stated tail, 68421 at two (0.508) and 97100 at three (0.408), in
`float` at 48 kHz: at one section the stated tail has little to spare. At 96 kHz the frames double
and the seconds stay (94806 frames, 0.99 s). The exact tail is what a flush to silence costs, 11.5 s
in `float` and 97.5 s in `double` at one section, and after it the largest output over 4096 frames
more was 0 at one section and 2.82e-38 at three, under the residue the bank states (1.6e-32). The
residue of a cascade is an estimate made here, not the library's: the library states a residue for a
section.

**The meter's settling** (`ballistics:`). With F (0.125 s) at 48 kHz a tone's reading is within 0.1
dB of its final value 0.475 s after the tone starts, and with S (1 s) 3.783 s after; it falls 4.319
dB a time constant with F and 4.340 with S (10 log10 e is 4.343). The rise misses the exponential
alone by 0.1145 dB with F, and by 0.0388 dB when the exponential is taken 66 frames late, the 1 kHz
band's own delay: a band's reading lags by the band's group delay, 3318 frames for the 20 Hz band,
which no time weighting removes. With S the two figures are 0.0138 and 0.0046 dB.

**A level has a dead band, and a time constant a longest in `float`** (`dead band:`, `long:`). The step is
`(y^2 - m) a`, `a` about 1 / T, and one under half the level's last place leaves the level where it
stands. So a level stops short of a steady square by up to half its last place over `a`, which is T 2^-24
of the level at the most in `float`: a sixteenth at T of 2^20. A square that does not move shows it whole,
where the level rose to it and where it fell to it, and a tone at a quarter of the rate, whose square a
band nearly holds still, comes near it through the meter, against the `double` meter's reading
(`meter.a_level_stops_short_of_a_steady_square_by_its_dead_band`):

| Time constant, frames | Rose to a square, dB off | Fell to one | The meter, a tone at a quarter of the rate |
|---|---|---|---|
| 48,000 (S at 48 kHz) | -0.0124 | +0.0124 | -0.0113 |
| 524,288 | -0.1336 | +0.1379 | -0.1273 |
| 1,048,576, the longest in `float` | -0.2633 | +0.2803 | -0.2586 |

The first two columns are the Limit. A tone whose square moves within the time constant dithers its own
rounding and stops nearer, and the table below, of such a tone, is not the worst. The reading a meter gives
after eight time constants of a tone, and its fall over one time constant of silence, against the
exponential's:

| Time constant, frames | What ran | Reading, dB off | Fall a time constant, dB off 4.3429 |
|---|---|---|---|
| 192,000 (S at 192 kHz) | the meter, `float` | -0.0033 | -0.0008 |
| 524,288 | the meter, `float` | -0.0158 | -0.0019 |
| 1,048,576 (21.8 s at 48 kHz) | the meter, `float` | -0.0390 | -0.0047 |
| 1,048,576 | the meter, `double` | +0.0000 | -0.0001 |
| 1,048,576 | the step alone, `float` | -0.0389 | -0.0045 |
| 4,194,304 | the step alone, `float` | -0.0377 | -0.1043 |
| 16,777,216 | the step alone, `float` | -0.0539 | +1.6777 |

So a meter refuses a time constant past `longest_time_constant_frames`, 2^(digits - 4) frames,
`out_of_range`: 1,048,576 in `float`, where a dead band is 0.28 dB at worst, and 2^49 in
`double`. The last two rows are the step with no meter round it, since the meter no longer makes
one. A longer average in `float` would be another method (the mean of a decimated square, or a
`double` level), which this sketch did not write. At a time constant the bound allows, a quiet tone
reads as a loud one does: with S at 192 kHz a tone of amplitude 1 reads -3.0100 dB after 10 s and
one of 1e-6 reads -123.0112 dB, 0.0013 dB apart less the 120.

**A level below the smallest normal value reads 0**, taken at each whole hop, where a result is taken,
and nowhere else. Under flush-to-zero this changes nothing. Where nothing flushes, it stops a level
standing at a subnormal for ever. Either way no result depends on how the input is cut into calls, as
CAT-TAP-002 promises of a `tap`: of 6004 results of a level falling through the bottom of `float`, a hop
at a time against seven frames at a time, 0 differ on a thread that flushes and 0 on one that does not
(`split:`, `meter.a_split_changes_no_result_where_nothing_flushes`, x86-64 alone). The first writing
took the floor at the end of each piece of a call, and 4 of the 6004 differed; that is the mutant
`floor_at_the_call_s_end`, which the test kills. The audit level does not stop such a thread at the
meter, as it does at the bank's own `run` (MB64).

**What the ramping form costs** (`bank/out/cost-<key>.txt`, `ramp_workload.cpp`). Instructions,
`float`, mono, calls of 64 frames, over 10 bands of one section and 31 of three. "At rest" is what a
call costs over the static form's: the compare and the calls around it. "Started" is a new design's
words taken and a ramp set going:

| | 10 x 1: at rest, a call | A frame of a ramp, of a resting one | Started | 31 x 3: at rest, a call | A frame of a ramp, of a resting one | Started |
|---|---|---|---|---|---|---|
| host | 203.2, 1.35 % | 530.6, 2.26 | 859.3 | 7,369.0, 6.76 % | 4,216.0, 2.48 | 7,532.9 |
| M4, soft float | 162.2, 0.05 % | 11,881.1, 2.45 | 16,986.5 | 1,799.5, 0.06 % | 107,867.0, 2.46 | 159,785.8 |
| M4F | 178.3, 1.83 % | 387.0, 2.55 | 1,396.8 | 1,673.1, 2.74 % | 3,227.8, 3.38 | 8,969.9 |
| M33 | 178.3, 1.83 % | 387.0, 2.55 | 1,358.8 | 1,672.2, 2.74 % | 3,073.2, 3.22 | 8,628.4 |
| M55 | 207.3, 2.29 % | 386.3, 2.73 | 1,350.5 | 1,734.3, 2.93 % | 3,381.4, 3.66 | 8,415.1 |

The host's 7,369 is not the compare, which is 1,223 of it (below): g++ makes a copy of the resting loop for
the static form's workload (`.constprop` in its symbols) and none for the ramping one's 31 bands of three, and
the copy takes fewer instructions, the same source in each. No board shows it.

The ways a new design could be noticed, 31 bands of three sections, a call where nothing changed:

| | host | M4, soft float | M4F | M33 | M55 |
|---|---|---|---|---|---|
| Three words a section, stopping where one differs: what the bank does | 1,223 | 1,504 | 1,504 | 1,504 | 1,504 |
| The same, one answer at the end | 1,225 | 1,507 | 1,507 | 1,507 | 1,415 |
| All five words, by the C library's `memcmp` | 576 | 4,219 | 4,219 | 4,219 | 4,219 |
| A 64-bit word the design's maker hashed | 12 | 20 | 20 | 20 | 20 |
| Each band's words as the resting loop loads them | 869 | 1,118 | 1,179 | 1,181 | 1,148 |

`memcmp` is quicker on the host alone, and needs a copy of all five words. The compare inside the resting
loop finds a new design at a band after the bands before it have run the call, so no one count could serve
the bank. The hashed word sees only a design that was made again (MB72, below). No Hexagon count: there is
no toolchain for it here.

**At MinSizeRel**, the build catenae's boards run their batteries in, g++ left a section's frame and a ramp's
word out of line in the ramping form, a call each, a section each, and not in the static form
(`bank/out/small.txt`, `bank/small.sh`). Both are always inlined now, as the crossover's are, and every
row's checksum is the one it was. Instructions a mono frame, calls of 64, left to the compiler, always
inlined, and at Release:

| | host | M4, soft float | M4F | M33 | M55 |
|---|---|---|---|---|---|
| Static, 10 x 1 | 243.9; 243.9; 234.7 | 4,954.0; 4,954.0; 4,852.2 | 152.4; 152.4; 152.0 | 152.4; 152.4; 152.0 | 152.9; 152.9; 141.3 |
| Static, 31 x 3 | 2,363.2; 2,363.2; 1,702.6 | 45,321.6; 45,321.6; 43,815.9 | 2,341.8; 2,341.8; 955.2 | 2,341.8; 2,341.8; 955.2 | 2,338.9; 2,338.9; 924.2 |
| Ramping, at rest, 10 x 1 | 379.6; 249.2; 237.8 | 5,028.5; 4,958.1; 4,854.7 | 351.7; 160.6; 154.7 | 351.7; 160.6; 154.7 | 352.8; 162.1; 144.5 |
| Ramping, at rest, 31 x 3 | 2,754.8; 2,411.4; 1,817.7 | 45,218.7; 45,375.1; 43,844.0 | 2,555.2; 2,399.3; 981.4 | 2,555.2; 2,399.3; 981.3 | 2,553.4; 2,397.5; 951.3 |
| A frame of a ramp, 10 x 1 | 920.9; 530.7; 530.6 | 12,204.8; 12,016.2; 11,881.1 | 809.4; 399.4; 387.0 | 809.4; 389.4; 387.0 | 809.4; 389.7; 386.3 |
| A frame of a ramp, 31 x 3 | 9,400.0; 6,296.2; 4,216.0 | 114,410.2; 113,111.7; 107,867.0 | 9,687.8; 8,014.3; 3,227.8 | 9,690.7; 8,017.2; 3,073.2 | 9,690.7; 8,017.2; 3,381.4 |

It takes the ramping form on a core with an FPU to 0.46 of what it cost at rest and to 0.48 or 0.49 on a
ramp, at ten bands of one section, and to 0.94 and 0.83 at 31 of three. What is left at three sections, 2.45
times Release on the M4F, is in the static form too, which never called out: at `-Os` the loop over a band's
sections stays a loop over their words in memory. Writing that loop out by the count of sections was not
tried. On the boards with a fused multiply-add the rows of 31 bands of three have another checksum at Release
than here, whether inlined or not, since a workload is built with the compiler's own contraction.

**The resting loop out of line costs the host's static form.** At `07e11a7` a frame of the static
form, 31 bands at three sections in buffers of 64, was 1670.5 instructions on the host and 955.1 on
the M4F (that commit's `cost-host.txt` and `cost-m4f.txt`); as a function of its own it is 1702.6 and
955.3. The loop was in `run()` itself then. A compiler may still copy it into its caller (MB42).

**Taking a table on the audio thread is not free** (`bank/out/cost-<key>.txt`). `from_table()`
checks every section, and a design that views and crosses threads as its table is made there. For
the 31 bands at three sections in `float`, mono, one `from_table()` and `set_design()` is:

| Instructions | A frame of the bank, in buffers of 64 | A table taken | In frames of the bank |
|---|---|---|---|
| host | 1702.6 | 15031.1 | 8.8 |
| M4, soft float | 43784.5 | 328835.8 | 7.5 |
| M4F | 955.3 | 15617.6 | 16.3 |
| M33 | 955.3 | 15431.5 | 16.2 |
| M55 | 925.7 | 15842.1 | 17.1 |

The second figure is a taken table and a call of one frame less a buffer's frame, so it carries the
set-up of that call too. A table that fails the check reaches the handler on that thread.

Making a table is dearer, and is no work for the audio thread: `from_spec()` costs 20,004
instructions a section on the host and 20,256 on the M4F at that shape, and a design that views its
table makes each band twice, once to judge the spec and once to write.

**No class is claimed.** F is 125 ms and S is 1 s as IEC 61672-1's time weightings are recalled; the
standard was not read for this sketch, nor was IEC 61260-1's mask for a fractional-octave band, and
the meter claims no class of either (MB12). The readings above say what a Butterworth band of each
order reads; whether that is inside a class's mask is not known here.

## What the design records

The maintainer answered the draft's list on 2026-12-25; its numbers are the design's.

- The ramping bank is built, and `steps` is a bank's default (MB52); its length is always written
  (MB41); the resting loop is out of line in each form and may be copied (MB42); when a ramp starts,
  and one count for the bank, are the crossover's (MB40), and a ramp is in no tail (MB8).
- An upper edge is held at 0.49 of the rate and a centre that does not fit is refused, named by
  `refused_band(spec)` (MB57). The seam's `at_rate()` refuses a list without saying which row.
- Five words a section, by value to 512 bytes and a view beyond, the type deciding (MB53); a
  section's gain at its output (MB54); two fits, `edges` by default (MB55); a Q to 100 at one section
  (MB56); the latency the middle of the delays and half their spread, the tails the slowest band's
  (MB58); a large design moves between threads as its table, checked where it is taken (MB59); the
  default spec (MB60); a bank in ROM a table generator's output (MB61). The meter's time constant in
  its design and its hop in its type (MB62), `summed` the sum of the channels' mean squares (MB63),
  no check of the thread's flush at the meter (MB64), and a reading's lag a Limit (MB65).

A requirement that says "a band is `svf`" says the same values and the same memory, a zero of either
sign, with contraction off: forming the output with `svf`'s two zero mixes would make the zeros agree
too, at two multiplies and two adds a section. The default spec is made at every count from 1 to 64
with 1 to 4 sections in both formats (`bank.a_default_spec_is_made_at_every_count_of_bands`,
`default:`), as CAT-STAGE-027 asks. It is not made at every count a type can have: more bands over the
same decades are sharper ones, and a section's damping is 1/100 at least, so the last counts it is made at
are 599, 423, 299 and 229 bands at one to four sections, in `float` and in `double`, and the next, whose
bands are of Q 100.1, 70.8, 50.1 and 38.4, is refused, `out_of_range`, as is any larger one
(`bank.a_default_spec_is_made_to_the_count_its_sharpest_section_holds`). The requirement states those four
counts. No list of that many bands is a use anyone named.

Two things this part had left open the maintainer answered on 2026-12-26, both as built, with what each
was weighed against:

- **How a new design is noticed** (MB72). The bank compares three words a section with the state's copy of
  its goal, every call, which a call at rest pays for (the table under "What the ramping form costs"). A
  64-bit word that the design's maker hashes costs a call next to nothing and 8 bytes of the design, and
  does not see a table written again under a design that was not made again: the bank would then run the
  new words at rest with no ramp. So a viewed table written again is ramped to, whether or not
  `set_design()` is called. It is a safeguard and not a second setter: the latency, the tails and the
  residue the bank reports are the old design's until `set_design()` is called, which the caller does before
  the next call. A table is written only between calls, by the thread that runs the bank or with it stopped.
- **Which bands the held edge is for** (MB73). Every band read by its edges, wherever it stands in the list,
  so a list of the caller's own may have two held. A band whose centre is at or past 0.49 of the rate is
  refused however sharp it is, as "The held edge" says. With the standard lists it is the last band alone.

And a third he settled the same day: the straight line of the three words is kept (MB52), its Limit is
stated, hosts are told to make a far move through designs between, and the bank makes none of its own ("How
loud a band is on the way").

An addition no answer asks for, and not built: `held_band(spec)`, the first band whose upper edge is
held and `Bands` where none is, beside `refused_band(spec)`. It would be one comparison a band from the
spec alone, as the test's own `is_held()` computes it (`bank/bank_support.h`). Only the card says that a
band reads low, as the maintainer answered.

## Found in the library and the seam, and not changed

- `catenae::holds_view<catenae::tap<Ch, A>>` does not follow its analyzer, so a `tap` over a meter
  that views would cross a mailbox. `band_meter.h` specialises it for its own meter.
- `catenae::detail::svf_damped` alone accepts held words far from their row's: a table whose `a1`
  was multiplied by 1.5 passed it. `from_table()` here also holds `a1` and `a2` to the row's own
  within four of the format's last bits.
- The seam's `butterworth_q<T>` converts from `double` where it is called (above).
- The offered test support has a harness for a stage and none for an analyzer; the meter is run
  through it as `tap`.

## How a vocoder would be said on this bank

MB13 leaves the vocoder to a design of its own; this part shows only that the bank can express its half. A
vocoder is two banks of one band list, read by their centres with a Q a band: one over the carrier and one
over the modulator, both static. The modulator's bank feeds a follower a band, which is the meter's own
recurrence with a short time constant, or a detector of catedyn's; each follower's level is a gain on the
carrier's band of the same index; and the carrier's bands are summed by a `mix` of `Bands * Ch` inputs. What
this bank gives it: a Q a band (`normalized_bands::q`, `with_q()`), 24 bands (`filter_bank<float, 1, 24>` at
Q 20 is 500 bytes by value, and its responses are in the table above), `band_fit::centre`, the bands side by
side on one port in a known order, and a design that steps or ramps. Two bands may have one centre, which
CatTools' vocoder makes when it holds its centres to 0.45 of a low rate: `explicit_bands()` refuses such a
list, since a maker's list ascends, and the bank asks nothing of the order, so the list is written as an
aggregate, its count the type's as ever, and the two bands are the same words and the same output
(`bank.two_bands_of_one_centre_are_made`). What it does not: a Q above 100 at one section (70, 49 and 38 at
two to four), so a vocoder's sharpest bands are refused; a gain a band, which is a stage this part did not
write; and a key into the bands, which MB13 leaves to that design.

## Mutants

`bank/mutants.py` changes one thing at a time in a copy of the sketch (the designer, the bank, the
meter), builds the part with g++ at `boundary` and `-O1` and runs its tests; a mutant is killed when a
test fails or the part no longer compiles. The slow tests run only where the quick ones found nothing,
so a line that names one test does not say that no other would have failed.

The run (`bank/out/mutants.txt`, its last line): 83 mutants, 82 killed, 1 survived, 0 not judged; 21 in
the designer, 43 in the bank and 19 in the meter. The survivor, `ramp_a_frame_longer`, runs a ramp's
last frame by the ramp's loop and not by the one at rest. With no frame of ramp left that loop reads
the goal's own words and derives their `a1` and `a2` as the designer did, so with contraction off no
bit differs and no test can tell; the frame is the resting loop's so that it is one where a multiply
and an add may be fused. What the figure is worth:

- Four are refused by the compiler and not by a test: `by_value_to_256_bytes` by the bank's maker's
  own static assertion, `by_value_to_1024_bytes` by the meter's of its bytes, and
  `exact_latency_claimed` and `in_place_claimed` by catenae's stage traits.
- `no_floor` and `floor_at_the_call_s_end` are killed by x86-64's two tests alone: on another host they are
  compiled out and the mutants survive. The second is the floor as it was first written, at the end of each
  call's piece, which made a result hang on the split.
- `time_constant_under_a_frame` survived the full run once the coefficient had its upper bound
  (`coefficient_to_one` is the mutant of that), since the bound refuses all but the last place under a frame. The
  test now asks for that last place, and the mutant was run again (`--merge`).
- `viewed_table_unchecked` was not in the first list and survived the tests as they then stood: a
  check of small tables says nothing of large ones, and
  `a_table_a_design_views_is_checked_as_one_it_holds` was written for it. `refused_table_written`,
  `viewed_table_checked_in_part`, `latency_without_the_scan` and the three on the longest time
  constant were added with the repairs they check.
- Four of the ramp's survived its first tests: a `k` with no lower end, a length past 2^24 written by
  hand, a length of 0 divided by, and `with_ramp_frames()` writing 0. Two tests were written for them
  and one was given a check. The lower end is reached only by a ramp near 2^24 frames, where the step
  times the frames left rounds past the ramp's whole way
  (`ramping_bank.a_word_a_long_ramp_rounds_under_its_lower_end_is_held_there`). That test ran a rising
  `k` alone at first, and a bank whose `g` had no lower end passed every test; it runs a rising `g` too,
  and `ramp_floor_missing_g` is the mutant that shows it. Of 256 ramps of 16,777,215 frames each way the
  first word of 103 whose `k` rises, and of 102 whose `g` does, comes out under its start before it is
  held (`floor:`).
- A mutant that only trips a warning of its own, a variable it left unused, is reported as not
  judged and is written again.
- The mutants are a list of faults in three files. They do not reach the audit level's checks, the
  board's builds, the programs or the refusal cases, and a fault outside the list is not shown to be
  found.

## Shapes for the counts

`bank/shapes.cpp` holds each type a count is asked of, made and run as a workload would
(`bank/out/shapes-host.txt` is its output, a checksum a type). A workload takes the same shape:

```cpp
// 10 octave bands, stereo: 220 bytes, by value.
const auto bands = *sketch::at_rate<float>(*sketch::standard_bands<10>(31.5f, 16000.0f), 48000.0f);
const auto bank  = sketch::filter_bank<float, 2, 10>::from_spec({bands, sketch::band_fit::edges});

// 31 third-octave bands, stereo, Sections 1 or 3: a view of a table the caller keeps.
static std::array<sketch::band_section<float>, 31 * Sections> table{};
const auto thirds = *sketch::at_rate<float>(*sketch::standard_bands<31>(20.0f, 20000.0f), 48000.0f);
const auto wide   = sketch::filter_bank<float, 2, 31, Sections>::from_spec({thirds, sketch::band_fit::edges}, table);

// 24 bands of Q 20, mono, a vocoder's: 500 bytes, by value.
const auto plain   = *sketch::at_rate<float>(sketch::spaced_bands<24>(50.0f, 12000.0f)->with_q(20.0f), 48000.0f);
const auto vocoder = sketch::filter_bank<float, 1, 24>::from_spec({plain, sketch::band_fit::centre});

// The 31 bands that ramp over 480 frames, a new design in the same table; the state is reset first.
auto moving = sketch::filter_bank<float, 2, 31, Sections, sketch::redesign::ramps>::from_spec(
    {thirds, sketch::band_fit::edges}, table, 480);

// The run: out holds Bands * Ch values a frame; a static state is at rest as it stands.
static sketch::filter_bank<float, 2, 10>::state state{};
catenae::no_workspace                          workspace{};
bank->run(state, workspace, in, out);

// The meter over the 31 bands, Ch 1 or 2, time weighting F: analyze, then read.
using meter_t    = sketch::band_meter<float, Ch, 31, Sections>;
const auto meter = meter_t::from_spec({{thirds, sketch::band_fit::edges}, sketch::time_weighting_fast<float>(48000)}, table);
static meter_t::state levels{};
meter->analyze(levels, in);
const auto& reading = meter->result(levels);
```

The work a frame is the sections: 31 third-octave bands are 31, 62 and 93 sections a frame at one,
two and three sections a band for one channel and 62, 124 and 186 for two
(`bank/out/sizes-host.txt`, `built:`), and the meter adds two multiplies and two adds a band's channel.
The bank runs band by band over the buffer, not frame by frame over the bands.
