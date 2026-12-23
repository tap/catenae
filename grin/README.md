<!-- Copyright 2026 Timothy Place -->

# Catenae with GRIN

The [standalone GRIN project](https://github.com/tap/grin-osc/tree/dfc59051795f0f697863a29783a65d23f14b90b9)
owns the OSC codec, endpoint machinery, adapters, bindings, book, examples
and portability tests. This directory exercises one consumer of its public
API. It contains Catenae's frame clock and queue tests, mixed audio trace
and render callback instrumentation. Ordinary Catenae builds have no GRIN
dependency. No build system downloads GRIN.

## Reproduce the pinned consumer

From the Catenae root, choose a new path for the GRIN checkout. The
[revision](REVISION) is a full Git commit ID. Use a clean checkout for
reproduction. A supplied development checkout can also be used locally.

```sh
git clone https://github.com/tap/grin-osc.git ../grin-osc
git -C ../grin-osc checkout --detach "$(cat grin/REVISION)"
grin=$(cd ../grin-osc && pwd)
sh grin/check.sh "$grin"
```

The runner verifies the revision, builds the three tests against source
and the installed package and runs callback instrumentation on Linux.
To work against a different revision, use CMake directly.

```sh
cmake -S . -B build-grin -DCATENAE_GRIN_SOURCE_DIR="$grin" \
    -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF
cmake --build build-grin --target grin_clock_test grin_playback grin_system --parallel
ctest --test-dir build-grin -R '^grin_' --output-on-failure --no-tests=error
```

To test a prebuilt package in a fresh build tree use
`-DCATENAE_GRIN_INSTALL_DIR=/absolute/install/prefix` in place of the
source option. The source build follows Catenae's check level. An installed
GRIN package exports its own level. Never mix GRIN check levels within an
executable.

With waf, use `waf configure --grin-source-dir="$grin"` then
`waf build --targets=grin_clock_test,grin_playback,grin_system --alltests`.
See [the reference trace](integration/README.md) and [callback checks](integration/rt/README.md).
The mixed test links the floating-point setup directly into the executable
so its startup initializer survives static linking.

## Updating the dependency

Record a reviewed upstream SHA in `grin/REVISION`. Run the checks against
that exact checkout and update the pinned documentation links. Retain
the previous known-good pair in Git. GRIN's [MIT License](https://github.com/tap/grin-osc/blob/dfc59051795f0f697863a29783a65d23f14b90b9/LICENSE)
applies to its distribution. Catenae's licensing decision is separate.
