// Copyright 2026 Timothy Place
//
// The seam as the first spike found it, over catenae at 893ec57: every name of catenae::detail the
// dynamics reached for. Each line is a finding. After D66 these are public, and this file is not used.
#ifndef CATEDYN_SEAM_H
#define CATEDYN_SEAM_H
#include "catenae/check.h"
#include "catenae/convert.h"
#include "catenae/detail/log_domain.h"
#include "catenae/detail/shift.h"
#include "catenae/sanitize.h"
#include "catenae/stage.h"
namespace catedyn { namespace detail {
using catenae::detail::check_audit;      // check.h
using catenae::detail::check_always;     // check.h
using catenae::detail::shift_right;      // detail/shift.h
using catenae::detail::k_log_one;        // detail/log_domain.h
using catenae::detail::log2_q7_24;       // detail/log_domain.h
using catenae::detail::exp2_q4_27;       // detail/log_domain.h
using catenae::detail::apply_q4_27;      // detail/log_domain.h
using catenae::detail::k_gain_one;       // detail/log_domain.h
using catenae::detail::leading_zeros;    // detail/log_domain.h
using catenae::detail::ieee_fields;      // sanitize.h
using catenae::detail::converter;        // convert.h
using catenae::detail::held_t;           // stage_traits.h
}}
#endif
