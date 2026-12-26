// Copyright 2026 Timothy Place

/// @file rest.cpp
/// @brief A crossover at rest: its bands at unequal gains at an odd order, its delay at Nyquist, a
/// constant and a quiet tone at low corners, what its sum and its states can come to, its residue, its
/// numbers over a range, the ramp's floor, and what a fixed-point designer that counts would run.
///
/// Throwaway (docs/sketches/multiband/audit).

#include <complex>
#include <cstring>
#include <limits>

#include "support.h"

namespace {

    using audit::k_pi;
    using audit::spread;

    double decibels(double ratio) {
        return 20.0 * std::log10(std::max(ratio, 1.0e-300));
    }


    template <typename S, std::size_t Bands, std::size_t Order>
    using still = sketch::crossover<S, 1, Bands, Order, sketch::redesign::steps>;


    /// A still crossover of corners in hertz at 48 kHz.
    template <typename S, std::size_t Bands, std::size_t Order>
    still<S, Bands, Order> at(const std::array<double, Bands - 1>& hz) {
        return still<S, Bands, Order>::from_spec(audit::spec_of<S>(hz, 48000.0)).value();
    }


    /// The bands' impulse responses, band b's frame n at `n * Bands + b`.
    template <std::size_t Bands, std::size_t Order>
    std::vector<double> impulse(const still<double, Bands, Order>& stage, std::size_t frames) {
        typename still<double, Bands, Order>::state state{};
        catenae::no_workspace                       none{};
        std::vector<double>                         in(frames, 0.0);
        std::vector<double>                         out(frames * Bands);
        in[0] = 1.0;
        stage.run(state, none, in, out);
        return out;
    }


    /// The range of the sum's level over frequency, the bands at 0 or 12 dB, or muted.
    template <std::size_t Bands, std::size_t Order>
    void gains(const std::array<double, Bands - 1>& hz) {
        const auto            h     = impulse<Bands, Order>(at<double, Bands, Order>(hz), 24000);
        constexpr std::size_t tones = 240;
        std::vector<std::array<std::complex<double>, Bands>> response(tones);
        for (std::size_t t = 0; t < tones; ++t) {
            const double w = 2.0 * k_pi * 20.0 * std::pow(23900.0 / 20.0, static_cast<double>(t) / 239.0) / 48000.0;
            for (std::size_t n = 0; n * Bands < h.size(); ++n) {
                const std::complex<double> turn = std::polar(1.0, -w * static_cast<double>(n));
                for (std::size_t b = 0; b < Bands; ++b) {
                    response[t][b] += h[n * Bands + b] * turn;
                }
            }
        }
        double low   = 1.0e9;
        double high  = -1.0e9;
        double muted = -1.0e9;
        for (std::size_t choice = 1; choice + 1 < (std::size_t{1} << Bands); ++choice) {
            for (const auto& at_tone : response) {
                std::complex<double> raised = 0.0;
                std::complex<double> gated  = 0.0;
                for (std::size_t b = 0; b < Bands; ++b) {
                    const bool on = (choice >> b & 1U) != 0;
                    raised += at_tone[b] * (on ? std::pow(10.0, 0.6) : 1.0);
                    gated += at_tone[b] * (on ? 1.0 : 0.0);
                }
                low   = std::min(low, decibels(std::abs(raised)));
                high  = std::max(high, decibels(std::abs(raised)));
                muted = std::max(muted, decibels(std::abs(gated)));
            }
        }
        std::printf(
            "  order %zu, %zu bands from %3.0f Hz an octave apart: the sum from %+6.2f to %+6.2f dB; some bands "
            "muted, up to %+5.2f dB\n",
            Order, Bands, hz[0], low, high, muted);
    }


    /// The sum's group delay at DC and at Nyquist, and its largest, from its impulse response.
    void delays(double hz) {
        const auto stage = at<double, 2, 4>({hz});
        const auto h     = impulse<2, 4>(stage, 4000);
        const auto delay = [&h](double w) {
            std::complex<double> sum     = 0.0;
            std::complex<double> weighed = 0.0;
            for (std::size_t n = 0; 2 * n < h.size(); ++n) {
                const std::complex<double> value =
                    (h[2 * n] + h[2 * n + 1]) * std::polar(1.0, -w * static_cast<double>(n));
                sum += value;
                weighed += static_cast<double>(n) * value;
            }
            return (weighed / sum).real();
        };
        double most = 0.0;
        for (int i = 0; i <= 400; ++i) {
            most = std::max(most, delay(k_pi * i / 400.0));
        }
        const auto latency = stage.latency();
        std::printf("  LR4 at %5.0f Hz: the sum's delay %.3f frames at DC, %.3f at Nyquist, at most %.3f; the design "
                    "states %.3f, deviation %.3f\n",
                    hz, delay(0.0), delay(k_pi), most, static_cast<double>(latency.nominal),
                    static_cast<double>(latency.deviation));
    }


