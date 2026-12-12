/// @file svf.cpp
/// @brief The design bridge's state-variable filter: designs made by `svf_design::from_spec()` in any
/// format and section count, a stage run over a signal with its design changed at given frames,
/// from given states and with what it holds recorded, and the kernel's own pieces (the derived
/// pair and the damping check, the fixed reciprocal and its Newton step), for design/svf.md; and
/// the stage whose corner a control sets: its design over a range, the stage run under a control
/// with its design changed at given frames, and the fit of `g`.
/// Two alternatives the design set aside are here too, each saying so: `tan(pi f)` in one form in
/// float, and a float direct form; and `biquad`, the stage a redesign's transient is measured
/// beside.
///
/// Samples cross as doubles: a float's or a double's value, or a fixed-point format's raw word
/// (an int16 or an int32), which a double holds exactly. A fixed state crosses as an int64, its
/// raw value. A status is 0 for success, or `catenae::status`'s number.
//
// Copyright 2026 Timothy Place

#include "catenae/svf.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "bridge.h"
#include "catenae/biquad.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/sample_format.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"

/// A spec as the notebook writes it: svf_spec's members, the response by its number.
struct catenae_design_svf_spec {
    int      response;
    double   frequency;
    double   q;
    double   resonance;
    double   position;
    double   gain_db;
    unsigned ramp_frames;
};


/// What a design holds: each section's row and derived pair, and the numbers its stage reports.
struct catenae_design_svf_made {
    double rows[4][5];
    double derived[4][2];
    double nominal_latency;
    double latency_deviation;
    double tail_frames;
    double practical_tail_frames;
    double flush_residue;
};


/// What a controlled design holds beside its design at rest: the clamp's two control values, the
/// rest's and a shelf's factor (a control's value, or a q31 word and a Q2.30 factor in fixed
/// point), and the numbers over its range.
struct catenae_design_svf_controlled {
    catenae_design_svf_made inner;
    double                  lowest;
    double                  highest;
    double                  rest;
    double                  factor;
    double                  nominal_latency;
    double                  latency_deviation;
    double                  tail_frames;
    double                  practical_tail_frames;
    double                  flush_residue;
};


CATENAE_DESIGN_EXPORT int  catenae_design_svf_make(int format, int sections, const catenae_design_svf_spec* spec,
                                                   catenae_design_svf_made* out);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_run(int format, int sections, const catenae_design_svf_spec* specs,
                                                  const std::size_t* at, std::size_t count, int ftz, const double* x,
                                                  std::size_t frames, double* y);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_trace(int format, int sections, const catenae_design_svf_spec* specs,
                                                    const std::size_t* at, std::size_t count, int ftz,
                                                    const double* start, const std::int64_t* start_fixed,
                                                    const double* x, std::size_t frames, double* y, std::size_t every,
                                                    double* states, std::int64_t* states_fixed, double* words);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_derive(int format, std::size_t n, const double* g, const double* k,
                                                     double* a1, double* a2, double* half, int* damped);
CATENAE_DESIGN_EXPORT void catenae_design_svf_divisor(std::size_t n, const std::int32_t* g, const std::int32_t* k,
                                                      std::uint64_t* d);
CATENAE_DESIGN_EXPORT void catenae_design_svf_reciprocal(std::size_t n, const std::uint64_t* d, std::uint32_t* a1);
CATENAE_DESIGN_EXPORT void catenae_design_svf_newton(std::size_t n, const std::uint32_t* r, const std::uint64_t* d,
                                                     std::uint32_t* out);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_sizes(int format, int sections, std::size_t* design, std::size_t* stage,
                                                    std::size_t* state);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_layout(int format, int* state_bits, int* below, double* state_limit,
                                                     double* joint_limit);
CATENAE_DESIGN_EXPORT void catenae_design_svf_tan_float(std::size_t n, const double* f, double* g);
CATENAE_DESIGN_EXPORT void catenae_design_svf_direct_form(const double* b, const double* x, std::size_t frames,
                                                          double* y);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_biquad_redesign(double from_f, double to_f, double q, std::size_t change,
                                                              const double* x, std::size_t frames, double* y);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_controlled_make(int format, int sections,
                                                              const catenae_design_svf_spec* spec, double lowest,
                                                              double highest, catenae_design_svf_controlled* out);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_controlled_run(int format, int sections,
                                                             const catenae_design_svf_spec* specs, const double* lowest,
                                                             const double* highest, const std::size_t* at,
                                                             std::size_t count, const double* x, const double* control,
                                                             std::size_t frames, double* y, double* largest_state);
