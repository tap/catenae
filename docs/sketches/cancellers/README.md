<!-- Copyright 2026 Timothy Place -->

# The cancellers' sketches

Throwaway evidence for `docs/design/cancellers.md`, as `docs/sketches/svf/` is for `svf.md`:
nothing here is library code, nothing in the library builds on it, and it goes when milestone CC's
last pull request lands.

## `oracle/`

The premise of the design's section 9.3, run before anything is built: MuTap's own fingerprint
harness, compiled against MuTap's headers with only its real FFT replaced by catenae's
(`oracle/mutap/fft.h` conjugates at the edges, moves the Nyquist value and scales the inverse by
`2 / N`), prints MuTap's committed x86-64 lines for its ten components that are not learned.

```sh
docs/sketches/cancellers/oracle/run.sh /path/to/MuTap /path/to/DspTap [build-dir]
```

MuTap at `c6ce7a7`. DspTap is read only for the learned suppressor's headers, whose two lines are
printed and not compared. On 2026-12-08, on x86-64 Linux with GCC 13.3.0 and glibc 2.39, catenae
at `36a11b5`, it printed `oracle: the 10 lines are MuTap's linux-gcc row`.

What it shows and what it does not: that catenae's transform carries MuTap's arithmetic bit for
bit on that host, so a port can be held to MuTap's committed lines as they are. It says nothing of
what the harness's corpus does not reach (the design's section 9.3 lists it), nor of any other
host: MuTap's rows differ by leg, and catenae pins one.
