/// @file ppm_design.h
/// @brief A peak programme meter's design: its attack and release, made from IEC 60268-10's times.
///
/// A `ppm_design<S>` holds the two coefficients of Zolzer's peak meter ("Digital Audio Signal
/// Processing", 2nd ed., Wiley 2008, ch. 7), y += attack (|x| - y) where |x| > y, else y x release,
/// which `ppm_meter` runs. `from_spec()` finds them from a `ppm_spec`: an integration time and a return
/// rate as IEC 60268-10 defines them (quoted in EBU Tech 3205-E, 1979, p. 5). The integration is
/// the length of a 5 kHz sine burst at a steady level that reads 2 dB below that level's steady
/// reading: `from_spec()` finds the attack that does so by simulating the burst at the spec's rate, from
/// phase 0, its reading the largest y during the burst and the steady reading the largest over 25
/// times the burst. The return is `return_db` in `return_ms` at a constant rate in dB: release =
/// 10^(-return_db / (20 return_ms x rate / 1000)). `ebu_ppm(rate)` is the EBU's Type IIb meter (EBU
/// Tech 3205-E, 3.3 and 3.10): an integration of 10 ms and a return of 24 dB in 2.8 s.
/// `from_table(numbers)` takes numbers made elsewhere, checked.
///
/// In fixed point the numbers are Q0.31 in an int32, the double ones rounded half away from zero, 1
/// held at the largest value; `from_spec()` runs the same simulation whatever the format. It runs
/// outside the audio path, in double: about ten simulations of 25 bursts, at worst of 44.1, 48 and
/// 96 kHz (Bench run 46060474080) 81.5 M instructions on the Cortex-M33, whose double is software,
/// and 4.5 M on the M55, with 1,108 B of stack static on the M33 and 424 painted. A target that
/// cannot afford it takes numbers made on a host, as `examples/meters.h` does.
///
/// | Contract |                                                                                                   |
/// |----------|---------------------------------------------------------------------------------------------------|
/// | A design | `ppm_design<S>`: the attack and release `ppm_meter` runs; made only by `from_spec()` or           |
/// |          | `from_table()`                                                                                    |
/// | EBU      | `ebu_ppm(rate)`: Type IIb, integration 10 ms, return 24 dB in 2.8 s                               |
/// | Rejects  | `status::invalid_argument` or `status::out_of_range`, as @reqref{CAT-PPM-DESIGN-002} lists        |
/// | Table    | `from_table()` checks attack in (0, 1] and release in (0, 1), in Q0.31 each at least an LSB       |
/// | Cost     | `from_spec()` outside the audio path, in double: about ten simulations of 25 bursts               |
/// | Formats  | float, double, q15, q31 and Q4.27: in fixed point the numbers are Q0.31 in an int32               |
///
/// Its requirements, @reqref{CAT-PPM-DESIGN-001} to @reqref{CAT-PPM-DESIGN-004}, are in
/// `requirements/ppm_design.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PPM_DESIGN_H
#define CATENAE_PPM_DESIGN_H

#include <cstdint>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// What a peak programme meter is designed from.
struct ppm_spec {
    double sample_rate_hz; ///< the rate the meter runs at
    double integration_ms; ///< the 5 kHz burst that reads 2 dB below its steady reading
    double return_db;      ///< the fall, dB ...
    double return_ms;      ///< ... in this time, at a constant rate in dB

    /// A copy with this `sample_rate_hz`.
    constexpr ppm_spec with_sample_rate_hz(double value) const noexcept {
        return with(*this, &ppm_spec::sample_rate_hz, value);
    }

    /// A copy with this `integration_ms`.
    constexpr ppm_spec with_integration_ms(double value) const noexcept {
        return with(*this, &ppm_spec::integration_ms, value);
    }

    /// A copy with this `return_db`.
    constexpr ppm_spec with_return_db(double value) const noexcept {
        return with(*this, &ppm_spec::return_db, value);
    }

    /// A copy with this `return_ms`.
    constexpr ppm_spec with_return_ms(double value) const noexcept {
        return with(*this, &ppm_spec::return_ms, value);
    }
};


/// The EBU's Type IIb meter (EBU Tech 3205-E, 3.3 and 3.10) at `sample_rate_hz`.
constexpr ppm_spec ebu_ppm(double sample_rate_hz) noexcept {
    return {sample_rate_hz, 10.0, 24.0, 2800.0};
}


/// A peak programme meter's numbers.
template <typename T>
struct ppm_numbers {
    T attack;  ///< the share of (|x| - y) added when |x| is above y
    T release; ///< y's factor per frame otherwise
};


namespace detail {

    /// What a meter's design holds its numbers in: the sample's own type when it floats,
    /// Q0.31 in an int32 for a fixed-point format.
    template <typename S>
    using ppm_value_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// The numbers in double, or why there are none (src/ppm_design.cpp).
    expected<ppm_numbers<double>, status> ppm_numbers_of(const ppm_spec& spec) noexcept;

    /// Whether the numbers are a peak meter's: attack in (0, 1], release in (0, 1); in Q0.31
    /// each at least one LSB, every int32 being below 1.
    template <typename T>
    constexpr bool valid_ppm(const ppm_numbers<T>& n) noexcept {
        if constexpr (std::is_integral<T>::value) {
            return n.attack > T{0} && n.release > T{0};
        }
        else {
            return n.attack > T{0} && n.attack <= T{1} && n.release > T{0} && n.release < T{1};
        }
    }

    /// A coefficient of (0, 1] in S's numbers: S's own rounding when it floats; in Q0.31
    /// rounded half away from zero, 1 held at the largest value.
    template <typename T>
    constexpr T ppm_coefficient(double c) noexcept {
        if constexpr (std::is_integral<T>::value) {
            const double r = c * 2147483648.0 + 0.5; // c is not negative
            return r >= 2147483647.0 ? T{2147483647} : static_cast<T>(r);
        }
        else {
            return static_cast<T>(c);
        }
    }

} // namespace detail


/// A peak programme meter's design in S.
template <typename S>
class ppm_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: a peak programme meter's design is float, double, q15, q31 or Q4.27");

  public:
    using value_type   = detail::ppm_value_t<S>;  ///< what its numbers are held in
    using numbers_type = ppm_numbers<value_type>; ///< the numbers

    /// The design for `spec` (the card's statuses). Outside the audio path.
    static expected<ppm_design, status> from_spec(const ppm_spec& spec) noexcept {
        const expected<ppm_numbers<double>, status> exact = detail::ppm_numbers_of(spec);
        if (!exact) {
            return unexpected(exact.error());
        }
        const numbers_type n{detail::ppm_coefficient<value_type>(exact->attack),
                             detail::ppm_coefficient<value_type>(exact->release)};
        if (!detail::valid_ppm(n)) {
            return unexpected(status::out_of_range);
        }
        return ppm_design(n);
    }

    /// A design from its numbers, checked. A table that fails does not initialise a
    /// constant; at run time it reaches the handler.
    static constexpr ppm_design from_table(const numbers_type& numbers) noexcept {
        detail::check_always(detail::valid_ppm(numbers), check::table_rejected);
        return ppm_design(numbers);
    }

    /// The numbers its meter runs.
    constexpr const numbers_type& numbers() const noexcept {
        return m_numbers;
    }

  private:
    constexpr explicit ppm_design(const numbers_type& numbers) noexcept
    : m_numbers(numbers) {}

    numbers_type m_numbers;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_PPM_DESIGN_H