CATENAE_DESIGN_EXPORT int  catenae_design_svf_fit(int format, std::size_t n, const double* control, double* g);


namespace catenae_design {

    namespace {

        template <typename S>
        catenae::svf_spec<S> spec_of(const catenae_design_svf_spec& in) noexcept {
            using real = typename catenae::svf_spec<S>::real;
            return catenae::svf_spec<S>{}
                .with_response(static_cast<catenae::svf_response>(in.response))
                .with_frequency(static_cast<real>(in.frequency))
                .with_q(static_cast<real>(in.q))
                .with_resonance(static_cast<real>(in.resonance))
                .with_position(static_cast<real>(in.position))
                .with_gain_db(static_cast<real>(in.gain_db))
                .with_ramp_frames(in.ramp_frames);
        }

        bool valid(const catenae_design_svf_spec& in) noexcept {
            return in.response >= 0 && in.response <= static_cast<int>(catenae::svf_response::morph);
        }

        /// The type a format's number names.
        template <typename T>
        struct type_tag {
            using type = T;
        };

        template <typename S, std::size_t Sections>
        int make(const catenae_design_svf_spec& in, catenae_design_svf_made& out) noexcept {
            if (!valid(in)) {
                return status_invalid_argument;
            }
            const auto made = catenae::svf_design<S, Sections>::from_spec(spec_of<S>(in));
            if (!made) {
                return static_cast<int>(made.error());
            }
            out = catenae_design_svf_made{};
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    out.rows[s][j] = static_cast<double>(made->rows()[s][j]);
                }
                for (std::size_t j = 0; j < 2; ++j) {
                    out.derived[s][j] = static_cast<double>(made->derived()[s][j]);
                }
            }
            const catenae::svf_numbers& n = made->numbers();
            out.nominal_latency           = static_cast<double>(n.nominal_latency);
            out.latency_deviation         = static_cast<double>(n.latency_deviation);
            out.tail_frames               = static_cast<double>(n.tail_frames);
            out.practical_tail_frames     = static_cast<double>(n.practical_tail_frames);
            out.flush_residue             = static_cast<double>(n.flush_residue);
            return status_ok;
        }

        template <typename S>
        catenae::storage_t<S> sample_of(double x) noexcept {
            return static_cast<catenae::storage_t<S>>(x);
        }

        /// The designs `specs` name, made in S's words, into `designs`; the first status the
        /// designer returns other than success, or `invalid_argument` where a spec is not valid or
        /// `at` is not in order.
        template <typename S, std::size_t Sections>
        int designs_of(const catenae_design_svf_spec* specs, const std::size_t* at, std::size_t count,
                       std::vector<catenae::svf_design<S, Sections>>& designs) noexcept {
            designs.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                if (!valid(specs[i]) || (i > 0 && at[i] < at[i - 1])) {
                    return status_invalid_argument;
                }
                const auto made = catenae::svf_design<S, Sections>::from_spec(spec_of<S>(specs[i]));
                if (!made) {
                    return static_cast<int>(made.error());
                }
                designs.push_back(*made);
            }
            return status_ok;
        }

        /// A mono stage over `x`, its design `specs[0]` from frame 0 and `specs[i]` from frame
        /// `at[i]`, the thread flushing subnormals to zero where `ftz` asks.
        template <typename S, std::size_t Sections>
        int run(const catenae_design_svf_spec* specs, const std::size_t* at, std::size_t count, bool ftz,
                const double* x, std::size_t frames, double* y) noexcept {
            using stage_t  = catenae::svf<S, 1, Sections>;
            using design_t = catenae::svf_design<S, Sections>;
            if (count == 0 || at[0] != 0) {
                return status_invalid_argument;
            }
            std::vector<design_t> designs;
            const int             made = designs_of<S, Sections>(specs, at, count, designs);
            if (made != status_ok) {
                return made;
            }
            using value_type = catenae::storage_t<S>;
            std::vector<value_type> in(frames);
            std::vector<value_type> out(frames);
            for (std::size_t i = 0; i < frames; ++i) {
                in[i] = sample_of<S>(x[i]);
            }
            stage_t                     stage(designs[0]);
            typename stage_t::state     st{};
            typename stage_t::workspace ws{};
            const flush_to_zero         setting(ftz);
            stage.reset(st);
            std::size_t from = 0;
            for (std::size_t i = 0; i <= count; ++i) {
                const std::size_t to = i < count ? (at[i] < frames ? at[i] : frames) : frames;
                if (to > from) {
                    const std::size_t wrote =
                        stage.run(st, ws, catenae::span<const value_type>(in.data() + from, to - from),
                                  catenae::span<value_type>(out.data() + from, to - from));
                    if (wrote != to - from) {
                        return status_size_mismatch;
                    }
                    from = to;
                }
                if (i > 0 && i < count) {
                    stage.set_design(designs[i]);
                }
            }
            for (std::size_t i = 0; i < frames; ++i) {
                y[i] = static_cast<double>(out[i]);
            }
            return status_ok;
        }

        /// The words a section applied in the frame just run: its row with the state's frames of
        /// ramp left, and the derived pair the state holds.
        template <typename S, std::size_t Sections>
        void words_of(const typename catenae::svf<S, 1, Sections>::state& st, std::size_t s, double* out) noexcept {
            if constexpr (catenae::format_traits<S>::is_fixed_point) {
                const auto row = catenae::detail::svf_ramp_row(st.goal[s], st.step[s], st.remaining);
                for (std::size_t j = 0; j < 5; ++j) {
                    out[j] = static_cast<double>(row[j]);
                }
            }
            else {
                const auto row = catenae::detail::svf_ramp_row(st.goal[s], st.step[s], st.memo[s].floor, st.remaining);
                for (std::size_t j = 0; j < 5; ++j) {
                    out[j] = static_cast<double>(row[j]);
                }
            }
            out[5] = static_cast<double>(st.derived[s][0]);
            out[6] = static_cast<double>(st.derived[s][1]);
        }

        /// Each section's two states set from `start` (or `start_fixed` in fixed point; zero where
        /// null).
        template <typename S, std::size_t Sections>
        void seed(typename catenae::svf<S, 1, Sections>::state& st, const double* start,
                  const std::int64_t* start_fixed) noexcept {
            using state_type = catenae::detail::svf_state_t<S>;
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 2; ++j) {
                    if constexpr (catenae::format_traits<S>::is_fixed_point) {
                        st.ic[0][s][j] = start_fixed != nullptr ? static_cast<state_type>(start_fixed[2 * s + j]) : 0;
                    }
                    else {
                        st.ic[0][s][j] = start != nullptr ? static_cast<state_type>(start[2 * s + j]) : state_type{};
                    }
                }
            }
        }

        /// Record `record` of a trace: each section's two states in `states` (or `states_fixed` in
        /// fixed point), and the seven words its frame applied in `words`, each where not null.
        template <typename S, std::size_t Sections>
        void record_of(const typename catenae::svf<S, 1, Sections>::state& st, std::size_t record, double* states,
                       std::int64_t* states_fixed, double* words) noexcept {
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 2; ++j) {
                    const std::size_t at_ij = ((record * Sections) + s) * 2 + j;
                    if constexpr (catenae::format_traits<S>::is_fixed_point) {
                        if (states_fixed != nullptr) {
                            states_fixed[at_ij] = static_cast<std::int64_t>(st.ic[0][s][j]);
                        }
                    }
                    else if (states != nullptr) {
                        states[at_ij] = static_cast<double>(st.ic[0][s][j]);
                    }
                }
                if (words != nullptr) {
                    words_of<S, Sections>(st, s, words + ((record * Sections) + s) * 7);
                }
            }
        }

        /// A mono stage as run() runs it, from the states `start` (or `start_fixed` in fixed point;
        /// zero where null), a frame at a time, recording after frames 0, `every`, 2 `every` and so
        /// on what it holds: each section's two states, and the seven words its frame applied.
        template <typename S, std::size_t Sections>
        int trace(const catenae_design_svf_spec* specs, const std::size_t* at, std::size_t count, bool ftz,
                  const double* start, const std::int64_t* start_fixed, const double* x, std::size_t frames, double* y,
                  std::size_t every, double* states, std::int64_t* states_fixed, double* words) noexcept {
            using stage_t    = catenae::svf<S, 1, Sections>;
            using design_t   = catenae::svf_design<S, Sections>;
            using value_type = catenae::storage_t<S>;
            if (count == 0 || at[0] != 0 || every == 0) {
                return status_invalid_argument;
            }
            std::vector<design_t> designs;
            const int             made = designs_of<S, Sections>(specs, at, count, designs);
            if (made != status_ok) {
                return made;
            }
            stage_t                     stage(designs[0]);
            typename stage_t::state     st{};
            typename stage_t::workspace ws{};
            const flush_to_zero         setting(ftz);
            stage.reset(st);
            seed<S, Sections>(st, start, start_fixed);
            std::size_t next = 1;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                while (next < count && at[next] <= frame) {
                    stage.set_design(designs[next]);
                    ++next;
                }
                const value_type in  = sample_of<S>(x[frame]);
                value_type       out = in;
                if (stage.run(st, ws, catenae::span<const value_type>(&in, 1), catenae::span<value_type>(&out, 1))
                    != 1) {
                    return status_size_mismatch;
                }
                y[frame] = static_cast<double>(out);
                if (frame % every == 0) {
                    record_of<S, Sections>(st, frame / every, states, states_fixed, words);
                }
            }
            return status_ok;
        }

        /// The derived pair of rows' `g` and `k` in S's words, by the kernel's own functions; the
        /// half damping where the words float; and whether each is damped as its row asks.
        template <typename S>
        int derive(std::size_t n, const double* g, const double* k, double* a1, double* a2, double* half,
                   int* damped) noexcept {
            using word_type = catenae::detail::svf_word_t<S>;
            for (std::size_t i = 0; i < n; ++i) {
                const auto gw   = static_cast<word_type>(g[i]);
                const auto kw   = static_cast<word_type>(k[i]);
                const auto pair = catenae::detail::svf_derived(gw, kw);
                a1[i]           = static_cast<double>(pair[0]);
                a2[i]           = static_cast<double>(pair[1]);
                if constexpr (catenae::format_traits<S>::is_fixed_point) {
                    half[i] = 0.0;
                }
                else {
                    half[i] = static_cast<double>(catenae::detail::svf_half_damping(gw, pair[0], pair[1]));
                }
                damped[i] = catenae::detail::svf_damped(gw, kw, pair[0], pair[1]) ? 1 : 0;
            }
            return status_ok;
        }

        /// A float biquad in the transposed direct form II over coefficients made elsewhere: the
        /// form design/svf.md compares this filter with and sets aside. Not the library's.
        void direct_form(const double* b, const double* x, std::size_t frames, double* y) noexcept {
            const auto b0 = static_cast<float>(b[0]);
            const auto b1 = static_cast<float>(b[1]);
            const auto b2 = static_cast<float>(b[2]);
            const auto a1 = static_cast<float>(b[3]);
            const auto a2 = static_cast<float>(b[4]);
            float      z1 = 0.0f;
            float      z2 = 0.0f;
            for (std::size_t i = 0; i < frames; ++i) {
                const auto  v   = static_cast<float>(x[i]);
                const float out = b0 * v + z1;
                z1              = b1 * v - a1 * out + z2;
                z2              = b2 * v - a2 * out;
                y[i]            = static_cast<double>(out);
            }
        }

        /// Calls `F<S, Sections>` for the format and section count by number.
        template <template <typename, std::size_t> class F, typename... A>
        int dispatch(int which, int sections, A&&... args) noexcept {
            const auto by_sections = [&](auto tag) noexcept -> int {
                using sample = typename decltype(tag)::type;
                switch (sections) {
                case 1:
                    return F<sample, 1>::call(args...);
                case 2:
                    return F<sample, 2>::call(args...);
                case 4:
                    return F<sample, 4>::call(args...);
                default:
                    return status_invalid_argument;
                }
            };
            switch (static_cast<format>(which)) {
            case format::f32:
                return by_sections(type_tag<float>{});
            case format::f64:
                return by_sections(type_tag<double>{});
            case format::q15:
                return by_sections(type_tag<catenae::q15>{});
            case format::q31:
                return by_sections(type_tag<catenae::q31>{});
            case format::q4_27:
                return by_sections(type_tag<catenae::q4_27>{});
            }
            return status_invalid_argument;
        }

        template <typename S, std::size_t Sections>
        struct make_call {
            static int call(const catenae_design_svf_spec& in, catenae_design_svf_made& out) noexcept {
                return make<S, Sections>(in, out);
            }
        };

        template <typename S, std::size_t Sections>
        struct run_call {
            static int call(const catenae_design_svf_spec* specs, const std::size_t* at, std::size_t count, bool ftz,
                            const double* x, std::size_t frames, double* y) noexcept {
                return run<S, Sections>(specs, at, count, ftz, x, frames, y);
            }
        };

        template <typename S, std::size_t Sections>
        struct trace_call {
            static int call(const catenae_design_svf_spec* specs, const std::size_t* at, std::size_t count, bool ftz,
                            const double* start, const std::int64_t* start_fixed, const double* x, std::size_t frames,
                            double* y, std::size_t every, double* states, std::int64_t* states_fixed,
                            double* words) noexcept {
                return trace<S, Sections>(specs, at, count, ftz, start, start_fixed, x, frames, y, every, states,
                                          states_fixed, words);
            }
        };

        template <typename S, std::size_t Sections>
        struct sizes_call {
            static int call(std::size_t& design, std::size_t& stage, std::size_t& state) noexcept {
                design = sizeof(catenae::svf_design<S, Sections>);
                stage  = sizeof(catenae::svf<S, 1, Sections>);
                state  = sizeof(typename catenae::svf<S, 1, Sections>::state);
                return status_ok;
            }
        };

        template <typename S, std::size_t Sections>
        struct layout_call {
            static int call(int& state_bits, int& below, double& state_limit, double& joint_limit) noexcept {
                if constexpr (catenae::format_traits<S>::is_fixed_point) {
                    using state       = catenae::detail::svf_state_t<S>;
                    const int    bits = 8 * static_cast<int>(sizeof(state));
                    const double full = std::ldexp(1.0, bits - 1 - catenae::detail::k_svf_headroom<state>);
                    state_bits        = bits;
                    below             = catenae::detail::k_svf_below<S>;
                    state_limit       = static_cast<double>(catenae::detail::k_svf_state_limit<state>) / full;
                    joint_limit       = static_cast<double>(catenae::detail::k_svf_joint_limit<state>) / full;
                    return status_ok;
                }
                else {
                    static_cast<void>(state_bits);
                    static_cast<void>(below);
                    static_cast<void>(state_limit);
                    static_cast<void>(joint_limit);
                    return status_invalid_argument;
                }
            }
        };

        template <typename S, std::size_t Sections>
        struct derive_call {
            static int call(std::size_t n, const double* g, const double* k, double* a1, double* a2, double* half,
                            int* damped) noexcept {
                return derive<S>(n, g, k, a1, a2, half, damped);
            }
        };

        /// What a design holds, into `out`: each section's row and derived pair, and its numbers.
        template <typename S, std::size_t Sections>
        void held_of(const catenae::svf_design<S, Sections>& d, catenae_design_svf_made& out) noexcept {
            out = catenae_design_svf_made{};
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    out.rows[s][j] = static_cast<double>(d.rows()[s][j]);
                }
                for (std::size_t j = 0; j < 2; ++j) {
                    out.derived[s][j] = static_cast<double>(d.derived()[s][j]);
                }
            }
            const catenae::svf_numbers& n = d.numbers();
            out.nominal_latency           = static_cast<double>(n.nominal_latency);
            out.latency_deviation         = static_cast<double>(n.latency_deviation);
            out.tail_frames               = static_cast<double>(n.tail_frames);
            out.practical_tail_frames     = static_cast<double>(n.practical_tail_frames);
            out.flush_residue             = static_cast<double>(n.flush_residue);
        }

        /// A range in the designer's type, its corners in cycles per sample (0: the spec's own).
        template <typename S>
        catenae::svf_control_range<S> range_of(double lowest, double highest) noexcept {
            using real = typename catenae::svf_control_range<S>::real;
            return catenae::svf_control_range<S>{}
                .with_lowest_frequency(static_cast<real>(lowest))
                .with_highest_frequency(static_cast<real>(highest));
        }

        template <typename S, std::size_t Sections>
        int controlled_make(const catenae_design_svf_spec& in, double lowest, double highest,
                            catenae_design_svf_controlled& out) noexcept {
            if (!valid(in)) {
                return status_invalid_argument;
            }
            const auto made =
                catenae::svf_controlled_design<S, Sections>::from_spec(spec_of<S>(in), range_of<S>(lowest, highest));
            if (!made) {
                return static_cast<int>(made.error());
            }
            out = catenae_design_svf_controlled{};
            held_of<S, Sections>(made->design(), out.inner);
            out.lowest                    = static_cast<double>(made->lowest());
            out.highest                   = static_cast<double>(made->highest());
            out.rest                      = static_cast<double>(made->rest());
            out.factor                    = static_cast<double>(made->factor());
            const catenae::svf_numbers& n = made->numbers();
            out.nominal_latency           = static_cast<double>(n.nominal_latency);
            out.latency_deviation         = static_cast<double>(n.latency_deviation);
            out.tail_frames               = static_cast<double>(n.tail_frames);
            out.practical_tail_frames     = static_cast<double>(n.practical_tail_frames);
            out.flush_residue             = static_cast<double>(n.flush_residue);
            return status_ok;
        }

        /// The largest magnitude of a mono stage's states: in full scales of the sample in fixed
        /// point, the value itself where it floats.
        template <typename State>
        double largest_of(const State& ic) noexcept {
            double largest = 0.0;
            for (const auto& section : ic) {
                for (const auto v : section) {
                    const double a = std::fabs(static_cast<double>(v));
                    largest        = a > largest ? a : largest;
                }
            }
            return largest;
        }

        /// A mono controlled stage over `x`, a frame at a time, `control[f]` its control's value at
        /// frame f, its design `specs[0]` over [`lowest[0]`, `highest[0]`] from frame 0 and
        /// `specs[i]` over its range from frame `at[i]`; the largest magnitude its states reach into
        /// `largest_state` where it is not null.
        template <typename S, std::size_t Sections>
        int controlled_run(const catenae_design_svf_spec* specs, const double* lowest, const double* highest,
                           const std::size_t* at, std::size_t count, const double* x, const double* control,
                           std::size_t frames, double* y, double* largest_state) noexcept {
            using stage_t      = catenae::svf<S, 1, Sections, catenae::svf_control::frequency>;
            using design_t     = catenae::svf_controlled_design<S, Sections>;
            using value_type   = catenae::storage_t<S>;
            using control_type = catenae::detail::svf_control_t<S>;
            if (count == 0 || at[0] != 0) {
                return status_invalid_argument;
            }
            std::vector<design_t> designs;
            designs.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                if (!valid(specs[i]) || (i > 0 && at[i] < at[i - 1])) {
                    return status_invalid_argument;
                }
                const auto made = design_t::from_spec(spec_of<S>(specs[i]), range_of<S>(lowest[i], highest[i]));
                if (!made) {
                    return static_cast<int>(made.error());
                }
                designs.push_back(*made);
            }
            double scale = 1.0;
            if constexpr (catenae::format_traits<S>::is_fixed_point) {
                using state = catenae::detail::svf_state_t<S>;
                scale =
                    std::ldexp(1.0, 8 * static_cast<int>(sizeof(state)) - 1 - catenae::detail::k_svf_headroom<state>);
            }
            stage_t                     stage(designs[0]);
            typename stage_t::state     st{};
            typename stage_t::workspace ws{};
            stage.reset(st);
            double      largest = 0.0;
            std::size_t next    = 1;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                while (next < count && at[next] <= frame) {
                    stage.set_design(designs[next]);
                    ++next;
                }
                const value_type   in  = sample_of<S>(x[frame]);
                const control_type c   = static_cast<control_type>(control[frame]);
                value_type         out = in;
                if (stage.run(st, ws, catenae::span<const value_type>(&in, 1), catenae::span<value_type>(&out, 1),
                              catenae::span<const control_type>(&c, 1))
                    != 1) {
                    return status_size_mismatch;
                }
                y[frame]         = static_cast<double>(out);
                const double now = largest_of(st.ic[0]) / scale;
                largest          = now > largest ? now : largest;
            }
            if (largest_state != nullptr) {
                *largest_state = largest;
            }
            return status_ok;
        }

        template <typename S, std::size_t Sections>
        struct controlled_make_call {
            static int call(const catenae_design_svf_spec& in, double lowest, double highest,
                            catenae_design_svf_controlled& out) noexcept {
                return controlled_make<S, Sections>(in, lowest, highest, out);
            }
        };

        template <typename S, std::size_t Sections>
        struct controlled_run_call {
            static int call(const catenae_design_svf_spec* specs, const double* lowest, const double* highest,
                            const std::size_t* at, std::size_t count, const double* x, const double* control,
                            std::size_t frames, double* y, double* largest_state) noexcept {
                return controlled_run<S, Sections>(specs, lowest, highest, at, count, x, control, frames, y,
                                                   largest_state);
            }
        };

    } // namespace

} // namespace catenae_design


