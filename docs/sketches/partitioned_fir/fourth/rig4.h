// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): what the checks share: a design with the table
// it views, a state run in storage of the test's own, and the verdicts.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_RIG4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_RIG4_H

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

#include "model4.h"
#include "partitioned_fir_sketch4.h"

namespace rig {

    inline bool g_ok = true; ///< no verdict has been FAIL

    inline void verdict(bool ok, const char* what) {
        std::printf("%s: %s\n\n", ok ? "PASS" : "FAIL", what);
        std::fflush(stdout);
        g_ok = g_ok && ok;
    }

    inline double db(long double ratio) {
        return ratio > 0.0L ? static_cast<double>(20.0L * std::log10(ratio)) : -999.0;
    }

    template <typename T>
    const char* type_name() {
        return sizeof(T) == sizeof(float) ? "float" : "double";
    }

    /// The values whose bits differ.
    template <typename T>
    std::size_t unlike(const T* a, const T* b, std::size_t n) {
        std::size_t c = 0;
        for (std::size_t k = 0; k < n; ++k) {
            c += std::memcmp(a + k, b + k, sizeof(T)) != 0 ? 1u : 0u;
        }
        return c;
    }

    /// A design and its table; `most_taps` the longest response its states are bound for.
    template <typename Stage>
    struct held_design {
        using T           = typename Stage::value_type;
        using bin         = typename Stage::bin_type;
        using design_type = typename Stage::design_type;

        std::vector<bin>             table;
        std::unique_ptr<design_type> design;

        held_design(const model::matrix<T>& h, std::size_t most_taps) {
            typename design_type::spec_type             spec{};
            std::array<std::size_t, design_type::paths> taps{};
            for (std::size_t path = 0; path < h.size(); ++path) {
                spec.responses[path] = catenae::span<const T>(h[path]);
                taps[path]           = h[path].size();
            }
            spec.longest_taps = most_taps;
            table.resize(design_type::table_size_for(taps) + 1); // never empty: designs differ
            const auto made = design_type::from_spec(spec, catenae::span<bin>(table));
            if (!made.has_value()) {
                std::printf("a design was refused: %s\n", catenae::status_words(made.error()));
                std::exit(2);
            }
            design = std::make_unique<design_type>(*made);
        }

        void poison() {
            for (bin& v : table) {
                v.re = std::numeric_limits<T>::quiet_NaN();
                v.im = v.re;
            }
        }
    };

    /// A stage and one state, all of whose storage held something else before its reset.
    template <typename Stage>
    struct runner {
        using T = typename Stage::value_type;

        Stage                                  stage;
        std::unique_ptr<typename Stage::state> state = std::make_unique<typename Stage::state>();
        std::unique_ptr<typename Stage::workspace> ws =
            std::make_unique<typename Stage::workspace>();
        std::vector<typename Stage::backing_value> ring;

        explicit runner(const typename Stage::design_type& d)
        : stage(d)
        , ring(stage.backing_size()) {
            std::memset(static_cast<void*>(state.get()), 0x5A, sizeof(typename Stage::state));
            std::memset(static_cast<void*>(ws.get()), 0xFF, sizeof(typename Stage::workspace));
            std::memset(static_cast<void*>(ring.data()), 0xFF, ring.size() * sizeof ring[0]);
            reset();
        }

        void reset() {
            stage.reset(*state, catenae::span<typename Stage::backing_value>(ring));
        }

        /// One call, its output appended.
        void run(const T* in, std::size_t frames, std::vector<T>& out) {
            const std::size_t made = Stage::outputs_for(*state, frames) * Stage::outputs;
            const std::size_t at   = out.size();
            out.resize(at + made);
            const std::size_t written =
                stage.run(*state, *ws, catenae::span<const T>(in, frames * Stage::inputs),
                          catenae::span<T>(out.data() + at, made));
            if (written * Stage::outputs != made) {
                std::printf("a call wrote another count than outputs_for()\n");
                std::exit(2);
            }
        }
    };

    /// The whole input in one call through a state at rest.
    template <typename Stage>
    std::vector<typename Stage::value_type>
    through(const typename Stage::design_type&             d,
            const std::vector<typename Stage::value_type>& in) {
        runner<Stage>                           r(d);
        std::vector<typename Stage::value_type> out;
        r.run(in.data(), in.size() / Stage::inputs, out);
        return out;
    }

    /// The largest error against long double, dB re the reference's peak; 999 for one not finite.
    template <typename T>
    double worst_db(const T* y, const std::vector<long double>& ref) {
        long double e = 0.0L;
        long double p = 0.0L;
        for (std::size_t n = 0; n < ref.size(); ++n) {
            if (!sketch4::parts::is_finite(y[n])) {
                return 999.0;
            }
            e = std::max(e, std::fabs(static_cast<long double>(y[n]) - ref[n]));
            p = std::max(p, std::fabs(ref[n]));
        }
        return p > 0.0L ? db(e / p) : (e > 0.0L ? 999.0 : -999.0);
    }

} // namespace rig

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_RIG4_H
