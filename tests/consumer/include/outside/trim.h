/// @file trim.h
/// @brief `trim`: the outside library's stage, a gain in 64ths of full scale.
//
// Copyright 2026 Timothy Place
//
// What a library written on catenae needs and finds public: the stage contract through
// catenae/stage.h, a compiled function in a namespace of its own, and an audit check in it.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_TRIM_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_TRIM_H

#include "catenae/stage.h"
#include "outside/names.h"
#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE

/// A trim's word, 0 to 64 sixty-fourths of full scale. Compiled, and taking and returning no type
/// of catenae's: its level is in its name only by the namespace's. That the word is in range is
/// an audit check, the library's own promise to itself.
std::int32_t trim_word(std::int64_t sixty_fourths) noexcept;


/// y[n] = (w / 64) x[n] on every channel, w a trim's word.
template <std::size_t Ch>
class trim : public catenae::one_to_one_immediate {
    static_assert(Ch >= 1, "outside: trim takes one channel or more");

  public:
    using input_port  = catenae::port<float, Ch>;
    using output_port = catenae::port<float, Ch>;

    static constexpr bool is_in_place = true;

    struct state {};

    static constexpr bool rests_at_zero = true;
    using workspace                     = catenae::no_workspace;

    /// A trim of w sixty-fourths: what trim_word makes of `sixty_fourths`.
    explicit trim(std::int64_t sixty_fourths) noexcept
    : m_factor(static_cast<float>(trim_word(sixty_fourths)) / 64.0f) {}

    std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = m_factor * in[i];
        }
        return in.size() / Ch;
    }

  private:
    float m_factor;
};


OUTSIDE_END_NAMESPACE


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<outside::trim<Ch>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_TRIM_H