/// Makes the design `spec` asks for in `format` with `sections` sections.
CATENAE_DESIGN_EXPORT int catenae_design_svf_make(int format, int sections, const catenae_design_svf_spec* spec,
                                                  catenae_design_svf_made* out) {
    if (spec == nullptr || out == nullptr) {
        return catenae_design::status_invalid_argument;
    }
    return catenae_design::dispatch<catenae_design::make_call>(format, sections, *spec, *out);
}


/// Runs a mono stage over `frames` frames of `x` into `y`: `specs[0]`'s design from frame 0, each
/// later one set from its frame in `at`, as a caller would between calls.
CATENAE_DESIGN_EXPORT int catenae_design_svf_run(int format, int sections, const catenae_design_svf_spec* specs,
                                                 const std::size_t* at, std::size_t count, int ftz, const double* x,
                                                 std::size_t frames, double* y) {
    if (specs == nullptr || at == nullptr || (frames > 0 && (x == nullptr || y == nullptr))) {
        return catenae_design::status_invalid_argument;
    }
    return catenae_design::dispatch<catenae_design::run_call>(format, sections, specs, at, count, ftz != 0, x, frames,
                                                              y);
}


/// catenae_design_svf_run from the states `start` (floating formats) or `start_fixed` (fixed
/// formats), each section's ic1 and ic2, or zero where null; a frame at a time, recording after
/// frames 0, `every`, 2 `every` and so on each section's two states into `states` or
/// `states_fixed` and the seven words its frame applied (the row, then a1 and a2) into `words`,
/// where each is not null.
CATENAE_DESIGN_EXPORT int catenae_design_svf_trace(int format, int sections, const catenae_design_svf_spec* specs,
                                                   const std::size_t* at, std::size_t count, int ftz,
                                                   const double* start, const std::int64_t* start_fixed,
                                                   const double* x, std::size_t frames, double* y, std::size_t every,
                                                   double* states, std::int64_t* states_fixed, double* words) {
    if (specs == nullptr || at == nullptr || (frames > 0 && (x == nullptr || y == nullptr))) {
        return catenae_design::status_invalid_argument;
    }
    return catenae_design::dispatch<catenae_design::trace_call>(format, sections, specs, at, count, ftz != 0, start,
                                                                start_fixed, x, frames, y, every, states, states_fixed,
                                                                words);
}


