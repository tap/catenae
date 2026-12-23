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
 * For a chain played from a MIDI queue `name` (D69), whose state holds the frame clock, the queue,
 * the parser's and the translation's states and the late count beside the chain's, the same
 * five, its init and process these, and four more:
 *
 *   catenae_c_<name>_init(configuration, size, state, size, ticks_numerator, ticks_denominator,
 *                         latency_frames)
 *                                                   reset: the chain's state, the queue emptied, the
 *                                                   parser and the translation at rest, both counts
 *                                                   0, and the frame clock made from its spec, no
 *                                                   buffer yet published; a spec from_spec()
 *                                                   refuses is its status, and the row is as it was
 *   catenae_c_<name>_process(configuration, size, state, size, workspace, size,
 *                            in, in_values, out, out_values, written, ticks, handler, user,
 *                            control, control_values...)
 *                                                   `play` on the audio thread: the buffer
 *                                                   published at the counter's reading `ticks`,
 *                                                   the chain run up to each due packet's frame
 *                                                   and handler(user, words, frame) called there;
 *                                                   a null handler is CATENAE_C_NULL, and a call
 *                                                   longer than the clock's latency is
 *                                                   CATENAE_C_CALL_ABOVE_LATENCY, the last of its
 *                                                   checks
 *   catenae_c_<name>_feed(configuration, size, state, size, bytes, count, ticks)
 *                                                   the producer's: MIDI 1.0's bytes parsed as the
 *                                                   first group's, translated into the MIDI 2.0
 *                                                   protocol, each packet stamped at `ticks` and
 *                                                   pushed; null bytes with a count are
 *                                                   CATENAE_C_NULL
 *   catenae_c_<name>_push(configuration, size, state, size, words, ticks)
 *                                                   the producer's: a packet translated where it is
 *                                                   MIDI 1.0's channel voice (type 2), stamped and
 *                                                   pushed; null words are CATENAE_C_NULL
 *   catenae_c_<name>_dropped(state, size, count)    the packets the queue had no room for since
 *                                                   init, from either thread
 *   catenae_c_<name>_late(state, size, count)       the packets applied after their frame since
 *                                                   init, read on the audio thread
 *
 * A row is given its _init, and CATENAE_C_OK by it, before any other of its calls: nothing is
 * promised of a row that was not, and no status names the mistake. _init runs while no other call
 * of the row does. _process, _outputs_for and _late are the audio thread's, and so are the
 * section's setters, between two calls of _process or inside the handler; _late is a plain count
 * that _process writes, so another thread does not read it. One thread is the producer of _feed
 * and _push. _dropped is safe from either thread.
 *
 * The handler runs on the audio thread inside process. It may set a design through the
 * section's own setters, its user pointer giving it the configuration, and write a control's
 * values from its frame on: process reads each control's values as the chain reaches them, not as
 * the call enters. It does not call _feed, _push or this row's _process, and does nothing else
 * that waits. Its words stand until it returns, when their place in the queue is the producer's
 * again: a handler that keeps a packet copies it. _late read inside the handler does not yet count
 * the packets the call in progress applies late: the count moves when _process returns.
 *
 * The row holds one translation, whose state is one group's (AOU-025). So the MIDI 1.0 packets
 * given to _push are of one group, the group _feed parses as, the first: a controller of another
 * group would complete an RPN the first selected. _push returns CATENAE_C_OK whether or not it
 * queued a packet: the translation holds a bank select and the parts of an RPN or NRPN until the
 * message they belong to is whole, and a packet of type 2 that is no channel voice message is
 * queued nowhere.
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
 * caller is a status, and at the boundary level never the library's check handler (a notebook
 * kernel survives it). A library built at the audit level makes its own audit checks behind
 * these, for every kind of row, and a call that fails one reaches the handler. Among them: a
 * control or a key that lies over the call's output; a backing that lies over the call's buffers
 * or, at _init, over the row's state; a state that was never initialised; a configuration whose
 * backing's size changed since _init; and a call of a row that holds a recursive stage on a
 * thread whose flush-to-zero is not the build's (catenae_c_set_flush_to_zero). No status names
 * these: a C caller keeps its buffers and its backings apart, its state initialised and each
 * thread's flush-to-zero as the build states it.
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
