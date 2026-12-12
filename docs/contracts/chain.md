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
| `reset(state)` | Each stage resets its own part and the state is ready (audit: `check::state_not_reset`). |
| `flush(state, workspace, out[, tail::exact])` | The end of the stream, resumable: zeros until `out` cannot take another burst or the tail is fed. Finished when `flush_remaining(state)` is 0 (@reqref{CAT-CHAIN-006}). A planar output's channels are taken in the caller's own containers too, as `process` takes them (@reqref{CAT-CHAIN-019}). A stage with a control is run held (@reqref{CAT-CONTROL-007}). |
| `stage<I>()`, `stage_state<I>(state)` | One stage's configuration, and its part of a state, by position (@reqref{CAT-CHAIN-007}). |
| `stage<T>()`, `stage_state<T>(state)` | The same by type, for the one stage of type `T`, as `std::get<T>` reads a tuple: `channel_strip.stage<gain<float, 2>>()` (@reqref{CAT-CHAIN-016}). A chain with none of that type, or with two, does not compile; two of one type are reached by position, or by a name each: `named<Name, Stage>` (`catenae/named.h`) is the stage with a name, a type of the caller's that adds no byte, and `channel_strip.stage<Name>()` reaches it (@reqref{CAT-NAMED-002}). |
| `stage<I>(chain)`, `stage<T>(chain)`, `apply_design<I>(chain, design)`, `apply_design<T>(chain, design)` | The same stage from a function of the namespace, and its `set_design(design)`. In a template of the caller's, where the chain's type depends on a parameter, the member is written `m_chain.template stage<T>()`; the function takes no `template`: `catenae::apply_design<fader>(m_chain, design)` (@reqref{CAT-CHAIN-020}). |
| `controls`, `latency_before<T>()` | The entries of the stages with a control the chain holds, in order (@reqref{CAT-CONTROL-003}), and the latency of the stages ahead of `T` (@reqref{CAT-CHAIN-023}). |
| The arrival numbers, latency, tails | Composed from the stages' (PLAN.md section 4): the arrival numbers (@reqref{CAT-CHAIN-002}, checked against counting by @reqref{CAT-CHAIN-013}), the latency (@reqref{CAT-CHAIN-008}), the tail (@reqref{CAT-CHAIN-009}) and the residue (@reqref{CAT-CHAIN-018}). |

## Requirements

The chain contract's requirements, @reqref{CAT-CHAIN-001} to @reqref{CAT-CHAIN-024}, are in
`requirements/chain.sdoc`. Four are of no member above: a run of in-place stages shares one
buffer (@reqref{CAT-CHAIN-005}), a planar port is carried as one span per channel
(@reqref{CAT-CHAIN-012}), a chain's type read through `decltype` is read as the chain's
(@reqref{CAT-CHAIN-017}), and at the audit level a control that overlaps the output is caught
(@reqref{CAT-CHAIN-024}).