/// `a1` and `a2` of `n` rows' `g` and `k`, by the kernel's `svf_derived` in `format`'s words (a
/// fixed format's raw Q5.26 words in, Q1.30 out); `svf_half_damping` of them where the words
/// float, 0 where they are fixed; and `svf_damped`, 1 or 0.
CATENAE_DESIGN_EXPORT int catenae_design_svf_derive(int format, std::size_t n, const double* g, const double* k,
                                                    double* a1, double* a2, double* half, int* damped) {
    if (n > 0
        && (g == nullptr || k == nullptr || a1 == nullptr || a2 == nullptr || half == nullptr || damped == nullptr)) {
        return catenae_design::status_invalid_argument;
    }
    return catenae_design::dispatch<catenae_design::derive_call>(format, 1, n, g, k, a1, a2, half, damped);
}


/// The kernel's divisor of `n` pairs of Q5.26 words: 2^52 + g (g + k).
CATENAE_DESIGN_EXPORT void catenae_design_svf_divisor(std::size_t n, const std::int32_t* g, const std::int32_t* k,
                                                      std::uint64_t* d) {
    for (std::size_t i = 0; i < n; ++i) {
        d[i] = catenae::detail::svf_divisor(g[i], k[i]);
    }
}


/// The kernel's `a1` of `n` divisors, Q1.30: the quotient and one Newton step.
CATENAE_DESIGN_EXPORT void catenae_design_svf_reciprocal(std::size_t n, const std::uint64_t* d, std::uint32_t* a1) {
    for (std::size_t i = 0; i < n; ++i) {
        a1[i] = catenae::detail::svf_reciprocal(d[i]);
    }
}


