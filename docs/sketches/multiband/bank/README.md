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
| `bank/list_bits.cpp`, `same_bits.sh` | the words every list and rate is given, and three sharp bands past 0.49 of the rate, against an earlier commit's |
| `bank/prove.sh`, `mutants.py` | the record's two scripts |
| `bank/out/` | what they wrote |

Of `catenae::detail` the two headers name `svf_damped`, `svf_finite`, `k_svf_max_ramp_frames`,
`k_audit_level`, `flush_to_zero_as_stated`, `power_db` and `reading_t`, with the seam's names (`sketch/nodes.h` lists
its own). The library would have to offer these, or the bank be written inside it.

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
bank/same_bits.sh [COMMIT]                        # every design's words beside COMMIT's (07e11a7): bank/out/same_bits.txt
```

Every number below is a line of a file in `bank/out/`, named where it is quoted. The tests' lines
open `[ bank ]` and a word (`response:`, `tail:`, `ballistics:`), and are the same text in all four
host trees (`cmp bank/out/tests-host-g++-boundary.txt bank/out/tests-host-clang++-18-audit.txt`, and
the other two).

What was run: g++ 13.3.0 and clang++ 18.1.3 on x86-64 at `boundary` and `audit`, 220 CTest tests in
each of the four trees (191 of them the image's own), each compiler again under catenae's own
warning sets as errors (`STRICT=1`, built and not run), and the image under g++'s address and
undefined-behaviour sanitizers at `audit` (`bank/out/sanitized.txt`); arm-none-eabi-g++ 13.2.1 under
QEMU for the Cortex-M4 without a floating-point unit, the M4F, the M33 and the M55 at `boundary`, and
the M4F and the M55 at `audit`, 179 of the image's tests; and the counted rows on the host and the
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
  edges are where the list puts them at any rate.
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

The answer was "Held at 0.49 by default", and this part reads "by default" as the fit: `edges` is what a
spec has when nothing is written, and by `edges` the edge is always held. No argument asks for the
refusal instead, and `centre` is another band and no way back to the asked one (question 3 at the end).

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

Of the two lists nothing else moved: `bank/same_bits.sh` designs both lists at 44.1, 48, 88.2 and 96 kHz, one to three
sections, both formats and both fits, here and at `07e11a7`, and 84 of the 96 are the same bits; the
other 12 are the ones at 44.1 kHz by their edges, refused there (`bank/out/same_bits.txt`).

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

**The stage contract** (`banks/*.the_stage_contract_holds`, twelve configurations: octave,
third-octave and Q-20 lists, one and two channels, one to three sections, `float` and `double`, by
value and by view). `catenae::stage_traits` forms, the state is the sections' memory and nothing else, and the generic
harness's four checks pass (`reset_ignores_storage`, `counts_are_exact`, `arrival_numbers_hold`,
`splitting_is_bit_exact`).
`bank.in_a_chain_its_output_port_is_bands_times_channels` joins it to a `mix` of `Bands * Ch`
inputs; a `mix` of another count does not compile, in the chain's own words (`bank_joint_channels`).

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
a fingerprint over them, is not, so the bank is not `svf` to a pin (question 3 below).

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
  `from_table()` rejects a coefficient under the longest's; the next value above each bound is
  refused and the bound itself is made. The same test holds the two lines that pin
  `time_weighting_fast()` and `time_weighting_slow()` (6000 frames at 48 kHz, 44100 at 44.1 kHz),
  and no other test would miss them: the tone's and the noise's readings are averages a time
  constant barely moves.
- `meter.a_long_time_constant_in_float_is_right_to_its_bound` (`long:`), under Limits.
- `meter.an_input_that_is_not_a_number_stays_in_the_reading_until_a_reset`,
  `a_level_that_would_be_subnormal_reads_zero_where_nothing_flushes` and
  `where_nothing_flushes_a_level_under_the_smallest_normal_depends_on_the_split` (x86-64 alone: they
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

**On the boards** (`bank/out/proof-<board>.txt`, `tests-<board>-boundary.txt`; `tests-m4f-audit.txt`
and `tests-m55-audit.txt`). The test image runs under QEMU with twelve tests compiled out, 179 of the
host's 191: ten measurements whose signals are megabytes the board has not (`BANK_HOSTED_TEST`) and
the two that clear an x86-64 thread's bits. Where a board runs the same case its line is the host's
text (the octave bands' responses, `nyquist:`, `step:`, `refusals:`, `rates:`, `tone:`,
`ballistics:`, `ramp:` and the lists' `held:`); `range:` is searched there by whole Qs. What differs is the board's: a view is 24
bytes, and 28 with a ramp's length; `long double` is `double` there, so the words are within 1.39e-13 dB; the harness runs 400
frames where the host runs 1000 to 2000, 62 channels of `double` at the host's lengths being past
the M55's 2 MB; and the comparison with `svf` runs 512 frames of noise and 1024 of a ring-down, no
value differing. `float_probe.cpp` makes the 31-band bank at three sections in each form and a meter in `float`
at run time and runs them, and catenae's link-stage gate finds no software double in it on the four
boards; the same image with one design made in `double` is refused where `double` is software
(`bank.link_gate.float_probe`, `bank.link_gate.float_probe_with_double`; the M55 has a `double`
unit). The gate found one thing while this was written: the seam's `butterworth_q<T>(order, i)`
casts a `double` table where it is called, so with an order known only at run time a `float`
designer converted from `double` on the target. The designer here reads a table in its own type made
in a constant expression (`pair_q`, `bank/filter_bank_design.cpp`).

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

**Words between two designs are no design, and can be louder than either.** At one section `k` and
`m1` are the same number and move together, so every row of a ramp is a band whose peak is 0 dB. At
two to four sections it is so where the two designs have one damping `d`, each section's `g` then
being the same share of `g0`, and not where their dampings differ. By `centre` one Q is one damping.
By `edges` it is not, since the damping is the warped edges' difference over their mean, and a held
edge gives a band one of its own. By their centres the model finds, at rest on such words, over 200
pairs drawn of each kind, +0.00 dB for one Q and two centres; +3.20, +5.14 and +8.34 dB for one
centre and two Qs at two, three and four sections; and +11.60, +18.15 and +28.21 dB for both
(`../model/out/q9_bank_motion.txt`, B). The stage passes near it where the ramp is slow
(`bank/out/motion.txt`, B), the most any tone comes out at:

| A ramp of | a step | 480 | 4,800 | 48,000 frames |
|---|---|---|---|---|
| 256 Hz, Q 0.35 to 11.18, one section | -0.55 | -0.02 | -0.00 | -0.00 dB |
| the same, two sections | -0.07 | +1.28 | +2.67 | +3.16 dB |
| the same, three | +0.17 | +1.04 | +3.47 | +4.76 dB |
| 30 Hz, Q 0.45 to 13,545 Hz, Q 7.51, two | -0.05 | +11.11 | +11.47 | +11.52 dB |
| the same, three | +0.18 | +17.26 | +17.96 | +18.06 dB |
| 30 Hz to 13,545 Hz, Q 7.51, three | +0.18 | +0.70 | +0.78 | +0.78 dB |

Q 20 to 5 at one centre is +0.03 dB at three sections. By their edges, bands of one Q
(`../model/out/q9_bank_motion.txt`, B): over 200 pairs an order with no edge held, +0.00 dB, and as
much over 200 more with an edge within 3 % of 0.49; with an edge held, or both, up to +1.61, +1.53
and +3.20 dB at two, three and four sections. No drawn pair is the worst: of the three pairs below
the first two have both bands' edges held and the last neither, one of its edges 27 Hz under 0.49 of
the rate. On the stage, at 48 kHz, the most any tone of 121 from 2 kHz to 23,520 Hz comes out at:

| A ramp of | a step | 480 | 4,800 | 48,000 frames |
|---|---|---|---|---|
| Q 0.353, 7,986 to 23,218 Hz, one section | +0.28 | +0.00 | +0.00 | -0.00 dB |
| the same, two sections | +9.75 | +2.75 | +2.75 | +2.76 dB |
| the same, three | +10.37 | +2.88 | +2.91 | +2.91 dB |
| the same, four | +12.80 | +5.51 | +5.52 | +5.52 dB |
| Q 1.417, 17,455 to 23,193 Hz, four | +3.35 | +1.55 | +1.57 | +1.57 dB |
| Q 1.618, 17,329 to 15,172 Hz, four | +16.26 | +0.13 | +0.31 | +0.34 dB |

So a list read by its centres, its Qs kept, has no louder words on the way. One read by its edges has
them where a band's upper edge is held, or at four sections nearly is, and any list that takes a wide
band to a narrow one has, at two sections or more, and the further the two are apart the louder. An
analyzer's two lists at 44.1 kHz are not among them: no move between the held band and another of its
list is above +0.00 dB at any order. In the table by edges a step is louder than any ramp.

**With no input nothing grows.** `svf`'s argument holds a section at a time: with `g` and `k` above 0
and `a1` and `a2` the row's own, a frame changes `ic1^2 + ic2^2` by `4 g (v0 v1 - k v1^2)`, which with
no input is not above 0, whatever the words were a frame before. So no run of designs makes a band's
first section louder in silence; the later ones are fed by it and rest after it. Measured with a new
design before every frame, 31 bands' centres and Qs drawn at random, over 40,000 frames of silence
(`bank/out/motion.txt`, C): the first section's energy grows in a frame by at most 1.4e-07 of itself
in `float`, its rounding, and by nothing in `double`, and the output comes to 0 in `float`. With an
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

**The latency is not one number** (`latency:`,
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

**A time constant has a longest in `float`** (`long:`, `dead band:`). The step is `(y^2 - m) a`, `a`
about 1 / T, so a level moves by about 1 / T of itself a frame, and as T nears 2^24 frames that move
nears the level's last place and is rounded away. The reading a meter gives after eight time
constants of a tone, and its fall over one time constant of silence, against the exponential's:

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
`out_of_range`: 1,048,576 in `float`, where the reading is 0.0390 dB low at worst, and 2^49 in
`double`. The last two rows are the step with no meter round it, since the meter no longer makes
one. A longer average in `float` would be another method (the mean of a decimated square, or a
`double` level), which this sketch did not write. At a time constant the bound allows, a quiet tone
reads as a loud one does: with S at 192 kHz a tone of amplitude 1 reads -3.0100 dB after 10 s and
one of 1e-6 reads -123.0112 dB, 0.0013 dB apart less the 120.

**A level below the smallest normal value reads 0**, taken at the end of each piece the meter runs
(at most a hop). Under flush-to-zero this changes nothing and no result depends on how the input is
cut into calls. Where nothing flushes, it stops a level standing at a subnormal for ever, and there
a reading that small depends on the split (`split:`): of 6004 results of a level falling through the
bottom of `float`, a hop at a time against seven frames at a time, 4 differ, the largest a level of
1.83e-38, 1.55 times the smallest normal value, and 0 differ where the thread flushes. The audit
level does not stop such a thread at the meter, as it does at the bank's own `run`.

**What the ramping form costs** (`bank/out/cost-<key>.txt`, `ramp_workload.cpp`). Instructions,
`float`, mono, calls of 64 frames, over 10 bands of one section and 31 of three. "At rest" is what a
call costs over the static form's: the compare and the calls around it. "Started" is a new design's
words taken and a ramp set going:

| | 10 x 1: at rest, a call | A frame of a ramp, of a resting one | Started | 31 x 3: at rest, a call | A frame of a ramp, of a resting one | Started |
|---|---|---|---|---|---|---|
| host | 179.2, 1.19 % | 520.6, 2.22 | 893.3 | 1,293.0, 1.12 % | 4,216.9, 2.35 | 7,253.3 |
| M4, soft float | 163.2, 0.05 % | 11,881.5, 2.45 | 17,036.1 | 1,828.5, 0.07 % | 107,588.0, 2.46 | 160,063.6 |
| M4F | 232.2, 2.39 % | 386.7, 2.55 | 1,413.0 | 1,673.2, 2.74 % | 3,227.8, 3.38 | 9,061.7 |
| M33 | 236.2, 2.43 % | 386.8, 2.55 | 1,358.1 | 1,672.3, 2.74 % | 3,042.2, 3.18 | 8,751.2 |
| M55 | 262.2, 2.90 % | 385.9, 2.73 | 1,414.9 | 1,734.3, 2.93 % | 3,350.4, 3.63 | 8,477.0 |

The ways a new design could be noticed, 31 bands of three sections, a call where nothing changed:

| | host | M4, soft float | M4F | M33 | M55 |
|---|---|---|---|---|---|
| Three words a section, stopping where one differs: what the bank does | 1,223 | 1,504 | 1,504 | 1,504 | 1,504 |
| The same, one answer at the end | 1,225 | 1,507 | 1,507 | 1,507 | 1,415 |
| All five words, by the C library's `memcmp` | 576 | 4,219 | 4,219 | 4,219 | 4,219 |
| A 64-bit word the design's maker hashed | 12 | 20 | 20 | 20 | 20 |
| Each band's words as the resting loop loads them | 869 | 1,118 | 1,179 | 1,181 | 1,148 |

`memcmp` is quicker on the host alone, and needs a copy of all five words. The compare inside the resting loop finds a new design at a band
after the bands before it have run the call, so no one count could serve the bank. The hashed word
sees only a design that was made again (question 1 below). No Hexagon count: there is no toolchain
for it here.

**The resting loop out of line costs the host's static form.** At `07e11a7` a frame of the static
form, 31 bands at three sections in buffers of 64, was 1670.5 instructions on the host and 955.1 on
the M4F (that commit's `cost-host.txt` and `cost-m4f.txt`); as a function of its own it is 1797.5 and
955.3. The loop was in `run()` itself then. A compiler may still copy it into its caller (MB42).

**Taking a table on the audio thread is not free** (`bank/out/cost-<key>.txt`). `from_table()`
checks every section, and a design that views and crosses threads as its table is made there. For
the 31 bands at three sections in `float`, mono, one `from_table()` and `set_design()` is:

| Instructions | A frame of the bank, in buffers of 64 | A table taken | In frames of the bank |
|---|---|---|---|
| host | 1797.5 | 14998.2 | 8.3 |
| M4, soft float | 43784.5 | 328835.8 | 7.5 |
| M4F | 955.3 | 15617.6 | 16.3 |
| M33 | 955.3 | 15431.5 | 16.2 |
| M55 | 925.7 | 15873.1 | 17.1 |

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
`default:`), as CAT-STAGE-027 asks.

What no answer decides, each with what was measured:

1. **How a new design is noticed.** The bank compares three words a section with the state's copy of
   its goal, which a call at rest pays for (the table under "What the ramping form costs"). A 64-bit
   word that the design's maker hashes costs a call next to nothing and 8 bytes of the design, and
   does not see a table written again under a design that was not made again: the bank would then run
   the new words at rest with no ramp. `from_table()` would have to hash in a constant expression.
2. **A viewed table written again is ramped to**, whether or not `set_design()` is called. It is a
   safeguard and not a second setter: the latency, the tails and the residue the bank reports are the
   old design's until `set_design()` is called, which the caller does before the next call. A table is
   written only between calls, by the thread that runs the bank or with it stopped. The alternative is
   that only `set_design()` starts a ramp, and then a bank that moves needs two tables.
3. **Which bands the held edge is for.** The answer says the last band. The bank holds every band read by
   its edges, wherever it stands in the list, so a list of the caller's own may have two held, and it
   refuses a band whose centre is at or past 0.49 of the rate however sharp it is, which was designed
   before. The alternative is the last band alone, any other refused as it was. With the standard lists the
   two are one.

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

MB13 leaves the vocoder to a design of its own; this part shows only that the bank can express its
half. A vocoder is two banks of one band list, read by their centres with a Q a band: one over the
carrier and one over the modulator, both static. The modulator's bank feeds a follower a band, which
is the meter's own recurrence with a short time constant, or a detector of catedyn's; each
follower's level is a gain on the carrier's band of the same index; and the carrier's bands are
summed by a `mix` of `Bands * Ch` inputs. What this bank gives it: a Q a band
(`normalized_bands::q`, `with_q()`), 24 bands (`filter_bank<float, 1, 24>` at Q 20 is 500 bytes by
value, and its responses are in the table above), `band_fit::centre`, the bands side by side on one
port in a known order, and a design that steps. What it does not: a Q above 100 at one section (70,
49 and 38 at two to four), so a vocoder's sharpest bands are refused; two bands on one centre, which
CatTools' vocoder makes when it holds its centres to 0.45 of a low rate, and which the seam's lists
refuse; a gain a band, which is a stage this part did not write; and a key into the bands, which
MB13 leaves to that design.

## Mutants

`bank/mutants.py` changes one thing at a time in a copy of the sketch (the designer, the bank, the
meter), builds the part with g++ at `boundary` and `-O1` and runs its tests; a mutant is killed when a
test fails or the part no longer compiles. The slow tests run only where the quick ones found nothing,
so a line that names one test does not say that no other would have failed.

The run (`bank/out/mutants.txt`, its last line): 81 mutants, 80 killed, 1 survived, 0 not judged; 21 in
the designer, 43 in the bank and 17 in the meter. The survivor, `ramp_a_frame_longer`, runs a ramp's
last frame by the ramp's loop and not by the one at rest. With no frame of ramp left that loop reads
the goal's own words and derives their `a1` and `a2` as the designer did, so with contraction off no
bit differs and no test can tell; the frame is the resting loop's so that it is one where a multiply
and an add may be fused. What the figure is worth:

- Four are refused by the compiler and not by a test: `by_value_to_256_bytes` by the bank's maker's
  own static assertion, `by_value_to_1024_bytes` by the meter's of its bytes, and
  `exact_latency_claimed` and `in_place_claimed` by catenae's stage traits.
- `no_floor` is killed by two tests, both x86-64's: on another host they are compiled out and the
  mutant survives.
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
