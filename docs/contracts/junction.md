# The junction contract {#junction_contract}

<!-- Copyright 2026 Timothy Place -->

A junction is where two call sites meet: one thread pushes, one other thread pulls (D19). Like
a stage it is a configuration and a state. `junction_traits<T>`
(`catenae/junction_traits.h`) reads the members below and fails with one `static_assert` for
each that is missing or ill-typed (@reqref{CAT-JUNCTION-001}); a junction opts in through
`is_junction<T>`. The members are documented here, once.

| Member | Meaning |
|---|---|
| `sink_port`, `source_port` | The port types `push` takes and `pull` fills. |
| `clocking` | `static constexpr clocks`: `shared` (two threads, one clock) or `independent`. |
| `rate_ratio` | `static constexpr ratio`: the nominal ratio between the sides. |
| `state` | Plain storage, at rest when all zero. The words the two sides share are plain 32-bit words under the atomic operations of `catenae/compiler.h`: a `std::atomic` member would give the state a constructor from C++20 on. Not copied while either side runs (@reqref{CAT-JUNCTION-002}). |
| `tolerance_ppm()` | Independent clocks only: the offset and drift it absorbs (@reqref{CAT-JUNCTION-003}). |
| `push(state&, in) const noexcept` | Exactly one thread: the frames accepted. Lock-free, and never blocking: it takes no lock and never waits for the other side, though an atomic operation may retry while the other side writes its word (@reqref{CAT-JUNCTION-005}). |
| `pull(state&, out) const noexcept` | Exactly one other thread: always fills `out`, silence where it could not supply, and returns how many frames were real. At most one pull per consumer period (D52). |
| `serves(largest_pull, quantum)` | `static constexpr bool`: whether pulls of up to `largest_pull` frames are served without running out, where `quantum` divides every push and pull (1 when their sizes vary). `fed_by` asserts it (@reqref{CAT-JUNCTION-004}). |
| `report(const state&) const` | Any thread: the junction's own report type, each field one atomic 32-bit word, with no snapshot across fields. |
| `latency(const state&) const` | `junction_latency{nominal, range}` in source frames: a junction's delay breathes with its fill. |
| `capacity_frames` | `static constexpr std::size_t`, a power of two (@reqref{CAT-JUNCTION-004}). |
| `largest_push` | `static constexpr std::size_t`, not zero: the most frames one push may hold. `feeding` asserts that one chunk of its chain writes no more (@reqref{CAT-JUNCTION-006}). |
| `reset(state&) const noexcept` | Empties it, while neither side runs. A static state needs none before first use. |
| `restart(state&) const noexcept` | The consumer's thread, while the producer runs: discards what is buffered and fills again. |

## What the members leave to the junction

Three things a junction decides for itself, which the asynchronous converter's fit skeleton
(CF, since replaced by `catenae/async.h`) met. None adds a member.

- **A target raised at run time.** A junction may raise its own target when a pull is larger
  than any before it. The state then holds the
  raise, 0 for none, so all zero is still rest, and `serves(largest_pull, quantum)` asks
  whether the raise a pull of `largest_pull` frames needs stays within `capacity_frames`. A
  target configured from `fed_by`'s largest pull is never raised.
- **What `quantum` means.** It is for a junction whose fill moves in whole pushes and pulls,
  as a `handoff`'s does. A resampler's fill moves by fractions of a frame, so it may ignore
  `quantum`; `fed_by` asks with 1.
- **A configuration made at run time.** A junction whose configuration is computed from
  numbers known only at run time (a sample rate, a target) makes it as a design is made
  (D37): a `from_spec()` that returns an `expected`, outside the audio path, with the codes its
  card names. Its default configuration is a constant, what a static one holds until then.

## Requirements

The junction contract's requirements, @reqref{CAT-JUNCTION-001} to @reqref{CAT-JUNCTION-006},
are in `requirements/junction.sdoc`.
