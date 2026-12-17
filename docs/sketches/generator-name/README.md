# A generator's type names what holds it: the sketch

<!-- Copyright 2026 Timothy Place -->

**Status: throwaway evidence for `docs/design/generator_name.md`, written 2026-12-17 against the
library at `b81cc52`. Nothing is decided, no library file changed, and nothing is copied from it
unread.** It asks whether a control, or `stage<T>()`, that names a generator's type can find the
`emit` or `overlay` that holds it, what that costs, and what it refuses.

| File | What it is |
|---|---|
| `generator_name.patch` | the change: two specialisations in `emit.h` and two in `overlay.h`, 30 lines added |
| `host_check.cpp` | what a generator's type finds, six facts, each printed `ok` or `FAIL` |
| `refusals/` | five cases, each a source that is refused or compiles |
| `refusals.sh` | prints each case's first `catenae:` message, or `compiles` |

## The commands

GCC 13.3.0 and CMake 3.28.3 on x86-64 Linux.

```sh
# A checkout with the patch applied.
git worktree add --detach /tmp/generator-name HEAD
git -C /tmp/generator-name apply "$PWD/docs/sketches/generator-name/generator_name.patch"

# The check: prints six lines of "ok" and "0 failed".
cmake -S docs/sketches/generator-name -B build-generator-name -DCMAKE_BUILD_TYPE=Release \
      -DCATENAE_SOURCE=/tmp/generator-name
cmake --build build-generator-name
build-generator-name/host_check

# The refusals, with the change and as the library is (the build holds the generated config.h).
docs/sketches/generator-name/refusals.sh /tmp/generator-name build-generator-name
docs/sketches/generator-name/refusals.sh . build-generator-name

# The part of the library's battery that was run over the patch.
cmake -S /tmp/generator-name -B build-generator-battery -DCMAKE_BUILD_TYPE=Release
cmake --build build-generator-battery --target catenae_tests_control catenae_tests_oscillator \
      catenae_c catenae_example_voice catenae_example_test_signals catenae_example_lfo_sweep
build-generator-battery/tests/catenae_tests_control      # 57 tests passed
build-generator-battery/tests/catenae_tests_oscillator   # 55 tests passed
ctest --test-dir build-generator-battery -L compile_fail \
      -R "generator|control|named|stage_|emit|overlay|key_"   # 102 of 102 passed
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
0 failed
```

`refusals.sh`, with the patch:

```
1_emit_and_overlay_controlled: catenae: a stage with a control or a key has one type or name in its chain
2_two_holders_by_generator: catenae: stage<T>(): this chain has more than one stage of type T: reach it by position, or give each a name (catenae/named.h)
3_named_hides_the_type: catenae: a control names no one controlled stage of this chain
4_no_such_generator: catenae: stage<T>(): this chain has no stage of type T, and none named T
5_by_generator: compiles
```

and as the library is:

```
1_emit_and_overlay_controlled: compiles
2_two_holders_by_generator: catenae: stage<T>(): this chain has no stage of type T, and none named T
3_named_hides_the_type: catenae: a control names no one controlled stage of this chain
4_no_such_generator: catenae: stage<T>(): this chain has no stage of type T, and none named T
5_by_generator: catenae: a control names no one controlled stage of this chain
```

## What is not here

The design note's Q2 and Q4, an `emit` that takes its generator's `set_design()` and a `tap`
found by its analyzer's type, are not prototyped. Only GCC compiled any of this.
