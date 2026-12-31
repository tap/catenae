// Copyright 2026 Timothy Place
//
// mended.cpp: what a design states after the mend (or before it: the program builds over either tree),
// against the reader and against a dense search with it.
//   1 the stated nominal latency against the reading at the design's reference, bit for bit: a biquad's the
//     reading in double made a float, a state-variable design's the reading in its own real type;
//   2 the stated deviation against the largest departure over 512 points an octave of the tangent, 2^-24 to
//     2^24, in the band the same rule finds there (within 0.4921875 of the largest power gain, or everywhere);
//   3 the float residue against what a float stage's output holds after its exact tail under flush-to-zero.
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <xmmintrin.h>

#include "catenae/biquad.h"
#include "catenae/response.h"
using namespace catenae;

struct tally {
    int    designs = 0, equal = 0, missed = 0;
    double worst_nominal = 0, worst_missed = 0, worst_over = 0;
    char   at[160] = "", over_at[160] = "";
};

// The largest departure from `nominal` over the dense points, by the reader in double.
template <typename D>
double dense(const D& d, double nominal, bool everywhere) {
    constexpr int       per = 512;
    static std::vector<double> gain, delay;
    gain.clear();
    delay.clear();
    double most = 0;
    for (int i = -24 * per; i <= 24 * per; ++i) {
        const double t = std::exp2(static_cast<double>(i) / per);
        const double f = std::atan(t) / 3.141592653589793238462643383279502884;
        const auto   h = response_at(d, f);
        gain.push_back(h.re * h.re + h.im * h.im);
        delay.push_back(group_delay_at(d, f));
        most = std::fmax(most, gain.back());
    }
    double worst = 0;
    for (std::size_t i = 0; i < gain.size(); ++i) {
        if (everywhere || gain[i] >= 0.4921875 * most) {
            worst = std::fmax(worst, std::fabs(delay[i] - nominal));
        }
    }
    return worst;
}

template <typename D>
void one(tally& t, const D& d, double reference, bool everywhere, bool in_double, const char* what) {
    ++t.designs;
    const float read = in_double ? static_cast<float>(group_delay_at(d, reference))
                                 : static_cast<float>(group_delay_at(d, static_cast<float>(reference)));
    t.equal += read == d.latency().nominal;
    t.worst_nominal = std::fmax(t.worst_nominal, std::fabs(static_cast<double>(read) - static_cast<double>(d.latency().nominal))
                                                     / (1 + std::fabs(static_cast<double>(read))));
    const double searched = dense(d, static_cast<double>(d.latency().nominal), everywhere);
    const double stated   = static_cast<double>(d.latency().deviation);
    const double miss     = (searched - stated) / (1 + searched);
    if (miss > 1e-3) {
        ++t.missed;
    }
    if (miss > t.worst_missed) {
        t.worst_missed = miss;
        std::snprintf(t.at, sizeof t.at, "%s: stated %.6g, searched %.6g", what, stated, searched);
    }
    if ((stated - searched) / (1 + searched) > t.worst_over) {
        t.worst_over = (stated - searched) / (1 + searched);
        std::snprintf(t.over_at, sizeof t.over_at, "%s: stated %.6g, searched %.6g", what, stated, searched);
    }
}

void show(const char* name, const tally& t) {
    std::printf("%-22s %4d designs: nominal is the reading bit for bit in %4d, at most %.3g of 1 + |it| apart; the search finds "
                "more than the stated deviation by over 1e-3 of 1 + it in %4d, at most by %.3g (%s); the stated is above the "
                "search by at most %.3g (%s)\n",
                name, t.designs, t.equal, t.worst_nominal, t.missed, t.worst_missed, t.at, t.worst_over, t.over_at);
}

const double k_corners[] = {1.01e-5, 1.01e-4, 20.0 / 192000, 20.0 / 48000, 1e-3, 3e-3, 0.01, 0.03, 0.1, 0.2, 0.3, 0.4, 0.49};
const double k_qs[]      = {0.0625, 0.25, 0.5, 0.70710678118654752, 1, 2, 4, 8, 30, 90};

