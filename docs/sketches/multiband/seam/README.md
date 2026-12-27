<!-- Copyright 2026 Timothy Place -->

# The seam

What the crossover, the bank and the holder all build on: the build, the word that chooses how a
redesign arrives, the list of bands with its makers, and the state-variable section with its nodes
handed back. Throwaway, as the rest of the sketch is.

| File | |
|---|---|
| `../CMakeLists.txt`, `../build.sh`, `../count.sh` | the build and the counting ([../README.md](../README.md)) |
| `../include/sketch/redesign.h` | `redesign::steps` and `redesign::ramps` |
| `../include/sketch/bands.h` | the list, the makers, the crossover frequencies, hertz to cycles per sample |
| `../include/sketch/nodes.h`, `../src/nodes.cpp` | the section's nodes, the first-order section, the designer's pieces |
| `../include/sketch/seam_tables.h` | 10^(m/10) and the Butterworth Qs, written by `make_tables.py` |
| `test_bands.cpp`, `test_nodes.cpp` | the tests, 51 of them, typed over `float` and `double` |
| `workload.cpp` | two counted rows: four sections by the nodes, and by `catenae::svf` |
| `float_probe.cpp` | the whole seam in `float` at build time and at run time, for the link-stage gate |
| `prove.sh`, `prove_parts.sh` | the from-nothing proof of the build, and that a part is its own files |
| `out/` | what the commands below wrote |

Every command is run from `docs/sketches/multiband`.

```sh
seam/prove.sh host                      # out/proof-host.txt, out/tests-host-<compiler>-<level>.txt
seam/prove.sh m4-softfp m4f m33 m55     # out/proof-<key>.txt, out/tests-<key>-<level>.txt
seam/prove_parts.sh                     # out/proof-parts.txt
./count.sh seam host                    # out/icount-host.txt
PLUGIN=/path/to/insn_count.so ./count.sh seam m4f     # out/icount-m4f.txt
python3 seam/make_tables.py --check     # the committed tables are the generator's
```

## 1. The build stands

