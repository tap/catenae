# A fixed-point redesign that ramps: an exploration

**Status: explored 2026-12-06. The maintainer chose the ramp the same day (section 5.1) and asked
whether the arithmetic should be able to saturate. R9 to R12 answer that, and he chose the shape
of section 5.2 as `biquad_overflow { unchecked, saturates }`, both in one pull request. The
library has them since (D56 as it now reads); its battery measures their limits on its own
output, and its numbers, not these, are the pins. Everything in this directory is throwaway
evidence, as `docs/sketches/third-band/` is: nothing is copied from it unread.** `findings.md`
holds what was measured (R1 to R12), R13 what the pull request's Hexagon leg found, and R14 what
the nightly's found later, in another stage.

## 1. The question

`PLAN.md` section 13 defers smoothing a fixed-point filter's redesign (D56): "two designs' rows are
scaled each for itself and may differ in gain shift, and the rows between them do not inherit
the joints' headroom". `ramped_biquad` does not compile in q15, q31 or Q4.27
(CAT-RAMPED-BIQUAD-014). There a redesign is `biquad`'s step.

The exploration asks three things:

1. What does a fixed-point redesign do now, in `biquad`, under a live signal?
2. Do rows ramped between two fixed-point designs keep the joints inside their word (4 full
   scales in q15, 8 in q31 and Q4.27)? It asks this for the changes the float ramp is for, which
   are adjustments, and for unlike filters.
3. Where they do not, does another way do better, and at what cost?

## 2. The ways

Each way is run bit-true on the library's own ladders (`detail/iir_fixed.h`), on the tables
`biquad_design::make()` and `butterworth_design::make()` give. Each section's exact value is
computed in 128 bits beside the ladder's, so a wrap is seen. A model in double over the same rows,
with no word, shows what each way asks of the joints. (`fixed_ramp.h`)

- **jump**: `biquad`'s redesign as it is. The new rows apply from the next frame, and the
  history stands, the last joint at the old gain shift.
- **jump_rescaled**: the same, with the last joint's two histories shifted to the new gain shift.
- **ramp**: the float stage's mechanism. Each frame's rows are computed from the goal, linear
  from the old design's to the new one's over n frames, at the larger of the two gain shifts. For
  the ramp alone, the other design's last numerator is shifted right to that shift, rounded half
  up. The last joint's two histories are shifted to that gain shift where the ramp starts, and to
  the new design's where it ends.
- **ramp_saturating**: the same, with each joint saturated to its word while the rows move and
  wrapping again, as `biquad` does, once they rest.
- **fade_copied**: two cascades whose outputs are crossfaded linearly over n frames, then the new
  one alone. The new one starts from the old one's joints, its last joint shifted to its own gain
  shift.
- **fade_cold**: the same, with the new cascade started from rest.
- **saturating throughout**: the jump and the ramp, with every section's value clamped to its
  joint's word on every frame, in place of the ladder's wrap (`saturating_throughout.cpp`). Its
  cost is measured on two portable sections the library could hold (`saturating_cost.cpp`).

## 3. The cases

The cases are the float card's battery (CAT-RAMPED-BIQUAD-013), with one change. Its low-pass at
0.05 and high-pass at 0.3 are at Q 3, not Q 8, because fixed point refuses those two (+12.04 dB).

- Unlike filters: eight cookbook sections of six responses, from 0.002 to 0.45 of the rate and of
  Q up to 20, each pair both ways (56 pairs). Also Butterworths of order 8 at 0.01 and 0.4, both
  ways.
- Adjustments of 1 dB: +1 dB on a peaking section (at 0.005, 0.02, 0.1 and 0.3, Q 0.7, 2 and 8,
  from -12 to +10 dB) and on a low or high shelf. That is 186 pairs, 4 of which change the gain
  shift.
- Adjustments of a cutoff: a cutoff moved up by a semitone or an octave, on a low-pass, a high-pass
  and a Butterworth of order 4, and on a Butterworth of order 8 both ways (56 pairs).

Each pair changes at frame 4,000 of fourteen inputs: full-scale noise and thirteen full-scale
sines from 0.0015 to 0.45 of the rate. It changes over 48, 480 and 4,800 frames, and a run is
counted as wrapped if any of its inputs wraps. The constant case is the float card's
CAT-RAMPED-BIQUAD-011, at a level of 0.5.