template <typename S>
void biquads(const char* name) {
    tally t, b;
    for (int r = 0; r < 9; ++r) {
        for (double fc : k_corners) {
            for (double q : k_qs) {
                const auto response = static_cast<biquad_response>(r);
                const auto d = biquad_design<S, 1>::from_spec(biquad_spec{}.with_response(response).with_frequency(fc).with_q(q).with_gain_db(6));
                if (!d) {
                    continue;
                }
                const bool band = response == biquad_response::bandpass_skirt || response == biquad_response::bandpass_peak;
                const double reference = response == biquad_response::highpass ? 0.5 : band ? fc : 0.0;
                const bool   everywhere = r >= 5; // the all-pass, the peaking section and the shelves
                char         what[80];
                std::snprintf(what, sizeof what, "r%d fc %g Q %g", r, fc, q);
                one(t, *d, reference, everywhere, true, what);
            }
        }
    }
    for (double fc : k_corners) {
        const auto b8 = butterworth_design<S, 8>::from_spec(butterworth_spec{fc});
        const auto b2 = butterworth_design<S, 2>::from_spec(butterworth_spec{fc});
        char       what[80];
        std::snprintf(what, sizeof what, "fc %g", fc);
        if (b8) {
            one(b, *b8, 0.0, false, true, what);
        }
        if (b2) {
            one(b, *b2, 0.0, false, true, what);
        }
    }
    char n[64];
    std::snprintf(n, sizeof n, "biquad %s", name);
    show(n, t);
    std::snprintf(n, sizeof n, "butterworth %s", name);
    show(n, b);
}

template <typename S, std::size_t K>
void svfs(const char* name) {
    using real = typename svf_spec<S>::real;
    tally t;
    for (int r = 0; r < 9; ++r) {
        for (double fc : k_corners) {
            for (double q : k_qs) {
                if (K > 1 && (q < 0.7 || q > 0.8)) {
                    continue;
                }
                const auto response = static_cast<svf_response>(r);
                const auto d = svf_design<S, K>::from_spec(
                    svf_spec<S>{}.with_response(response).with_frequency(static_cast<real>(fc)).with_q(static_cast<real>(q)).with_gain_db(6));
                if (!d) {
                    continue;
                }
                const double reference = response == svf_response::highpass ? 0.5
                                         : response == svf_response::bandpass ? static_cast<double>(static_cast<real>(fc)) : 0.0;
                const bool   everywhere = response == svf_response::allpass || response == svf_response::bell
                                        || response == svf_response::low_shelf || response == svf_response::high_shelf;
                char what[80];
                std::snprintf(what, sizeof what, "r%d fc %g Q %g", r, fc, q);
                one(t, *d, reference, everywhere, sizeof(real) == 8, what);
            }
        }
    }
    char n[64];
    std::snprintf(n, sizeof n, "svf x%zu %s", K, name);
    show(n, t);
}

// What a float cascade's output holds after its exact tail, in least normal values, under flush-to-zero.
template <std::size_t K>
double left(const biquad_design<float, K>& d) {
    const biquad<float, 1, K> stage{d};
    const std::size_t         len = d.tail_frames();
    double                    most = 0;
    std::mt19937              gen(7);
    std::uniform_real_distribution<float> u(-1, 1);
    for (int kind = 0; kind < 3; ++kind) {
        const std::size_t  lead = kind == 0 ? 1 : 4096;
        std::vector<float> x(lead + len + 20000, 0.0f);
        for (std::size_t n = 0; n < lead; ++n) {
            x[n] = kind == 0 ? 1.0f : kind == 1 ? ((n / 32) % 2 ? -1.0f : 1.0f) : u(gen);
        }
        typename biquad<float, 1, K>::state     st{};
        typename biquad<float, 1, K>::workspace ws{};
        stage_traits<biquad<float, 1, K>>::reset(stage, st);
        stage.run(st, ws, span<const float>(x.data(), x.size()), span<float>(x.data(), x.size()));
        for (std::size_t n = lead + len; n < x.size(); ++n) {
            most = std::fmax(most, std::fabs(static_cast<double>(x[n])));
        }
    }
    return most / static_cast<double>(std::numeric_limits<float>::min());
}

