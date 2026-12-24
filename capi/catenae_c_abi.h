/* @file catenae_c_abi.h
 * @brief What every library built on the C ABI's machinery shares (PLAN.md section 7.5, D45): the
 * statuses, the layouts, the export macro and the macros a manifest's expansion is written in.
 *
 * Copyright 2026 Timothy Place
 *
 * catenae_c.h is catenae's library: these, and its manifest expanded under the prefix catenae_c_.
 * A second library written on catenae expands a manifest of its own under a prefix of its own, by
 * catenae_c_entries.h (it says how); its statuses and layouts are these, so a caller of both reads
 * one set. The machinery is catenae's workshop, promised to no one.
 */
#ifndef CATENAE_CAPI_CATENAE_C_ABI_H
#define CATENAE_CAPI_CATENAE_C_ABI_H

#include <stddef.h>
#include <stdint.h>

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
 * packet's four words, the first first, and the frame of the call it falls on. The words are the
 * packet's place in the row's queue, which is the producer's again once the handler returns: they
 * stand until then, and a handler that keeps a packet copies its four words. */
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

/* The name of an entry's function or constant under a library's prefix: the prefix, then the rest. */
#define CATENAE_C_CAT2(a, b) a##b
#define CATENAE_C_CAT(a, b) CATENAE_C_CAT2(a, b)

/* `unsigned char var[...]` with the capacity and alignment of one part of an entry's storage, the
 * entry's constants named under `prefix` (catenae_c_ for catenae's): a part is configuration, state,
 * workspace or report, or, for a table design's maker, table or scratch, its name name_maker. */
#define CATENAE_C_STORAGE(prefix, name, part, var)                                                                     \
    CATENAE_C_ALIGNAS(CATENAE_C_CAT(prefix, name##_##part##_alignment))                                                \
    unsigned char var[CATENAE_C_CAT(prefix, name##_##part##_capacity)]

#ifdef __cplusplus
}
#endif

#endif /* CATENAE_CAPI_CATENAE_C_ABI_H */
