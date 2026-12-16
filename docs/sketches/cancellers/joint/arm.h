// The joint update's sketch: each arm's name, as the drivers print it and table.py reads it, from
// the switches run.sh defines (joint.patch's CATENAE_EXPLORE_* and the drivers' own
// CATENAE_EXPLORE_CORE_NLMS). Throwaway evidence: nothing in the library builds on it.
//
// Copyright 2026 Timothy Place
#ifndef JOINT_SKETCH_ARM_H
#define JOINT_SKETCH_ARM_H

namespace {

#if defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED) && defined(CATENAE_EXPLORE_NLMS_FLOORED)
    constexpr const char* k_arm = "nlms, coupled, floored";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED) && defined(CATENAE_EXPLORE_NLMS_SMOOTHED)
    constexpr const char* k_arm = "nlms, coupled, smoothed";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_OWN) && defined(CATENAE_EXPLORE_NLMS_SMOOTHED)
    constexpr const char* k_arm = "nlms, own power, smoothed";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_COUPLED)
    constexpr const char* k_arm = "nlms, coupled";
#elif defined(CATENAE_EXPLORE_CORE_NLMS) && defined(CATENAE_EXPLORE_NLMS_OWN)
    constexpr const char* k_arm = "nlms, own power";
#elif defined(CATENAE_EXPLORE_CORE_NLMS)
    constexpr const char* k_arm = "nlms";
#elif defined(CATENAE_EXPLORE_JOINT_UNCOUPLED) && defined(CATENAE_EXPLORE_JOINT_DISCOUNT_OWN)
    constexpr const char* k_arm = "uncoupled, own discount";
#elif defined(CATENAE_EXPLORE_JOINT_UNCOUPLED) && defined(CATENAE_EXPLORE_JOINT_DISCOUNT_MEAN)
    constexpr const char* k_arm = "uncoupled, mean discount";
#elif defined(CATENAE_EXPLORE_JOINT_UNCOUPLED)
    constexpr const char* k_arm = "uncoupled, least discount";
#elif defined(CATENAE_EXPLORE_JOINT_FULL_PROCESS)
    constexpr const char* k_arm = "coupled, full process noise";
#elif defined(CATENAE_EXPLORE_JOINT_CLAMP) && defined(CATENAE_EXPLORE_JOINT_FLOOR) && \
    defined(CATENAE_EXPLORE_JOINT_DISCOUNT_MEAN)
    constexpr const char* k_arm = "coupled, mean discount";
#elif defined(CATENAE_EXPLORE_JOINT_CLAMP) && defined(CATENAE_EXPLORE_JOINT_FLOOR)
    constexpr const char* k_arm = "coupled";
#elif defined(CATENAE_EXPLORE_JOINT_CLAMP)
    constexpr const char* k_arm = "coupled, clamp alone";
#elif defined(CATENAE_EXPLORE_JOINT_FLOOR)
    constexpr const char* k_arm = "coupled, floor alone";
#elif defined(CATENAE_EXPLORE_JOINT)
    constexpr const char* k_arm = "coupled, bare";
#else
    constexpr const char* k_arm = "diagonal";
#endif

} // namespace

#endif
