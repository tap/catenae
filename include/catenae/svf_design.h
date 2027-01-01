/// @file svf_design.h
/// @brief The state-variable filter's designs: one to four sections from a spec, in the stage's own
/// type, and a checked table.
///
/// A design holds each section's row (`g`, `k` and three mixes) with the two numbers a frame derives
/// from it, and the numbers its stage reports. It is made by a designer that works in the stage's
/// type: a `float` design is made without one operation in `double`, so a sweep, a series of
/// `from_spec()` calls, costs single precision on a core that has no more. The filter is Simper's, by
/// trapezoidal integration; eight of its responses are the cookbook's (Bristow-Johnson, "Cookbook
/// formulae for audio EQ biquad filter coefficients"): `lowpass`, `highpass`, `bandpass` (of skirt
/// gain: its peak is Q), `notch`, `allpass`, `bell` (the peaking EQ), `low_shelf` and `high_shelf`
/// (their Q form). `peak` is high-pass less low-pass, unity far from the corner and 2 Q at it. `morph`
/// walks five stops a quarter apart, low-pass, band-pass, high-pass, notch and low-pass, and between
/// two neighbours blends their mixes linearly: a blend of one section's outputs, whose level falls
/// between stops. One section takes the spec's `q`; two to four take the Butterworth Qs of order 4, 6
/// or 8 (Oppenheim and Schafer, "Discrete-Time Signal Processing", 7.2), the sharpest last, whose 1/Q
/// the `resonance` scales by `1 - resonance` down to 1/100, so that a low-pass or a high-pass at
/// resonance 0 is the Butterworth; a `bell` or a shelf there is `unsupported`.
///
/// A spec's `order`, 1 to twice the sections, asks for a Butterworth low-pass or high-pass of that
/// order. An odd one's pole alone is its first section, `{g, 2, 0, 1, 1}` or `{g, 2, 1, -1, -1}`, its
/// pairs follow, and the sections it does not need pass their input by `{g, 2, 1, 0, 0}`, in no
/// number, so one type runs every order up to its own. `q` is then not read and `resonance` is, at one
/// section too: it scales the sharpest pair, so that at 0.5 every order but 1, which has no pair, is
/// +3.010 dB at the corner. In fixed point every section is in the count of sums, so past a resonance
/// of 0.93 an order can be refused that its own type takes. `butterworth_spec` (`biquad_design.h`)
/// asks the other family for the same two cuts in the same words, `lowpass` and `highpass`, and
/// differs so: its order goes to 16; it has no `q`, `resonance`, ramp or other response; its numbers
/// are in double; and its member is `cutoff` where this one's is `frequency`. What each costs and
/// where each is accurate is on its own card.
///
/// A spec is refused as `invalid_argument` where a member its response reads is not finite or `q` is
/// not above 0, and as `out_of_range` where a frequency, `q` (1/16 to 100), `resonance` or `position`
/// (0 to 1), `gain_db` (-24 to 24) or `ramp_frames` (2^24) is outside its bounds, where a row's `g` or
/// `k` is outside its own (a bell's `k` is 1 / (Q A), a shelf's `g` its own), or where the words a
/// stage would hold are not damped as the row asks. The nominal latency is the group delay at the
/// response's reference: DC, Nyquist for `highpass`, the corner for `bandpass` and for a `morph` up to
/// its high-pass stop, so a morph's steps there, at 1/2; a boost makes it negative. The deviation is
/// its largest departure over points about each section's corner and the band's edges, the band within
/// 3.08 dB of the largest gain. Both are read from the words the design holds, in its own type, but
/// for what their roundings leave of a high-pass's, a notch's and a peak's middle term
/// (@reqref{CAT-RESPONSE-KERNEL-007}): in float a low corner's filter moves, its nominal 0.28 % from
/// double's at 1e-3 of the rate and 3.64 % at 1e-4, as measured. `from_table()` derives `a1` and `a2`
/// and checks the words finite, `g` and `k` in bounds and the damping: a failing table does not
/// initialise a constant, and at run time reaches the handler. `from_spec()` is compiled with
/// contraction off; `from_table()` at run time derives `a1` under its caller's flags, where a fused
/// multiply-add can move its last bit. In q15, q31 and Q4.27 the mixes the formulas make 0, 1, -1 or
/// -2 are those words exactly, and `a1` is a quotient and a Newton step, never above the exact
/// reciprocal and within 1.001 of its last bit below; the exact tail is the frames each state takes
/// from its limit to a 1,024th of the sample's last bit, and the residue bounds where the roundings
/// leave zero input, 0 in q31 and Q4.27 and in q15 3 to 348 of its last bit at 1e-4 of the rate.
///
/// `from_spec()` is called outside the audio path and runs on the caller's stack. On the Cortex-M33
/// its worst call (the key `m33` of `scripts/icount.py` and `scripts/ceilings.py`), a low-pass of four
/// sections at 0.2, is 41,520 instructions in float and 1,231,673 in double, which that core computes
/// in software; four sections take 1,936 B of stack in float and 3,040 B in double.
///
/// | Contract    |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | A design    | `svf_design<S, Sections>`, Sections 1 to 4, by `from_spec()`, `from_rows()`, `from_table()` only   |
/// | Responses   | ten: the cookbook's eight, `peak` and `morph`                                                      |
/// | One section | the spec's `q`, 1/16 to 100, and no `resonance`; with an `order` its `resonance`, and no `q`       |
/// | Two to four | the Butterworth Qs of their order, sharpest last, the last 1/Q by `1 - resonance`; `q` not read    |
/// | Frequencies | cycles per sample: 1e-5 to 1/2 - 1e-5 in double, 1e-4 to 1/2 - 1e-4 in float                       |
/// | Rejects     | `invalid_argument`, `out_of_range`, and `unsupported` for a bell or a shelf past one section       |
/// | Damping     | both makers refuse words whose `1 - a1 - g a2`, exactly, is not above 0 and within 1/8 of `k a2`   |
/// | Latency     | the group delay at the response's reference, and its largest departure over the card's points      |
/// | Read at     | `response_at()` and `group_delay_at()`, at any frequency (`catenae/response.h`)                    |
/// | Table       | `from_table(rows, numbers, ramp_frames)`, checked as `from_spec()` checks; `check::table_rejected` |
/// | Deviation   | a table's: finite and not below 0 by its bits, whatever the thread flushes; -0 is stated as 0      |
/// | Formats     | float and double; q15, q31 and Q4.27 made in float, rounded to the words, their sums counted       |
/// | Contraction | `from_spec()` is compiled with it off; `from_table()` derives `a1` under its caller's flags        |
/// | Limits      | a cascade's other responses; a morph's level; a boost's latency; long tails; float's low corners   |
///
/// Its requirements, @reqref{CAT-SVF-DESIGN-001} to @reqref{CAT-SVF-DESIGN-040}, are in
/// `requirements/svf_design.sdoc`, its limits @reqref{CAT-SVF-DESIGN-006}, @reqref{CAT-SVF-DESIGN-008},
/// @reqref{CAT-SVF-DESIGN-016}, @reqref{CAT-SVF-DESIGN-022}, @reqref{CAT-SVF-DESIGN-028},
/// @reqref{CAT-SVF-DESIGN-034} and @reqref{CAT-SVF-DESIGN-038} to @reqref{CAT-SVF-DESIGN-040}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SVF_DESIGN_H
#define CATENAE_SVF_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/svf_rows.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// The filter's responses, under Simper's names.
enum class svf_response : std::uint8_t {
    lowpass,    ///< the cookbook's low-pass
    highpass,   ///< the cookbook's high-pass
    bandpass,   ///< the cookbook's band-pass of constant skirt gain: its peak is Q
    notch,      ///< the cookbook's notch
    allpass,    ///< the cookbook's all-pass
    peak,       ///< high-pass less low-pass: unity far from the corner, 2 Q at it
    bell,       ///< the cookbook's peaking EQ
    low_shelf,  ///< the cookbook's low shelf, Q form
    high_shelf, ///< the cookbook's high shelf, Q form
    morph,      ///< a blend of two neighbouring responses, by `position`
};


