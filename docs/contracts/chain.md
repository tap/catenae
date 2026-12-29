# The chain contract {#chain_contract}

<!-- Copyright 2026 Timothy Place -->

A chain is a type the caller writes (D13): `a | b | c` over configurations builds
`chain<A, B, C>` (`catenae/chain.h`). It holds its stages' configurations and nothing else,
so it is a configuration too, trivially copyable when they are and exempt from the 512-byte
limit (D54). It is itself a stage, so chains nest (@reqref{CAT-CHAIN-003}). Its memory is in
two parts, as a stage's is: a `state` per instance and a `workspace` per thread (D50);
`memory_of<Chain>` holds one of each (@reqref{CAT-CHAIN-011}).

| Member | Meaning |
|---|---|
| `a \| b` | Always flattens, whichever side a chain is on: `(a \| b) \| (c \| d)` is `chain<A, B, C, D>`. A stage of another namespace joins through `chain(a) \| b`, or with `using catenae::operator\|` (@reqref{CAT-CHAIN-001}). |
| `chain(s)`, `with_chunk<N>(c)` | A chain of one; a chain in chunks of N frames (64 by default). A `chunked_chain` is one stage to `\|`, never flattened, and keeps its chunk (@reqref{CAT-CHAIN-010}). |
| `C{}` | When every stage has a default configuration, the chain of them, `constexpr` when theirs are; otherwise a chain has no default (@reqref{CAT-CHAIN-014}). |
| `process(state, workspace, in, out)` | The caller's entry: the input is whole frames and the output holds `outputs_for(n)` (boundary checks, every build), then the work a chunk at a time (@reqref{CAT-CHAIN-004}). Fixed extents (`std::array`, a built-in array, a span of static extent) are checked by the compiler instead: whole frames, whole input groups, room for `max_outputs_for` (@reqref{CAT-CHAIN-015}). A planar chain also takes its channels in the caller's own containers: `Ch` of them in a `std::array`, or a class derived from one, each a container a span views; an output that is const or a temporary holds views. Their sizes are checked at the boundary whatever the channels' type: a planar chain has no fixed extent (@reqref{CAT-CHAIN-019}). A chain that holds a stage with a control takes each control after `out`, `control<Stage, Unit>(values)`, in any order, and checks its length at the boundary, with a fixed extent too (@reqref{CAT-CHAIN-021}); its call refuses controls that are not its own (@reqref{CAT-CHAIN-022}). The @ref control_contract "control contract" says the rest. |
| `run(state, workspace, in, out)` | The same work with no check: what an enclosing chain calls. With controls, each control's view after `out`, in the order of the chain's `controls`, and `run_held(state, workspace, in, out)` beside it. |
| `check_call(state, in, out)`, `run_call(state, workspace, in, out)` | The entry in two halves, for a caller that runs one call in parts: its checks alone, and a call so checked (@reqref{CAT-CHAIN-033}, @reqref{CAT-CHAIN-034}), below. |
| `reset(state)` | Each stage resets its own part and the state is ready (audit: `check::state_not_reset`). A chain that holds a stage with a backing is reset only with each, `reset(state, backing<Stage>(values)...)`, below. |
| `backings`, `backing_sizes()`, `reset_backings(state, backings...)` | The entries of the stages with a backing the chain holds, in order; the `backing_size()` of each, in that order (@reqref{CAT-CHAIN-030}); and the trusted reset an enclosing holder calls, which does not compile where a stage is given none (@reqref{CAT-CHAIN-031}). |
| `flush(state, workspace, out[, tail::exact])` | The end of the stream, resumable: zeros until `out` cannot take another burst or the tail is fed. Finished when `flush_remaining(state)` is 0 (@reqref{CAT-CHAIN-006}). A planar output's channels are taken in the caller's own containers too, as `process` takes them (@reqref{CAT-CHAIN-019}). A stage with a control is run held (@reqref{CAT-CONTROL-007}). |
| `stage<I>()`, `stage_state<I>(state)` | One stage's configuration, and its part of a state, by position (@reqref{CAT-CHAIN-007}). |
| `state::chain_type` | The chain a state is of, for a function given a state alone, at either check level: `chain<Stages...>` at the default chunk, a `chunked_chain` of that chunk's too, and `chunked_chain<Chunk, Stages...>` at another (@reqref{CAT-CHAIN-035}). |
| `stage<T>()`, `stage_state<T>(state)` | The same by type, for the one stage of type `T`, as `std::get<T>` reads a tuple: `channel_strip.stage<gain<float, 2>>()` (@reqref{CAT-CHAIN-016}). A chain with none of that type, or with two, does not compile; two of one type are reached by position, or by a name each: `named<Name, Stage>` (`catenae/named.h`) is the stage with a name, a type of the caller's that adds no byte, and `channel_strip.stage<Name>()` reaches it (@reqref{CAT-NAMED-002}). Where the chain has no stage of type `T` and none named `T`, an `emit`, an `overlay`, a `steady` or a `tap` with no name that holds a `T`, or a stage named `T`, answers: `voice.stage<tone<float, 2>>()` is the `emit` of that tone (@reqref{CAT-EMIT-005}, @reqref{CAT-OVERLAY-005}, @reqref{CAT-STEADY-007}, @reqref{CAT-TAP-005}). A name hides what its stage holds. One type finds one stage or does not compile: where one stage is of type `T` or named `T` and a holder with no name holds one, neither is preferred, and where a call's control or key of `T`, or a reset's backing of `T`, reaches a stage that is not the holder, the holder is not found by what it holds; each message says to give the holder a name. |
| `stage<I>(chain)`, `stage<T>(chain)`, `apply_design<I>(chain, design)`, `apply_design<T>(chain, design)` | The same stage from a function of the namespace, and its `set_design(design)`, which for an `emit`, an `overlay`, a `steady` or a `tap` is the design of what it holds (@reqref{CAT-EMIT-006}, @reqref{CAT-OVERLAY-006}, @reqref{CAT-STEADY-008}, @reqref{CAT-TAP-006}); a stage with no `set_design()` for the design is refused in words that say so. In a template of the caller's, where the chain's type depends on a parameter, the member is written `m_chain.template stage<T>()`; the function takes no `template`: `catenae::apply_design<fader>(m_chain, design)` (@reqref{CAT-CHAIN-020}). |
| `controls`, `latency_before<T>()` | The entries of the stages with a control the chain holds, in order (@reqref{CAT-CONTROL-003}), and the latency of the stages ahead of the stage `T` finds, asked in order: a direct member of type `T` or named `T`, a stage with a control through every holder that carries one, a direct member with no name that holds a `T` or a stage named `T`; refused, as `stage<T>()` is, where one direct member is of type `T` or named `T` and another, with no name, holds one, and, for a holder found by what it holds, where another holder answers too or a backing of `T` is another stage's (@reqref{CAT-CHAIN-023}). |
| The arrival numbers, latency, tails | Composed from the stages' (PLAN.md section 4): the arrival numbers (@reqref{CAT-CHAIN-002}, checked against counting by @reqref{CAT-CHAIN-013}), the latency (@reqref{CAT-CHAIN-008}), the tail (@reqref{CAT-CHAIN-009}) and the residue (@reqref{CAT-CHAIN-018}). |

