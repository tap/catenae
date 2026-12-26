<!-- Copyright 2026 Timothy Place -->

# The third sketch, checked: three cases the draft reasoned about and no sketch measured

Throwaway evidence, as the sketch beside it is. `cases.cpp` is the program of the reviewer who
checked the draft of `docs/design/partitioned_fir.md` for coverage, over the third sketch's stage
and its public surface alone; `cases.txt` is what it printed. The design's sections 3.5, 5.2 and
7.1 rest on it.

From the checkout's root, over the Release build of the library in `build/`:

```sh
D=docs/sketches/partitioned_fir
g++-13 -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -Iinclude -Ibuild/generated/include \
    -I$D/third -I$D -I$D/second $D/third/check/cases.cpp $D/second/partitioned_fir_kernel2.cpp \
    build/libcatenae.a -o cases
./cases | diff -B - $D/third/check/cases.txt     # the file is its output less a last blank line
```

The lead built and ran it again that way on 2026-12-23 (GCC 13.3.0, x86-64), and it printed the
file.

What it prints, mono, Hop 64, calls of 8 frames:

1. **The tail across a design taken up.** The last output value that is not zero, counted from
   the input's last frame, against the stage's `tail_frames()` after the set, over responses of 4,
   1 and 0 partitions set at four places in a hop. A stage that steps writes nothing past the
   `tail_frames()` of the design it holds. A stage that fades from a response of 4 partitions to
   one of none writes up to 126 frames past the input where its `tail_frames()` says 63: the
   section's last line counts 18 such rows not spread and 18 spread, and none for a step.
2. **A design set after the reset and before the first call.** A stage that steps writes hop 0
   with the new design. A stage that fades writes hop 0 as the fade from the reset's design to
   the new one, and `settled()` is false from the set.
3. **`settled()` of a state that is all zero**, never reset: true for a step, false for a fade.