/// What a design is made from. Its numbers are in the type the designer works in: double for a
/// double stage, float for every other. `svf_spec<S>{}` is a Butterworth low-pass at 1 kHz at a
/// rate of 48 kHz, reached with no ramp, of its type's order.
///
/// `order` 0 is the type's own: twice its sections, but of one section the response at `q`. An order
/// from 1 to twice the sections makes a low-pass or a high-pass the Butterworth of that order, the
/// sections it does not need passing their input, with `q` not read; one above is `out_of_range`, and
/// any order of another response is `unsupported`.
template <typename S>
struct svf_spec {
    using real = detail::svf_real_t<S>; ///< the type the designer works in

    svf_response  response    = svf_response::lowpass;                 ///< which of the ten
    real          frequency   = real{1} / real{48};                    ///< the corner, in cycles per sample
    real          q           = static_cast<real>(0.7071067811865476); ///< one section, no order: its Q, 1/16 to 100
    real          resonance   = real{0};                               ///< 0 to 1; unread at one section with no order
    real          position    = real{0};                               ///< morph: 0 to 1; unread otherwise
    real          gain_db     = real{0}; ///< bell and shelves: dB, -24 to +24; unread otherwise
    std::uint32_t ramp_frames = 0;       ///< frames a stage takes to reach it from another, at most 2^24
    std::uint32_t order       = 0;       ///< a cut's: 1 to twice the type's sections; 0 is the type's own