**Flush counts.** When reading a tail or flushing, the converted count at each
stage must be representable. The chain checks each addition before summing in
`size_t` and checks that the requested input count fits the 32-bit progress
counter (@reqref{CAT-CHAIN-032}). Check long exact tails at configuration time.
A shorter practical tail is computed independently.

## A chain with a backing

A stage with a backing (the @ref stage_contract "stage contract") leaves its storage to the caller,
so a chain that holds one is reset with it (D67):

```cpp
CATENAE_CONSTINIT static float s_line[k_line_values]; // at least backing_sizes()[0]
slap_chain.reset(memory.state, catenae::backing<slapback>(s_line));
```

The reset takes each backing after the state, or one instance's memory, as
`backing<Stage>(values)`, `Stage` the type or the name of the stage it backs, or the name of a
holder in which it is the one with a backing, `values` a writable container a span views, in any
order; a `catenae::span` given by value views the caller's values and is taken. Each stage gets the
first `backing_size()` values of its backing, the rest untouched (@reqref{CAT-CHAIN-025}). A chain
with no backing keeps `reset(state)`, and one with a backing has no reset without them, so none is
forgotten. A reset given backings that are not its own does not compile, and prints one message,
the first of nine that fails: no backing taken, a bare span, a value or a pointer, a const or a
temporary container, one that names no stage with a backing, one whose type or name finds more than
one stage with a backing, one given twice, one missing, one of another value type
(@reqref{CAT-CHAIN-026}). A name on a holder finds the backing inside it, and is refused where it
finds two (@reqref{CAT-NAMED-005}): two echoes of one type, each in a `steady`, are reset by the
names of the two `steady`s, `backing<early>(a)` and `backing<late>(b)`.

