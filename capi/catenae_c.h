/* @file catenae_c.h
 * @brief The C ABI (PLAN.md section 7.5, D45): each entry of catenae_manifest.h as C functions over
 * storage the caller supplies.
 *
 * Copyright 2026 Timothy Place
 *
 * An entry is an instantiation fixed when the library is built: a chain or a junction with its
 * sample formats, channel counts, design types and capacities. Nothing is chosen at run time
 * behind a handle. The caller holds an entry's configuration, state and workspace (D50) in
 * storage it declares with the macros below, sized by the manifest's capacities, or sizes at run
 * time from catenae_c_<name>_layout(), which gives the exact sizes and alignments on this target.
 *
 * For a chain `name`, run by process:
 *
 *   catenae_c_<name>_layout(layout)                 its sizes and alignments on this target
 *   catenae_c_<name>_configuration_copy(dst, size)  its configuration as the library ships it,
 *                                                   constructed in the caller's storage
 *   catenae_c_<name>_init(configuration, size, state, size)
 *                                                   reset (D49), after checking every size and
 *                                                   alignment: C names do not carry the inline
 *                                                   namespace, so this is where storage made for
 *                                                   another target, check level or back end is
 *                                                   caught
 *   catenae_c_<name>_outputs_for(configuration, size, state, size, frames, outputs)
 *                                                   exactly the frames the next call of `frames`
 *                                                   frames writes
 *   catenae_c_<name>_process(configuration, size, state, size, workspace, size,
 *                            in, in_values, out, out_values, written)
 *                                                   the chain over interleaved values of its
 *                                                   ports' types: whole frames in, room for what
 *                                                   they write, `written` values out
 *
 * For a chain with controls `name`, the same five, its process taking each control after
 * `written`:
 *
 *   catenae_c_<name>_process(configuration, size, state, size, workspace, size,
 *                            in, in_values, out, out_values, written, control, control_values...)
 *                                                   each control one value a frame, as many as
 *                                                   the call's frames
 *
 * For a chain whose stage takes a key `name`, the same five, its process taking the key after
 * `written` and then each control:
 *
 *   catenae_c_<name>_process(configuration, size, state, size, workspace, size,
 *                            in, in_values, out, out_values, written, key, key_values, ...)
 *                                                   the key's values interleaved, its values a
 *                                                   frame times the call's frames
 *
 * For a chain that holds a backing `name`, storage the caller supplies (D67), the same five, its
 * init taking each backing after the state, and one more:
 *
 *   catenae_c_<name>_init(configuration, size, state, size, backing, backing_values, ...)
 *                                                   reset over each backing, in the order of the
 *                                                   chain's, each at least the values
 *                                                   _backing_sizes gives it and aligned for them;
 *                                                   the state views them until its next init, so
 *                                                   the caller keeps them alive and uses them for
 *                                                   nothing else while it runs
 *   catenae_c_<name>_backing_sizes(configuration, size, sizes, count)
 *                                                   each backing's values for this configuration,
 *                                                   a size known only at run time
 *
 * For a chain that holds a backing and whose stage takes a control (D68), those six, its init
 * a backed chain's and its process a controlled chain's.
 *
 * For a junction `name`, run by push on one thread and pull on another (D19):
 *
 *   catenae_c_<name>_layout, _configuration_copy, _init as above, and
 *   catenae_c_<name>_push(configuration, size, state, size, in, in_values, accepted)
 *   catenae_c_<name>_pull(configuration, size, state, size, out, out_values, real)
 *   catenae_c_<name>_report(configuration, size, state, size, report, report_size)
 *
 * And, as the manifest lists them for an entry:
 *
 *   catenae_c_<name>_<maker>(configuration, size, parameters...)
 *                                                   a configuration made from numbers (D37), in
 *                                                   the caller's storage, or the from_spec() status
 *   catenae_c_<name>_<maker>_layout(design_layout)  for a table design: its table's and its
 *                                                   designer's scratch's sizes and alignments
 *   catenae_c_<name>_<maker>(table, size, scratch, size, configuration, size, parameters...)
 *                                                   a table design made into the caller's table,
 *                                                   which must outlive the configuration over it
 *   catenae_c_<name>_set_<parameter>(configuration, size, value)
 *                                                   a parameter, between calls
 *   catenae_c_<name>_<reader>(configuration, size, state, size, out, count)
 *                                                   an analyzer's result, copied out
 *   catenae_c_<name>_<event>(configuration, size, state, size)
 *                                                   an event, between calls: acts on the state
 *                                                   from the next frame its stage runs
 *
 * Every function that takes storage returns a status: a wrong size or pointer from a C or Python
 * caller is a status, never the library's check handler (a notebook kernel survives it).
 *
 * Its statuses, layouts and macros are catenae_c_abi.h's, and its entries' declarations
 * catenae_c_entries.h's over catenae_manifest.h under the prefix catenae_c_; a second library
 * written on catenae expands a manifest of its own under a prefix of its own the same way.
 */
#ifndef CATENAE_CAPI_CATENAE_C_H
#define CATENAE_CAPI_CATENAE_C_H

#include "catenae_c_abi.h"
#include "catenae_manifest.h"

#define CATENAE_C_PREFIX catenae_c_
#define CATENAE_C_THIS_MANIFEST CATENAE_C_MANIFEST
#include "catenae_c_entries.h"
#undef CATENAE_C_THIS_MANIFEST
#undef CATENAE_C_PREFIX

/* `unsigned char var[...]` with the entry's capacity and alignment for one part of its storage. */
#define CATENAE_C_CONFIGURATION_STORAGE(name, var) CATENAE_C_STORAGE(catenae_c_, name, configuration, var)
#define CATENAE_C_STATE_STORAGE(name, var) CATENAE_C_STORAGE(catenae_c_, name, state, var)
#define CATENAE_C_WORKSPACE_STORAGE(name, var) CATENAE_C_STORAGE(catenae_c_, name, workspace, var)
#define CATENAE_C_REPORT_STORAGE(name, var) CATENAE_C_STORAGE(catenae_c_, name, report, var)
#define CATENAE_C_TABLE_STORAGE(name, maker, var) CATENAE_C_STORAGE(catenae_c_, name##_##maker, table, var)
#define CATENAE_C_SCRATCH_STORAGE(name, maker, var) CATENAE_C_STORAGE(catenae_c_, name##_##maker, scratch, var)

#endif /* CATENAE_CAPI_CATENAE_C_H */