    /// A copy with this `response`.
    constexpr svf_spec with_response(svf_response value) const noexcept {
        return with(*this, &svf_spec::response, value);
    }

    /// A copy with this `frequency`.
    constexpr svf_spec with_frequency(real value) const noexcept {
        return with(*this, &svf_spec::frequency, value);
    }

    /// A copy with this `q`.
    constexpr svf_spec with_q(real value) const noexcept {
        return with(*this, &svf_spec::q, value);
    }

    /// A copy with this `resonance`.
    constexpr svf_spec with_resonance(real value) const noexcept {
        return with(*this, &svf_spec::resonance, value);
    }

    /// A copy with this `position`.
    constexpr svf_spec with_position(real value) const noexcept {
        return with(*this, &svf_spec::position, value);
    }

    /// A copy with this `gain_db`.
    constexpr svf_spec with_gain_db(real value) const noexcept {
        return with(*this, &svf_spec::gain_db, value);
    }

    /// A copy with this `ramp_frames`.
    constexpr svf_spec with_ramp_frames(std::uint32_t value) const noexcept {
        return with(*this, &svf_spec::ramp_frames, value);
    }

    /// A copy with this `order`.
    constexpr svf_spec with_order(std::uint32_t value) const noexcept {
        return with(*this, &svf_spec::order, value);
    }
};


/// The numbers a design stores beside its rows, and a stage reports.
struct svf_numbers {
    float       nominal_latency;       ///< frames; below 0 for a boost referred to DC
    float       latency_deviation;     ///< frames
    std::size_t tail_frames;           ///< the exact tail
    std::size_t practical_tail_frames; ///< 120 dB of decay
    float       flush_residue;         ///< the bound after the exact tail
};


/// The lowest and the highest corner a design in S is made at, in cycles per sample, in the
/// type its designer works in. In double 1e-5 and 1/2 less it. In float 1e-4 and 1/2 less it:
/// across that range the words a float stage holds are damped as their rows ask within 1.8 %, and
/// a low-pass settles on a step of 0, -40 and -80 dBFS within 0.001 dB of it
/// (CAT-SVF-DESIGN-012, CAT-SVF-005). The fixed-point formats' are their
/// words': 1e-4 to 0.49, where `g` is below 32.
template <typename S>
inline constexpr detail::svf_real_t<S> svf_min_frequency =
    std::is_same<S, double>::value ? detail::svf_real_t<S>(1e-5) : detail::svf_real_t<S>(1e-4);