/// The kernel's Newton step toward 2^82 / d from `r`, for `n` pairs.
CATENAE_DESIGN_EXPORT void catenae_design_svf_newton(std::size_t n, const std::uint32_t* r, const std::uint64_t* d,
                                                     std::uint32_t* out) {
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = catenae::detail::svf_newton(r[i], d[i]);
    }
}


/// The sizes, in bytes on this host, of `svf_design<S, Sections>`, of a mono `svf<S, 1, Sections>`
/// and of its state.
CATENAE_DESIGN_EXPORT int catenae_design_svf_sizes(int format, int sections, std::size_t* design, std::size_t* stage,
                                                   std::size_t* state) {
    if (design == nullptr || stage == nullptr || state == nullptr) {
        return catenae_design::status_invalid_argument;
    }
    return catenae_design::dispatch<catenae_design::sizes_call>(format, sections, *design, *stage, *state);
}


/// A fixed format's states: the bits of their word, the bits they hold below the sample's last,
/// and the limits of a state and of a joint in the format's full scales.
CATENAE_DESIGN_EXPORT int catenae_design_svf_layout(int format, int* state_bits, int* below, double* state_limit,
                                                    double* joint_limit) {
    if (state_bits == nullptr || below == nullptr || state_limit == nullptr || joint_limit == nullptr) {
        return catenae_design::status_invalid_argument;
    }
    return catenae_design::dispatch<catenae_design::layout_call>(format, 1, *state_bits, *below, *state_limit,
                                                                 *joint_limit);
}


