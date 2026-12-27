/// @file chains.cpp
/// Throwaway (docs/sketches/yin): the detector alone, and the chains that put it near 12 kHz, as a
/// shared library `measure.py` calls. Each is the library's own chain over its public headers, run
/// in calls of the length asked for, every result kept.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <cstdint>
#include <memory>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/dc_blocker.h"
#include "catenae/iir_cascade.h"
#include "catenae/sanitize.h"
#include "catenae/tap.h"
#include "yin_sketch.h"

namespace {

    using catenae::span;

    /// What a run is asked for and what it says of itself.
    struct request {
        double        lowest;    ///< cycles per sample of the detector's input, 0 for the type's
        double        highest;   ///< the same
        double        threshold; ///< the spec's
        double        cutoff;    ///< the low-pass's, cycles per sample of the detector's input
        std::uint32_t call;      ///< frames a call
        double        nominal;   ///< out: the frames ahead of the detector, at its rate
        double        deviation; ///< out: and how far from them a frequency may be
        std::uint64_t memory;    ///< out: bytes, of the state alone for a detector alone
    };

    /// The detector's results as they come: two numbers each.
    template <typename Detector, typename S>
    struct keeper {
        S*            out;
        std::uint32_t kept = 0;

        void operator()(const Detector& detector, const typename Detector::state& st) {
            if (detector.results_ready(st) != kept) {
                out[2 * kept]     = detector.result(st)[0].period;
                out[2 * kept + 1] = detector.result(st)[0].aperiodicity;
                ++kept;
            }
        }
    };

    template <typename Detector, typename S>
    int run_alone(request& r, const S* x, std::size_t n, S* out) {
        const auto detector = Detector::from_spec(
            sketch::yin_spec<S>{static_cast<S>(r.lowest), static_cast<S>(r.highest), static_cast<S>(r.threshold)});
        if (!detector) {
            return -1;
        }
        const auto          st = std::make_unique<typename Detector::state>();
        keeper<Detector, S> keep{out};
        r.memory = sizeof(typename Detector::state);
        for (std::size_t i = 0; i + r.call <= n; i += r.call) {
            detector->analyze(*st, span<const S>(x + i, r.call));
            keep(*detector, *st);
        }
        return static_cast<int>(keep.kept);
    }

    template <typename Detector, typename Chain>
    int run_chain(const Chain& c, request& r, const float* x, std::size_t n, float* y, float* out) {
        const auto held = std::make_unique<catenae::memory_of<Chain>>();
        c.reset(held->state);
        r.nominal   = static_cast<double>(c.template latency_before<Detector>().nominal);
        r.deviation = static_cast<double>(c.template latency_before<Detector>().deviation);
        r.memory    = sizeof(*held);
        keeper<Detector, float> keep{out};
        std::size_t             written = 0;
        for (std::size_t i = 0; i + r.call <= n; i += r.call) {
            written += c.process(held->state, held->workspace, span<const float>(x + i, r.call),
                                 span<float>(y + written, c.max_outputs_for(r.call)));
            keep(catenae::stage<Detector>(c).analyzer(), Chain::template stage_state<Detector>(held->state));
        }
        return static_cast<int>(keep.kept);
    }

    /// `order` 0 is no low-pass; `sanitized` 0 no `sanitize`, and 2 a `dc_blocker` after it.
    template <typename Detector, std::size_t Factor>
    int run(int order, int sanitized, request& r, const float* x, std::size_t n, float* y, float* out) {
        const auto detector = Detector::from_spec(sketch::yin_spec<float>{
            static_cast<float>(r.lowest), static_cast<float>(r.highest), static_cast<float>(r.threshold)});
        const auto two      = catenae::butterworth_design<float, 2>::from_spec({r.cutoff});
        const auto four     = catenae::butterworth_design<float, 4>::from_spec({r.cutoff});
        if (!detector || !two || !four) {
            return -1;
        }
        const auto down = catenae::iir_down_by<float, 1, Factor, catenae::economy>{};
        const auto tap  = catenae::tap{*detector};
        if (sanitized == 0) {
            return run_chain<Detector>(down | catenae::butterworth<float, 1, 2>{*two} | tap, r, x, n, y, out);
        }
        if (sanitized == 2) {
            return run_chain<Detector>(catenae::sanitize<float, 1>{} | catenae::dc_blocker<float, 1>{} | down
                                           | catenae::butterworth<float, 1, 2>{*two} | tap,
                                       r, x, n, y, out);
        }
        const auto start = catenae::sanitize<float, 1>{} | down;
        switch (order) {
        case 0:
            return run_chain<Detector>(start | tap, r, x, n, y, out);
        case 2:
            return run_chain<Detector>(start | catenae::butterworth<float, 1, 2>{*two} | tap, r, x, n, y, out);
        default:
            return run_chain<Detector>(start | catenae::butterworth<float, 1, 4>{*four} | tap, r, x, n, y, out);
        }
    }

    using usual = sketch::yin<float, 1, 300, 120, 360>;
    using small = sketch::yin<float, 1, 219, 64, 256>; // 55 Hz and 256 frames of 48 kHz, by 4

} // namespace


extern "C" {

/// The usual detector behind a reduction by `factor`; the small one where `factor` is 104, by 4.
int yin_chain(int factor, int order, int sanitized, request* r, const float* x, std::size_t n, float* y, float* out) {
    switch (factor) {
    case 2:
        return run<usual, 2>(order, sanitized, *r, x, n, y, out);
    case 3:
        return run<usual, 3>(order, sanitized, *r, x, n, y, out);
    case 4:
        return run<usual, 4>(order, sanitized, *r, x, n, y, out);
    case 8:
        return run<usual, 8>(order, sanitized, *r, x, n, y, out);
    case 16:
        return run<usual, 16>(order, sanitized, *r, x, n, y, out);
    case 104:
        return run<small, 4>(order, sanitized, *r, x, n, y, out);
    default:
        return -2;
    }
}


/// The detector alone, in float and in double.
int yin_alone_f32(request* r, const float* x, std::size_t n, float* out) {
    return run_alone<usual, float>(*r, x, n, out);
}


int yin_alone_f64(request* r, const double* x, std::size_t n, double* out) {
    return run_alone<sketch::yin<double, 1, 300, 120, 360>, double>(*r, x, n, out);
}
}