/// The highest corner a design in S is made at, in cycles per sample, as svf_min_frequency
/// says: 1/2 less 1e-5 in double, 1/2 less 1e-4 in float, and 0.49 in the fixed-point formats.
template <typename S>
inline constexpr detail::svf_real_t<S> svf_max_frequency =
    std::is_same<S, double>::value
        ? detail::svf_real_t<S>(0.49999)
        : (format_traits<S>::is_fixed_point ? detail::svf_real_t<S>(0.49) : detail::svf_real_t<S>(0.4999));


namespace detail {

    /// The least and the greatest `g` a row in S may hold: the `g` of S's frequency bounds, a
    /// little wider (under a part in five thousand), so that no maths library's `tan` at a bound
    /// is outside them.
    /// A shelf's `g` is its corner's times or over the root of its gain, and is held to these.
    template <typename S>
    inline constexpr svf_real_t<S> k_svf_g_low =
        std::is_same<S, double>::value ? svf_real_t<S>(3.1415e-5) : svf_real_t<S>(3.1415e-4);
    template <typename S>
    inline constexpr svf_real_t<S> k_svf_g_high =
        std::is_same<S, double>::value
            ? svf_real_t<S>(31834.0)
            : (format_traits<S>::is_fixed_point ? svf_real_t<S>(31.9) : svf_real_t<S>(3184.0));

    /// What the compiled designer is asked: a spec's members and the bounds of the format the
    /// design is for, in the type it works in.
    template <typename R>
    struct svf_request {
        svf_response  response;      ///< which of the ten
        R             frequency;     ///< the corner, in cycles per sample
        R             q;             ///< one section's Q
        R             resonance;     ///< a cascade's or an order's resonance
        R             position;      ///< the morph's position
        R             gain_db;       ///< the bell's and the shelves' gain
        std::uint32_t ramp_frames;   ///< the ramp, checked and not used
        R             min_frequency; ///< the format's lowest corner
        R             max_frequency; ///< the format's highest corner
        R             g_low;         ///< the least `g` a row may hold
        R             g_high;        ///< the greatest
        std::uint32_t order;         ///< 0, or a cut's order
    };

    // The compiled designer (src/svf_design.cpp), in float and in double, each in its own
    // type throughout: the float one calls the maths library in single precision alone.

    /// The rows of `rows.size()` sections for `request`, the `a1` and `a2` of each into
    /// `derived`, and the design's numbers from those words; or the status of the card.
    /// Precondition: 1 to 4 sections, and `derived` as long as `rows`.
    expected<svf_numbers, status> svf_designed(const svf_request<float>& request, span<svf_row<float>> rows,
                                               span<svf_pair<float>> derived) noexcept;
    expected<svf_numbers, status> svf_designed(const svf_request<double>& request, span<svf_row<double>> rows,
                                               span<svf_pair<double>> derived) noexcept;

    /// What the fixed-point designer takes of a format: the bits a state holds under the sample's
    /// last, the sample's fraction bits and its storage's, and the bits under a state's top at
    /// which the format's full scale stands.
    struct svf_fixed_format {
        int below;    ///< 10 in q15, 24 in q31 and Q4.27
        int fraction; ///< 15, 31 or 27
        int storage;  ///< 16 or 32
        int headroom; ///< 6 over an int32 state, 8 over an int64
    };

    /// S's, for a fixed-point S.
    template <typename S>
    inline constexpr svf_fixed_format k_svf_format = {k_svf_below<S>, format_traits<S>::fraction_bits,
                                                      8 * static_cast<int>(sizeof(storage_t<S>)),
                                                      k_svf_headroom<svf_state_t<S>>};

    /// The fixed-point design for `request` in `format`: the float design's rows rounded to the
    /// words, their `a1` and `a2` into `derived`, the words checked and their sums counted against
    /// the format's limits, and the numbers of those words; or the status of the card.
    /// Precondition as above.
    expected<svf_numbers, status> svf_designed_fixed(const svf_request<float>& request, const svf_fixed_format& format,
                                                     span<svf_row<std::int32_t>>  rows,
                                                     span<svf_pair<std::int32_t>> derived) noexcept;