`seam/prove.sh` removes its trees and runs `./build.sh seam` from nothing in each configuration.
`out/proof-host.txt`: g++ 13.3.0 and clang 18.1.3, each at `boundary` and at `audit`, four trees,
each "100% tests passed, 0 tests failed out of 52" (the image's 51 tests and the float probe run).
The four records of the tests' printed numbers, `out/tests-host-*.txt`, are the same text: no number
below depends on the compiler or the level (`cmp out/tests-host-g++-boundary.txt
out/tests-host-clang++-18-audit.txt`).

`out/proof-<key>.txt` for the four Cortex-M boards under qemu-system-arm 8.2.2, arm-none-eabi-g++
13.2.1, MinSizeRel, both levels: the image's 51 tests pass on each, with the link-stage gate's tests
(section 6), and `out/tests-<key>-<level>.txt` holds what they printed there. On the M4F, the M33 and
the M55 every line of a `float` number is the host's text; section 5 says what differs on the M4
without an FPU and in `double`. There is no Hexagon toolchain on this machine: nothing here was
built or run for Hexagon.

A part is added by its own files alone. `seam/prove_parts.sh` tries it in a copy of the sketch,
with three parts no file of the sketch names: one that adds a source to the library and a test
image, one that builds on it by `sketch_requires`, and one whose `CMakeLists.txt` does not parse.
`out/proof-parts.txt`: `./build.sh third` configures the third and the second, passes, and never
reads the broken one; `./build.sh all` stops at it.

## 2. `redesign.h`

```cpp
namespace sketch {
enum class redesign : std::uint8_t { steps, ramps };
}
```

A value template argument of the crossover and of the bank. `steps` is the static form: its state is
the filters' memory alone, a new design is taken at the next frame, and the click is a Limit.
`ramps` is the moving form: its design is the static one and `ramp_frames`, and at rest it is the
static form bit for bit.

## 3. `bands.h`

```cpp
enum class band_unit : std::uint8_t { hertz, cycles_per_sample };

template <typename R, std::size_t N, band_unit Unit>
struct band_list {
    using real = R;
    static constexpr std::size_t size = N;
    static constexpr band_unit   unit = Unit;
    std::array<R, N> centre;    // ascending
    std::array<R, N> q;         // each band's Q
    constexpr band_list with_q(R value) const noexcept;                    // every band
    constexpr band_list with_q(std::size_t band, R value) const noexcept;  // one band
};
template <typename R, std::size_t N> using bands            = band_list<R, N, band_unit::hertz>;
template <typename R, std::size_t N> using normalized_bands = band_list<R, N, band_unit::cycles_per_sample>;

// R is float or double, deduced from the first end; N is written.
template <std::size_t N, typename R>
constexpr catenae::expected<bands<R, N>, catenae::status> standard_bands(R nominal_low, R nominal_high) noexcept;
template <std::size_t N, typename R>
constexpr catenae::expected<bands<R, N>, catenae::status> spaced_bands(R low, R high) noexcept;
template <typename R, std::size_t N>
constexpr catenae::expected<bands<R, N>, catenae::status> explicit_bands(const std::array<R, N>& centre) noexcept;
template <typename R, std::size_t N>
constexpr catenae::expected<bands<R, N>, catenae::status> explicit_bands(const std::array<R, N>& centre,
                                                                         const std::array<R, N>& q) noexcept;

template <typename R, std::size_t N, band_unit U>
constexpr std::array<R, N + 1> band_edges(const band_list<R, N, U>& list) noexcept;
template <typename R, std::size_t N, band_unit U>
constexpr std::array<R, N - 1> crossover_frequencies(const band_list<R, N, U>& list) noexcept;

// S is the stage's sample type; the list's R is catenae::svf_spec<S>::real.
template <typename S, std::size_t N, typename Rate>
constexpr catenae::expected<normalized_bands<typename catenae::svf_spec<S>::real, N>, catenae::status>
at_rate(const bands<typename catenae::svf_spec<S>::real, N>& list, Rate rate) noexcept;
```

`standard_bands<10>(31.5, 16000.0)` is the ten octave centres and `standard_bands<31>(20.0, 20000.0)`
the 31 third-octave ones, each centre 1000 times 10^(n/10) rounded once. `spaced_bands<N>(low, high)`
puts N centres log-evenly through exactly the two numbers. Each returns the one list type. The
crossover frequencies are the N - 1 geometric means of neighbouring centres.

**Refusals.** `standard_bands`: `invalid_argument` where an end is no nominal label from 1 Hz to
100 kHz, or the labels are neither N - 1 third-octaves apart nor N - 1 octaves apart on the octave
series (9 or 11 bands from 31.5 to 16000; 30 or 32 from 20 to 20000; 4 from 20 to 160, octaves
apart and not octave labels; 10 from 30, from 32 or from the exact centre 31.6227766; the ends the
wrong way round). `spaced_bands` and `explicit_bands`: `invalid_argument` for a number that is not
finite or not above 0, or centres that do not ascend, or that stand so near one another that a band
between two has no width in R: 64 bands from 1000 to 1000.002 Hz are refused in `float`, which has 32
numbers there, and made in `double`. `at_rate`: `invalid_argument` for a rate that
is not finite or not above 0, `out_of_range` for a centre outside `catenae::svf_min_frequency<S>` to
`svf_max_frequency<S>`, so at Nyquist or past it, or under the format's lowest corner. The 31
third-octaves to 20 kHz are refused at 32 kHz and at exactly twice the top centre, and accepted at
40 kHz and at 44.1 kHz, the top band's exact centre being 19,952.6 Hz; at 384 kHz they are refused
in `float`, whose lowest corner is above 20 Hz there, and accepted in `double`. The tests pin each.

**Why the makers are `constexpr` and not compiled.** A list that is a constant is then in ROM and
costs nothing at run time, and a design made from it can be a constant too. C++17 has no `constexpr`
`pow` or `sqrt`, so the standard maker reads 10^(m/10) from a table (`seam_tables.h`, m = 0 to 50,
1 Hz to 100 kHz, each entry the `float` or the `double` nearest the exact value, written by
`make_tables.py` from 60 digits), and the plain maker takes the root of the ratio, and the geometric
means their square root, by Newton's iteration in R. No maker calls the maths library or works in a
wider type than R, so a list made at run time in `float` runs no `double` operation: section 6's
gate reads an image that does so.

**Why a list holds hertz.** The standard's centres are numbers of hertz whatever the rate, the
maintainer's example is in hertz, and one constant list serves every rate. A design holds cycles per
sample, so `at_rate` converts once, by `catenae::cycles_per_sample`, into a list of another type:
the unit is the type's, and a list in hertz does not pass for one in cycles per sample.
`crossover_frequencies` and `band_edges` take either and answer in its unit.

**Why a Q a band, and two arrays.** A bank must be able to say a Q a band; a crossover reads the
centres alone and takes `list.centre` as it is. Each maker sets the Q the spacing implies, the centre
over the width between its edges: 1.4193 for an octave series and 4.3334 for a third-octave one.

**The labels are recalled, not read.** The nominal labels (1, 1.25, 1.6, 2, 2.5, 3.15, 4, 5, 6.3, 8
in each decade, the octave ones every third from 1) are written from memory of IEC 61260-1's table
of nominal mid-band frequencies, and the header's comment says so; the text was not at hand. The
test bounds what an error there could be: each label is within 0.953 % of the exact centre it names.

### What was measured (`out/tests-host-g++-boundary.txt`)

| | `float` | `double` |
|---|---|---|
| Standard centres against 1000 10^(n/10) in long double, every series the labels name, 1,275 of third-octaves and 136 of octaves | within 0.4707 of a last place | 0.4976 |
| Crossover frequencies against `sqrt(c[i] c[i+1])`, six lists | 0.9088 of a last place | 0.8784 |
| Plain spacing, 10 bands from 31.5 to 16000, worst centre | 3.33 last places | 0.89 |
| Plain spacing, 31 bands from 20 to 20000 | 12.92 | 6.63 |
| Plain spacing, 64 bands from 20 to 20000 | 25.41 | 20.71 |
| Plain spacing, 200 bands from 20 to 20000 | 22.31 | 80.25 |

The plain maker's first and last centres are the two numbers given, to the bit, in every list. Its
error between them grows with the count: the root is within a last place or so and is raised to as
much as the power N/2, each half counted from its own end. The test's bound is N/2 + 4 last places a
list. In value that is 1.84e-06 of the centre at worst in `float` (64 bands) and 9.60e-15 in
`double` (200 bands). The standard maker has no such growth, each centre one table entry times a
power of ten.

## 4. `nodes.h`

```cpp
template <typename T> using pair = catenae::detail::svf_pair<T>;      // std::array<T, 2>

// A second-order section. T is float or double.
template <typename T> struct two_pole_nodes { T low; T band; T high; };
template <typename T> constexpr pair<T> two_pole_derived(T g, T k) noexcept;          // {a1, a2}
template <typename T> constexpr bool    two_pole_accepted(T g, T k) noexcept;
template <typename T> constexpr two_pole_nodes<T> two_pole_tick(T g, T k, const pair<T>& derived,
                                                                pair<T>& ic, T x) noexcept;
template <typename T> constexpr T two_pole_allpass(T k, T x, const two_pole_nodes<T>& nodes) noexcept;
template <typename T> constexpr T two_pole_notch(T k, T x, const two_pole_nodes<T>& nodes) noexcept;

// A first-order section.
template <typename T> struct one_pole_nodes { T low; T high; };
template <typename T> constexpr T one_pole_derived(T g) noexcept;                     // G = g / (1 + g)
template <typename T> constexpr one_pole_nodes<T> one_pole_tick(T derived, T& s, T x) noexcept;
template <typename T> constexpr T one_pole_allpass(const one_pole_nodes<T>& nodes) noexcept;

// g, from a corner in cycles per sample.
float  g_of(float frequency) noexcept;                                // src/nodes.cpp: the library's tangent
double g_of(double frequency) noexcept;
template <typename T> constexpr T g_fit(T frequency) noexcept;        // catenae::svf_fit_g, no maths library

// The Butterworth low-pass of order 1 to 16.
inline constexpr std::size_t max_order = 16;
constexpr std::size_t butterworth_pairs(std::size_t order) noexcept;                  // order / 2
constexpr bool        butterworth_has_real_pole(std::size_t order) noexcept;          // order odd
template <typename T> constexpr T butterworth_q(std::size_t order, std::size_t i) noexcept;   // ascending Q
template <typename T> constexpr T butterworth_k(std::size_t order, std::size_t i) noexcept;   // T{1} / q

// A two-way split of order 1 to 16, and the all-pass its sides sum to.
enum class section_kind : std::uint8_t { one_pole, two_pole };
template <typename T> struct section { section_kind kind; T k; };
constexpr std::size_t section_memory(section_kind kind) noexcept;                     // 1 or 2 values a channel
constexpr std::size_t split_prototype(std::size_t order) noexcept;    // odd: order; even: order / 2
constexpr std::size_t split_passes(std::size_t order) noexcept;       // odd: 1; even: 2
constexpr bool        split_inverts_high(std::size_t order) noexcept; // 2, 6, 10, 14
constexpr std::size_t split_section_count(std::size_t order) noexcept;
template <typename T, std::size_t Order>
constexpr std::array<section<T>, split_section_count(Order)> split_sections() noexcept;
constexpr bool        allpass_keeps_pair(std::size_t order, std::size_t i) noexcept;
constexpr std::size_t allpass_section_count(std::size_t order) noexcept;
template <typename T, std::size_t Order>
constexpr std::array<section<T>, allpass_section_count(Order)> allpass_sections() noexcept;
```

**The second-order section** is the library's kernel with its nodes handed back. Its words are the
kernel's: `g`, the tangent of pi times the corner in cycles per sample; `k`, 1/Q; and `{a1, a2}`
from `catenae::detail::svf_derived`. Its memory is the kernel's, a `pair<T>` a channel a section:
`[0]` is `ic1eq` and `[1]` is `ic2eq`, as `catenae::svf`'s `state::ic[channel][section]` holds them.
All zero is at rest. `two_pole_tick` runs `detail::svf_frame`'s five statements in their order and
returns low (`v2`), band (`v1`) and high (`(x - k v1) - v2`), each formed as `svf`'s mix of that
response forms it. One tick of one input gives both sides of a split.

**The all-pass is `x - (2 k) band`,** `two_pole_allpass`: the kernel's own form, and `svf`'s bits.
The form composed from the nodes, `low - k band + high`, rounds three more times and differs from it
in 125,210 of 294,912 frames in `float` (furthest 2.086e-07) and 126,123 in `double` (4.441e-16).
The same holds for the notch, `x - k band`.

**The first-order section** is one the library does not have: Zavalishin's trapezoidal one-pole, one
word `G = g / (1 + g)` and one value of memory a channel. `v = G (x - s)`, low `v + s`, the state
`low + v`, high `x - low`, its all-pass `low - high`.

**`g`.** `g_of` is the library designer's own tangent, compiled in each type (`tanf` alone in
`float`); `g_fit` is the controlled filter's fit, a constant expression. A design of a split made
with `g_of`, `butterworth_k` and `two_pole_derived` holds the words `svf_design::from_spec` makes.

