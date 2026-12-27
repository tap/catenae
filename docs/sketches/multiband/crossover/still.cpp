// Copyright 2026 Timothy Place

/// @file still.cpp
/// @brief A crossover that stands still, over the whole range of corners it takes: its bands at unequal
/// gains by order, its delay, what `float` loses at low corners and near the highest, the headroom its
/// bands and its memory take, what it rests at, and one set of numbers for a range of corners.
///
/// Throwaway (docs/sketches/multiband). At 48 kHz, subnormals flushed. Every figure is of the stage run,
/// but for D's in `double`, which are sums of the magnitudes of its impulse responses.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "sketch/crossover.h"

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace {

    using sketch::crossover;
    using sketch::redesign;

    constexpr double k_pi   = 3.14159265358979323846;
    constexpr double k_rate = 48000.0;

    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    double decibels(double ratio) {
        return 20.0 * std::log10(std::max(ratio, 1.0e-300));
    }


    template <typename S, std::size_t Bands, std::size_t Order>
    using still = crossover<S, 1, Bands, Order, redesign::steps>;

    template <std::size_t Bands>
    using hertz = std::array<double, Bands - 1>;


    /// A crossover of corners in hertz; the program stops where one is refused.
    template <typename S, std::size_t Bands, std::size_t Order>
    still<S, Bands, Order> at(const std::array<double, Bands - 1>& hz) {
        sketch::crossover_spec<S, Bands> spec{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            spec.frequency[i] = static_cast<S>(hz[i] / k_rate);
        }
        const auto made = still<S, Bands, Order>::from_spec(spec);
        if (!made) {
            std::printf("a design was refused\n");
            std::exit(1);
        }
        return *made;
    }

    template <std::size_t Bands>
    hertz<Bands> spread(double low, double high) {
        hertz<Bands> hz{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            hz[i] =
                Bands == 2 ? low : low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(Bands - 2));
        }
        return hz;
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


    // --- A. Bands at unequal gains -------------------------------------------------------------------

    template <std::size_t Bands, std::size_t Order>
    void gains(const hertz<Bands>& hz) {
        const auto            h     = impulse<Bands, Order>(at<double, Bands, Order>(hz), 24000);
        constexpr std::size_t tones = 240;
        std::vector<std::array<std::complex<double>, Bands>> response(tones);
        for (std::size_t t = 0; t < tones; ++t) {
            const double w = 2.0 * k_pi * 20.0 * std::pow(23900.0 / 20.0, static_cast<double>(t) / 239.0) / k_rate;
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
            "   order %2lu, %lu bands from %3.0f Hz an octave apart: %+6.2f to %+6.2f dB; some muted, to %+5.2f dB\n",
            count(Order), count(Bands), hz[0], low, high, muted);
        std::fflush(stdout);
    }

    template <std::size_t Order>
    void gains_of() {
        gains<2, Order>({500.0});
        gains<3, Order>({500.0, 1000.0});
        gains<4, Order>({250.0, 500.0, 1000.0});
    }

    void section_a() {
        std::printf("A. The sum over 240 tones from 20 Hz to 23.9 kHz, each band at 0 or 12 dB, every choice but all\n"
                    "   alike; and with some bands muted and the rest at 0 dB\n\n");
        gains_of<1>();
        gains_of<2>();
        gains_of<3>();
        gains_of<4>();
        gains_of<5>();
        gains_of<6>();
        gains_of<7>();
        gains_of<8>();
        gains_of<9>();
        gains_of<15>();
        std::printf("\n");
    }


    // --- B. The sum's delay --------------------------------------------------------------------------

    template <std::size_t Order>
    void delays(double hz) {
        const auto stage = at<double, 2, Order>({hz});
        const auto h     = impulse<2, Order>(stage, 1000 + static_cast<std::size_t>(20.0 * k_rate / hz));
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
        std::printf(
            "   LR%lu at %5.0f Hz: %8.3f frames at DC, %8.3f at Nyquist, at most %8.3f; the design's %8.3f, its deviation "
            "%8.3f\n",
            count(Order), hz, delay(0.0), delay(k_pi), most, static_cast<double>(latency.nominal),
            static_cast<double>(latency.deviation));
    }

    void section_b() {
        std::printf("B. The delay of two bands' sum, at 401 tones from DC to Nyquist, and what the design states\n\n");
        for (const double hz : {200.0, 1000.0, 5000.0, 10000.0, 12000.0, 15000.0, 20000.0, 23000.0, 23520.0}) {
            delays<4>(hz);
        }
        for (const double hz : {200.0, 1000.0, 5000.0, 10000.0, 12000.0, 15000.0, 20000.0, 23000.0, 23520.0}) {
            delays<8>(hz);
        }
        std::printf("\n");
    }


    // --- C. `float` at low corners --------------------------------------------------------------------

    template <std::size_t Bands, std::size_t Order>
    void constant(const char* name, const hertz<Bands>& hz) {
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
        std::printf("   LR%-2lu %2lu bands, %-28s the sum of a constant is %8.5f dB\n", count(Order), count(Bands),
                    name, decibels(std::fabs(sum)));
    }

    template <std::size_t Bands, std::size_t Order>
    void quiet_tone(const char* name, const hertz<Bands>& hz) {
        const auto                                 stage = at<float, Bands, Order>(hz);
        typename still<float, Bands, Order>::state state{};
        catenae::no_workspace                      none{};
        std::vector<float>                         in(2400);
        std::vector<float>                         out(2400 * Bands);
        std::complex<double>                       heard = 0.0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = static_cast<float>(0.5 + 1.0e-5 * std::sin(2.0 * k_pi * static_cast<double>(n) / 2400.0));
        }
        for (int call = 0; call < 500; ++call) {
            stage.run(state, none, in, out);
            for (std::size_t n = 0; call >= 400 && n < in.size(); ++n) {
                double sum = 0.0;
                for (std::size_t b = 0; b < Bands; ++b) {
                    sum += static_cast<double>(out[n * Bands + b]);
                }
                heard += sum * std::polar(1.0, -2.0 * k_pi * static_cast<double>(n) / 2400.0);
            }
        }
        std::printf("   LR%-2lu %2lu bands, %-28s 20 Hz at -100 dB on a constant of 0.5 is %6.2f dB low\n",
                    count(Order), count(Bands), name, -decibels(std::abs(heard) / (100.0 * 1200.0) / 1.0e-5));
    }

    void section_c() {
        std::printf(
            "C. `float` at low corners: what a constant's sum comes to, 480,000 frames on, and a quiet tone of 20\n"
            "   Hz on a constant of 0.5, over its last 100 periods\n\n");
        const double third = std::exp2(1.0 / 3.0);
        constant<2, 4>("5 Hz", {5.0});
        constant<4, 4>("5, 5.2 and 5.4 Hz", {5.0, 5.2, 5.4});
        constant<10, 4>("thirds of an octave from 5 Hz", spread<10>(5.0, 5.0 * std::pow(third, 8.0)));
        constant<13, 4>("thirds of an octave from 5 Hz", spread<13>(5.0, 5.0 * std::pow(third, 11.0)));
        constant<16, 4>("thirds of an octave from 5 Hz", spread<16>(5.0, 5.0 * std::pow(third, 14.0)));
        constant<10, 4>("octaves from 31.5 Hz", spread<10>(31.5, 31.5 * 256.0));
        constant<2, 8>("5 Hz", {5.0});
        constant<10, 8>("thirds of an octave from 5 Hz", spread<10>(5.0, 5.0 * std::pow(third, 8.0)));
        constant<2, 16>("5 Hz", {5.0});
        constant<10, 16>("thirds of an octave from 5 Hz", spread<10>(5.0, 5.0 * std::pow(third, 8.0)));
        quiet_tone<2, 4>("100 Hz", {100.0});
        quiet_tone<2, 4>("1000 Hz", {1000.0});
        quiet_tone<4, 4>("100, 894 and 8000 Hz", spread<4>(100.0, 8000.0));
        quiet_tone<4, 4>("100, 200 and 400 Hz", {100.0, 200.0, 400.0});
        quiet_tone<4, 4>("40, 400 and 4000 Hz", {40.0, 400.0, 4000.0});
        std::printf("\n");
    }


    // --- D. Headroom at rest -------------------------------------------------------------------------

    template <std::size_t Bands, std::size_t Order>
    void headroom(const char* name, const hertz<Bands>& hz) {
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
        double                    most = 0.0;
        std::size_t               n    = 0;
        for (; n < 4000000; ++n) {
            const double in = n == 0 ? 1.0 : 0.0;
            stage.run(state, none, catenae::span<const double>(&in, 1), out);
            double sum = 0.0;
            for (std::size_t b = 0; b < Bands; ++b) {
                bands[b] += std::fabs(out[b]);
                sum += out[b];
            }
            sums += std::fabs(sum);
            std::memcpy(now.data(), &state, sizeof state);
            double size = 0.0;
            for (std::size_t i = 0; i < held; ++i) {
                states[i] += std::fabs(now[i]);
                size = std::max(size, std::fabs(now[i]));
            }
            most = std::max(most, size);
            if (size < 1.0e-9 * most) {
                break;
            }
        }
        std::printf("   LR%lu %2lu bands, %-30s sum %6.2f   band %5.2f   memory %6.1f\n", count(Order), count(Bands),
                    name, sums, *std::max_element(bands.begin(), bands.end()),
                    *std::max_element(states.begin(), states.end()));
        std::fflush(stdout);
    }

    void section_d() {
        std::printf("D. The largest the bands' sum, a band and a value of the memory can be at rest under any input\n"
                    "   within full scale, followed until the memory is 1e-9 of its largest\n\n");
        headroom<2, 4>("1000 Hz", {1000.0});
        headroom<2, 4>("23520 Hz", {23520.0});
        headroom<2, 8>("1000 Hz", {1000.0});
        headroom<2, 8>("23000 Hz", {23000.0});
        headroom<2, 8>("23520 Hz", {23520.0});
        headroom<10, 4>("octaves from 44.7 Hz", spread<10>(44.668, 11220.185));
        headroom<10, 8>("octaves from 44.7 Hz", spread<10>(44.668, 11220.185));
        headroom<9, 8>("5 Hz to 23.5 kHz, even in log", spread<9>(5.0, 23500.0));
        headroom<10, 8>("5 Hz to 23.5 kHz, even in log", spread<10>(5.0, 23500.0));
        headroom<10, 8>("5 Hz to 23.5 kHz, uneven", {5.0, 20.0, 50.0, 167.0, 429.0, 823.0, 2571.0, 7027.0, 23500.0});
        headroom<11, 8>("5 Hz to 23.5 kHz, even in log", spread<11>(5.0, 23500.0));
        headroom<12, 8>("5 Hz to 23.5 kHz, even in log", spread<12>(5.0, 23500.0));
        headroom<13, 8>("20 Hz to 20 kHz, uneven",
                        {20.0, 20.5, 81.0, 158.0, 244.0, 404.0, 702.0, 1214.0, 2008.0, 4298.0, 5351.0, 20000.0});
        headroom<10, 8>("23515 to 23520 Hz", spread<10>(23515.0, 23520.0));
        headroom<13, 8>("23515 to 23520 Hz", spread<13>(23515.0, 23520.0));
        std::printf("\n");
    }


    // --- E. Rest --------------------------------------------------------------------------------------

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
        std::printf("   order %lu at %7.1f Hz: %.4f of the residue its design states\n", count(Order), hz,
                    stage.flush_residue() > 0.0F ? most / static_cast<double>(stage.flush_residue()) : 0.0);
    }

    void section_e() {
        std::printf(
            "E. What a `float` crossover of two bands rests at after a constant, 1.2 million frames of silence later\n\n");
        for (const double hz : {4.8, 20.0, 1000.0, 23520.0}) {
            residue<1>(hz);
            residue<3>(hz);
            residue<4>(hz);
            residue<8>(hz);
        }
        std::printf("\n");
    }


    // --- F. One set of numbers for a range -------------------------------------------------------------

    template <std::size_t Order>
    void numbers(double low, double high) {
        const auto lowest = at<float, 2, Order>({low});
        const auto over   = [&](auto number) {
            double most = 0.0;
            for (int i = 0; i <= 200; ++i) {
                most = std::max(
                    most, static_cast<double>(number(at<float, 2, Order>({low * std::pow(high / low, i / 200.0)})))
                              / static_cast<double>(number(lowest)));
            }
            return most;
        };
        std::printf("   LR%lu %5.0f to %5.0f Hz: practical tail %.3f, exact tail %.3f, residue %.3f, deviation %.3f\n",
                    count(Order), low, high, over([](const auto& s) { return s.practical_tail_frames(); }),
                    over([](const auto& s) { return s.tail_frames(); }),
                    over([](const auto& s) { return s.flush_residue(); }),
                    over([](const auto& s) { return s.latency().deviation; }));
    }

    /// What a host reads of a design to flush by: its two tails, its residue and its deviation.
    using reported = std::array<double, 4>;

    constexpr std::array<const char*, 4> k_reported = {"practical tail", "exact tail", "residue", "deviation"};

    /// A design's numbers, or nothing where the corners make none: two that move past each other.
    template <typename S, std::size_t Bands, std::size_t Order>
    bool report(const hertz<Bands>& hz, reported& numbers) {
        sketch::crossover_spec<S, Bands> spec{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            spec.frequency[i] = static_cast<S>(hz[i] / k_rate);
        }
        const auto made = still<S, Bands, Order>::from_spec(spec);
        if (!made) {
            return false;
        }
        numbers = {static_cast<double>(made->practical_tail_frames()), static_cast<double>(made->tail_frames()),
                   static_cast<double>(made->flush_residue()), static_cast<double>(made->latency().deviation)};
        return true;
    }

    /// Two bands, every range whose ends are two of 4,001 corners from 20 Hz to 23,520: how far a corner inside a
    /// range reports more than both of its ends, the most of each number.
    template <typename S, std::size_t Order>
    void inside_two_bands() {
        std::vector<reported> all;
        for (int i = 0; i <= 4000; ++i) {
            reported numbers{};
            if (report<S, 2, Order>({20.0 * std::pow(23520.0 / 20.0, i / 4000.0)}, numbers)) {
                all.push_back(numbers);
            }
        }
        std::printf("   order %2lu %-6s", count(Order), sizeof(S) == 4 ? "float" : "double");
        for (std::size_t k = 0; k < k_reported.size(); ++k) {
            // The range that shows a corner up the most has the least on either side of it for its ends.
            std::vector<double> after(all.size());
            for (std::size_t i = all.size(); i-- > 0;) {
                after[i] = i + 1 < all.size() ? std::min(after[i + 1], all[i][k]) : all[i][k];
            }
            double most   = 1.0;
            double before = all.front()[k];
            for (std::size_t i = 0; i < all.size(); ++i) {
                before = std::min(before, all[i][k]);
                most   = std::max(most, all[i][k] / std::max(before, after[i]));
            }
            std::printf("  %s %.4f", k_reported[k], most);
        }
        std::printf("\n");
    }

    /// More bands, every corner moving at once from one design to another, evenly in the logarithm.
    template <std::size_t Bands>
    hertz<Bands> on_the_way(const hertz<Bands>& from, const hertz<Bands>& to, double part) {
        hertz<Bands> hz{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            hz[i] = from[i] * std::pow(to[i] / from[i], part);
        }
        return hz;
    }

    template <std::size_t Bands, std::size_t Order>
    void inside_ranges() {
        std::mt19937 word(7);
        const auto   draw = [&word] { return static_cast<double>(word()) / 4294967296.0; };
        reported     ends{1.0, 1.0, 1.0, 1.0};
        reported     nine{1.0, 1.0, 1.0, 1.0};
        hertz<Bands> worst_from{};
        hertz<Bands> worst_to{};
        int          worst_step = 0;
        reported     worst{};
        int          ranges = 0;
        for (int trial = 0; trial < 6000; ++trial) {
            hertz<Bands> from{};
            hertz<Bands> to{};
            for (std::size_t i = 0; i + 1 < Bands; ++i) {
                from[i] = 40.0 * std::pow(23520.0 / 40.0, draw());
                to[i]   = std::min(23520.0, from[i] * std::pow(2.0, 0.2 + 3.0 * draw()));
            }
            std::sort(from.begin(), from.end());
            std::sort(to.begin(), to.end());
            if (trial % 2 != 0) { // one corner alone moves
                const std::size_t moved = static_cast<std::size_t>(word()) % (Bands - 1);
                const double goal = std::min(moved + 2 < Bands ? 0.99 * from[moved + 1] : 23520.0, 8.0 * from[moved]);
                to                = from;
                to[moved]         = goal;
            }
            std::array<reported, 49> way{};
            bool                     made = true;
            for (std::size_t i = 0; i < way.size() && made; ++i) {
                made = report<float, Bands, Order>(on_the_way<Bands>(from, to, static_cast<double>(i) / 48.0), way[i]);
            }
            if (!made) {
                continue;
            }
            ++ranges;
            for (std::size_t k = 0; k < k_reported.size(); ++k) {
                double sixths = 0.0;
                for (std::size_t i = 0; i < way.size(); i += 6) {
                    sixths = std::max(sixths, way[i][k]);
                }
                for (std::size_t i = 0; i < way.size(); ++i) {
                    const double over = way[i][k] / std::max(way.front()[k], way.back()[k]);
                    if (k == 0 && over > ends[k]) {
                        worst_from = from;
                        worst_to   = to;
                        worst_step = static_cast<int>(i);
                        worst      = {way.front()[k], way.back()[k], way[i][k], 0.0};
                    }
                    ends[k] = std::max(ends[k], over);
                    nine[k] = std::max(nine[k], way[i][k] / sixths);
                }
            }
        }
        std::printf("   %2lu bands LR%lu, %4d ranges, over the ends' ", count(Bands), count(Order), ranges);
        for (std::size_t k = 0; k < k_reported.size(); ++k) {
            std::printf(" %s %.4f", k_reported[k], ends[k]);
        }
        std::printf("\n%32s over nine designs'", "");
        for (std::size_t k = 0; k < k_reported.size(); ++k) {
            std::printf(" %s %.4f", k_reported[k], nine[k]);
        }
        if (ends[0] > 1.0) {
            std::printf("\n      the practical tail's from");
            for (const double hz : worst_from) {
                std::printf(" %.1f", hz);
            }
            std::printf(" to");
            for (const double hz : worst_to) {
                std::printf(" %.1f", hz);
            }
            std::printf(" Hz: %.0f and %.0f frames at the ends, %.0f at %d/48 of the way", worst[0], worst[1], worst[2],
                        worst_step);
        }
        std::printf("\n");
    }

    /// One way worked beside the draws.
    template <std::size_t Order>
    void inside_one(const hertz<4>& from, const hertz<4>& to, double part) {
        reported a{};
        reported b{};
        reported at{};
        if (report<float, 4, Order>(from, a) && report<float, 4, Order>(to, b)
            && report<float, 4, Order>(on_the_way<4>(from, to, part), at)) {
            std::printf(
                "   4 bands LR%lu, %.1f %.1f %.1f to %.1f %.1f %.1f Hz: practical tails of %.0f and %.0f at the ends,"
                " %.0f at %.4f of the way\n",
                count(Order), from[0], from[1], from[2], to[0], to[1], to[2], a[0], b[0], at[0], part);
        }
    }

    void section_f() {
        std::printf("F. The largest of a range's numbers over its lowest corner's, two bands, 201 corners a range\n\n");
        numbers<4>(60.0, 2000.0);
        numbers<4>(60.0, 10000.0);
        numbers<4>(2000.0, 20000.0);
        numbers<4>(10000.0, 20000.0);
        numbers<4>(20.0, 23520.0);
        numbers<8>(60.0, 2000.0);
        numbers<8>(60.0, 10000.0);
        numbers<8>(2000.0, 20000.0);
        numbers<8>(10000.0, 20000.0);
        numbers<8>(20.0, 23520.0);
        std::printf(
            "\n   Two bands: the most a corner inside a range reports over the larger of the range's two ends,\n"
            "   over every range between two of 4,001 corners from 20 Hz to 23,520; 1 where the ends hold it\n\n");
        inside_two_bands<float, 1>();
        inside_two_bands<float, 2>();
        inside_two_bands<float, 3>();
        inside_two_bands<float, 4>();
        inside_two_bands<double, 4>();
        inside_two_bands<float, 5>();
        inside_two_bands<float, 6>();
        inside_two_bands<float, 7>();
        inside_two_bands<float, 8>();
        inside_two_bands<double, 8>();
        inside_two_bands<float, 12>();
        inside_two_bands<float, 16>();
        std::printf(
            "\n   More bands, in `float`: a design moving up, every corner 0.2 to 3.2 octaves or one alone, evenly in the\n"
            "   logarithm, the corners drawn from 40 Hz to 23,520 and 49 designs read on each way: the most one\n"
            "   reports over the larger of the two ends, and over the largest of nine designs evenly spaced\n\n");
        inside_ranges<2, 4>();
        inside_ranges<2, 8>();
        inside_ranges<3, 4>();
        inside_ranges<3, 8>();
        inside_ranges<4, 4>();
        inside_ranges<4, 8>();
        inside_ranges<6, 4>();
        inside_ranges<6, 8>();
        inside_ranges<10, 4>();
        inside_one<4>({252.0, 8146.8, 13223.9}, {290.9, 11859.6, 20000.0}, 7.0 / 24.0);
        inside_one<8>({252.0, 8146.8, 13223.9}, {290.9, 11859.6, 20000.0}, 7.0 / 24.0);
        std::printf("\n");
    }


    // --- G. `float`'s noise, by the corner --------------------------------------------------------------

    /// A noise within 0.5, the same in both formats.
    class noise {
      public:
        float next() noexcept {
            m_word ^= m_word << 13U;
            m_word ^= m_word >> 17U;
            m_word ^= m_word << 5U;
            return static_cast<float>(static_cast<std::int32_t>(m_word) >> 8) / 16777216.0F;
        }

      private:
        std::uint32_t m_word = 0x9E3779B9U;
    };

    /// The `float` stage's sum and its worst band against the `double` stage of the same words, dB below the
    /// input's own level, over 96,000 frames. (`float`'s own highest `g` is above `double`'s, by the rounding
    /// of 0.49, so the last corner below is a hertz under it.)
    template <std::size_t Order>
    void noise_at(double hz) {
        const auto single = at<float, 2, Order>({hz});
        const auto exact  = still<double, 2, Order>(
            still<double, 2, Order>::design_type::from_table({static_cast<double>(single.design().g()[0])}, {}));
        typename still<float, 2, Order>::state  a{};
        typename still<double, 2, Order>::state b{};
        catenae::no_workspace                   none{};
        constexpr std::size_t                   frames = 480;
        std::array<float, frames>               x{};
        std::array<double, frames>              y{};
        std::array<float, 2 * frames>           from_a{};
        std::array<double, 2 * frames>          from_b{};
        noise                                   source;
        double                                  input = 0.0;
        double                                  sum   = 0.0;
        std::array<double, 2>                   band{};
        for (int call = 0; call < 300; ++call) {
            for (std::size_t n = 0; n < frames; ++n) {
                x[n] = source.next();
                y[n] = static_cast<double>(x[n]);
            }
            single.run(a, none, x, from_a);
            exact.run(b, none, y, from_b);
            for (std::size_t n = 0; call >= 100 && n < frames; ++n) {
                const double low  = static_cast<double>(from_a[2 * n]) - from_b[2 * n];
                const double high = static_cast<double>(from_a[2 * n + 1]) - from_b[2 * n + 1];
                input += y[n] * y[n];
                sum += (low + high) * (low + high);
                band[0] += low * low;
                band[1] += high * high;
            }
        }
        const auto below = [&](double power) { return 0.5 * decibels(power / input); };
        std::printf(
            "   LR%lu at %7.1f Hz, g %9.5f: the sum's error %7.1f dB, the low band's %7.1f, the high band's %7.1f\n",
            count(Order), hz, static_cast<double>(single.design().g()[0]), below(sum), below(band[0]), below(band[1]));
    }

    void section_g() {
        std::printf(
            "G. `float`'s own rounding: a two-band stage's error against the `double` stage of the same words, white\n"
            "   noise in, dB from the input's level, over 96,000 frames\n\n");
        for (const double hz :
             {5.0, 20.0, 100.0, 1000.0, 5000.0, 12000.0, 18000.0, 20000.0, 22000.0, 23000.0, 23519.0}) {
            noise_at<4>(hz);
        }
        for (const double hz :
             {5.0, 20.0, 100.0, 1000.0, 5000.0, 12000.0, 18000.0, 20000.0, 22000.0, 23000.0, 23519.0}) {
            noise_at<8>(hz);
        }
    }

} // namespace


int main(int argc, char** argv) {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040U); // subnormals flushed, as the library assumes
#endif
    const std::string wanted = argc > 1 ? argv[1] : "ABCDEFG";
    const auto        asked  = [&](char section) { return wanted.find(section) != std::string::npos; };
    std::printf("A crossover that stands still, at 48 kHz, over the whole range of corners it takes.\n\n");
    if (asked('A')) {
        section_a();
    }
    if (asked('B')) {
        section_b();
    }
    if (asked('C')) {
        section_c();
    }
    if (asked('D')) {
        section_d();
    }
    if (asked('E')) {
        section_e();
    }
    if (asked('F')) {
        section_f();
    }
    if (asked('G')) {
        section_g();
    }
    return 0;
}
