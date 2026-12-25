<!-- Copyright 2026 Timothy Place -->

# The filter bank and the band meter

Throwaway evidence for the multiband design (`docs/sketches/multiband`), part "bank": the band-pass
filter bank and the meter a real-time analyzer reads, on the seam's band lists and state-variable
sections. Nothing here is library code, and nothing is copied from it unread.

| File | What it is |
|---|---|
| `include/sketch/filter_bank.h` | `filter_bank<S, Ch, Bands, Sections = 1, Redesign = redesign::steps>`, its spec, its table and its design |
| `include/sketch/band_meter.h` | `band_meter<S, Ch, Bands, Sections = 1, Hop = 480, Channels = each>`, an analyzer, with its spec and design |
| `bank/filter_bank_design.cpp` | the compiled designer, in `float` and in `double`, and the meter's coefficient |
| `bank/test_filter_bank.cpp`, `test_band_meter.cpp`, `bank_support.h` | the tests |
| `bank/refusals/` | twelve sources that must not compile, each with the words it must be refused in |
| `bank/sizes.cpp`, `shapes.cpp`, `float_probe.cpp`, `host_thread.h` | programs: the bytes, the shapes a workload takes, the image the link-stage gate reads |
| `bank/contracted.cpp` | a program: a band against `svf` where the compiler may fuse a multiply and an add |
| `bank/workload.cpp`, `cost.py` | the counted rows, a frame of the bank, a table taken on the audio thread and a table made by the designer at three shapes, and the script that divides them |
| `bank/prove.sh`, `mutants.py` | the record's two scripts |
| `bank/out/` | what they wrote |

Of `catenae::detail` the two headers name `svf_damped`, `svf_finite`, `k_audit_level`,
`flush_to_zero_as_stated`, `power_db` and `reading_t`, with the seam's names (`sketch/nodes.h` lists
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
                                                  # contracted-host.txt, refusals-host.txt; FRESH=1 builds each
                                                  # tree from nothing
BOARD_TESTS=1 bank/prove.sh m4-softfp m4f m33 m55 # each board: bank/out/proof-<board>.txt,
                                                  # tests-<board>-boundary.txt, sizes-<board>.txt, shapes-<board>.txt
LEVEL=audit KEY=m4f RECORD=1 ./build.sh bank      # a board at audit: bank/out/tests-m4f-audit.txt (and m55)
python3 bank/mutants.py                           # 53 mutants, one at a time: bank/out/mutants.txt
python3 bank/mutants.py NAME...                   # some of them, printed and not recorded