**The section lists.** A list holds each section's kind and `k`; every section of a split is at the
one corner, so a list holds no `g`. `split_sections<T, Order>()` is one side, in the order it runs:
each pass the first-order section first where the Butterworth has one, then its pairs in ascending
Q. An odd order is one pass of the Butterworth of that order; an even one two passes of the
Butterworth of half the order, Linkwitz-Riley. The low side takes each section's low node and the
high side its high node, the high side negated where `split_inverts_high(Order)`. Low plus high is
then the all-pass `allpass_sections<T, Order>()` lists, each section's all-pass node: for an even
order the Butterworth of half the order as all-passes, and for an odd order only the pairs
`allpass_keeps_pair` keeps, none at order 1 and one of Q 1 at order 3.

| Order | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 12 | 16 |
|---|---|---|---|---|---|---|---|---|---|---|
| sections a side | 1 | 2 | 2 | 2 | 3 | 4 | 4 | 4 | 6 | 8 |
| values of memory a side a channel | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 12 | 16 |
| all-pass sections | 0 | 1 | 1 | 1 | 1 | 2 | 2 | 2 | 3 | 4 |

(`test_nodes.cpp`'s `the_lists_have_the_counts_the_orders_ask` holds the counts at every order.)

### What the seam takes from `catenae::detail`

`svf_pair`, `svf_derived`, `svf_finite`, `svf_damped`, `k_svf_k_low`, `k_svf_k_high`, `k_svf_g_low`
and `k_svf_g_high`, the last two from the public header `catenae/svf_design.h` and the rest from
`catenae/detail/svf_kernel.h`. It copies three things the library keeps private: the first five
statements of `detail::svf_frame` (the tick), and from an anonymous namespace of
`src/svf_design.cpp` the tangent `g_of` and, as numbers, the Butterworth Qs the designer holds for
two and four sections. A change that put the crossover and the bank in the library would need of the
kernel: the frame split in two, the state's advance returning `v1` and `v2` and the mix applied
after, so that `svf` and the new stages run one body; and of the designer: `g_of` and the
Butterworth Qs shared, for orders 1 to 16, with the first-order section new.

### What was measured (`out/tests-host-g++-boundary.txt`)

| | `float` | `double` |
|---|---|---|
| `g_of`, `butterworth_k` and `two_pole_derived` against `svf_design::from_spec`, 2004 designs | every word the same bits | the same |
| `g_of` against tan(pi f) in long double, 4,001 corners | within 1.601e-07 | 2.586e-16 |
| `g_fit` against the same | 2.287e-07 | 3.965e-16 |
| Each node against `catenae::svf` of that response, 294,912 frames a response, 144 states | 0 frames and 0 states differ but in a zero's sign | the same |
| Frames that are a zero of the other sign: low, band, high, all-pass, notch | 11, 1297, 0, 0, 0 | 0, 11, 0, 0, 0 |
| Butterworth 4 and 8 from `butterworth_k` against `svf` of 2 and 4 sections, 81,920 frames | 0 differ but 1 zero's sign | 0 |
| First-order impulse response against G, 2G(1 - G)(1 - 2G)^(n-1), 2,000 frames a corner | furthest 5.222e-08 | 1.056e-16 |
| First-order low + high against the input, 49,152 frames | 833 differ, furthest 2.980e-08 | 830, 5.551e-17 |
| Low + high through the ticks against the all-pass list, orders 1 to 16, worst order | 7.9e-07 | 1.7e-15 |

In `double` alone: the 64 Butterworth Qs of orders 1 to 16 are within 0.4922 of a last place of
1/(2 sin((2j+1) pi/(2N))) in long double; each order's two sides, evaluated from the lists at 7
frequencies, are within 4.563e-16 of Butterworth's magnitude (odd) and of its square (even,
Linkwitz-Riley); and low plus high, the high inverted at 2, 6, 10 and 14, is within 4.563e-16 of the
all-pass list's response at 81 frequencies, orders 1 to 16.

