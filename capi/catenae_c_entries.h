/* @file catenae_c_entries.h
 * @brief A manifest's entries declared under a library's prefix (PLAN.md section 7.5, D45): their
 * capacities as constants and their functions, then the library's own five. No include guard: a
 * library's header includes it once, with two macros defined.
 *
 * Copyright 2026 Timothy Place
 *
 *   CATENAE_C_PREFIX         the prefix of every name: catenae_c_ for catenae's own
 *   CATENAE_C_THIS_MANIFEST  the manifest, a macro of the twelve kinds of row (catenae_manifest.h)
 *
 * catenae_c.h is the first such header. A second library's header includes catenae_c_abi.h and its
 * own manifest, defines the two, includes this, and undefines them; its definitions file
 * (catenae_c_definitions.h, which says how) and catenae_c.cpp are compiled with the same prefix.
 */
#if !defined(CATENAE_C_PREFIX) || !defined(CATENAE_C_THIS_MANIFEST)
#error "catenae_c_entries.h: define CATENAE_C_PREFIX and CATENAE_C_THIS_MANIFEST first"
#endif

#include "catenae_c_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Each chain's and junction's capacities, as constants a C caller sizes storage by. */
#define CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, \
                                   share)                                                                              \
    enum {                                                                                                             \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_in_values_per_frame)     = in_vpf,                                      \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_out_values_per_frame)    = out_vpf,                                     \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_capacity)  = ccap,                                        \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_alignment) = calign,                                      \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_state_capacity)          = scap,                                        \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_state_alignment)         = salign,                                      \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_workspace_capacity)      = wcap,                                        \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_workspace_alignment)     = walign                                       \
    };
#define CATENAE_C_JUNCTION_CAPACITIES(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                 \
    enum {                                                                                                             \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_values_per_frame)        = vpf,                                         \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_capacity)  = ccap,                                        \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_alignment) = calign,                                      \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_state_capacity)          = scap,                                        \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_state_alignment)         = salign,                                      \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_report_capacity)         = rcap,                                        \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_report_alignment)        = ralign                                       \
    };
#define CATENAE_C_DESIGN_CAPACITIES(name, maker, tcap, talign, wcap, walign, params, args)                             \
    enum {                                                                                                             \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker##_table_capacity)    = tcap,                                    \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker##_table_alignment)   = talign,                                  \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker##_scratch_capacity)  = wcap,                                    \
        CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker##_scratch_alignment) = walign                                   \
    };
#define CATENAE_C_CONTROLLED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,    \
                                        walign, share, controls, control_args)                                         \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)
#define CATENAE_C_KEYED_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, \
                                   share, key_type, key_vpf, inputs, input_args)                                       \
    CATENAE_C_CHAIN_CAPACITIES(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)                                                                                  \
    enum { CATENAE_C_CAT(CATENAE_C_PREFIX, name##_key_values_per_frame) = key_vpf };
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
    enum { CATENAE_C_CAT(CATENAE_C_PREFIX, name##_queue_capacity) = capacity };
CATENAE_C_THIS_MANIFEST(CATENAE_C_CHAIN_CAPACITIES, CATENAE_C_JUNCTION_CAPACITIES, CATENAE_C_SKIP,
                        CATENAE_C_DESIGN_CAPACITIES, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_CONTROLLED_CAPACITIES,
                        CATENAE_C_KEYED_CAPACITIES, CATENAE_C_BACKED_CAPACITIES, CATENAE_C_BACKED_CONTROLLED_CAPACITIES,
                        CATENAE_C_PLAYED_CAPACITIES, CATENAE_C_SKIP)
#undef CATENAE_C_PLAYED_CAPACITIES
#undef CATENAE_C_BACKED_CONTROLLED_CAPACITIES
#undef CATENAE_C_BACKED_CAPACITIES
#undef CATENAE_C_KEYED_CAPACITIES
#undef CATENAE_C_CONTROLLED_CAPACITIES
#undef CATENAE_C_CHAIN_CAPACITIES
#undef CATENAE_C_JUNCTION_CAPACITIES
#undef CATENAE_C_DESIGN_CAPACITIES


/* The declarations, one family per manifest row. */
#define CATENAE_C_DECLARE_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share)                                                                                 \
    CATENAE_C_API void             CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout);          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void*  dst,              \
                                                                                              size_t dst_size);        \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size);                         \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs);                                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                    \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values,                  \
        size_t* written);
#define CATENAE_C_DECLARE_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,       \
                                     walign, share, controls, control_args)                                            \
    CATENAE_C_API void             CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout);          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void*  dst,              \
                                                                                              size_t dst_size);        \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size);                         \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs);                                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                    \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP controls);
#define CATENAE_C_DECLARE_KEYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share, key_type, key_vpf, inputs, input_args)                                          \
    CATENAE_C_DECLARE_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, inputs, input_args)
