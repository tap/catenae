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
 *                                                   reset, the queue emptied and the frame clock
 *                                                   made from its spec, or its from_spec() status
 *   catenae_c_<name>_process(configuration, size, state, size, workspace, size,
 *                            in, in_values, out, out_values, written, ticks, handler, user,
 *                            control, control_values...)
 *                                                   `play` on the audio thread: the buffer
 *                                                   published at the counter's reading `ticks`,
 *                                                   the chain run up to each due packet's frame
 *                                                   and handler(user, words, frame) called there;
 *                                                   a call longer than the clock's latency is
 *                                                   CATENAE_C_CALL_ABOVE_LATENCY
 *   catenae_c_<name>_feed(configuration, size, state, size, bytes, count, ticks)
 *                                                   the producer's: MIDI 1.0's bytes parsed,
 *                                                   translated into the MIDI 2.0 protocol, each
 *                                                   packet stamped at `ticks` and pushed
 *   catenae_c_<name>_push(configuration, size, state, size, words, ticks)
 *                                                   the producer's: a packet translated where it is
 *                                                   MIDI 1.0's channel voice, stamped and pushed
 *   catenae_c_<name>_dropped(state, size, count)    the packets the queue had no room for
 *   catenae_c_<name>_late(state, size, count)       the packets applied after their frame, read on
 *                                                   the audio thread
 *
 * The handler runs on the audio thread inside process. It may set a design through the
 * section's own setters, its user pointer giving it the configuration, and write a control's
 * values from its frame on; it does not call _feed, _push or this row's _process, and does
 * nothing else that waits. One thread is the producer of _feed and _push.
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
 *
 * Every function that takes storage returns a status: a wrong size or pointer from a C or Python
 * caller is a status, never the library's check handler (a notebook kernel survives it).
 */
#ifndef CATENAE_CAPI_CATENAE_C_H
#define CATENAE_CAPI_CATENAE_C_H

#include <stddef.h>
#include <stdint.h>

#include "catenae_manifest.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The functions this library exports, and no others (the shared target's symbol pin). */
#if defined(_WIN32) && defined(CATENAE_C_BUILDING_SHARED)
#define CATENAE_C_API __declspec(dllexport)
#elif defined(_WIN32) && defined(CATENAE_C_USING_SHARED)
#define CATENAE_C_API __declspec(dllimport)
#elif defined(__GNUC__) || defined(__clang__)
#define CATENAE_C_API __attribute__((visibility("default")))
#else
#define CATENAE_C_API
#endif

/* What a call returns. The first four are catenae::status's (catenae/expected.h): a from_spec() that
 * cannot meet its arguments returns its own reason. */
typedef int catenae_c_status;
#define CATENAE_C_OK 0                  /* done */
#define CATENAE_C_INVALID_ARGUMENT 1    /* from_spec(): an argument no design can be made from */
#define CATENAE_C_OUT_OF_RANGE 2        /* from_spec(): an argument outside the range the design supports */
#define CATENAE_C_UNSUPPORTED 3         /* from_spec(): a combination the build or the format does not provide */
#define CATENAE_C_WRONG_SIZE 4          /* a size is not the entry's on this target and build */
#define CATENAE_C_MISALIGNED 5          /* storage is not aligned as the entry needs */
#define CATENAE_C_NOT_WHOLE_FRAMES 6    /* values that are not a whole number of frames */
#define CATENAE_C_OUTPUT_TOO_SMALL 7    /* the output cannot hold what the call writes */
#define CATENAE_C_NULL 8                /* a pointer is null where values or storage are needed */
#define CATENAE_C_TOO_LONG 9            /* a push or pull longer than the junction takes */
#define CATENAE_C_CONTROL_LENGTH 10     /* a control whose count is not the call's frames */
#define CATENAE_C_KEY_LENGTH 11         /* a key whose count is not the call's frames times its values a frame */
#define CATENAE_C_BACKING_LENGTH 12     /* a backing shorter than its configuration's backing size */
#define CATENAE_C_CALL_ABOVE_LATENCY 13 /* a played call longer than its frame clock's latency */

/* What a played chain's process calls at each packet due in the call: its user pointer, the
 * packet's four words, the first first, and the frame of the call it falls on. */
