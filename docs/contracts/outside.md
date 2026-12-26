# A library written on catenae {#outside_contract}

<!-- Copyright 2026 Timothy Place -->

A library of stages of its own, outside catenae, meets the same contracts catenae's stages do
and is built and tested as catenae's are. What it is offered here is **public and
provisional**: it may change in any release, and C9's freeze of the public surface does not
cover it. What is not provisional is the two words, the level's and the FFT back ends', which
are part of the namespace's contract (@reqref{CAT-ABI-003}, @reqref{CAT-ABI-004}).

## The level's word

catenae's check level, `boundary` or `audit`, is spelled into its inline namespace, so that an
object built at one level does not link into an image built at the other
(@reqref{CAT-ABI-001}). A function of an outside library that takes and returns no type of
catenae's carries no word of catenae's in its name, so it would link across levels silently.
The word is `CATENAE_CHECKS_NAMESPACE`, from `catenae/namespace.h`; the library opens an inline
namespace of its own with it, under a macro of its own (catenae's `CATENAE_BEGIN_NAMESPACE` is
catenae's alone):

```cpp
#define OUTSIDE_BEGIN_NAMESPACE namespace outside { inline namespace CATENAE_CHECKS_NAMESPACE {
#define OUTSIDE_END_NAMESPACE } }
```

## The back ends' word

catenae's transforms, and its classes that hold one, are in a second inline namespace named for
the FFT back ends of float, double, q15 and q31 (`fft_own_own_own_own`), so that code built for
one choice does not link against a core built for another (@reqref{CAT-ABI-002}). What of an
outside library holds a transform, or answers by one, as a function returning the scratch a back
end asks for does, carries no word of catenae's unless it takes a type of catenae's. The word is
`CATENAE_FFT_NAMESPACE`; the library opens a second inline namespace with it, inside its own,
under a macro of its own (catenae's `CATENAE_BEGIN_FFT_NAMESPACE` is catenae's alone):

```cpp
#define OUTSIDE_BEGIN_FFT_NAMESPACE inline namespace CATENAE_FFT_NAMESPACE {
#define OUTSIDE_END_FFT_NAMESPACE }
```

## A stage of its own

A stage of its namespace opts in by specialising `is_stage` in plain `namespace catenae`, and
joins catenae's stages through `catenae::chain(a) | b` or `using catenae::operator|;`, since
argument-dependent lookup finds catenae's `|` only when one operand is a catenae type.

## What the build offers

A project adds a catenae checkout with `add_subdirectory()` and sets `CATENAE_TEST_SUPPORT` on
before it does; catenae's own battery turns it on. Then `cmake/catenae_testing.cmake` is
included, and the project has:

| Name | What it is |
|---|---|
| `catenae::catenae` | The library, its headers and its compiled core at the build's level. |
| `catenae::no_exceptions`, `catenae::contraction` | The flags catenae's battery is built with: no exceptions and no RTTI, and contraction off, so the numeric contracts pinned there hold. |
| `catenae::warnings`, `catenae::library_warnings`, `catenae::test_warnings` | The warning sets of `tools/warnings/`, as errors where `CATENAE_WERROR` is on. |
| `catenae::test_support` | The generic harness (`catenae_test/harness.h` and its checks, which every stage runs) and the instruments, with GoogleTest. |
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

catenae's battery builds such a library as one outside it would be (`tests/consumer/`): a
project of its own, `outside`, with two stages in a namespace opened by the level's word, the
second a scrub over catenae's `line` that reads back through its own frames, and a function that answers by a transform in a second opened by the back ends', its battery through
the generic harness, a compile-fail case and two whose own runs must be refused, and link cases showing that its compiled functions
built at one level, or for one choice of back ends, do not link into an image built at the other
or for another. CTest configures, builds and tests it as `consumer.BuildsAndPassesItsTests`, with
the toolchain and the options of the build that runs it, so it runs on every leg.