#define CATENAE_C_DECLARE_BACKED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, backings, backing_args)                                                        \
    CATENAE_C_API void             CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout);          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void*  dst,              \
                                                                                              size_t dst_size);        \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size,                          \
        CATENAE_C_UNWRAP backings);                                                                                    \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs);                                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                    \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values,                  \
        size_t* written);                                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_backing_sizes)(                              \
        const void* configuration, size_t configuration_size, size_t* sizes, size_t count);
#define CATENAE_C_DECLARE_BACKED_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign,      \
                                            wcap, walign, share, backings, backing_args, controls, control_args)       \
    CATENAE_C_API void             CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout);          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void*  dst,              \
                                                                                              size_t dst_size);        \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size,                          \
        CATENAE_C_UNWRAP backings);                                                                                    \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs);                                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                    \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP controls);                                                                                    \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_backing_sizes)(                              \
        const void* configuration, size_t configuration_size, size_t* sizes, size_t count);
#define CATENAE_C_DECLARE_PLAYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, capacity, controls, control_args)                                              \
    CATENAE_C_API void             CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout);          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void*  dst,              \
                                                                                              size_t dst_size);        \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size,                          \
        uint32_t ticks_numerator, uint32_t ticks_denominator, uint32_t latency_frames);                                \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs);                                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                    \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        uint32_t ticks, catenae_c_handler handler, void* user, CATENAE_C_UNWRAP controls);                             \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_feed)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, const uint8_t* bytes,    \
        size_t count, uint32_t ticks);                                                                                 \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_push)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, const uint32_t words[4], \
        uint32_t ticks);                                                                                               \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_dropped)(void* state, size_t state_size,     \
                                                                                   uint32_t* count);                   \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_late)(void* state, size_t state_size,        \
                                                                                uint32_t* count);
#define CATENAE_C_DECLARE_JUNCTION(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                    \
    CATENAE_C_API void             CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout);          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void*  dst,              \
                                                                                              size_t dst_size);        \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size);                         \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_push)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, const value_type* in,    \
        size_t in_values, size_t* accepted);                                                                           \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_pull)(                                       \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, value_type* out,         \
        size_t out_values, size_t* real);                                                                              \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_report)(                                     \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, void* report,      \
        size_t report_size);
#define CATENAE_C_DECLARE_MAKER(name, maker, params, args)                                                             \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker)(                                    \
        void* configuration, size_t configuration_size, CATENAE_C_UNWRAP params);
#define CATENAE_C_DECLARE_DESIGN(name, maker, tcap, talign, wcap, walign, params, args)                                \
    CATENAE_C_API void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker##_layout)(catenae_c_design_layout * layout);     \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker)(                                    \
        void* table, size_t table_size, void* scratch, size_t scratch_size, void* configuration,                       \
        size_t configuration_size, CATENAE_C_UNWRAP params);
#define CATENAE_C_DECLARE_SETTER(name, parameter, value_type)                                                          \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_set_##parameter)(                            \
        void* configuration, size_t configuration_size, value_type value);
#define CATENAE_C_DECLARE_READER(name, reader, value_type, count)                                                      \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##reader)(                                   \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, value_type* out,   \
        size_t out_count);
#define CATENAE_C_DECLARE_EVENT(name, event)                                                                           \
    CATENAE_C_API catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##event)(                                    \
        const void* configuration, size_t configuration_size, void* state, size_t state_size);
CATENAE_C_THIS_MANIFEST(CATENAE_C_DECLARE_CHAIN, CATENAE_C_DECLARE_JUNCTION, CATENAE_C_DECLARE_MAKER,
                        CATENAE_C_DECLARE_DESIGN, CATENAE_C_DECLARE_SETTER, CATENAE_C_DECLARE_READER,
                        CATENAE_C_DECLARE_CONTROLLED, CATENAE_C_DECLARE_KEYED, CATENAE_C_DECLARE_BACKED,
                        CATENAE_C_DECLARE_BACKED_CONTROLLED, CATENAE_C_DECLARE_PLAYED, CATENAE_C_DECLARE_EVENT)
#undef CATENAE_C_DECLARE_EVENT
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
 *         (<control declarations>)
 *   event <name> <event> */
CATENAE_C_API const char* CATENAE_C_CAT(CATENAE_C_PREFIX, manifest)(void);
/* This build: its version and configuration (its check level and FFT back ends), and whether
 * it was built for hosts that flush subnormal results to zero, as "catenae 0.0.0 boundary_own_own_own_own ftz=1". */
CATENAE_C_API const char* CATENAE_C_CAT(CATENAE_C_PREFIX, build)(void);
/* The manifest's own count: its chains and junctions, and the functions the library exports. */
CATENAE_C_API size_t CATENAE_C_CAT(CATENAE_C_PREFIX, entries)(void);
CATENAE_C_API size_t CATENAE_C_CAT(CATENAE_C_PREFIX, functions)(void);
/* Sets or clears the calling thread's flush-to-zero (FTZ and DAZ on x86-64, FZ on Arm), as a host
 * does once per audio thread (AOU-008), and returns whether it was set before. */
CATENAE_C_API int CATENAE_C_CAT(CATENAE_C_PREFIX, set_flush_to_zero)(int on);


#ifdef __cplusplus
}
#endif
