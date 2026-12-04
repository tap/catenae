/// @file residue.h
/// @brief The larger of stages' residues, told without the floating-point unit, to which a
/// subnormal residue is zero on a thread that flushes to zero.
//
// Copyright 2026 Timothy Place
//
// A residue is a float. A double stage's does not fit one, and is stated as float's smallest
// positive value, a subnormal. On a thread whose flush-to-zero bits are set (AOU-008) the
// floating-point unit reads a subnormal operand as zero, so `own > largest` made there is false
// for it, and what holds stages would report no residue where one is stated; whether the
// compiler made the comparison first is its own choice, and differs between compilers. So what
// holds stages never compares residues that way (CAT-CHAIN-018):
//
//  - a residue that is the stage's type's, a static member a constant expression reads, is
//    compared in a constant expression, which is IEEE's whatever the thread's bits;
//  - any other (a biquad's is its design's, a wrapper's its stage's) is compared by its bits,
//    which order as residues do, none being negative.

#ifndef CATENAE_DETAIL_RESIDUE_H
#define CATENAE_DETAIL_RESIDUE_H

#include <cstdint>
#include <cstring>
#include <type_traits>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether T's residue is its type's: `T::flush_residue()` is a constant expression, and
    /// not negative. False for a member that needs an object and for a static one that is not
    /// `constexpr`, each of which is read from the object.
    template <typename T, typename = void>
    struct residue_is_typed : std::false_type {};

    template <typename T>
    struct residue_is_typed<T, std::enable_if_t<(T::flush_residue() >= 0.0f)>> : std::true_type {};

    /// T's residue where it is its type's, and 0 where it is not.
    template <typename T>
    constexpr float typed_residue() noexcept {
        if constexpr (residue_is_typed<T>::value) {
            return T::flush_residue();
        }
        else {
            return 0.0f;
        }
    }

    /// The larger of two residues in a constant expression, where the comparison is IEEE's.
    constexpr float larger_typed_residue(float a, float b) noexcept {
        return a > b ? a : b;
    }

    /// The largest of the residues that are their stages' types', 0 where none is.
    template <typename... Stages>
    constexpr float largest_typed_residue() noexcept {
        float largest = 0.0f;
        static_cast<void>(((largest = larger_typed_residue(typed_residue<Stages>(), largest)), ...));
        return largest;
    }

    /// A residue's bits without its sign (a memcpy bit cast, DEV-006): they order as residues do.
    inline std::uint32_t residue_bits(float residue) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &residue, sizeof bits);
        return bits & 0x7fffffffu;
    }

    /// The larger of two residues by their bits, whatever the thread's flush-to-zero bits.
    inline float larger_residue(float a, float b) noexcept {
        return residue_bits(a) > residue_bits(b) ? a : b;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_RESIDUE_H