## 5. What the tests found that a design should say

- **A node is `svf`'s output except in the sign of a zero.** `svf` adds the products of its zero
  mixes, which makes a -0 a +0; a node does not. A stage built on the nodes is "`svf` bit for bit"
  only with that said, or compares values and not bits at a zero. No frame and no state differs
  otherwise on any key, at either level. How many zeros there are is the key's: on the M4 without an
  FPU, whose test image does not flush subnormals to zero, the `float` band-pass has 238 where the
  host has 1297, and the low-pass none (`out/tests-m4-softfp-boundary.txt`). The cause was not
  traced further than that.
- **Order 1 does not return its input bit for bit.** The first-order low and high sum to the input
  within one rounding, not exactly: 833 of 49,152 frames differ in `float`.
- **The plain maker's error grows with the count** (section 3): up to N/2 last places. A list of 31
  bands in `float` is within 12.92 last places of the exact spacing, 8.14e-07 of the centre.
- **The composed all-pass is not the kernel's** (section 4).
- **The labels were not read from the standard** (section 3).
- **A reference in long double is weaker on Arm.** There long double is double, and the `double`
  standard centres read 3.0000 last places from the test's own `pow` (`out/tests-m4f-boundary.txt`)
  where the host reads 0.4976, so on the boards they are bounded at 4 last places and on the host at
  0.5005. The centres themselves are the same literals on every target, so the distance is the
  reference's. The boards' other `double` lines move a little with it, the tests' corners being made
  with the target's `pow`: `g_of` reads within 3.997e-12 of the board's `tan`, the host within
  2.586e-16 of long double's.

