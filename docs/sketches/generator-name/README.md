# A generator's type names what holds it: the sketch

<!-- Copyright 2026 Timothy Place -->

**Status: throwaway evidence for `docs/design/generator_name.md`, written 2026-12-17 against the
library at `b81cc52` and revised the same day by the maintainer's answers and two reviews
(`docs/audits/2026-12-17-generator-name-design.md`). The design was decided that day and the
change is in the library since, written from the patch here with its cards, requirements and
tests; the sketch stays as the evidence the note and the record cite, and its commands apply
the patch to the library as it was before, at `a88d238`.** It asks whether a control, or `stage<T>()`, that names the type of what
an `emit`, an `overlay` or a `tap` holds can find that holder, what that costs, and what it
refuses.

| File | What it is |
|---|---|
| `generator_name.patch` | the change, over `chain.h`, `emit.h`, `overlay.h` and `tap.h`: 225 lines added, 38 removed |
| `host_check.cpp` | what a held type finds, and a holder's design: nine facts, each printed `ok` or `FAIL` |
| `refusals/` | twelve cases, each a source that is refused or compiles; 8 to 12 are the first reviewer's programs |
| `refusals.sh` | prints each case's first `catenae:` message, `compiles`, or `another error` (the compiler's own) |
| `shapes.cpp`, `shapes.sh` | the second reviewer's 42 shapes of chain, one a build, each run with the change and without, and how the two compare |
| `clash_pairs.cpp` | the second reviewer's check of the clash rule against its definition, over every ordered pair of 26 stage types |
| `design_conversion.cpp` | a generator made from an `int` or a `double` whose design is an `int`: which constructor each expression picks |

## The commands

GCC 13.3.0, Clang 18 and CMake 3.28.3 on x86-64 Linux.

```sh
# A checkout with the patch applied, and one of the library as it was.
git worktree add --detach /tmp/generator-name a88d238
git worktree add --detach /tmp/generator-before a88d238
git -C /tmp/generator-name apply "$PWD/docs/sketches/generator-name/generator_name.patch"

# The checks: nine lines of "ok" and "0 failed"; the pairs; the constructors picked.
cmake -S docs/sketches/generator-name -B build-generator-name -DCMAKE_BUILD_TYPE=Release \
      -DCATENAE_SOURCE=/tmp/generator-name
cmake --build build-generator-name
build-generator-name/host_check
build-generator-name/clash_pairs | tail -1
build-generator-name/design_conversion

# The refusals, with the change and as the library is (the build holds the generated config.h).
docs/sketches/generator-name/refusals.sh /tmp/generator-name build-generator-name
docs/sketches/generator-name/refusals.sh /tmp/generator-before build-generator-name

# The 42 shapes, each with the change and as the library is.
docs/sketches/generator-name/shapes.sh /tmp/generator-name /tmp/generator-before build-generator-name

# Clang, at each standard: no error.
for std in 17 20 23; do
    clang++ -std=c++$std -fno-exceptions -fno-rtti -fsyntax-only -I /tmp/generator-name/include \
            -I build-generator-name/catenae/generated/include docs/sketches/generator-name/host_check.cpp
done

# The library's whole battery over the patch.
cmake -S /tmp/generator-name -B build-generator-battery -DCMAKE_BUILD_TYPE=Release
cmake --build build-generator-battery
ctest --test-dir build-generator-battery -j6
```

## What it printed

`host_check`:

```
ok    control<generator> is control<emit<Ch, generator>>, bit for bit
ok    and is the named emit's, bit for bit
ok    stage<generator>() is stage<emit<Ch, generator>>() and stage<0>()
ok    an overlay over silence, in a chain of its own chunk behind a delay, is the emit's sound
ok    latency_before<generator>() is the delay's 7 frames
ok    an emit and an overlay of one generator type are each found by their own type
ok    apply_design<generator>() is the generator's set_design()
ok    and an emit made from a design is the emit of the generator made from it
ok    stage<analyzer>() is the tap that holds it
0 failed
```

`clash_pairs`, its last line, and `design_conversion`, which prints the same built against the
library as it is:

```
676 pairs, 0 mismatches, 8 ordered pairs clash only by the new rule
2 2 2 1
```

`refusals.sh`, with the patch:

```
1_emit_and_overlay_controlled: catenae: a stage with a control or a key has one type or name in its chain, and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)
2_two_holders_by_generator: catenae: stage<T>(): this chain has more than one stage of type T, named T or holding a T: reach it by position, or give each a name (catenae/named.h)
3_named_hides_the_type: catenae: a control names no one controlled stage of this chain
4_no_such_generator: catenae: stage<T>(): this chain has no stage of type T, none named T, and no emit, overlay or tap without a name that holds a T
5_by_generator: compiles
6_two_taps_by_analyzer: catenae: stage<T>(): this chain has more than one stage of type T, named T or holding a T: reach it by position, or give each a name (catenae/named.h)
7_design_of_a_generator_without_one: another error
8_one_control_for_two_stages: catenae: a stage with a control or a key has one type or name in its chain, and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)
9_a_name_that_is_a_named_type: catenae: a stage with a control or a key has one type or name in its chain, and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)
10_a_held_type_that_names_a_stage_elsewhere: compiles
11_two_overlays_of_one_generator: catenae: a stage with a control or a key has one type or name in its chain, and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)
12_a_stage_named_by_a_generator_type: catenae: a stage with a control or a key has one type or name in its chain, and an emit or an overlay its generator's type too: give one of the two a name of its own (catenae/named.h)
```

and as the library is:

```
1_emit_and_overlay_controlled: compiles
2_two_holders_by_generator: catenae: stage<T>(): this chain has no stage of type T, and none named T
3_named_hides_the_type: catenae: a control names no one controlled stage of this chain
4_no_such_generator: catenae: stage<T>(): this chain has no stage of type T, and none named T
5_by_generator: catenae: a control names no one controlled stage of this chain
6_two_taps_by_analyzer: catenae: stage<T>(): this chain has no stage of type T, and none named T
7_design_of_a_generator_without_one: catenae: stage<T>(): this chain has no stage of type T, and none named T
8_one_control_for_two_stages: catenae: a stage with a control or a key has one type or name in its chain
9_a_name_that_is_a_named_type: compiles
10_a_held_type_that_names_a_stage_elsewhere: compiles
11_two_overlays_of_one_generator: compiles
12_a_stage_named_by_a_generator_type: compiles
```

Case 7's "another error" is the compiler's: an `emit` of a generator with no design has no
`set_design()`. Case 10 prints 7, the frames ahead of the stage it finds, with the patch and
without.

`shapes.sh`:

```
26 the same, 12 newly compile, 4 refused in other words, 0 newly refused, 0 give another answer
```

The battery over the patch, under GCC 13.3.0: built with no warning, and CTest's last lines

```
100% tests passed, 0 tests failed out of 2277
```

## After R11 and R12

The maintainer replaced R9 on reading the pull request (the note's section 8). R11 and R12 are
in the library and not in the patch here, which stays the design as R9 had it, so what is
printed above is R9's. The 42 shapes were run again over the branch's own checkout, at the
commit that brings this section, against the library as `main` has it (`7e5dbab`, whose headers
are `a88d238`'s):

```sh
git worktree add --detach /tmp/generator-main 7e5dbab
docs/sketches/generator-name/shapes.sh "$PWD" /tmp/generator-main build-generator-name
```

```
case 21 is newly refused: REFUSED: catenae: stage<T>(): T is the type or the name of one stage of this chain, and an emit, overlay or tap without a name holds a T: give the holder a name (catenae/named.h)
case 22 is newly refused: REFUSED: catenae: stage<T>(): T is the type or the name of one stage of this chain, and an emit, overlay or tap without a name holds a T: give the holder a name (catenae/named.h)
case 23 is newly refused: REFUSED: catenae: latency_before<T>(): T is the type or the name of one stage of this chain, and an emit, overlay or tap without a name holds a T: give the holder a name (catenae/named.h)
case 40 is newly refused: REFUSED: catenae: latency_before<T>(): T is the type or the name of one stage of this chain, and an emit, overlay or tap without a name holds a T: give the holder a name (catenae/named.h)
22 the same, 12 newly compile, 4 refused in other words, 4 newly refused, 0 give another answer
```

`host_check`, `refusals.sh`, `clash_pairs` and `design_conversion` were not run again.

## What is not here

The requirements, the battery's own tests and the pages: those are the pull request's. MSVC
has compiled none of this.