typedef void (*catenae_c_handler)(void* user, const uint32_t words[4], size_t frame);


/* An entry's sizes and alignments on this target: a chain's workspace, a junction's report. */
typedef struct catenae_c_layout {
    size_t configuration_size;
    size_t configuration_align;
    size_t state_size;
    size_t state_align;
    size_t workspace_size; /* a chain's; 0 for a junction */
    size_t workspace_align;
    size_t report_size; /* a junction's; 0 for a chain */
    size_t report_align;
} catenae_c_layout;


/* A table design's storage on this target: the table the configuration views, and the scratch
 * its designer works in. */
typedef struct catenae_c_design_layout {
    size_t table_size;
    size_t table_align;
    size_t scratch_size;
    size_t scratch_align;
} catenae_c_design_layout;


/* Storage a caller declares for an entry, with the manifest's capacity and alignment. */
#ifdef __cplusplus
#define CATENAE_C_ALIGNAS(a) alignas(a)
#else
#define CATENAE_C_ALIGNAS(a) _Alignas(a)
#endif

/* Expands to nothing: a kind of manifest row an expansion does not want. */
#define CATENAE_C_SKIP(...)

/* A parenthesised parameter list, unwrapped. */
#define CATENAE_C_UNWRAP(...) __VA_ARGS__

/* Each chain's and junction's capacities, as constants a C caller sizes storage by. */
#define CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, \
                                   share)                                                                              \
    enum {                                                                                                             \
        catenae_c_##name##_in_values_per_frame     = in_vpf,                                                           \
        catenae_c_##name##_out_values_per_frame    = out_vpf,                                                          \
        catenae_c_##name##_configuration_capacity  = ccap,                                                             \
        catenae_c_##name##_configuration_alignment = calign,                                                           \
        catenae_c_##name##_state_capacity          = scap,                                                             \
        catenae_c_##name##_state_alignment         = salign,                                                           \
        catenae_c_##name##_workspace_capacity      = wcap,                                                             \
        catenae_c_##name##_workspace_alignment     = walign                                                            \
    };
#define CATENAE_C_JUNCTION_CAPACITIES(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                 \
    enum {                                                                                                             \
        catenae_c_##name##_values_per_frame        = vpf,                                                              \
        catenae_c_##name##_configuration_capacity  = ccap,                                                             \
        catenae_c_##name##_configuration_alignment = calign,                                                           \
        catenae_c_##name##_state_capacity          = scap,                                                             \
        catenae_c_##name##_state_alignment         = salign,                                                           \
        catenae_c_##name##_report_capacity         = rcap,                                                             \
        catenae_c_##name##_report_alignment        = ralign                                                            \
    };
#define CATENAE_C_DESIGN_CAPACITIES(name, maker, tcap, talign, wcap, walign, params, args)                             \
    enum {                                                                                                             \
        catenae_c_##name##_##maker##_table_capacity    = tcap,                                                         \
        catenae_c_##name##_##maker##_table_alignment   = talign,                                                       \
        catenae_c_##name##_##maker##_scratch_capacity  = wcap,                                                         \
        catenae_c_##name##_##maker##_scratch_alignment = walign                                                        \
    };
#define CATENAE_C_CONTROLLED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,    \
                                        walign, share, controls, control_args)                                         \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)
#define CATENAE_C_KEYED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, \
                                   share, key_type, key_vpf, inputs, input_args)                                       \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)                                                                                  \
    enum { catenae_c_##name##_key_values_per_frame = key_vpf };
#define CATENAE_C_BACKED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,        \
                                    walign, share, backings, backing_args)                                             \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)
#define CATENAE_C_BACKED_CONTROLLED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign,   \
                                               wcap, walign, share, backings, backing_args, controls, control_args)    \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)