    /// How far a constant of 1 and a tone of 20 Hz under half of full scale come out of the float sum.
    template <std::size_t Bands, std::size_t Order>
    void low_corners(const char* name, const std::array<double, Bands - 1>& hz) {
        const auto                                 stage = at<float, Bands, Order>(hz);
        typename still<float, Bands, Order>::state state{};
        catenae::no_workspace                      none{};
        std::vector<float>                         in(480, 1.0F);
        std::vector<float>                         out(480 * Bands);
        for (int call = 0; call < 1000; ++call) {
            stage.run(state, none, in, out);
        }
        double sum = 0.0;
        for (std::size_t b = 0; b < Bands; ++b) {
            sum += static_cast<double>(out[b]);
        }
        std::printf("  LR%-2zu %2zu bands, %-26s a constant's sum %.5f dB off\n", Order, Bands, name,
                    std::fabs(decibels(std::fabs(sum))));
    }


    template <std::size_t Bands, std::size_t Order>
    void quiet_tone(const char* name, const std::array<double, Bands - 1>& hz) {
        const auto                                 stage = at<float, Bands, Order>(hz);
        typename still<float, Bands, Order>::state state{};
        catenae::no_workspace                      none{};
        std::vector<float>                         in(2400);
        std::vector<float>                         out(2400 * Bands);
        std::complex<double>                       heard = 0.0;
        for (int call = 0; call < 500; ++call) {
            for (std::size_t n = 0; n < in.size(); ++n) {
                in[n] = static_cast<float>(0.5 + 1.0e-5 * std::sin(2.0 * k_pi * static_cast<double>(n) / 2400.0));
            }
            stage.run(state, none, in, out);
            for (std::size_t n = 0; call >= 400 && n < in.size(); ++n) {
                double sum = 0.0;
                for (std::size_t b = 0; b < Bands; ++b) {
                    sum += static_cast<double>(out[n * Bands + b]);
                }
                heard += sum * std::polar(1.0, -2.0 * k_pi * static_cast<double>(n) / 2400.0);
            }
        }
        std::printf("  LR%-2zu %2zu bands, %-26s 20 Hz at -100 dB on a constant of 0.5 comes out %.2f dB low\n", Order,
                    Bands, name, -decibels(std::abs(heard) / (100.0 * 1200.0) / 1.0e-5));
    }


