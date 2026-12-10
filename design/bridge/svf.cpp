/// @file svf.cpp
/// @brief The design bridge's state-variable filter: designs made by `svf_design::make()` in any
/// format and section count, a stage run over a signal with its design changed at given frames,
/// and the kernel's own pieces, for design/svf.md.
///
/// Samples cross as doubles: a float's or a double's value, or a fixed-point format's raw word
/// (an int16 or an int32), which a double holds exactly. A status is 0 for success, or
/// `catenae::status`'s number.
//
// Copyright 2026 Timothy Place

#include "catenae/svf.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "bridge.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/sample_format.h"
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


CATENAE_DESIGN_EXPORT int catenae_design_svf_make(int format, int sections, const catenae_design_svf_spec* spec,
                                                  catenae_design_svf_made* out);
CATENAE_DESIGN_EXPORT int catenae_design_svf_run(int format, int sections, const catenae_design_svf_spec* specs,
                                                 const std::size_t* at, std::size_t count, int ftz, const double* x,
                                                 std::size_t frames, double* y);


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
            const auto made = catenae::svf_design<S, Sections>::make(spec_of<S>(in));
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
            designs.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                if (!valid(specs[i]) || (i > 0 && at[i] < at[i - 1])) {
                    return status_invalid_argument;
                }
                const auto made = design_t::make(spec_of<S>(specs[i]));
                if (!made) {
                    return static_cast<int>(made.error());
                }
                designs.push_back(*made);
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