#define CATENAE_C_PLAYED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,        \
                                    walign, share, capacity, controls, control_args)                                   \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)                                                                                  \
    enum { catenae_c_##name##_queue_capacity = capacity };
CATENAE_C_MANIFEST(CATENAE_C_CHAIN_CAPACITIES, CATENAE_C_JUNCTION_CAPACITIES, CATENAE_C_SKIP,
                   CATENAE_C_DESIGN_CAPACITIES, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_CONTROLLED_CAPACITIES,
                   CATENAE_C_KEYED_CAPACITIES, CATENAE_C_BACKED_CAPACITIES, CATENAE_C_BACKED_CONTROLLED_CAPACITIES,
                   CATENAE_C_PLAYED_CAPACITIES)
#undef CATENAE_C_PLAYED_CAPACITIES
#undef CATENAE_C_BACKED_CONTROLLED_CAPACITIES
#undef CATENAE_C_BACKED_CAPACITIES
#undef CATENAE_C_KEYED_CAPACITIES
#undef CATENAE_C_CONTROLLED_CAPACITIES
#undef CATENAE_C_CHAIN_CAPACITIES
#undef CATENAE_C_JUNCTION_CAPACITIES
#undef CATENAE_C_DESIGN_CAPACITIES

/* `unsigned char var[...]` with the entry's capacity and alignment for one part of its storage. */
#define CATENAE_C_CONFIGURATION_STORAGE(name, var)                                                                     \
    CATENAE_C_ALIGNAS(catenae_c_##name##_configuration_alignment)                                                      \
    unsigned char var[catenae_c_##name##_configuration_capacity]
#define CATENAE_C_STATE_STORAGE(name, var)                                                                             \
    CATENAE_C_ALIGNAS(catenae_c_##name##_state_alignment) unsigned char var[catenae_c_##name##_state_capacity]
#define CATENAE_C_WORKSPACE_STORAGE(name, var)                                                                         \
    CATENAE_C_ALIGNAS(catenae_c_##name##_workspace_alignment) unsigned char var[catenae_c_##name##_workspace_capacity]
#define CATENAE_C_REPORT_STORAGE(name, var)                                                                            \
    CATENAE_C_ALIGNAS(catenae_c_##name##_report_alignment) unsigned char var[catenae_c_##name##_report_capacity]
#define CATENAE_C_TABLE_STORAGE(name, maker, var)                                                                      \
    CATENAE_C_ALIGNAS(catenae_c_##name##_##maker##_table_alignment)                                                    \
    unsigned char var[catenae_c_##name##_##maker##_table_capacity]
#define CATENAE_C_SCRATCH_STORAGE(name, maker, var)                                                                    \
    CATENAE_C_ALIGNAS(catenae_c_##name##_##maker##_scratch_alignment)                                                  \
    unsigned char var[catenae_c_##name##_##maker##_scratch_capacity]

/* The declarations, one family per manifest row. */
#define CATENAE_C_DECLARE_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share)                                                                                 \
    CATENAE_C_API void             catenae_c_##name##_layout(catenae_c_layout* layout);                                \
    CATENAE_C_API catenae_c_status catenae_c_##name##_configuration_copy(void* dst, size_t dst_size);                  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_init(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size);                            \
    CATENAE_C_API catenae_c_status catenae_c_##name##_outputs_for(const void* configuration,                           \
                                                                  size_t configuration_size, const void* state,        \
                                                                  size_t state_size, size_t frames, size_t* outputs);  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_process(                                                         \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values,                  \
        size_t* written);
#define CATENAE_C_DECLARE_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,       \
                                     walign, share, controls, control_args)                                            \
    CATENAE_C_API void             catenae_c_##name##_layout(catenae_c_layout* layout);                                \
    CATENAE_C_API catenae_c_status catenae_c_##name##_configuration_copy(void* dst, size_t dst_size);                  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_init(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size);                            \
    CATENAE_C_API catenae_c_status catenae_c_##name##_outputs_for(const void* configuration,                           \
                                                                  size_t configuration_size, const void* state,        \
                                                                  size_t state_size, size_t frames, size_t* outputs);  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_process(                                                         \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP controls);
#define CATENAE_C_DECLARE_KEYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share, key_type, key_vpf, inputs, input_args)                                          \
    CATENAE_C_DECLARE_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, inputs, input_args)
#define CATENAE_C_DECLARE_BACKED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, backings, backing_args)                                                        \
    CATENAE_C_API void             catenae_c_##name##_layout(catenae_c_layout* layout);                                \
    CATENAE_C_API catenae_c_status catenae_c_##name##_configuration_copy(void* dst, size_t dst_size);                  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_init(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, CATENAE_C_UNWRAP backings); \
    CATENAE_C_API catenae_c_status catenae_c_##name##_outputs_for(const void* configuration,                           \
                                                                  size_t configuration_size, const void* state,        \
                                                                  size_t state_size, size_t frames, size_t* outputs);  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_process(                                                         \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values,                  \
        size_t* written);                                                                                              \
    CATENAE_C_API catenae_c_status catenae_c_##name##_backing_sizes(                                                   \
        const void* configuration, size_t configuration_size, size_t* sizes, size_t count);
#define CATENAE_C_DECLARE_BACKED_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign,      \
                                            wcap, walign, share, backings, backing_args, controls, control_args)       \
    CATENAE_C_API void             catenae_c_##name##_layout(catenae_c_layout* layout);                                \
    CATENAE_C_API catenae_c_status catenae_c_##name##_configuration_copy(void* dst, size_t dst_size);                  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_init(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, CATENAE_C_UNWRAP backings); \
    CATENAE_C_API catenae_c_status catenae_c_##name##_outputs_for(const void* configuration,                           \
                                                                  size_t configuration_size, const void* state,        \
                                                                  size_t state_size, size_t frames, size_t* outputs);  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_process(                                                         \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP controls);                                                                                    \
    CATENAE_C_API catenae_c_status catenae_c_##name##_backing_sizes(                                                   \
        const void* configuration, size_t configuration_size, size_t* sizes, size_t count);
#define CATENAE_C_DECLARE_PLAYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, capacity, controls, control_args)                                              \
    CATENAE_C_API void             catenae_c_##name##_layout(catenae_c_layout* layout);                                \
    CATENAE_C_API catenae_c_status catenae_c_##name##_configuration_copy(void* dst, size_t dst_size);                  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_init(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, uint32_t ticks_numerator,   \
                                                           uint32_t ticks_denominator, uint32_t latency_frames);       \
    CATENAE_C_API catenae_c_status catenae_c_##name##_outputs_for(const void* configuration,                           \
                                                                  size_t configuration_size, const void* state,        \
                                                                  size_t state_size, size_t frames, size_t* outputs);  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_process(                                                         \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        uint32_t ticks, catenae_c_handler handler, void* user, CATENAE_C_UNWRAP controls);                             \
    CATENAE_C_API catenae_c_status catenae_c_##name##_feed(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, const uint8_t* bytes,       \
                                                           size_t count, uint32_t ticks);                              \
    CATENAE_C_API catenae_c_status catenae_c_##name##_push(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, const uint32_t words[4],    \
                                                           uint32_t ticks);                                            \
    CATENAE_C_API catenae_c_status catenae_c_##name##_dropped(void* state, size_t state_size, uint32_t* count);        \
    CATENAE_C_API catenae_c_status catenae_c_##name##_late(void* state, size_t state_size, uint32_t* count);
