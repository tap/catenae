# A library built on catenae {#outside_contract}

<!-- Copyright 2026 Timothy Place -->

A library built on catenae, anyone's, with stages of its own, meets the same contracts
catenae's stages do and is built and tested as catenae's are. What it is offered here is **public and
provisional**: it may change in any release, and C9's freeze of the public surface does not
cover it. What is not provisional is the two words, the level's and the FFT back ends', which
are part of the namespace's contract (@reqref{CAT-ABI-003}, @reqref{CAT-ABI-004}).

## The level's word

catenae's check level, `boundary` or `audit`, is spelled into its inline namespace, so that an
object built at one level does not link into an image built at the other
(@reqref{CAT-ABI-001}). A function of such a library that takes and returns no type of
catenae's carries no word of catenae's in its name, so it would link across levels silently.
The word is `CATENAE_CHECKS_NAMESPACE`, from `catenae/namespace.h`; the library opens an inline
namespace of its own with it, under a macro of its own (catenae's `CATENAE_BEGIN_NAMESPACE` is
catenae's alone):

```cpp
#define OUTSIDE_BEGIN_NAMESPACE namespace outside { inline namespace CATENAE_CHECKS_NAMESPACE {
#define OUTSIDE_END_NAMESPACE } }
```

The level itself is asked in a constant expression, `CATENAE_CHECKS == CATENAE_CHECKS_AUDIT`:
`CATENAE_CHECKS` and its two values, `CATENAE_CHECKS_BOUNDARY` and `CATENAE_CHECKS_AUDIT`, are macros of
the generated `catenae/config.h`, which every header of catenae's brings. A stage's own
checks need no such test, since `check_audit` tests nothing in a boundary build; but its condition is
an argument, evaluated at either level, so a condition that costs something where it runs is written
inside one. A recursive stage's check that its thread flushes subnormals as the build states reads the
control register, and is written so (@reqref{CAT-COMPILER-005}, and the stage contract's page):

```cpp
if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
    catenae::check_audit(catenae::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
}
```

## The back ends' word

catenae's transforms, and its classes that hold one, are in a second inline namespace named for
the FFT back ends of float, double, q15 and q31 (`fft_own_own_own_own`), so that code built for
one choice does not link against a core built for another (@reqref{CAT-ABI-002}). What of such
a library holds a transform, or answers by one, as a function returning the scratch a back
end asks for does, carries no word of catenae's unless it takes a type of catenae's. The word is
`CATENAE_FFT_NAMESPACE`; the library opens a second inline namespace with it, inside its own,
under a macro of its own (catenae's `CATENAE_BEGIN_FFT_NAMESPACE` is catenae's alone):

```cpp
#define OUTSIDE_BEGIN_FFT_NAMESPACE inline namespace CATENAE_FFT_NAMESPACE {
#define OUTSIDE_END_FFT_NAMESPACE }
```

What of a library holds a transform is easily missed, so catenae's own check of it reads a second tree:
`scripts/check_fft_namespace.py --root DIR`, run from the checkout, asks of each file under `include/`
and `src/` that opens the library's namespace and includes a header of catenae's in the FFT namespace,
or one of its own that does, that it open the library's second namespace too. It takes the macros'
prefix and the include directory from a `workshop.toml` at the tree's root (`namespace_prefix` and
`include_dir`, as catenae's own has them), and which of catenae's headers those are from the checkout.
Like the other source checks that read a second tree by that file, it is catenae's workshop and is
promised to no one.

What it reads is a file's includes and the two macros, and no more. A macro is read wherever it stands in
the code, and an include by its path however that is written, to the file beside the one that includes it
or under the tree's `include/`; an include that only another include directory of the build finds, or
whose header a macro names, is not followed. The umbrella, `catenae/catenae.h`, includes every header,
`fft.h` among them, so a file that includes it is held to the rule whatever it uses: a file that holds no
transform includes the headers it uses. Which declarations stand between the second namespace's macros is
not read, so a file that opens it around one function and keeps a class that holds a transform beside it
passes. And a namespace opened by hand, or through a macro of another name, is not read: a file that
writes `namespace outside {` where the library's macro would stand is held to nothing, and one that
writes `inline namespace CATENAE_FFT_NAMESPACE {` in the macro's place is refused.

## A stage of its own

A stage of its namespace opts in by specialising `is_stage` in plain `namespace catenae`, and
joins catenae's stages through `catenae::chain(a) | b` or `using catenae::operator|;`, since
argument-dependent lookup finds catenae's `|` only when one operand is a catenae type.

It goes in a band of a `multiband`, or of the holder `each_band` alone, beside catenae's stages and
with nothing more said (@reqref{CAT-OUTSIDE-005}): `multiband_of(crossover, a, b, c)` takes one stage a
band, and each reads and writes the crossover's channels in its format. A band's stage is reached in
two hops, the chain's to the holder and the holder's to the band, by its type or by the name it was
given: `catenae::stage<mid>(catenae::stage<1>(mb))`. A stage whose latency is not exact goes in
`multiband_of<align::by_caller>(...)`, which delays no band; one that keeps a backing is given it at
the multiband's reset; and one that takes a key or a control is refused.

What it names its own functions is its own affair (@reqref{CAT-OUTSIDE-006}): catenae's templates call
their own functions by qualified names, so a `packed`, a `stage` or a `play` of the library's is never
found through the namespace of a type it gives them. `operator|` alone is found that way, on purpose.

## An analyzer of its own

An analyzer of its namespace opts in the same way, by specialising `is_analyzer`, and goes in a
chain by catenae's `tap`. Its generic tests are `catenae_test/analyzer_harness.h`, apart from a
stage's (@reqref{CAT-OUTSIDE-004}): a tap's checks see the audio it passes, and these the results.
Each takes the analyzer and returns whether it holds, over the hops that fill `window_frames`, 12
more and half of another, unless it is given a count of hops. An analyzer whose results reach
further back than the window it declares is given more; a count that does not fill the window leaves
what goes wrong with it full unseen.

| Check | What it holds an analyzer to |
|---|---|
| `results_ignore_storage` | the same counts and results over storage that held garbage before its reset, over noise and over silence (@reqref{CAT-ANALYZER-007}); a check of an analyzer that writes its own reset, since one that rests at zero is zeroed by its tap |
| `results_complete_each_hop` | a count of n / `hop_frames` results after n frames, in calls of any size (@reqref{CAT-ANALYZER-003}) |
| `reading_changes_nothing` | `result` and `results_ready` leave the state as it was (@reqref{CAT-ANALYZER-003}) |
| `splitting_gives_the_same_results` | the same results, bit for bit, under any split (@reqref{CAT-ANALYZER-006}) |

`results_of(analyzer, in, largest, seed)` is every result an analyzer completes over a signal, in
calls of up to `largest` frames, for a model written from the analyzer's own requirements; `largest`
is at most a hop, or 0 for one call and its last result alone. Results are compared by their bytes;
one that holds a view, or whose type has padding, is given a function that returns what it says as a
vector of values. A view or an array of them without one does not compile; a view inside a struct
is not seen, and there the check that fails says what to give it.

## What the build offers

A project adds a catenae checkout with `add_subdirectory()` and sets `CATENAE_TEST_SUPPORT` on
before it does; catenae's own battery turns it on. Then `cmake/catenae_testing.cmake` is
included, and the project has:

| Name | What it is |
|---|---|
| `catenae::catenae` | The library, its headers and its compiled core at the build's level. |
| `catenae::no_exceptions`, `catenae::contraction` | The flags catenae's battery is built with: no exceptions and no RTTI, and contraction off, so the numeric contracts pinned there hold. |
| `catenae::warnings`, `catenae::library_warnings`, `catenae::test_warnings` | The warning sets of `tools/warnings/`, as errors where `CATENAE_WERROR` is on. |
| `catenae::test_support` | The generic harness (`catenae_test/harness.h` and its checks, which every stage runs, and `catenae_test/analyzer_harness.h`, which every analyzer does) and the instruments, with GoogleTest. |
| `catenae::check_trap` | The battery's `check_failed`, which returns to a test that expected the check (`catenae_test/check_trap.h`). |
| `catenae_add_test_image(target SOURCES ... [OWN_HANDLER] [MAIN_FILTER filter] [LABELS ...] [TIMEOUT s] [EMULATED_TIMEOUT s] [TEST_PREFIX prefix] [NOT_ON_SITE])` | An image of GoogleTest tests over the two, built as catenae's are: on a hosted target an executable whose tests CTest finds; on a bare-metal leg one run under the emulator, its `main` catenae's, its summary judged (@reqref{CAT-OUTSIDE-001}). `OWN_HANDLER` leaves the trap out. `TIMEOUT` is each hosted test's limit, 300 s unless given, and `EMULATED_TIMEOUT` the emulated image's, 1,200 s; `TEST_PREFIX` stands before each hosted test's name, for an image built from another's sources; `NOT_ON_SITE` keeps the image off the list of images whose results the site carries. |
| `catenae_add_compile_fail_cases(prefix DIRECTORY dir [INCLUDE_DIRECTORIES ...] [LINK_LIBRARIES ...])` | Each source of `dir` a case CTest builds and must see fail, its `// Expect: ` regex in the compiler's output and its `// Never: ` regex, where it has one, not, and the cases' controls built in the ordinary build (@reqref{CAT-OUTSIDE-002}). |
| `catenae_add_link_case(target SOURCES ... LEVEL level [AGAINST level] [LINK_LIBRARIES ...] [EXPECT regex] [NAME test])` | An image built at one level, against catenae's core at a level, that must link, or with `EXPECT` must fail to with the regex in the linker's output (@reqref{CAT-OUTSIDE-003}). `catenae_link_headers_<level>` gives an object of the library the headers at either level. |
| `catenae_add_link_core(config LEVEL level [FFT_NONE])` | catenae's headers, core and handler again at a level, with the build's back ends or with every FFT left out, under a name of the project's choosing, for a link case: `catenae_link_headers_<config>`, `catenae_link_core_<config>` and `catenae_link_handler_<config>`. The two levels' are made already, as `boundary` and `audit`. |

A compile-fail case is the form catenae's are: a source whose opening comment holds an `// Expect: `
line, and optionally `// Never: `, `// Compilers: ` and `// Requires: `, and whose defect is under
`#ifndef CATENAE_CF_CONTROL`. The functions take the calling project's directories and make targets
under its own names; the trap and the harness are catenae's, built once.

## The proof

catenae's battery builds such a library, as anyone's would be built (`tests/consumer/`): a
project of its own, `outside`, with four stages in a namespace opened by the level's word, the
second a scrub over catenae's `line` that reads back through its own frames, the third with a key
and a control, the fourth a recursion that checks at the audit level that its thread flushes
subnormals as the build states (@reqref{CAT-COMPILER-005}), an analyzer that counts changes of
sign, a function that answers by a transform in a second opened by the back ends', and a function
of each name catenae's templates call with a type of a caller's, which does not compile where a
call finds it; its battery through the generic harness, the first two stages in a band of
catenae's `multiband` beside catenae's gains, two compile-fail cases and two whose own runs must
be refused, and link cases showing that its compiled functions built at one level, or for one
choice of back ends, do not link into an image built at the other or for another. CTest
configures, builds and tests it as `consumer.BuildsAndPassesItsTests`, with the toolchain and the
options of the build that runs it, so it runs on every leg.
