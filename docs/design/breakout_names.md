# What the dynamics' names still match

The breakout plan's done test for rule 7 (`breakout.md`, section 6, test 6): after the removal a
search of catenae's whole tree for the dynamics' names finds only the files below, each with its
reason. The dynamics left on 2026-12-18; `fdbd0bb` is the last commit of `main` that holds them,
and catedyn is their source from then.

The two searches, each over the tree less the files of the table, find nothing:

```sh
except=$(sed -n 's/^| `\([^`]*\)` |.*/:(exclude,glob)\1/p' docs/design/breakout_names.md)
git grep -nwiE 'compressor|limiter|expander|agc|leveler|leveling|dynamics|detect' -- . $except
git grep -niE '\b(agc|compressor|limiter|expander|dynamics)_' -- . $except
```

Run without `$except`, they print every line the table excuses.

| Path | Why it names them |
|---|---|
| `PLAN.md` | The decisions: D66 and the rows it amends (D59, D65, C3, C6, CC, section 3.5), each saying what happened. |
| `CLAUDE.md` | The record of what was built here and, in CB's eighth part, of the removal. |
| `NOTICE.md` | The notice of what was carried out, and to where. |
| `README.md` | Prose that says where the dynamics went. |
| `guide/src/key.md` | Prose that says where the keyed stages went. |
| `guide/src/about.md` | The list of the companion libraries, catedyn's subject among them. |
| `guide/src/splitting_into_bands.md` | Prose that names a compressor as what a caller puts in a band. |
| `bench/README.md` | The record of runs that were made, and a section that says where the rows and probe sets went. |
| `src/pink_noise_design.cpp` | A citation of the literature: Middleton's treatment of a limiter. |
| `docs/design/breakout.md` | The plan of the breakout. |
| `docs/design/breakout_names.md` | This list, and its searches. |
| `docs/design/key.md` | The key's design, which records what was built on the dynamics. |
| `docs/design/control.md` | The control's design, which records the leveler's weighting among the holders. |
| `docs/design/caller_storage.md` | The caller's storage's design, which records the holders it was written beside. |
| `docs/design/feedback_delay.md` | The feedback delay's design, which records the dynamics it was measured beside. |
| `docs/design/midi.md` | The MIDI queue's design, which records an example it was written beside. |
| `docs/design/taps.md` | The line's and the multitap's design, which quotes the list of holders that refused a backing, the leveler's weighting and a detector's filter among them. |
| `docs/design/schroeder.md` | The Schroeder section's design, whose scope says that it depends on no dynamics. |
| `docs/design/multiband.md` | The bands' design, which says that the multiband compressor is catedyn's and measures the holder with catedyn's stages in it. |
| `docs/audits/**` | The audits and their responses, records of what happened. |
| `docs/sketches/**` | The designs' throwaway evidence, records of what happened. |