#define CATENAE_C_DECLARE_JUNCTION(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                    \
    CATENAE_C_API void             catenae_c_##name##_layout(catenae_c_layout* layout);                                \
    CATENAE_C_API catenae_c_status catenae_c_##name##_configuration_copy(void* dst, size_t dst_size);                  \
    CATENAE_C_API catenae_c_status catenae_c_##name##_init(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size);                            \
    CATENAE_C_API catenae_c_status catenae_c_##name##_push(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, const value_type* in,       \
                                                           size_t in_values, size_t* accepted);                        \
    CATENAE_C_API catenae_c_status catenae_c_##name##_pull(const void* configuration, size_t configuration_size,       \
                                                           void* state, size_t state_size, value_type* out,            \
                                                           size_t out_values, size_t* real);                           \
    CATENAE_C_API catenae_c_status catenae_c_##name##_report(const void* configuration, size_t configuration_size,     \
                                                             const void* state, size_t state_size, void* report,       \
                                                             size_t report_size);
#define CATENAE_C_DECLARE_MAKER(name, maker, params, args)                                                             \
    CATENAE_C_API catenae_c_status catenae_c_##name##_##maker(void* configuration, size_t configuration_size,          \
                                                              CATENAE_C_UNWRAP params);
#define CATENAE_C_DECLARE_DESIGN(name, maker, tcap, talign, wcap, walign, params, args)                                \
    CATENAE_C_API void             catenae_c_##name##_##maker##_layout(catenae_c_design_layout* layout);               \
    CATENAE_C_API catenae_c_status catenae_c_##name##_##maker(void* table, size_t table_size, void* scratch,           \
                                                              size_t scratch_size, void* configuration,                \
                                                              size_t configuration_size, CATENAE_C_UNWRAP params);