    /// The largest the sum, a band and a state can be at rest under an input of at most 1: the sums of
    /// the impulse responses' magnitudes.
    template <std::size_t Bands, std::size_t Order>
    void headroom(const char* name, const std::array<double, Bands - 1>& hz, std::size_t frames) {
        using stage_type                = still<double, Bands, Order>;
        using state_type                = typename stage_type::state;
        const auto                stage = at<double, Bands, Order>(hz);
        constexpr std::size_t     held  = sizeof(state_type) / sizeof(double);
        state_type                state{};
        catenae::no_workspace     none{};
        std::array<double, held>  states{};
        std::array<double, held>  now{};
        std::array<double, Bands> bands{};
        std::array<double, Bands> out{};
        double                    sums = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const double in = n == 0 ? 1.0 : 0.0;
            stage.run(state, none, catenae::span<const double>(&in, 1), out);
            double sum = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                bands[b] += std::fabs(out[b]);
                sum += out[b];
            }
            sums += std::fabs(sum);
            std::memcpy(now.data(), &state, sizeof state);
            for (std::size_t i = 0; i < held; ++i) {
                states[i] += std::fabs(now[i]);
            }
        }
        std::printf("  LR%zu %2zu bands, %-30s sum %6.2f   band %5.2f   state %6.1f\n", Order, Bands, name, sums,
                    *std::max_element(bands.begin(), bands.end()), *std::max_element(states.begin(), states.end()));
    }


    /// What a `float` stage's bands rest at in silence, against the residue its design states.
    template <std::size_t Order>
    void residue(double hz) {
        const auto                             stage = at<float, 2, Order>({hz});
        typename still<float, 2, Order>::state state{};
        catenae::no_workspace                  none{};
        std::vector<float>                     in(480, 1.0F);
        std::vector<float>                     out(960);
        for (int call = 0; call < 40; ++call) {
            stage.run(state, none, in, out);
        }
        std::fill(in.begin(), in.end(), 0.0F);
        for (int call = 0; call < 2500; ++call) {
            stage.run(state, none, in, out);
        }
        double most = 0.0;
        for (const float v : out) {
            most = std::max(most, static_cast<double>(std::fabs(v)));
        }
        std::printf("  order %zu at %.1f Hz: %.4f of the residue its design states\n", Order, hz,
                    most / static_cast<double>(stage.flush_residue()));
    }


    /// Whether the numbers of a range's lowest corner hold every corner of the range.
    void numbers(double low, double high) {
        const auto lowest   = at<float, 2, 4>({low});
        double     tail     = 0.0;
        double     exact    = 0.0;
        double     settling = 0.0;
        double     apart    = 0.0;
        for (int i = 0; i <= 200; ++i) {
            const auto stage = at<float, 2, 4>({low * std::pow(high / low, i / 200.0)});
            tail             = std::max(tail, static_cast<double>(stage.practical_tail_frames())
                                                  / static_cast<double>(lowest.practical_tail_frames()));
            exact =
                std::max(exact, static_cast<double>(stage.tail_frames()) / static_cast<double>(lowest.tail_frames()));
            settling = std::max(settling, static_cast<double>(stage.flush_residue())
                                              / static_cast<double>(lowest.flush_residue()));
            apart    = std::max(apart, static_cast<double>(stage.latency().deviation)
                                           / static_cast<double>(lowest.latency().deviation));
        }
        std::printf(
            "  LR4 from %5.0f to %5.0f Hz, the largest over the lowest corner's: practical tail %.3f, exact tail "
            "%.3f, residue %.3f, deviation %.3f\n",
            low, high, tail, exact, settling, apart);
    }


    /// How many ramps have a first word under their lower end at the upper of two crossovers.
    void floors() {
        using filter = sketch::crossover<float, 1, 3, 4, sketch::redesign::ramps>::filter_type;
        int bound    = 0;
        int tried    = 0;
        for (const std::uint32_t length : {16777216U, 10000000U, 4194304U}) {
            for (const float top : {0.4999F, 0.499F, 0.49F}) {
                for (int i = 1; i < 400; ++i) {
                    sketch::crossover_spec<float, 3> a{};
                    sketch::crossover_spec<float, 3> b{};
                    a.frequency      = {1.0e-4F, 1.0e-4F * (1.0F + 0.01F * static_cast<float>(i))};
                    b.frequency      = {1.0e-4F, top};
                    const float now  = filter::from_spec(a).value().g()[1];
                    const float goal = filter::from_spec(b).value().g()[1];
                    const float step = (goal - now) / static_cast<float>(length);
                    ++tried;
                    bound += goal - step * static_cast<float>(length - 1) < now ? 1 : 0;
                }
            }
        }
        std::printf(
            "  the upper crossover from 10 Hz up: %d of %d ramps start under their lower end but for the floor\n",
            bound, tried);
    }


    /// The sections of a crossover's tree at an even order, by what each feeds.
    struct tree {
        std::size_t              side;
        std::size_t              pass;
        std::vector<std::size_t> after{};   // for each section, how many sections come after it
        std::size_t              longest{}; // the most sections a band passes

        tree(std::size_t order, std::size_t bands)
        : side(order / 2)
        , pass(order / 4) {
            walk(0, bands - 1, 0);
        }

        // Returns how many sections stand under the range.
        std::size_t walk(std::size_t lo, std::size_t hi, std::size_t depth) {
            longest = std::max(longest, depth);
            if (lo == hi) {
                return 0;
            }
            const std::size_t mid   = lo + (hi - lo - 1) / 2;
            const std::size_t low   = side - 1 + pass * (hi - mid - 1);
            const std::size_t high  = side - 1 + pass * (mid - lo);
            const std::size_t under = walk(lo, mid, depth + 1 + low);
            const std::size_t over  = walk(mid + 1, hi, depth + 1 + high);
            after.push_back(low + high + under + over);
            for (std::size_t i = 1; i <= low; ++i) {
                after.push_back(low - i + under);
            }
            for (std::size_t i = 1; i <= high; ++i) {
                after.push_back(high - i + over);
            }
            return 1 + low + high + under + over;
        }
    };


    /// The section-frames a designer runs that counts a crossover's sums of magnitudes, and bounds its
    /// residue from each of a section's three roundings (two at the first), over the practical tail; at
    /// the 205 instructions for three sections a frame that svf.md 10.11 counts on the M4F.
    template <std::size_t Bands, std::size_t Order>
    void counting(const char* name, const std::array<double, Bands - 1>& hz) {
        const tree  plan(Order, Bands);
        std::size_t total = plan.after.size();
        for (std::size_t i = 0; i < plan.after.size(); ++i) {
            total += (plan.after[i] == plan.after.size() - 1 ? 2 : 3) * (plan.after[i] + 1);
        }
        const std::size_t tail = at<double, Bands, Order>(hz).practical_tail_frames();
        std::printf(
            "  LR%zu %2zu bands, %-16s %2zu sections, %4zu section-frames a frame, a practical tail of %5zu frames: "
            "%.0f million instructions\n",
            Order, Bands, name, plan.after.size(), total, tail,
            static_cast<double>(total) * static_cast<double>(tail) * 205.0 / 3.0 / 1.0e6);
    }

} // namespace


