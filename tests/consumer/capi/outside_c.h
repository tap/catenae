/* @file outside_c.h
 * @brief The outside library's C ABI: its manifest's entries as C functions under the prefix
 * outside_c_, by catenae's machinery (catenae's capi/catenae_c_entries.h).
 *
 * Copyright 2026 Timothy Place
 *
 * Its statuses and layouts are catenae's (catenae_c_abi.h); a caller sizes an entry's storage with
 * CATENAE_C_STORAGE(outside_c_, name, part, var).
 */
#ifndef CATENAE_TESTS_CONSUMER_CAPI_OUTSIDE_C_H
#define CATENAE_TESTS_CONSUMER_CAPI_OUTSIDE_C_H

#include "catenae_c_abi.h"
#include "outside_manifest.h"

#define CATENAE_C_PREFIX outside_c_
#define CATENAE_C_THIS_MANIFEST OUTSIDE_C_MANIFEST
#include "catenae_c_entries.h"
#undef CATENAE_C_THIS_MANIFEST
#undef CATENAE_C_PREFIX

#endif // CATENAE_TESTS_CONSUMER_CAPI_OUTSIDE_C_H