/// `tan(pi f)` of `n` frequencies by one form in float, the frequency and pi rounded to float
/// first: the form design/svf.md sets aside. Not the library's.
CATENAE_DESIGN_EXPORT void catenae_design_svf_tan_float(std::size_t n, const double* f, double* g) {
    constexpr float pi = 3.14159265358979323846f;
    for (std::size_t i = 0; i < n; ++i) {
        g[i] = static_cast<double>(std::tan(pi * static_cast<float>(f[i])));
    }
}


/// The float transposed direct form II over the coefficients `b` (b0, b1, b2, a1, a2), run over
/// `frames` frames of `x`: the alternative design/svf.md measures. Not the library's.
CATENAE_DESIGN_EXPORT void catenae_design_svf_direct_form(const double* b, const double* x, std::size_t frames,
                                                          double* y) {
    catenae_design::direct_form(b, x, frames, y);
}


/// A float `biquad<float, 1, 1>` of the cookbook's low-pass at `from_f` and Q `q` over `frames`
/// frames of `x`, its design set to the low-pass at `to_f` before frame `change`: the stage
/// design/svf.md measures a redesign's transient beside, which steps. Not the svf.
CATENAE_DESIGN_EXPORT int catenae_design_svf_biquad_redesign(double from_f, double to_f, double q, std::size_t change,
                                                             const double* x, std::size_t frames, double* y) {
    if (frames > 0 && (x == nullptr || y == nullptr)) {
        return catenae_design::status_invalid_argument;
    }
    const auto a = catenae::biquad_design<float>::from_spec({catenae::biquad_response::lowpass, from_f, q, 0.0});
    const auto b = catenae::biquad_design<float>::from_spec({catenae::biquad_response::lowpass, to_f, q, 0.0});
    if (!a.has_value()) {
        return static_cast<int>(a.error());
    }
    if (!b.has_value()) {
        return static_cast<int>(b.error());
    }
    catenae::biquad<float, 1, 1>        stage(*a);
    catenae::biquad<float, 1, 1>::state st{};
    catenae::no_workspace               ws{};
    std::vector<float>                  in(frames);
    std::vector<float>                  out(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        in[i] = static_cast<float>(x[i]);
    }
    const std::size_t first = change < frames ? change : frames;
    static_cast<void>(
        stage.run(st, ws, catenae::span<const float>(in.data(), first), catenae::span<float>(out.data(), first)));
    stage.set_design(*b);
    static_cast<void>(stage.run(st, ws, catenae::span<const float>(in.data() + first, frames - first),
                                catenae::span<float>(out.data() + first, frames - first)));
    for (std::size_t i = 0; i < frames; ++i) {
        y[i] = static_cast<double>(out[i]);
    }
    return catenae_design::status_ok;
}