int main() {
    audit::flush_to_zero();
    std::printf("A. Bands at 0 or 12 dB, every choice but all alike, or on or muted: the sum over 20 Hz to 23.9 kHz\n");
    gains<2, 1>({500.0});
    gains<3, 1>({500.0, 1000.0});
    gains<4, 1>({250.0, 500.0, 1000.0});
    gains<4, 3>({250.0, 500.0, 1000.0});
    gains<4, 5>({250.0, 500.0, 1000.0});
    gains<4, 2>({250.0, 500.0, 1000.0});
    gains<4, 4>({250.0, 500.0, 1000.0});

    std::printf("\nB. The sum's delay\n");
    delays(1000.0);
    delays(12000.0);
    delays(20000.0);

    std::printf("\nC. The float sum at low corners, by how many bands and where\n");
    low_corners<2, 4>("5 Hz", {5.0});
    low_corners<4, 4>("5, 5.2 and 5.4 Hz", {5.0, 5.2, 5.4});
    low_corners<10, 4>("thirds from 5 Hz", spread<9>(5.0, 5.0 * std::pow(2.0, 8.0 / 3.0)));
    low_corners<13, 4>("thirds from 5 Hz", spread<12>(5.0, 5.0 * std::pow(2.0, 11.0 / 3.0)));
    low_corners<2, 8>("5 Hz", {5.0});
    low_corners<10, 8>("thirds from 5 Hz", spread<9>(5.0, 5.0 * std::pow(2.0, 8.0 / 3.0)));
    low_corners<2, 16>("5 Hz", {5.0});
    low_corners<10, 16>("thirds from 5 Hz", spread<9>(5.0, 5.0 * std::pow(2.0, 8.0 / 3.0)));
    quiet_tone<4, 4>("100 to 8000 Hz, even in log", spread<3>(100.0, 8000.0));
    quiet_tone<4, 4>("100, 200 and 400 Hz", {100.0, 200.0, 400.0});
    quiet_tone<4, 4>("40, 400 and 4000 Hz", {40.0, 400.0, 4000.0});

    std::printf("\nD. The largest the bands' sum, a band and a state can be at rest, an input of at most 1\n");
    headroom<10, 8>("octaves from 44.7 Hz", spread<9>(44.668, 11220.185), 100000);
    headroom<10, 8>("5 Hz to 23.5 kHz, searched", {5.0, 20.0, 50.0, 167.0, 429.0, 823.0, 2571.0, 7027.0, 23500.0},
                    300000);
    headroom<11, 8>("5 Hz to 23.5 kHz, even in log", spread<10>(5.0, 23500.0), 300000);
    headroom<12, 8>("5 Hz to 23.5 kHz, even in log", spread<11>(5.0, 23500.0), 300000);
    headroom<13, 8>("20 Hz to 20 kHz, searched",
                    {20.0, 20.5, 81.0, 158.0, 244.0, 404.0, 702.0, 1214.0, 2008.0, 4298.0, 5351.0, 20000.0}, 100000);
    headroom<2, 8>("23519 Hz", {23519.0}, 20000);
    headroom<10, 8>("23515 to 23519 Hz", spread<9>(23515.0, 23519.0), 40000);
    headroom<13, 8>("23515 to 23519 Hz", spread<12>(23515.0, 23519.0), 40000);

    std::printf("\nE. What a float crossover rests at after a constant, 1.2 million frames of silence later\n");
    residue<1>(4.8);
    residue<4>(4.8);
    residue<8>(4.8);

    std::printf("\nF. The numbers of a table made once for a range\n");
    numbers(60.0, 2000.0);
    numbers(2000.0, 20000.0);
    numbers(10000.0, 20000.0);

    std::printf("\nG. The ramp's floor at a crossover that is not the lowest\n");
    floors();

    std::printf(
        "\nH. The sections a band passes at most: %zu at order 16 and 14 bands, the most a float design holds; %zu "
        "at LR8 and 16\n",
        tree(16, 14).longest, tree(8, 16).longest);

    std::printf("\nI. A fixed-point designer that counts as svf's does, on the M4F\n");
    counting<4, 4>("100 to 10000 Hz", spread<3>(100.0, 10000.0));
    counting<4, 8>("100 to 10000 Hz", spread<3>(100.0, 10000.0));
    counting<10, 8>("octaves", spread<9>(44.668, 11220.185));
    return 0;
}