## 4. Running it

The programs build against the library at the boundary level, with GCC or Clang:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --target catenae
    for p in asks recovery saturating saturating_throughout; do
      g++ -std=c++17 -O2 -Iinclude -Ibuild/generated/include docs/sketches/fixed-ramp/$p.cpp \
          build/libcatenae.a src/handler/trap.cpp -o /tmp/$p && /tmp/$p
    done
    /tmp/saturating_throughout --list      # R11: each saturating run still wrong
    g++ -std=c++17 -O2 -DHOST_CHECK -Iinclude -Ibuild/generated/include \
        docs/sketches/fixed-ramp/saturating_cost.cpp -o /tmp/saturating_cost && /tmp/saturating_cost

`asks` takes about 30 seconds, `recovery` 20, `saturating_throughout` 6 and the rest a few, in q15
and then q31. R12's counts are taken on the Cortex-M4 under QEMU with the counting plugin, built
as `bench.yml` builds it (the header's URL and SHA-256 are there):

    gcc -shared -fPIC $(pkg-config --cflags glib-2.0) -I<dir of qemu-plugin.h> \
        -o /tmp/libinsn.so tools/qemu_insn_plugin/insn_count.c
    for f in none15:j15:14 wrap15:j15:14 sat15e:j15:14 none31:j31:29 wrap31:j31:29 sat31e:j31:29; do
      IFS=: read F J SH <<< "$f"
      arm-none-eabi-g++ -std=c++17 -Os -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -ffunction-sections \
          -fdata-sections -fno-exceptions -fno-rtti -Iinclude -Ibuild/generated/include \
          -DF=$F -DJOINT=$J -DSHIFT=$SH docs/sketches/fixed-ramp/saturating_cost_m4.cpp \
          docs/sketches/fixed-ramp/saturating_cost.cpp --specs=rdimon.specs -nostartfiles \
          -Wl,--gc-sections -Tplatform/mps2_an386.ld -x c platform/cortexm_startup.c -x none -o /tmp/$F.elf
      qemu-system-arm -M mps2-an386 -nographic -semihosting -d plugin -plugin /tmp/libinsn.so \
          -kernel /tmp/$F.elf 2>&1 | grep -E 'checksum|CATENAE_INSN_COUNT'
    done

A section's count per call is its image's count less `none`'s, divided by 10,000. The same with
`-O2` gives the table's other column, and `sat15` and `sat31` give the first versions.

## 5. What is chosen, and what is proposed

### 5.1 Chosen: the ramp (the maintainer, 2026-12-06)

`ramped_biquad<S, Ch, Sections>` comes in every format `biquad` has, as one stage with one design
type, carrying the float stage's ramp:

- At rest it is `biquad` of its filter, bit for bit, as in float.
- A ramp's rows are computed from the goal each frame, at the larger of the two designs' gain
  shifts: the other design's last numerator is shifted right to it, rounded half up, for the ramp
  alone. The last joint's history is shifted to that gain shift where the ramp starts and to the
  new design's where it ends. At a length of 0 that shift is all there is, so its jump does not
  scale the output's history (R2).
- The restart rule, latency, residue and tail are float's.
- Its limits are measured and pinned as float's are:
  - For adjustments the battery's rows ask the joints no more than the filters do, and nothing
    wraps (R3).
  - A constant is left alone (R7).
  - Between unlike filters a joint can pass its word and leave the stage wrong until it is reset
    (R4). `biquad`'s own redesign does the same between single sections, in more pairs (R1).
  - Through the Butterworths' sweep between 0.01 and 0.4 the ramp wraps in both directions, where
    the jump wraps in one (R4).

Each ramp frame takes, per coefficient, a 32-by-32 multiply into 64 bits and a shift, from a step
held with extra fraction bits and computed once a ramp. The state gains the goal, the steps, the
count and the gain shift it runs at.

Not taken: the crossfade from rest (R6), saturating only while the rows move (R5), and the
crossfade from the old state (R8).

### 5.2 Chosen: the arithmetic as a template parameter (the maintainer, 2026-12-06)

The maintainer chose the enumeration below, spelled `{ unchecked, saturates }`, and one pull request
for it and the ramp. What follows is the proposal as it was made.

The maintainer asked whether a template parameter should choose between wrapping and saturating,
or a class passed in, as `agc`'s weighting is. R9 to R12 say what saturation buys and costs:

- **It is a pure option.** Wherever nothing overflows it gives the wrapping section's bits (R9), so
  choosing it changes nothing for a signal that stays inside the word.
- **Under overload it clips where wrapping inverts.** In `biquad`'s three overload limits no frame
  has the wrong sign, and the switched-on sine comes back to the design. The other two cases stay
  away from it, at an error that is not always smaller (R10).
- **After a redesign fewer runs stay wrong, but not none.** The table is R11's. Every run left
  wrong is a full-scale sine through a new design that peaks within 5 % of full scale, held
  inverted in a second steady state. So saturation is not the answer to R1 by itself: the ramp
  and its scope (adjustments) still are.
- **Its cost is 1.9 times q15's section and 1.15 times q31's** on the Cortex-M4 (R12).

The proposed shape is a scoped enumeration as a value template parameter, defaulted to today's
arithmetic:

    enum class biquad_overflow : std::uint8_t { wraps, saturates };

    biquad<S, Ch, Sections = 1, Overflow = biquad_overflow::wraps>
    butterworth<S, Ch, Order, Overflow = biquad_overflow::wraps>
    ramped_biquad<S, Ch, Sections, Overflow = biquad_overflow::wraps>

It is declared in `biquad.h` beside `biquad`, as `biquad_response` is beside the designer, and
written `biquad<q15, 2, 2, biquad_overflow::saturates>`.

- **An enumeration and not a class.** A closed set of a stage's variants is a scoped enumeration
  in the library already: `iir_phase`, `fir_phase`, `layout` and `tail`. `agc`'s weighting is
  another kind of argument. It is a stage the caller may write, an open set that does work of its
  own, behind a contract a caller can meet. How a section overflows is a closed set of two, done
  inside the ladder (`detail/iir_fixed.h`). A class the caller wrote could only choose it if the
  ladder's sums became a public contract. A tag type (`biquad<q15, 2, 2, saturating>`) would read as
  well. The enumeration follows the precedent.
- **The default is `wraps`.** No one's bits or counts move: not the ratchet's rows, the K-weighting,
  the loudness meter or the PPM, which keep the ladder they have.
- **In float and double only the default compiles.** A float section has no word, and a
  `static_assert` says that the parameter is fixed point's. If a float type that names `wraps` reads
  wrongly, the default could instead be spelled for both, as `{ unchecked, saturates }`.
- **The requirements.** CAT-BIQUAD-010, 013 and 017 state each arithmetic, and R1 becomes a limit of
  both, with R11's second steady state as a limit of `saturates`. The card's cost row gives R12's
  counts, and the glossary gains *wrap* beside *rail*.

## 6. The work

As proposed it would be two pull requests; the maintainer chose one. The arithmetic comes first in
it, since the ramped stage's fixed-point path runs on it:

1. **`biquad_overflow`**:
   - The parameter on `biquad`, `butterworth` and their designs' card.
   - The saturating ladders in `detail/iir_fixed.h`: R12's sections, written for the library, with
     their five terms written out as the wrapping sections' are and every signed shift
     `shift_right`.
   - The requirements of section 5.2, each pinned by a test, with R9's same-bits test among them.
   - The ratchet's rows for a saturating biquad in Q15 and Q31, their baselines from the run that
     measures them.
2. **The ramp in fixed point** (section 5.1):
   - D56's sentence "`float` and `double` first" changed, section 13's entry removed, and
     `CLAUDE.md`'s paragraph updated.
   - `ramped_biquad.h`'s fixed-point path, in both arithmetics. Its rows come from the goal in
     integers, exact at the ramp's end, with the gain shift at both ends.
   - The compile-fail case `ramped_biquad_fixed_format.cpp` goes, and CAT-RAMPED-BIQUAD-014 with
     it.
   - Its requirements in every format where they hold, each pinned by a test: bit for bit at rest
     against `biquad` in q15, q31 and Q4.27, the ramp's end exact, the restart rule and the tail.
     R3, R4 and R7 become Limits, also pinned by tests.
   - The ratchet's `ramped_biquad_rest` and `ramped_biquad_ramp` in Q15 and Q31.
   - The page that names the stage (`guide/src/audio_callback.md`), written by a Fable agent (D53).