/// Makes the design `spec` asks for over the range [`lowest`, `highest`] in cycles per sample, in
/// `format` with `sections` sections.
CATENAE_DESIGN_EXPORT int catenae_design_svf_controlled_make(int format, int sections,
                                                             const catenae_design_svf_spec* spec, double lowest,
                                                             double highest, catenae_design_svf_controlled* out) {
    return catenae_design::dispatch<catenae_design::controlled_make_call>(format, sections, *spec, lowest, highest,
                                                                          *out);
}


/// Runs a mono controlled stage over `x` under `control`, its designs from the frames `at`.
CATENAE_DESIGN_EXPORT int catenae_design_svf_controlled_run(int format, int sections,
                                                            const catenae_design_svf_spec* specs, const double* lowest,
                                                            const double* highest, const std::size_t* at,
                                                            std::size_t count, const double* x, const double* control,
                                                            std::size_t frames, double* y, double* largest_state) {
    return catenae_design::dispatch<catenae_design::controlled_run_call>(format, sections, specs, lowest, highest, at,
                                                                         count, x, control, frames, y, largest_state);
}


/// The fit's `g` of `n` controls, fractions of Nyquist: in `float` or `double` of the value in
/// that type, and in fixed point of a q31 word, its `g` a Q5.26 word.
CATENAE_DESIGN_EXPORT int catenae_design_svf_fit(int format, std::size_t n, const double* control, double* g) {
    using kind = catenae_design::format;
    switch (static_cast<kind>(format)) {
    case kind::f32:
        for (std::size_t i = 0; i < n; ++i) {
            g[i] = static_cast<double>(catenae::detail::svf_fit_g(static_cast<float>(control[i])));
        }
        return catenae_design::status_ok;
    case kind::f64:
        for (std::size_t i = 0; i < n; ++i) {
            g[i] = catenae::detail::svf_fit_g(control[i]);
        }
        return catenae_design::status_ok;
    case kind::q15:
    case kind::q31:
    case kind::q4_27:
        for (std::size_t i = 0; i < n; ++i) {
            g[i] = static_cast<double>(catenae::detail::svf_fit_g_q26(static_cast<std::int32_t>(control[i])));
        }
        return catenae_design::status_ok;
    }
    return catenae_design::status_invalid_argument;
}
