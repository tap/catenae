# The analyzer contract {#analyzer_contract}

<!-- Copyright 2026 Timothy Place -->

An analyzer reads a signal and writes nothing: a meter, a pitch tracker (D11).
`tap<Ch, Analyzer>` is the stage that holds one and passes its input through; `tap{analyzer}`
deduces the channel count from the analyzer's port. A chain finds a tap with no name by its
analyzer's type, `channel_strip.stage<meter_t>()` (@reqref{CAT-TAP-005}), and a tap has its
analyzer's design where the analyzer has one whole, so `apply_design<meter_t>(chain, design)`
is the analyzer's `set_design(design)` (@reqref{CAT-TAP-006}). Its results
are read on the chain's thread and leave it through a mailbox. `analyzer_traits<T>`
(`catenae/analyzer_traits.h`) reads the members below and fails with one `static_assert` for
each that is missing or ill-typed (@reqref{CAT-ANALYZER-001}); an analyzer opts in through
`is_analyzer<T>`. The members are documented here, once.

| Member | Meaning |
|---|---|
| `input_port` | What it reads. It has no output port. |
| `hop_frames`, `window_frames` | `static constexpr std::size_t`: a result every `hop_frames`, over the last `window_frames`. |
| `state` | As a stage's: plain storage. |
| `reset(state&) const noexcept` or `rests_at_zero = true` | As a stage's: exactly one (@reqref{CAT-ANALYZER-002}). |
| `analyze(state&, in) const noexcept` | Trusted, as a stage's `run`. |
| `result_type`, `result(const state&) const` | The latest result: a value, or a view of storage in the state. |
| `results_ready(const state&) const` | `std::uint32_t`: results completed since reset, a running count that wraps. The reader keeps the last count it saw and takes the difference, so reading changes nothing (@reqref{CAT-ANALYZER-003}). |

## Requirements

The analyzer contract's requirements, @reqref{CAT-ANALYZER-001} to @reqref{CAT-ANALYZER-003},
are in `requirements/analyzer.sdoc`.
