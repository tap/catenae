<!-- Copyright 2026 Timothy Place -->

# Bounded GRIN fuzz targets

Each executable exercises one contract with the default profile. Inputs
above the stated bound return immediately. The targets keep all per-input
state local, and abort on any violated invariant even under NDEBUG.

| Target | Bytes | Property |
|---|---:|---|
| [packet](packet.cpp) | 1,024 | Decode and iterate every argument. Re-encode identical bytes after verifying atomic rejection one byte short. |
| [traversal](traversal.cpp) | 1,024 | Compare the iterative walker with a recursive oracle limited to four bundle levels and 32 elements. Check dates, group offsets, borrowed contents and atomic failure. The oracle shares the message decoder. |
| [framing](framing.cpp) | 1,024 | Compare completed packets, discards, closure and carry state between contiguous and bytewise input. Round-trip each aligned frame through all three modes. |
| [routing](routing.cpp) | 64 | Feed raw and pattern-biased paths through the codec. Compare full-space resolution with single-descriptor results. Check reserved paths, order, deduplication and insufficient capacity. The independent wildcard oracle lives in [stress.cpp](../tests/stress.cpp). |

## Reproduce on Linux

The smoke driver runs the 12 [seed vectors](smoke.cpp), their nonempty
prefixes, two size boundaries and 40,000 deterministic mutations and random
inputs per target. Run from the parent repository root with GCC or Clang.
The campaign option requires a Clang installation with libFuzzer. Both
modes use ASan and UBSan. The campaign build supplies libFuzzer's required
entry-point spelling with a preprocessor alias.

```sh
sh grin/fuzz/run.sh smoke
CXX=clang++ sh grin/fuzz/run.sh campaign
```

An alternative Linux x86-64 campaign uses the Zig 0.13.0 Clang driver to
instrument the C++ sources. The Atheris 3.1.0 wheel supplies a shared LLVM
fuzzer and sanitizer runtime for the test executable. Only the harness
needs it. Reproduce with Python 3.12 and a compatible binary wheel.

```sh
d=$(mktemp -d)
python3 -m pip install --only-binary=:all: --target "$d" ziglang==0.13.0 atheris==3.1.0
ZIG="$d/ziglang/zig" FUZZ_RUNTIME="$d/asan_with_fuzzer.so" sh grin/fuzz/run.sh zig
```

The runner places its temporary corpus and binaries in a fresh directory.
Crash inputs from a campaign remain in TMPDIR, default /tmp, with the
target name as prefix. Preserve failures as minimal source-level regression
vectors before changing the implementation. A seed fixes the starting
point. Coverage-driven mutation can diverge across builds and processes.

## Local result

GCC 14.2 passed all four deterministic smoke runs. Zig Clang and the
Atheris-supplied LLVM runtime passed 100,000 coverage-guided executions
per target with seed 1196575054. Both runs used ASan and UBSan, with
leak detection disabled in the traced environment. No crash input was
produced. These finite checks leave long-running campaigns and coverage
on other toolchains open.
