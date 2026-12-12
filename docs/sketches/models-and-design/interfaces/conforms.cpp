/// @file conforms.cpp
/// The instances the generated check is held to here; in the library they would be the battery's.
//
// Copyright 2026 Timothy Place

#include "interfaces.h"

#include <catenae/biquad.h>
#include <catenae/biquad_design.h>
#include <catenae/chain.h>
#include <catenae/expected.h>
#include <catenae/handoff.h>
#include <catenae/mailbox.h>
#include <catenae/named.h>
#include <catenae/ramped_biquad.h>
#include <catenae/svf.h>
#include <catenae/svf_controlled_design.h>
#include <catenae/svf_design.h>
#include <catenae/table_view.h>

#include "../../../../tests/fixtures/catenae_fixtures/controlled.h"
#include "toggled.h"

namespace {

struct cutoff_name;

} // namespace

static_assert(catenae_model::conforms<catenae::biquad<float, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::biquad<double, 1, 3>>::value, "");
static_assert(catenae_model::conforms<catenae::biquad<catenae::q31, 2, 1, catenae::biquad_overflow::saturates>>::value, "");
static_assert(catenae_model::conforms<catenae::biquad_design<float, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::biquad_design<catenae::q15, 1>>::value, "");
static_assert(catenae_model::conforms<catenae::ramped_biquad<float, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::ramped_biquad<catenae::q31, 1, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::svf<float, 2, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::svf<catenae::q15, 1>>::value, "");
static_assert(catenae_model::conforms<catenae::svf_design<double, 1>>::value, "");
static_assert(catenae_model::conforms<catenae::svf<float, 2, 1, catenae::svf_control::frequency>>::value, "");
static_assert(catenae_model::conforms<catenae::svf<catenae::q31, 1, 2, catenae::svf_control::frequency>>::value, "");
static_assert(catenae_model::conforms<catenae::svf_controlled_design<float, 1>>::value, "");
static_assert(catenae_model::conforms<catenae::handoff<float, 2, 1024, 256, 256>>::value, "");
static_assert(catenae_model::conforms<catenae::handoff<catenae::q15, 1, 64, 16, 8>>::value, "");
static_assert(catenae_model::conforms<catenae::mailbox<catenae::biquad_design<float, 1>>>::value, "");
static_assert(catenae_model::conforms<catenae::named<cutoff_name, catenae::svf<float, 2>>>::value, "");
static_assert(catenae_model::conforms<catenae::chain<catenae::biquad<float, 2>, catenae::svf<float, 2>>>::value, "");
static_assert(catenae_model::conforms<catenae::span<const float, catenae::dynamic_extent>>::value, "");
static_assert(catenae_model::conforms<catenae::expected<float, catenae::status>>::value, "");
static_assert(catenae_model::conforms<catenae::ratio_t<1, 2>>::value, "");
static_assert(catenae_model::conforms<catenae::port<float, 2, catenae::layout::planar>>::value, "");
static_assert(catenae_model::conforms<catenae::table_view<float, 4>>::value, "");
static_assert(catenae_model::conforms<catenae_sketch::toggled<float, 2>>::value, "");
static_assert(catenae_model::conforms<catenae_sketch::toggled<double, 1, catenae_sketch::toggle::level>>::value, "");
static_assert(catenae_model::conforms<catenae_fixtures::swept<2>>::value, "");
static_assert(catenae_model::conforms<catenae::named<cutoff_name, catenae_fixtures::swept<1>>>::value, "");

int main() {
    return 0;
}
