// Copyright 2026 Timothy Place
// The tails of an order asked in the spec of a larger type against the same order in its own type, over each
// format's whole range of corners (41, spaced by ratio, both responses, orders 1 to 8), in both families:
// whether both designers make or refuse the same, whether the exact and the practical tails are the same numbers,
// and, at six of the corners, what the stage's output is after each tail of silence that follows full-scale
// noise, with the largest state an idle section of the svf still holds at the exact tail.
//
//   ./build.sh TREE OUT/tails tails.cpp && OUT/tails > tails.txt
#include <cstring>
#include <utility>
#include "cuts_support.h"
using namespace cuts;

/// A stated residue as a double, read from its bits: under denormals-are-zero a subnormal float converts to 0.
static double residue_of(float r) {
    std::uint32_t b = 0;
    std::memcpy(&b, &r, sizeof b);
    return (b >> 23u) == 0 ? std::ldexp(double(b & 0x7fffffu), -149) : double(r);
}

struct tally {
    int made = 0, refused = 0, disagree = 0, exact_differs = 0, practical_differs = 0, past_residue = 0, checked = 0;
    int own_past_residue = 0, left_differs = 0;
    double exact_ratio = 0, practical_ratio = 0, worst_left = 0, practical_level = -999, idle_left = 0;
    std::size_t longest = 0;
};

/// The largest output over 4,096 frames after `tail` frames of silence that follow 16,384 of full-scale noise.
template <typename T, typename V, typename Peek>
double after(const T& stage, std::size_t tail, double one, Peek&& peek) {
    auto st = std::make_unique<typename T::state>();
    typename T::workspace w{};
    stage_traits<T>::reset(stage, *st);
    std::vector<V> x(4096), y(4096);
    lcg g;
    for (int c = 0; c < 4; ++c) {
        for (auto& v : x) {
            v = V(std::is_floating_point<V>::value ? g.next() : std::nearbyint(g.next() * (one - 1)));
        }
        stage.run(*st, w, span<const V>(x), span<V>(y));
    }
    std::fill(x.begin(), x.end(), V{});
    for (std::size_t left = tail; left > 0;) {
        const std::size_t n = std::min<std::size_t>(left, 4096);
        stage.run(*st, w, span<const V>(x.data(), n), span<V>(y.data(), n));
        left -= n;
    }
    peek(*st);
    stage.run(*st, w, span<const V>(x), span<V>(y));
    double m = 0;
    for (const V v : y) {
        m = std::max(m, std::fabs(double(v)) / one);
    }
    return m;
}

