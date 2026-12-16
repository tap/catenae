<!-- Copyright 2026 Timothy Place -->

# The architecture pilot is frozen

2026-12-16. The maintainer's decision, on the review of the same day
(`2026-12-16-architecture-pilot.md`) and a night's thought about what the pilot was for.

## The decision

The `architecture` branch is frozen where it stands, at the merge of `main` that carries this
note, and tagged `architecture-pilot-frozen`. Nothing more is built on it, `main` is no longer
merged into it, and it does not land on `main`.

## Why

What the maintainer wants from this work is a working method, and a tutorial for setting it up:
a way to write requirements, an architecture and above all a detailed design that serves both an
ASPICE assessment (capability level 2) and the people who read and decide. catenae was the place
to try ideas for it, and was "simultaneously useful and distracting": the library's size and
history set the pilot's cost, and the pilot's upkeep took time from the library.

The method goes to a short book with its supporting tools, in a repository of its own, around a
new small example. catenae is its case study of fitting the method to a library that already
exists. This branch is that case study's evidence, which is the reason it is kept and tagged
instead of deleted.

## What happens to the choices of 2026-12-16

- **1 to 7 are withdrawn**: the model over the whole tree, `@Planned` parts, the notebooks
  reshaped and `svf.md` rewritten, MyST under its own builder, the Parents by hand, and the
  landing in one pull request. None was started. The interfaces prototype stays on the branch as
  it was reviewed.
- **8 stands, on `main`**: the pull request that pins CAT-SVF-023's numbers and `svf_a2`'s
  rounding, the sweep of every Limit, and the pull request that pins what the sweep found.
- **9 in part**: the coverage ratchet and the review records for contract headers at C9 stay on
  `main`'s list. The two that waited on the landing lapse with it: the assumptions of use linked
  to requirements, and the baseline tag with its JUnit evidence.
- **10 stands**: this page is the record.

## What the branch holds, for whoever reads it later

| Part | Where | The review's verdict |
|---|---|---|
| The levels | `requirements/library.sdoc`, `scripts/link_gate.py --allocators`, `tests/link/no_heap.cpp` | keep; the only test of "no heap" |
| The model | `models/`, `scripts/check_model.py`, the views at `/architecture/` | reshape; about a quarter of the library, stale on `svf` |
| The interfaces prototype | `docs/sketches/models-and-design/interfaces/` | drop |
| The design notebooks | `design/svf.md`, `design/threads.md` | `threads.md`'s shape works; `svf.md`'s does not |
| The process record | `docs/sketches/models-and-design/`, `docs/audits/2026-12-07-*` to `2026-12-16-*` | 66,409 words; stop |

The defects the review found in the pilot (its findings 1 to 3, 5, 12 and 14) are left as they
are. The branch's documents (`PLAN.md`'s D63 and its row for CA, `CLAUDE.md`, the site) describe
the pilot as it was planned, not as it ended; read them through this page.

## What `main` does not get, and may want

`main` has no test that the library never allocates. The branch's allocator scan is that test,
is built, and does not depend on the model or the notebooks. Whether it goes to `main` on its own
is not decided.