    /// What the compiled designer is asked beside a caller's own rows, in the type it works in.
    template <typename R>
    struct svf_rows_request {
        R             reference;   ///< where the nominal latency is read, in cycles per sample
        latency_band  band;        ///< what its deviation is read over
        bool          stated;      ///< the latency is the caller's, and the two above are not read
        stage_latency latency;     ///< the caller's, where `stated`
        std::uint32_t ramp_frames; ///< the ramp, checked and not used
        R             g_low;       ///< the least `g` a row may hold
        R             g_high;      ///< the greatest
    };

    /// The numbers of a caller's own rows, from the words, and the `a1` and `a2` of each into
    /// `derived`; or the status of `svf_rows.h`'s card. Precondition: 1 to 4 sections, and
    /// `derived` as long as `rows`.
    expected<svf_numbers, status> svf_rows_numbers(const svf_rows_request<float>& request,
                                                   span<const svf_row<float>>     rows,
                                                   span<svf_pair<float>>          derived) noexcept;
    expected<svf_numbers, status> svf_rows_numbers(const svf_rows_request<double>& request,
                                                   span<const svf_row<double>>     rows,
                                                   span<svf_pair<double>>          derived) noexcept;

    /// The same in `format`, the float rows `given` rounded to the words in `rows`.
    expected<svf_numbers, status> svf_rows_numbers_fixed(const svf_rows_request<float>& request,
                                                         const svf_fixed_format&        format,
                                                         span<const svf_row<float>>     given,
                                                         span<svf_row<std::int32_t>>    rows,
                                                         span<svf_pair<std::int32_t>>   derived) noexcept;

    /// Whether a stored number is finite.
    constexpr bool svf_finite_number(float x) noexcept {
        return svf_finite(x);
    }

} // namespace detail


/// `Sections` sections of the state-variable filter in S's words, with the numbers its stage
/// reports and the ramp a stage takes to reach it. A class, not an aggregate: only `from_spec()` and
/// `from_table()` produce one. It holds seven words a section, the row and `a1`, `a2`, so a stage
/// that is not ramping divides nothing. Its tails come from the words: each section's decay from
/// its damping, never through a pole radius, and a bound on the cascade's states by a recurrence of
/// at most 64 passes, plus two frames a section, `size_t`'s largest where that does not fit. The
/// exact tail is the frames for anything S holds to fall to the level at which the host's
/// flush-to-zero can hold the states, a bound proven from what a frame's flushed results can add;
/// the practical tail is 120 dB. The residue is that level through the mixes, and a double's is
/// float's smallest positive value. The tails are bounds, longer than the decay of the words'
/// transition by up to 1.03 times over float's range, 1.17 over double's and 1.59 at 120 dB
/// (CAT-SVF-DESIGN-022).
///
/// | Numbers     |                                                                                                    |
/// |-------------|----------------------------------------------------------------------------------------------------|
/// | Words       | seven a section: the row, `a1` and `a2`; 264 bytes at four sections in double                      |
/// | Tails       | from the words: each section's decay from its damping, and a recurrence of at most 64 passes       |
/// | Exact tail  | to the level at which the host's flush-to-zero can hold the states; practical, 120 dB              |
/// | Residue     | that level through the mixes; a double's is float's smallest positive value                        |
/// | Limits      | bounds: up to 1.03 times the words' decay over float's range, 1.17 over double's, 1.59 at 120 dB   |
template <typename S, std::size_t Sections = 1>
class svf_design {
    static_assert(Sections >= 1 && Sections <= 4, "catenae: an svf design has 1, 2, 3 or 4 sections");
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: an svf design is float, double, q15, q31 or Q4.27");

  public:
    using real                            = detail::svf_real_t<S>;          ///< what its designer works in
    using word_type                       = detail::svf_word_t<S>;          ///< one of a row's numbers
    using row_type                        = detail::svf_row<word_type>;     ///< g, k, m0, m1, m2
    using table_type                      = std::array<row_type, Sections>; ///< every section, in order
    using derived_type                    = std::array<detail::svf_pair<word_type>, Sections>; ///< each a1, a2
    static constexpr std::size_t sections = Sections;                                          ///< how many