#define CATENAE_C_DECLARE_SETTER(name, parameter, value_type)                                                          \
    CATENAE_C_API catenae_c_status catenae_c_##name##_set_##parameter(void* configuration, size_t configuration_size,  \
                                                                      value_type value);
#define CATENAE_C_DECLARE_READER(name, reader, value_type, count)                                                      \
    CATENAE_C_API catenae_c_status catenae_c_##name##_##reader(const void* configuration, size_t configuration_size,   \
                                                               const void* state, size_t state_size, value_type* out,  \
                                                               size_t out_count);
CATENAE_C_MANIFEST(CATENAE_C_DECLARE_CHAIN, CATENAE_C_DECLARE_JUNCTION, CATENAE_C_DECLARE_MAKER,
                   CATENAE_C_DECLARE_DESIGN, CATENAE_C_DECLARE_SETTER, CATENAE_C_DECLARE_READER,
                   CATENAE_C_DECLARE_CONTROLLED, CATENAE_C_DECLARE_KEYED, CATENAE_C_DECLARE_BACKED,
                   CATENAE_C_DECLARE_BACKED_CONTROLLED, CATENAE_C_DECLARE_PLAYED)
#undef CATENAE_C_DECLARE_PLAYED
#undef CATENAE_C_DECLARE_BACKED_CONTROLLED
#undef CATENAE_C_DECLARE_BACKED
#undef CATENAE_C_DECLARE_KEYED
#undef CATENAE_C_DECLARE_CONTROLLED
#undef CATENAE_C_DECLARE_CHAIN
#undef CATENAE_C_DECLARE_JUNCTION
#undef CATENAE_C_DECLARE_MAKER
#undef CATENAE_C_DECLARE_DESIGN
#undef CATENAE_C_DECLARE_SETTER
#undef CATENAE_C_DECLARE_READER

/* The library itself. */

/* Every entry, one line each, for a caller that binds them at run time (notebooks/catenae_py.py):
 *   chain <name> <in type> <in values a frame> <out type> <out values a frame>
 *   junction <name> <value type> <values a frame>
 *   maker <name> <maker> (<parameter declarations>)
 *   design <name> <maker> (<parameter declarations>)
 *   setter <name> <parameter> <value type>
 *   reader <name> <reader> <value type> <count>
 *   controlled <name> <in type> <in values a frame> <out type> <out values a frame> (<control declarations>)
 *   keyed <name> <in type> <in values a frame> <out type> <out values a frame> <key type> <key values a frame>
 *         (<key and control declarations>)
 *   backed <name> <in type> <in values a frame> <out type> <out values a frame> (<backing declarations>)
 *   backed_controlled <name> <in type> <in values a frame> <out type> <out values a frame>
 *         (<backing declarations>) (<control declarations>)
 *   played <name> <in type> <in values a frame> <out type> <out values a frame> <queue capacity>
 *         (<control declarations>) */
CATENAE_C_API const char* catenae_c_manifest(void);
/* This build: its version and configuration (its check level and FFT back ends), and whether
 * it was built for hosts that flush subnormal results to zero, as "catenae 0.0.0 boundary_own_own_own_own ftz=1". */
CATENAE_C_API const char* catenae_c_build(void);
/* The manifest's own count: its chains and junctions, and the functions the library exports. */
CATENAE_C_API size_t catenae_c_entries(void);
CATENAE_C_API size_t catenae_c_functions(void);
/* Sets or clears the calling thread's flush-to-zero (FTZ and DAZ on x86-64, FZ on Arm), as a host
 * does once per audio thread (AOU-008), and returns whether it was set before. */
CATENAE_C_API int catenae_c_set_flush_to_zero(int on);

#ifdef __cplusplus
}
#endif

#endif /* CATENAE_CAPI_CATENAE_C_H */
