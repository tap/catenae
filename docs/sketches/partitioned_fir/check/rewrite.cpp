// Copyright 2026 Timothy Place
//
// An independent checker's smallest case of a table written again in place: mono, four
// partitions, Hop 64, calls of 8 frames. 40 frames into hop 5 the configuration's own table A is
// written again in place and its design set again, as the second README's rule asks; then, by
// the case, a design B of another table is set with no call between. Every hop against my
// convolver (myconv.h): hops 0 to 4 are A's first values; hop 5 is A's new values (cases 1, 2),
// or the fade from A's new values to B (cases 3, 4, 5), and the hops after are B's.

#include <cstdio>
#include <memory>
#include <vector>

#include "myconv.h"
#include "partitioned_fir_sketch2.h"

namespace {

    constexpr std::size_t k_hop = 64;

    using bin_t = mine::bin<float>;

    std::vector<float> taps_of(std::uint64_t seed) {
        mine::numbers      from(seed);
        std::vector<float> t(4 * k_hop);
        double             level = 0.3;
        for (float& v : t) {
            v = static_cast<float>(from.sample() * level);
            level *= 0.99;
        }
        return t;
    }

    template <std::size_t Spread, sketch2::exchange X>
    void run_case(int which) {
        using stage_t  = sketch2::partitioned_fir<float, 1, 1, k_hop, Spread, X>;
        using design_t = typename stage_t::design_type;
        const std::size_t  bins = 4 * (k_hop + 1);
        std::vector<bin_t> table_a(bins), table_b(bins);
        auto make = [](std::vector<bin_t>& table, const std::vector<float>& taps) {
            const auto spec = typename stage_t::spec_type{}.with_most_partitions(4).with_response(0, 0, taps);
            return *design_t::from_spec(spec, catenae::span<bin_t>(table.data(), table.size()),
                                        catenae::span<typename design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
        };
        const std::vector<float> a1 = taps_of(1), a2 = taps_of(2), b = taps_of(3);
        const design_t           design_a = make(table_a, a1);
        const design_t           design_b = make(table_b, b);
        const auto ref_a1 = mine::design_of<float, 1, 1, k_hop>({a1}, false);
        const auto ref_a2 = mine::design_of<float, 1, 1, k_hop>({a2}, false);
        const auto ref_b  = mine::design_of<float, 1, 1, k_hop>({b}, false);

        stage_t            stage(design_a);
        std::vector<bin_t> ring(stage_t::backing_size_for(4));
        auto               st = std::make_unique<typename stage_t::state>();
        auto               ws = std::make_unique<typename stage_t::workspace>();
        stage.reset(*st, catenae::span<bin_t>(ring.data(), ring.size()));

        const std::size_t  hops = 9;
        std::vector<float> in(hops * k_hop), got, want(hops * k_hop);
        mine::numbers      from(9);
        for (float& v : in) {
            v = static_cast<float>(from.sample() * 0.5);
        }
        const std::size_t when = 5 * k_hop + 40;
        for (std::size_t at = 0; at < in.size(); at += 8) {
            if (at == when) {
                switch (which) {
                    case 1: // A written again in place and set again
                        make(table_a, a2);
                        stage.set_design(design_a);
                        break;
                    case 2: // the second README's finding 27: B set, A written again in place and set again
                        stage.set_design(design_b);
                        make(table_a, a2);
                        stage.set_design(design_a);
                        break;
                    case 3: // A written again in place and set again; then B set, no call between
                        make(table_a, a2);
                        stage.set_design(design_a);
                        stage.set_design(design_b);
                        break;
                    case 4: { // the same with a call of no frame between
                        make(table_a, a2);
                        stage.set_design(design_a);
                        float none = 0.0f;
                        static_cast<void>(stage.run(*st, *ws, catenae::span<const float>(&none, std::size_t{0}),
                                                    catenae::span<float>(&none, std::size_t{0})));
                        stage.set_design(design_b);
                        break;
                    }
                    default: // B set, A written again in place, A set, B set: B's is the configuration's
                        stage.set_design(design_b);
                        make(table_a, a2);
                        stage.set_design(design_a);
                        stage.set_design(design_b);
                        break;
                }
            }
            float             out[k_hop];
            const std::size_t room    = stage_t::outputs_for(*st, 8);
            const std::size_t written = stage.run(*st, *ws, catenae::span<const float>(in.data() + at, 8),
                                                  catenae::span<float>(out, room));
            got.insert(got.end(), out, out + written);
        }
        mine::convolver<float, 1, 1, k_hop> conv(4);
        const bool to_b  = which >= 3;
        const bool fades = X == sketch2::exchange::fade;
        for (std::size_t h = 0; h < hops; ++h) {
            conv.push(in.data() + h * k_hop);
            float* const to = want.data() + h * k_hop;
            if (h < 5) {
                conv.sum(ref_a1, to);
            }
            else if (h == 5 && to_b && fades) {
                float now[k_hop];
                conv.sum(ref_a2, to);
                conv.sum(ref_b, now);
                mine::fade(to, now, k_hop, 1);
            }
            else {
                conv.sum(to_b ? ref_b : ref_a2, to);
            }
        }
        std::size_t differ[9] = {};
        float       worst     = 0.0f;
        for (std::size_t k = 0; k < want.size() && k < got.size(); ++k) {
            if (!mine::same_bits(got[k], want[k])) {
                ++differ[k / k_hop];
                worst = std::max(worst, std::fabs(got[k] - want[k]));
            }
        }
        float peak = 0.0f;
        for (const float v : want) {
            peak = std::max(peak, std::fabs(v));
        }
        std::printf("  case %d, Spread %2zu, %s: values of hops 0 to 8 that differ: %zu %zu %zu %zu %zu %zu %zu %zu %zu", which, Spread,
                    fades ? "fade" : "step", differ[0], differ[1], differ[2], differ[3], differ[4], differ[5], differ[6], differ[7],
                    differ[8]);
        if (worst > 0.0f) {
            std::printf("; the largest difference %.1f dB re the output's peak", 20.0 * std::log10(static_cast<double>(worst / peak)));
        }
        std::printf("\n");
    }

} // namespace

int main() {
    using sketch2::exchange;
    for (int which = 1; which <= 5; ++which) {
        std::printf("Case %d: %s\n", which,
                    which == 1 ? "A written again in place and set again"
                    : which == 2 ? "B set, A written again in place and set again, no call between (the second README's finding 27)"
                    : which == 3 ? "A written again in place and set again, then B set, no call between"
                    : which == 4 ? "A written again in place and set again, a call of no frame, then B set"
                                 : "B set, A written again in place and set again, then B set, no call between");
        run_case<0, exchange::step>(which);
        run_case<32, exchange::step>(which);
        run_case<0, exchange::fade>(which);
        run_case<1, exchange::fade>(which);
        run_case<32, exchange::fade>(which);
        run_case<63, exchange::fade>(which);
        run_case<64, exchange::fade>(which);
    }
    return 0;
}
