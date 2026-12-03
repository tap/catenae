/// @file map.h
/// @brief `map`: a function applied to every sample on its own, as a 1:1 stage (PLAN.md 9.1).
///
/// | Contract   |                                                                         |
/// |------------|-------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                |
/// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)     |
/// | Configured | by `F`, a trivially copyable callable `value_type(value_type) const noexcept` |
/// | State      | none (`rests_at_zero`)                                                  |
/// | Workspace  | none                                                                    |
/// | Latency    | exactly 0                                                               |
/// | Tail       | 0 frames                                                                |
/// | Formats    | any: `F` maps the port's storage, so its arithmetic is the caller's     |
/// | Limits     | `F` sees one value at a time and no channel index                       |
/// | Method     | `std::transform` over the block's values                                |
/// | Rationale  | D24, D34, PLAN.md 9.1                                                   |
///
/// @req{CAT-MAP-001} Every value of every frame is replaced by `F` of it, in order, and a
/// map in place (input and output the same values) writes the same as one that is not.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_MAP_H
#define CATENAE_MAP_H

#include "catenae/namespace.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE

/// @brief `F` applied to every value of a `port<S, Ch>`.
template <typename S, std::size_t Ch, typename F>
class map : public one_to_one_immediate {
  public:
    using input_port  = port<S, Ch>; ///< what it reads
    using output_port = port<S, Ch>; ///< what it writes

  private:
    using value_type = storage_t<S>;
    static_assert(std::is_trivially_copyable<F>::value,
                  "catenae: a map's function is part of its configuration, so it is trivially copyable");
    static_assert(std::is_nothrow_invocable_r<value_type, const F&, value_type>::value,
                  "catenae: a map's function is value_type(value_type) const noexcept");

  public:
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing: a map remembers nothing.
    struct state {};
    using workspace = no_workspace; ///< nothing

    /// The map of `f`.
    constexpr explicit map(const F& f) noexcept
        : m_function(f) {}

    /// The function.
    constexpr const F& function() const noexcept { return m_function; }

    /// Each value replaced by the function of it.
    std::size_t run(state&, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        std::transform(in.begin(), in.end(), out.begin(), m_function);
        return in.size() / Ch;
    }

  private:
    F m_function;
};

template <typename S, std::size_t Ch, typename F>
struct is_stage<map<S, Ch, F>> : std::true_type {};

CATENAE_END_NAMESPACE

#endif // CATENAE_MAP_H