## 6. No software double, and the counts

`float_probe.cpp` makes the standard and the plain lists from ends it reads through volatiles,
converts them at a rate read the same way, takes `g_of` and the derived words of every band, and
compares the run-time lists with the constants' bits. On the host it is a test (`seam.float_probe`).
On a board whose double is software, catenae's link-stage gate (`scripts/link_gate.py`) reads its
image and finds no software-double routine and no double routine of the maths library
(`seam.link_gate.float_probe` in `out/proof-m4-softfp.txt`, `-m4f.txt`, `-m33.txt` and `-m55.txt`);
and the same image with one `g_of(double)` added is refused, as it must be
(`seam.link_gate.float_probe_with_double`, on the three boards whose double is software; the M55's
FPU has double precision, which the gate cannot see, so that test is not made there). The probe
prints nothing, since the C library's `printf` links software double of its own, and it is not run
on a board.

`workload.cpp` runs 1000 buffers of 64 mono frames through the Butterworth low-pass of order 8 at
0.1 of the rate: four sections by `two_pole_tick`, each one's low node the next one's input, and the
same through `catenae::svf<float, 1, 4>`. The two rows print one checksum on each key.

| Key | `seam_two_pole_f32` | `seam_svf_f32` | |
|---|---|---|---|
| host (g++ 13.3.0, callgrind) | 5,132,109 | 8,575,138 | `out/icount-host.txt` |
| M4F (arm-none-eabi-g++ 13.2.1, QEMU's plugin) | 2,713,759 | 4,185,137 | `out/icount-m4f.txt` |

The counts take in the workload's own input and checksum, the same in both rows. They say that
handing the nodes back costs nothing against the mixed form, not what a crossover costs.

## 7. Not checked

- Hexagon: there is no toolchain here.
- The counts on the M4 without an FPU, the M33 and the M55 (`./count.sh seam m4-softfp m33 m55`
  would make them).
- C++20 and 23; clang-tidy; catenae's naming and shift checks over the sketch.
- The float probe is linked and gated on the boards and run on the host alone.
- Fixed point: the seam is `float` and `double`.