void residues() {
    std::mt19937                           gen(1);
    std::uniform_real_distribution<double> u(0, 1);
    for (int set = 0; set < 4; ++set) {
        int    ran = 0, over = 0, over256 = 0;
        double worst = 0, worst256 = 0, loosest = 0;
        for (int i = 0; i < (set == 3 ? 12 : 60); ++i) {
            double stated = 0, held = 0;
            if (set < 2) {
                const double lo = set == 0 ? 1.01e-4 : 0.3, hi = set == 0 ? 1e-3 : 0.4999;
                const auto d = biquad_design<float, 1>::from_spec(biquad_spec{}
                                                                     .with_response(static_cast<biquad_response>(i % 9))
                                                                     .with_frequency(lo * std::pow(hi / lo, u(gen)))
                                                                     .with_q(0.3 * std::pow(set == 0 ? 13.0 : 300.0, u(gen)))
                                                                     .with_gain_db(12 * (2 * u(gen) - 1)));
                if (!d || d->tail_frames() > 3000000) {
                    continue;
                }
                stated = static_cast<double>(d->flush_residue());
                held   = left(*d);
            }
            else if (set == 2) {
                const auto d = butterworth_design<float, 8>::from_spec(butterworth_spec{2e-3 * std::pow(0.4999 / 2e-3, u(gen))});
                if (!d || d->tail_frames() > 3000000) {
                    continue;
                }
                stated = static_cast<double>(d->flush_residue());
                held   = left(*d);
            }
            else {
                const double cuts[] = {0.001, 0.0003, 0.4999, 0.45, 0.002, 0.49, 0.499, 0.3, 0.1, 0.01, 0.005, 0.0005};
                const auto   d      = butterworth_design<float, 16>::from_spec(butterworth_spec{cuts[i]});
                if (!d || d->tail_frames() > 3000000) {
                    continue;
                }
                stated = static_cast<double>(d->flush_residue());
                held   = left(*d);
            }
            const double in_least = stated / static_cast<double>(std::numeric_limits<float>::min());
            ++ran;
            over += held > in_least;
            over256 += held > 256;
            worst    = std::fmax(worst, held / in_least);
            worst256 = std::fmax(worst256, held / 256);
            loosest  = std::fmax(loosest, in_least / std::fmax(held, 1.0));
        }
        const char* names[] = {"one section, 1e-4 to 1e-3 of the rate, Q 0.3 to 4", "one section, 0.3 to 0.4999, Q 0.3 to 90",
                               "Butterworth of order 8, 2e-3 to 0.4999", "Butterworth of order 16, twelve cutoffs"};
        std::printf("residue, float, %-50s %2d run: above the stated residue %2d (worst %.3g of it); above 256 least normal "
                    "values %2d (worst %.3g times); the stated is at most %.3g times what is held or 1\n",
                    names[set], ran, over, worst, over256, worst256, loosest);
    }
}

int main() {
    _mm_setcsr(_mm_getcsr() | 0x8040);
    {
        const auto d = *biquad_design<double, 1>::from_spec(biquad_spec{}.with_frequency(20.0 / 48000).with_q(0.70710678118654752));
        const auto p = *biquad_design<double, 1>::from_spec(
            biquad_spec{}.with_response(biquad_response::peaking).with_frequency(20.0 / 48000).with_q(4).with_gain_db(6));
        std::printf("a low-pass at 20 Hz of 48 kHz, Q 0.7071, double: deviation stated %.6g, searched %.6g; a peaking section "
                    "there, Q 4, +6 dB: stated %.6g, searched %.6g\n",
                    static_cast<double>(d.latency().deviation), dense(d, static_cast<double>(d.latency().nominal), false),
                    static_cast<double>(p.latency().deviation), dense(p, static_cast<double>(p.latency().nominal), true));
    }
    biquads<double>("double");
    biquads<float>("float");
    biquads<q31>("q31");
    biquads<q15>("q15");
    svfs<double, 1>("double");
    svfs<float, 1>("float");
    svfs<q31, 1>("q31");
    svfs<q15, 1>("q15");
    svfs<float, 4>("float");
    svfs<double, 4>("double");
    residues();
}