./count.sh bank                                   # the two counted rows on the host: bank/out/icount-host.txt, .json
PLUGIN=/path/to/insn_count.so ./count.sh bank m4f # and on the M4F under QEMU's counting plugin: bank/out/icount-m4f.*
python3 bank/cost.py host                         # a frame and a table taken: bank/out/cost-host.txt (and m4f)
```

Every number below is a line of a file in `bank/out/`, named where it is quoted. The tests' lines
open `[ bank ]` and a word (`response:`, `tail:`, `ballistics:`), and are the same text in all four
host trees (`cmp bank/out/tests-host-g++-boundary.txt bank/out/tests-host-clang++-18-audit.txt`, and
the other two).

What was run: g++ 13.3.0 and clang++ 18.1.3 on x86-64 at `boundary` and `audit`, 75 CTest tests in
each of the four trees (58 of them the image's own), and each compiler again under catenae's own
warning sets as errors (`STRICT=1`, built and not run); arm-none-eabi-g++ 13.2.1 under QEMU for the
Cortex-M4 without a floating-point unit, the M4F, the M33 and the M55 at `boundary`, and the M4F and
the M55 at `audit`, 47 of the image's tests; and five counted rows on the host and the M4F. Not run:
Hexagon (there is no Hexagon toolchain on the machine this was written on, and nothing here
estimates it), C++20 and 23, MSVC, AppleClang, the sanitizers, and the counts of the bank's and the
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
only form written: the state is the sections' memory and nothing else, rests at zero, and
`set_design()` is an assignment (MB6). `redesign::ramps` does not compile, in these words: "sketch: a
filter bank that ramps to a new design is not yet written: filter_bank<S, Ch, Bands, Sections> is
the static form, whose set_design() steps" (`bank/out/refusals-host.txt`). That `steps` is the
bank's default is this sketch's choice and no answer's: MB2 makes `ramps` the default of a
crossover alone (question 1 below).

`band_meter<S, Ch, Bands, Sections, Hop, Channels>` is an analyzer. It holds the static bank's
design and memory, runs the bank's own kernel, and keeps for each band and channel a mean square
with exponential time weighting, `m += (y^2 - m) a`, `a = 1 - exp(-1 / T)`, T in frames. Its result
is `std::array<S, Bands * Lanes>`, taken every `Hop` frames; `Channels` is `each` (a level a band
and a channel) or `summed` (a band's levels added over the channels). `catenae::tap` holds it in a
chain.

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
bands at random, centres from 1e-5 to 1/2 of the rate and Qs from 1/20 to 200, 31051, 29119, 26680
and 26275 are designed in `float` at one to four sections and 40451, 38386, 35100 and 34733 in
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

The two kernels are
different expressions, and a compiler free to fuse fuses them differently; where a consumer's flags
allow it, a band is `svf` to a few of the last bits and no closer.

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
`bank/out/refusals-host.txt`: a bank that ramps; no bands; five sections; a fixed-point type;
`from_spec(spec)` for a design that views and `from_spec(spec, table)` for one held by value; a
mailbox of a design that views; a joint of another channel count; a meter whose hop is 0; a meter
under a `tap` of another channel count; and a constant design over a table that is not a stage's,
viewed and held by value.

**On the boards** (`bank/out/proof-<board>.txt`, `tests-<board>-boundary.txt`; `tests-m4f-audit.txt`
and `tests-m55-audit.txt`). The test image runs under QEMU with eleven tests compiled out, 47 of the
host's 58: nine measurements whose signals are megabytes the board has not (`BANK_HOSTED_TEST`) and
the two that clear an x86-64 thread's bits. Where a board runs the same case its line is the host's
text (the octave bands' responses, `nyquist:`, `step:`, `refusals:`, `rates:`, `tone:`,
`ballistics:`); `range:` is searched there by whole Qs. What differs is the board's: a view is 24
bytes; `long double` is `double` there, so the words are within 1.39e-13 dB; the harness runs 400
frames where the host runs 1000 to 2000, 62 channels of `double` at the host's lengths being past
the M55's 2 MB; and the comparison with `svf` runs 512 frames of noise and 1024 of a ring-down, no
value differing. `float_probe.cpp` makes the 31-band bank at three sections and a meter in `float`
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

**The top bands near Nyquist** (`nyquist:`, `response:`, `refusals:`). The tangent moves a band's
peak off its centre when its edges are held. The 20 kHz third-octave band at 48 kHz by its edges:
-0.4153 dB at the centre at one section (-0.0044 dB at three), -3.0103 dB at both of the list's
edges, the peak at 20783.5 Hz. By its centre: 0 dB at the centre and the peak at 19952.6 Hz, with
the list's edges at -12.6192 and -19.5139 dB at one section, the upper edge lost to the warp. Over
the 31 bands the centres are within 4.15e-01 dB of 0 at one section, 4.35e-02 at two and 4.38e-03 at
three; the 10 octave bands' within 6.19e-01, 1.01e-01, 1.55e-02 and 2.38e-03 dB at one to four. At
44.1 kHz the 20 kHz band's upper edge is past Nyquist: the 31 bands are refused by their edges,
`out_of_range` at band 30, and designed by their centres, where the top bands are narrow and read
low: the 20 kHz band is 477 Hz wide of the 4604 asked and reads pink noise 9.64 dB low at three
sections. With the last edge held at 0.49 of the rate it is 3826 Hz wide and reads 0.51 dB low, and
the other thirty bands are the list's (`../model/out/q5_bank.txt`, D2).

**The list fails at both ends of the rates** (`rates:`). The 31 bands from 20 Hz to 20 kHz, at one
and three sections:

| Rate | `float`, by edges | `float`, by centre | `double`, either fit |
|---|---|---|---|
| 22.05 and 32 kHz | no list: the seam's `at_rate()` refuses a centre at or past Nyquist | no list | no list |
| 44.1 kHz | refused at band 30 (20 kHz: its upper edge is past Nyquist) | designed | by edges refused at band 30; by centre designed |
| 48, 88.2, 96 and 176.4 kHz | designed | designed | designed |
| 192 kHz | refused at band 0 (20 Hz) | designed at one section, refused at band 0 at three | designed |
| 384 kHz | no list: `at_rate()` refuses the 20 Hz centre in `float` | no list | designed |

The low end is `float`'s: the seam's sections take a corner down to 1e-4 of the rate in `float`
(`sketch/nodes.h`), 19.2 Hz at 192 kHz, and the 20 Hz band's lower edge (17.8 Hz) and the lower of a
pair's two corners fall under it. So a `float` RTA of the standard 31 bands exists at 48 to 176.4 kHz
and not at 192 kHz, where the list must start at 25 Hz or the bank be `double`; a vocoder's list by
its centres reaches 192 kHz at one section alone. Which bands of a standard list a rate holds, and
whether the RTA's maker drops them or the caller does, is the design's to say (question 5 below).

**The range of Q** (`range:`). The kernel takes a damping of 1/100 to 16, and the limit is on a
section's damping, not on the band's Q. By its centre, where the band's `d` is 1 / Q, the sharpest Q
designed at 1 kHz at 48 kHz, searched to a hundredth, is 100.00 at one section, 70.70 at two, 49.99
at three and 38.26 at four, since a pair's sections are sharper than the band, and the same 100.00
at 10 kHz; the widest band is a Q of 0.0625 at one and three sections and 0.0100 at two and four.
By its edges the band's `d` is the warped edges' difference over their mean, so the range moves with
the centre: at 1 kHz the sharpest Q at one section is 100.28 and the widest 0.0741, and at 10 kHz
the sharpest is 135.51, 95.82, 67.75 and 51.85 at one to four sections and the widest 0.5714, a wider
band's upper edge passing Nyquist.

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

**Taking a table on the audio thread is not free** (`bank/out/cost-host.txt`, `cost-m4f.txt`).
`from_table()` checks every section, and a design that views and crosses threads as its table is
made there. For the 31 bands at three sections in `float`, mono, one `from_table()` and
`set_design()` is:

| | A frame of the bank, in buffers of 64 | A table taken | In frames of the bank |
|---|---|---|---|
| host, instructions | 1670.5 | 14780.4 | 8.8 |
| M4F, instructions | 955.1 | 15579.9 | 16.3 |

Making a table is dearer, and is no work for the audio thread. The same two files have what
`from_spec()` costs: 20,002 instructions a section on the host and 20,245 on the M4F at that shape,
and a design that views its table makes each band twice, once to judge the spec and once to write.

The second figure is a taken table and a call of one frame less a buffer's frame, so it carries the
set-up of that call too. A table that fails the check reaches the handler on that thread.

**No class is claimed.** F is 125 ms and S is 1 s as IEC 61672-1's time weightings are recalled; the
standard was not read for this sketch, nor was IEC 61260-1's mask for a fractional-octave band, and
the meter claims no class of either (MB12). The readings above say what a Butterworth band of each
order reads; whether that is inside a class's mask is not known here.

## What the design must record

Each is this sketch's choice, or a question it leaves; the maintainer's answers decide none of them.
The numbers are this page's own.

1. **Static alone.** The bank takes MB5's argument, defaults to `redesign::steps` and refuses
   `redesign::ramps` as not yet written. The default is the sketch's: MB2 gives one to a crossover
   alone. Whether this milestone builds the ramping bank is open: MB13's vocoder asks for a design
   that steps, the RTA never redesigns under a signal that is heard, and nothing here measured what
   ramping 31 bands' words costs, or tried MB7's wrapped design or MB8's tail for a bank.
2. **The size.** By value to 512 bytes and a view beyond, decided by the bank's table's `sizeof`;
   five words a section. The alternative that keeps one form is two words a band with the sections
   derived in the state, at the cost in the table above. The meter follows the bank's form and
   asserts its own bytes.
3. **How a requirement words "a band is `svf`".** The same values and the same memory, a zero of
   either sign, with contraction off. Forming the output with `svf`'s two zero mixes would make the
   zeros agree too, at two multiplies and two adds a section.
4. **A design that moves is its table.** The table type is public, owns its words and crosses a
   mailbox; the design over it is made again on the audio thread, at the cost above. A refused
   `from_spec(spec, table)` leaves the table as it was; one that is made writes it, so the bank that
   views it must not run meanwhile.
5. **Which bands of a standard list a rate holds**, at both ends: whether the RTA's maker drops the
   bands a rate has no room for, the caller does, or the fit falls back to the centre.
6. **Two fits.** `edges` for an RTA and `centre` for a vocoder, a member of the spec.
7. **A refusal names its band** by a second call, `refused_band(spec)`, since `expected` carries a
   status alone. The seam's `at_rate()` refuses a list without saying which row.
8. **Latency.** The middle of the bands' delays across their pass bands and half their spread,
   `has_exact_latency` false. The alternatives are the largest delay, or none stated.
9. **Tails.** The slowest band's, a sum of its sections' as the library reports a section's.
10. **The meter's time constant is the design's**, in frames, so F and S are a `set_design()` between
    calls and a rate known at run time needs no new type; `Hop` and `Channels` are the type's.
    `time_weighting_fast(rate)` and `time_weighting_slow(rate)` give the frames. Its longest is the
    format's, above.
11. **`summed`** adds the channels' mean squares; it does not meter the channels' sum.
12. **The meter does not check the thread's flush-to-zero at the audit level**; the bank's `run`
    does, as the library's recursive stages do. The programs here set it as a host does
    (`host_thread.h`).
13. **A default spec** is `Bands` bands of one width side by side from 50 Hz to 20 kHz at 48 kHz,
    and one band the octave about 1 kHz, since one band over that whole range has a `k` of 20 and a
    section holds 16. Each is made at every count from 1 to 64 with 1 to 4 sections, in both formats
    (`bank.a_default_spec_is_made_at_every_count_of_bands`, `default:`), as CAT-STAGE-027 asks. The
    alternative is that a bank's spec has none, a list having no conventional value.
14. **A constant bank needs a table written ahead.** `from_table()` is a constant expression and
    `from_spec()` is not, so a bank in ROM is a table generator's output, as the library's other
    tables are.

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
meter), builds the part with g++ at `boundary` and runs its tests; a mutant is killed when a test
fails or the part no longer compiles. `bank/out/mutants.txt` is the run's record.

The run (`bank/out/mutants.txt`, its last line): 53 mutants, 53 killed, 0 survived, 0 not judged;
19 in the designer, 17 in the bank and 17 in the meter. There is no survivor to list. What the
figure is worth:

- Four are refused by the compiler and not by a test: `by_value_to_256_bytes` by the bank's maker's
  own static assertion, `by_value_to_1024_bytes` by the meter's of its bytes, and
  `exact_latency_claimed` and `in_place_claimed` by catenae's stage traits.
- Nineteen are killed by one test alone.
- `no_floor` is killed by two tests, both x86-64's: on another host they are compiled out and the
  mutant survives.
- `viewed_table_unchecked` was not in the first list and survived the tests as they then stood: a
  check of small tables says nothing of large ones, and
  `a_table_a_design_views_is_checked_as_one_it_holds` was written for it. `refused_table_written`,
  `viewed_table_checked_in_part`, `latency_without_the_scan` and the three on the longest time
  constant were added with the repairs they check.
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