    /// The design `spec` asks for, or the card's status. Outside the audio path.
    static expected<svf_design, status> from_spec(const svf_spec<S>& spec) noexcept {
        const detail::svf_request<real> request = {
            spec.response,          spec.frequency,          spec.q,
            spec.resonance,         spec.position,           spec.gain_db,
            spec.ramp_frames,       svf_min_frequency<S>,    svf_max_frequency<S>,
            detail::k_svf_g_low<S>, detail::k_svf_g_high<S>, spec.order};
        table_type                          rows{};
        derived_type                        derived{};
        const expected<svf_numbers, status> numbers = designed(request, rows, derived);
        if (!numbers) {
            return unexpected(numbers.error());
        }
        return svf_design(rows, derived, *numbers, spec.ramp_frames);
    }

    /// The design of a caller's own sections, its latency, tails and residue worked out from the
    /// words it holds, or the status `svf_rows.h` lists. Outside the audio path.
    static expected<svf_design, status> from_rows(const svf_rows<S, Sections>& rows) noexcept {
        return numbered(rows, {rows.reference_frequency, rows.band, false, stage_latency{0.0f, 0.0f}, rows.ramp_frames,
                               detail::k_svf_g_low<S>, detail::k_svf_g_high<S>});
    }

    /// The same with the latency stated by a caller who knows it: nothing is read for it, and the
    /// rows' reference and band are not looked at. Its nominal may be below 0.
    static expected<svf_design, status> from_rows(const svf_rows<S, Sections>& rows, stage_latency latency) noexcept {
        return numbered(rows, {real{0}, latency_band::everywhere, true, latency, rows.ramp_frames,
                               detail::k_svf_g_low<S>, detail::k_svf_g_high<S>});
    }

    /// A design from its rows, its numbers and its ramp, checked: every word finite, `g` and
    /// `k` inside their bounds, the words damped as the row asks, the numbers finite, the latency's
    /// deviation not below 0 and the ramp at most 2^24 frames; in fixed point the mixes within what
    /// the output's sum holds. `a1` and `a2` are derived here. A table that fails does not
    /// initialise a constant; at run time it reaches the handler. The numbers are its author's, the
    /// deviation read by its bits whatever the thread's flush-to-zero setting (a subnormal one below
    /// 0 refused, -0 stated as 0), and a fixed-point table's sums are not counted.
    static constexpr svf_design from_table(const table_type& rows, const svf_numbers& numbers,
                                           std::uint32_t ramp_frames = 0) noexcept {
        derived_type derived{};
        bool         ok = detail::svf_finite_number(numbers.nominal_latency)
                  && detail::stated_bound_ok(numbers.latency_deviation)
                  && detail::svf_finite_number(numbers.flush_residue) && ramp_frames <= detail::k_svf_max_ramp_frames;
        for (std::size_t s = 0; s < Sections; ++s) {
            ok = ok && accepted(rows[s], derived[s]);
        }
        check_always(ok, check::table_rejected);
        return svf_design(rows, derived, numbers, ramp_frames, detail::from_a_table{});
    }

    /// The sections' rows, in the order they run.
    constexpr const table_type& rows() const noexcept {
        return m_rows;
    }

    /// Each section's `a1` and `a2`.
    constexpr const derived_type& derived() const noexcept {
        return m_derived;
    }

    /// The stored numbers.
    constexpr const svf_numbers& numbers() const noexcept {
        return m_numbers;
    }

    /// The frames a stage takes to reach this design from another; 0 jumps.
    constexpr std::uint32_t ramp_frames() const noexcept {
        return m_ramp_frames;
    }

    /// A copy with this ramp, at most 2^24 frames: a longer one reaches the handler.
    constexpr svf_design with_ramp_frames(std::uint32_t value) const noexcept {
        check_always(value <= detail::k_svf_max_ramp_frames, check::table_rejected);
        return svf_design(m_rows, m_derived, m_numbers, value);
    }

    /// `{nominal, deviation}`, in frames.
    constexpr stage_latency latency() const noexcept {
        return {m_numbers.nominal_latency, m_numbers.latency_deviation};
    }

    /// The exact tail, in frames.
    constexpr std::size_t tail_frames() const noexcept {
        return m_numbers.tail_frames;
    }

