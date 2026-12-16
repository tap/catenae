<!-- Copyright 2026 Timothy Place -->

# breakout: the dynamics outside catenae (PLAN.md section 10, CB)

Throwaway evidence for `docs/design/breakout.md`, as the other sketches are: nothing here is
library code, and nothing of catedyn's is copied from it unread. Two spikes, each a script that
writes only under the work directory it is given.

## The first: what the dynamics reach for in `detail`

`lift.sh` copies the dynamics' nine library files (`agc.h`, `agc_design.h`, `compressor.h`,
`limiter.h`, `expander.h`, `dynamics_design.h`, `detect.h`, `detail/dynamics_kernel.h` and
`src/dynamics_design.cpp`) into a namespace `catedyn` that sees catenae's public names by a
using-directive and none of `catenae::detail`, moves each trait specialisation into namespace
`catenae` (`lift_traits.py`), and builds the two examples (`dynamics`, `leveling`) over the copy.

```sh
git worktree add /tmp/catenae-main 893ec57                       # main before the seam
docs/sketches/breakout/lift.sh /tmp/catenae-main /tmp/lift --list   # the names it misses
docs/sketches/breakout/lift.sh /tmp/catenae-main /tmp/lift          # with seam.h: builds, compares
docs/sketches/breakout/lift.sh . /tmp/lift --public                 # this checkout, no seam.h
```

Over `893ec57` the list is twelve names (`check_audit`, `check_always`, `shift_right`,
`k_log_one`, `k_gain_one`, `log2_q7_24`, `exp2_q4_27`, `apply_q4_27`, `leading_zeros`, `converter`,
`ieee_fields`, `held_t`), and with `seam.h`, a using-declaration for each, both examples print what
catenae's own print ("lifted output identical", "seam: 12 names from catenae::detail"). Over a
checkout where D66's seam is public, `--public` builds with no `seam.h` and prints the same
("seam: none").

## The second: the move itself

`port.py` carries the same nine files, the two examples and their tables, and the dynamics' eight
test files with `detect_support.h`, as catedyn would hold them: the library in
`CATEDYN_BEGIN_NAMESPACE` (a plain `namespace catedyn`), every name of catenae's written
`catenae::name`, the traits specialised in `namespace catenae`, each message `catedyn: ...`; a
test's or an example's `catenae::compressor` written `catedyn::compressor`. The names are
`names.txt`: 35 of catenae's and 27 of catedyn's. `carry.sh` builds the result against a built
checkout and runs it.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build   # the checkout, its battery
docs/sketches/breakout/carry.sh . build /tmp/carry --discover   # names.txt found again, by compiling
docs/sketches/breakout/carry.sh . build /tmp/carry              # builds and runs
```

It prints the three images' results (87, 144 and 82 tests passed), that each example's output is
catenae's, and the count of names. `--discover` takes every identifier of the moved files for
which `using catenae::NAME;` compiles over the public headers they include, less three that are
locals there (`fixed`, `key`, `stage`), and every `catenae::NAME` of a test or an example for
which `using catedyn::NAME;` compiles, and prints "names.txt: as committed".

The carried library's compiled symbols do not carry the check level, as catenae's do (F3):

```sh
nm --defined-only /tmp/carry/obj/dynamics_design.cpp.o | grep -c ' T _ZN7catedyn'                  # 9
nm --defined-only /tmp/carry/obj/dynamics_design.cpp.o | grep ' T _ZN7catedyn' | grep -c boundary   # 0
grep -rhoE 'catenae::detail::[a-z_0-9]+' /tmp/carry/out/tests | sort | uniq -c                     # F7's two
```

What it does not show: any compiler but GCC 13 and Clang 18 on x86-64 Linux, the audit level, the
compile-fail cases, the bench, the C ABI and the notebooks. The carried tests still name two of
catenae's internals, `catenae::detail::k_audit_level` and `catenae::detail::converter`, each of
which has a public form (`docs/design/breakout.md`, F7).

## The audit's checks

`audit/` holds the lead's checks for the audit of the plan
(`docs/audits/2026-12-16-breakout-plan.md`): `checks.sh` and the five sources it builds. They are
the lead's own and not the spikes': each re-runs what stands behind a finding.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build   # the link tests' two cores
docs/sketches/breakout/audit/checks.sh . build WORK            # all thirteen sections
docs/sketches/breakout/audit/checks.sh . build WORK level      # one: level, kernel, adl, multiband,
                                                               # order, gate, history, words, scripts,
                                                               # workshop, focus, clients, ratchet
```

`ratchet` builds two workloads of the bench in `WORK` and counts them under valgrind. Each section
writes only under `WORK`.