A backing's length is in no type, so the reset checks it in every build: fewer values than
`backing_size()` call the handler with `check::backing_length` (@reqref{CAT-CHAIN-027}). At the
audit level the state records each backing's size and where its values are. Every call and flush
compares the stages' designs' sizes with the record, `check::backing_changed` where one differs, a
design set later having asked for more or less than its state holds (@reqref{CAT-CHAIN-028}); the
reset refuses backings that overlap each other or the state, and each call and flush a backing that
overlaps its input or output, `check::buffers_overlap` (@reqref{CAT-CHAIN-029}, AOU-020).

`named`, `steady`, `parallel` and `each_band` carry a backing, publish its entry and give it at the reset;
`planar_section`, `oversample`, `feeding`, `fed_by` and a generator refuse one, each with its own message (@reqref{CAT-CHAIN-031}). The caller sizes every
backing from the chain alone, through `backing_sizes()`.

## A call run in parts

A caller that cuts one call into parts, with work of its own between them, checks the whole call
first and then runs each part without the checks of its buffers again. `play` (`catenae/play.h`)
is such a caller: it runs a handler between the parts.

```cpp
strip.check_call(memory.state, in, out, catenae::control<cutoff, unit>(sweep));   // every check, nothing run
written += strip.run_call(memory.state, memory.workspace, first_in, first_out, first_sweep);
// the caller's own work: a design set, a control written from here on
written += strip.run_call(memory.state, memory.workspace, rest_in, rest_out, rest_sweep);
```

`check_call(state, in, out, controls...)` takes what `process` over views takes, without the
workspace, makes every check `process` makes of them in the same order, and runs no stage: whole
frames, each control's and the key's length and the output's room in every build, and at the audit
level the state, the backings and each overlap. A call of no frames is checked as any other
(@reqref{CAT-CHAIN-033}). `run_call(state, workspace, in, out, controls...)` is `process` after
those checks of the caller's buffers: the same frames and the same state, a flush's progress cleared
by new input, the controls in any order. It trusts its caller for whole frames, each length and the
output's room, and at the audit level still checks the state, the backings and the overlaps, since
a design set between two parts can ask another backing (@reqref{CAT-CHAIN-034}).

The whole call's check covers its parts where nothing between them moves what it read. The frames a
frame-synchronous chain writes are its type's, so its parts fit the room the whole was given
whatever is done to its state between them, and `play` takes no other chain. Any other chain's count
depends on its state: a caller whose work between two parts may reset the state checks the output's
room again before the part after it, by `outputs_for`.

## Requirements

The chain contract's requirements, @reqref{CAT-CHAIN-001} to @reqref{CAT-CHAIN-035}, are in
`requirements/chain.sdoc`. Four are of no member above: a run of in-place stages shares one
buffer (@reqref{CAT-CHAIN-005}), a planar port is carried as one span per channel
(@reqref{CAT-CHAIN-012}), a chain's type read through `decltype` is read as the chain's
(@reqref{CAT-CHAIN-017}), and at the audit level a control that overlaps the output is caught
(@reqref{CAT-CHAIN-024}).
