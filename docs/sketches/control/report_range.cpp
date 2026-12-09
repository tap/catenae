/// @file report_range.cpp
/// What a design over a range reports (docs/design/control.md 6.7) against the library's own designs
/// at the corners inside the range: what the document quotes as `report_range`. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
//   build-control/report_range

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "catenae/svf_design.h"

namespace {

using design = catenae::svf_design<float, 1>;

design at(catenae::svf_response response, float q, float gain_db, float f) {
    return *design::make(catenae::svf_spec<float>{}.with_response(response).with_frequency(f).with_q(q).with_gain_db(gain_db));
}

/// The points a design over [low, high] reports over: its two ends, two to the octave below the
/// upper end, and a quarter of the rate where the range holds it.
std::vector<float> points(float low, float high) {
    std::vector<float> at_these = {low, high};
    for (int j = 1; high * std::pow(2.0f, -0.5f * static_cast<float>(j)) > low; ++j) {
        at_these.push_back(high * std::pow(2.0f, -0.5f * static_cast<float>(j)));
    }
    if (low < 0.25f && 0.25f < high) {
        at_these.push_back(0.25f);
    }
    return at_these;
}

void row(catenae::svf_response response, const char* name, float q, float gain_db, float low, float high, float own) {
    const design rest    = at(response, q, gain_db, own);
    const double nominal = static_cast<double>(rest.latency().nominal);
    // The deviation widened to a set of corners; the largest tails and residue over it.
    struct report {
        double      deviation = 0.0, residue = 0.0;
        std::size_t tail = 0, practical = 0;
    };
    const auto over = [&](const std::vector<float>& corners) {
        report r;
        for (const float f : corners) {
            const design d = at(response, q, gain_db, f);
            r.deviation    = std::fmax(r.deviation, std::fabs(static_cast<double>(d.latency().nominal) - nominal)
                                                        + static_cast<double>(d.latency().deviation));
            r.residue      = std::fmax(r.residue, static_cast<double>(d.flush_residue()));
            r.tail         = std::max(r.tail, d.tail_frames());
            r.practical    = std::max(r.practical, d.practical_tail_frames());
        }
        return r;
    };
    std::vector<float> dense;
    for (int i = 0; i <= 4000; ++i) {
        dense.push_back(low * std::pow(high / low, static_cast<float>(i) / 4000.0f));
    }
    const report ends = over({low, high}), reported = over(points(low, high)), needed = over(dense);
    std::printf("  %-10s Q %-6g %.3g to %.3g, its own corner %.3g: latency %.3f, deviation to the ends %.3f, to the points %.3f, "
                "needed %.3f (%.2f times the ends', %.2f the points'); tail %zu of %zu, practical %zu of %zu, residue %.3g of %.3g "
                "(%.2f)\n",
                name, static_cast<double>(q), static_cast<double>(low), static_cast<double>(high), static_cast<double>(own),
                nominal, ends.deviation, reported.deviation, needed.deviation, needed.deviation / ends.deviation,
                needed.deviation / reported.deviation, reported.tail, needed.tail, reported.practical, needed.practical,
                reported.residue, needed.residue, needed.residue / reported.residue);
}

} // namespace

int main() {
    std::printf("== report_range: float designs of one section; 'needed' is over 4,001 corners of the range, and 'the points' are\n"
                "   its two ends, two to the octave below the upper one, and a quarter of the rate where the range holds it\n");
    using r = catenae::svf_response;
    const struct {
        r           response;
        const char* name;
        float       gain_db;
    } responses[] = {{r::lowpass, "low-pass", 0.0f},     {r::highpass, "high-pass", 0.0f}, {r::bandpass, "band-pass", 0.0f},
                     {r::notch, "notch", 0.0f},          {r::allpass, "all-pass", 0.0f},   {r::peak, "peak", 0.0f},
                     {r::bell, "bell", 12.0f},           {r::low_shelf, "low shelf", 12.0f}, {r::high_shelf, "high shelf", 12.0f}};
    for (const auto& which : responses) {
        for (const float q : {0.7071f, 10.0f, 50.0f}) {
            row(which.response, which.name, q, which.gain_db, 0.1f, 0.4f, 0.1f);
        }
    }
    row(r::bandpass, "band-pass", 10.0f, 0.0f, 0.05f, 0.45f, 0.05f);
    row(r::bandpass, "band-pass", 10.0f, 0.0f, 0.05f, 0.45f, 0.25f);
    row(r::bandpass, "band-pass", 10.0f, 0.0f, 0.2f, 0.3f, 0.2f);
    row(r::bandpass, "band-pass", 10.0f, 0.0f, 0.001f, 0.1f, 0.01f);
    row(r::lowpass, "low-pass", 10.0f, 0.0f, 0.001f, 0.1f, 0.01f);
    row(r::lowpass, "low-pass", 0.5f, 0.0f, 0.2f, 0.3f, 0.2f);
    row(r::lowpass, "low-pass", 0.5f, 0.0f, 0.24f, 0.26f, 0.24f);
    row(r::lowpass, "low-pass", 0.5f, 0.0f, 0.1f, 0.24f, 0.1f);
    return 0;
}
