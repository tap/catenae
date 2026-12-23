<!-- Copyright 2026 Timothy Place -->

# GRIN scalar binding experiment

The input is the version 1 [mixer catalogue](../examples/mixer.json)
exported from the C++ demonstration before the first write. The generated
[control reference](generated/mixer.md) and four language interfaces use
that same declaration. No generator or dynamic runtime is needed by the
portable C++ library.

From the Catenae root, run

```sh
python3 -B grin/examples/loopback.py --export /tmp/grin-actual.json
cmp /tmp/grin-actual.json grin/examples/mixer.json
python3 -B grin/bindings/emit.py /tmp/grin-actual.json /tmp/grin-generated
python3 -B grin/bindings/check.py --require-all
```

The last command needs a C11 compiler, a C++17 compiler, Node 24 with
TypeScript stripping, a Rust 2021 compiler, the Kotlin JVM compiler with
fun interface support and Java. It creates two clean exports in temporary
directories, compares every byte with the committed files and exercises each
consumer. The local mode without --require-all reports unavailable optional
language tools. Generated text is ASCII with LF endings and sorted paths.

## Interfaces

- Include generated/mixer.h with this directory and capi on the include
  path. Link grin_c and the C++ core. Call grin_set_channel_1_gain with
  a float, output buffer, capacity and pointer to the written size. It
  checks the closed interval and calls grin_encode_v1. Only use the
  initialized prefix on success. This adapter assumes IEEE binary32 with
  identical float and unsigned integer byte order.
- Kotlin, Rust and TypeScript expose a typed setter per path. Pass a
  synchronous writer and value. On success the writer receives a literal
  path and the accepted binary32 value. False means rejection by the
  binding or writer. A writer can feed the application's existing OSC
  client or platform bridge. TypeScript first rounds to binary32. A
  successful submission gives no assurance of execution or delivery.
  Check.kt, check.rs and check.mjs show the three call conventions.
- The writer receives no untrusted routing metadata. It owns discovery,
  authorization, peer selection, queue space and any eventual transport.
  The generated surfaces do not duplicate the OSC encoder or implement
  platform JNI, WebAssembly or native application packaging.

## Limits and migration

This experiment accepts up to 1,024 readable and writable binary32 scalar
parameters with a reject policy and dB, linear or Hz units. Use exact
binary32 bounds and defaults. The literal component alphabet is ASCII
letters, digits and underscore. Ambiguous generated identifiers, reserved
control paths, unsupported signatures, unrecognized fields and unknown
schema versions stop generation. Extend the export and compatibility rules
before widening this profile.

emit.compare returns changed or removed paths. Any unsupported contract
fails the comparison. Additive methods can coexist with established ones.
A changed default, unit or range requires review even if the OSC signature
is identical. Compare transport and peer capabilities independently before
activating any writable binding.