template <typename S, std::size_t N>
void order(tally& b, tally& v) {
    using V = storage_t<S>;
    constexpr std::size_t K = (N + 1) / 2;
    const double one = one_of<S>();
    const double lo_b = min_frequency<S>, hi_b = 0.5 - lo_b;
    const double lo_v = double(svf_min_frequency<S>), hi_v = double(svf_max_frequency<S>);
    for (int i = 0; i <= 40; ++i) {
        for (int hp = 0; hp < 2; ++hp) {
            const double fb = std::min(hi_b, std::max(lo_b, lo_b * std::pow(hi_b / lo_b, i / 40.0)));
            const double fv = std::min(hi_v, std::max(lo_v, lo_v * std::pow(hi_v / lo_v, i / 40.0)));
            const auto own = butterworth_design<S, N>::from_spec(bq(fb, hp, 0));
            const auto in8 = butterworth_design<S, 8>::from_spec(bq(fb, hp, N));
            if (own.has_value() != in8.has_value()) {
                ++b.disagree;
            }
            if (own && in8) {
                ++b.made;
                b.exact_differs += own->tail_frames() != in8->tail_frames();
                b.practical_differs += own->practical_tail_frames() != in8->practical_tail_frames();
                b.exact_ratio = std::max(b.exact_ratio, double(in8->tail_frames()) / double(own->tail_frames()));
                b.practical_ratio = std::max(
                    b.practical_ratio, double(in8->practical_tail_frames()) / double(own->practical_tail_frames()));
                b.longest = std::max(b.longest, in8->tail_frames());
                if (i % 8 == 0) {
                    ++b.checked;
                    const biquad<S, 1, 4> stage{*in8};
                    const auto none = [](const auto&) {};
                    const double m = after<biquad<S, 1, 4>, V>(stage, in8->tail_frames(), one, none);
                    const double mine = after<biquad<S, 1, K>, V>(biquad<S, 1, K>{*own}, own->tail_frames(), one, none);
                    b.left_differs += m != mine;
                    b.own_past_residue += mine > residue_of(own->flush_residue());
                    if (m > residue_of(in8->flush_residue())) {
                        ++b.past_residue;
                        b.worst_left = std::max(b.worst_left, m);
                    }
                    b.practical_level = std::max(
                        b.practical_level,
                        db(after<biquad<S, 1, 4>, V>(stage, in8->practical_tail_frames(), one, none)));
                }
            }
            else {
                ++b.refused;
            }
            const auto vown = svf_design<S, K>::from_spec(sv<S>(fv, hp, N));
            const auto vin4 = svf_design<S, 4>::from_spec(sv<S>(fv, hp, N));
            if (vown.has_value() != vin4.has_value()) {
                ++v.disagree;
            }
            if (vown && vin4) {
                ++v.made;
                v.exact_differs += vown->tail_frames() != vin4->tail_frames();
                v.practical_differs += vown->practical_tail_frames() != vin4->practical_tail_frames();
                v.exact_ratio = std::max(v.exact_ratio, double(vin4->tail_frames()) / double(vown->tail_frames()));
                v.practical_ratio = std::max(
                    v.practical_ratio, double(vin4->practical_tail_frames()) / double(vown->practical_tail_frames()));
                v.longest = std::max(v.longest, vin4->tail_frames());
                if (i % 8 == 0) {
                    ++v.checked;
                    const svf<S, 1, 4> stage{*vin4};
                    double idle = 0;
                    const double scale = std::is_floating_point<V>::value
                                             ? 1.0
                                             : std::ldexp(1.0, 8 * int(sizeof(detail::svf_state_t<S>)) - 1
                                                                   - detail::k_svf_headroom<detail::svf_state_t<S>>);
                    const auto peek = [&](const typename svf<S, 1, 4>::state& st) {
                        for (std::size_t s = K; s < 4; ++s) {
                            for (const auto ic : st.ic[0][s]) {
                                idle = std::max(idle, std::fabs(double(ic)) / scale);
                            }
                        }
                    };
                    const double m = after<svf<S, 1, 4>, V>(stage, vin4->tail_frames(), one, peek);
                    v.idle_left = std::max(v.idle_left, idle);
                    const double mine =
                        after<svf<S, 1, K>, V>(svf<S, 1, K>{*vown}, vown->tail_frames(), one, [](const auto&) {});
                    v.left_differs += m != mine;
                    v.own_past_residue += mine > residue_of(vown->flush_residue());
                    if (m > residue_of(vin4->flush_residue())) {
                        ++v.past_residue;
                        v.worst_left = std::max(v.worst_left, m);
                    }
                    v.practical_level = std::max(
                        v.practical_level,
                        db(after<svf<S, 1, 4>, V>(stage, vin4->practical_tail_frames(), one, [](const auto&) {})));
                }
            }
            else {
                ++v.refused;
            }
        }
    }
}

template <typename S>
void format(const char* name) {
    tally b, v;
    order<S, 1>(b, v);
    order<S, 2>(b, v);
    order<S, 3>(b, v);
    order<S, 4>(b, v);
    order<S, 5>(b, v);
    order<S, 6>(b, v);
    order<S, 7>(b, v);
    order<S, 8>(b, v);
    const auto line = [&](const char* family, const tally& t, bool idle) {
        std::printf("%-6s %-6s made %3d refused %3d, one made and the other refused %d; exact tail differs in %d "
                    "(largest ratio %.6f), practical in %d (%.6f); longest exact tail %zu frames; of %d run, %d past "
                    "the residue after the exact tail (largest %.3g) and %d in the type of its own sections, the "
                    "largest left differing between the two in %d; after the practical tail %.1f dBFS at most",
                    name, family, t.made, t.refused, t.disagree, t.exact_differs, t.exact_ratio, t.practical_differs,
                    t.practical_ratio, t.longest, t.checked, t.past_residue, t.worst_left, t.own_past_residue,
                    t.left_differs, t.practical_level);
        if (idle) {
            std::printf("; an idle section's state at the exact tail %.3g full scales at most", t.idle_left);
        }
        std::puts("");
    };
    line("biquad", b, false);
    line("svf", v, true);
}

int main() {
    flush_to_zero();
    std::puts("order N asked in the spec of the largest type (biquad: butterworth_design<S, 8>; svf: svf_design<S, 4>) "
              "against the type of N's own sections; 41 corners over the format's range, low-pass and high-pass, "
              "N 1 to 8: 656 designs a line");
    format<float>("float");
    format<double>("double");
    format<q15>("q15");
    format<q31>("q31");
    format<q4_27>("q4_27");
}