    /// The practical tail, in frames.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return m_numbers.practical_tail_frames;
    }

    /// The residue bound after the exact tail.
    constexpr float flush_residue() const noexcept {
        return m_numbers.flush_residue;
    }

  private:
    static constexpr bool k_fixed = format_traits<S>::is_fixed_point;

    /// The compiled designer for S's words.
    static expected<svf_numbers, status> designed(const detail::svf_request<real>& request, table_type& rows,
                                                  derived_type& derived) noexcept {
        const span<row_type>                    row_span(rows);
        const span<detail::svf_pair<word_type>> derived_span(derived);
        if constexpr (k_fixed) {
            return detail::svf_designed_fixed(request, detail::k_svf_format<S>, row_span, derived_span);
        }
        else {
            return detail::svf_designed(request, row_span, derived_span);
        }
    }

    /// The design of a caller's rows, by the compiled designer for S's words.
    static expected<svf_design, status> numbered(const svf_rows<S, Sections>&          given,
                                                 const detail::svf_rows_request<real>& request) noexcept {
        const span<const detail::svf_row<real>> given_span(given.rows);
        derived_type                            derived{};
        const span<detail::svf_pair<word_type>> derived_span(derived);
        if constexpr (k_fixed) {
            table_type                          rows{};
            const expected<svf_numbers, status> numbers = detail::svf_rows_numbers_fixed(
                request, detail::k_svf_format<S>, given_span, span<row_type>(rows), derived_span);
            if (!numbers) {
                return unexpected(numbers.error());
            }
            return svf_design(rows, derived, *numbers, given.ramp_frames);
        }
        else {
            const expected<svf_numbers, status> numbers = detail::svf_rows_numbers(request, given_span, derived_span);
            if (!numbers) {
                return unexpected(numbers.error());
            }
            return svf_design(given.rows, derived, *numbers, given.ramp_frames);
        }
    }

    /// Whether a row's words are finite, its `g` and `k` in their bounds and its `a1` and `a2`,
    /// derived into `pair`, damped as it asks; in fixed point, its mixes within the output sum's.
    static constexpr bool accepted(const row_type& row, detail::svf_pair<word_type>& pair) noexcept {
        if constexpr (k_fixed) {
            const bool ok = row[0] >= detail::svf_word_of(detail::k_svf_g_low<S>)
                            && row[0] <= detail::svf_word_of(detail::k_svf_g_high<S>)
                            && row[1] >= detail::svf_word_of(detail::k_svf_k_low<float>)
                            && row[1] <= detail::svf_word_of(detail::k_svf_k_high<float>) && detail::svf_sum_fits(row);
            if (!ok) {
                return false;
            }
        }
        else {
            bool ok = true;
            for (const word_type word : row) {
                ok = ok && detail::svf_finite(word);
            }
            ok = ok && row[0] >= detail::k_svf_g_low<S> && row[0] <= detail::k_svf_g_high<S>
                 && row[1] >= detail::k_svf_k_low<word_type> && row[1] <= detail::k_svf_k_high<word_type>;
            if (!ok) {
                return false;
            }
        }
        pair = detail::svf_derived(row[0], row[1]);
        return detail::svf_damped(row[0], row[1], pair[0], pair[1]);
    }

    constexpr svf_design(const table_type& rows, const derived_type& derived, const svf_numbers& numbers,
                         std::uint32_t ramp_frames) noexcept
    : m_rows(rows)
    , m_derived(derived)
    , m_numbers(numbers)
    , m_ramp_frames(ramp_frames) {}

    /// A table's design: the same, the deviation stated by `stated_bound()` where it stands.
    constexpr svf_design(const table_type& rows, const derived_type& derived, const svf_numbers& numbers,
                         std::uint32_t ramp_frames, detail::from_a_table) noexcept
    : svf_design(rows, derived, numbers, ramp_frames) {
        detail::state_deviation(m_numbers);
    }

    table_type    m_rows;
    derived_type  m_derived;
    svf_numbers   m_numbers;
    std::uint32_t m_ramp_frames;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_SVF_DESIGN_H
