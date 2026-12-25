// Copyright 2026 Timothy Place
//
// An independent checker's measurement of the revised sketch's two designers: each table against
// the transform of the taps summed in long double, the two tables against each other, and the
// stage's output with each table against the linear convolution in long double. The taps and the
// input are this program's own.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <vector>

#include "myconv.h"
#include "partitioned_fir_sketch2.h"

namespace {

    double db(long double error, long double peak) {
        return error <= 0.0L ? -999.0 : static_cast<double>(20.0L * std::log10(error / peak));
    }

    template <typename T>
    const char* type_name() {
        return sizeof(T) == sizeof(float) ? "float" : "double";
    }

    // One partition's bins in long double: H[k] = (1 / Hop) sum h[n] exp(-2 pi i k n / (2 Hop)).
    template <typename T>
    void exact_bins(const T* h, std::size_t n, std::size_t hop, std::vector<long double>& re, std::vector<long double>& im) {
        const long double pi = std::acos(-1.0L);
        re.assign(hop + 1, 0.0L);
        im.assign(hop + 1, 0.0L);
        for (std::size_t k = 0; k <= hop; ++k) {
            long double a = 0.0L, b = 0.0L;
            for (std::size_t j = 0; j < n; ++j) {
                const std::size_t turn = (k * j) % (2 * hop);
                const long double w    = pi * static_cast<long double>(turn) / static_cast<long double>(hop);
                a += static_cast<long double>(h[j]) * std::cos(w);
                b -= static_cast<long double>(h[j]) * std::sin(w);
            }
            re[k] = a / static_cast<long double>(hop);
            im[k] = b / static_cast<long double>(hop);
        }
    }

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop>
    struct both {
        using stage_t  = sketch2::partitioned_fir<T, In, Out, Hop>;
        using design_t = typename stage_t::design_type;
        using bin_t    = mine::bin<T>;

        mine::taps_of<T, In, Out> taps;
        std::vector<bin_t>        own, dbl;
        std::size_t               most = 0;

        design_t make(std::vector<bin_t>& table, bool in_double) {
            typename design_t::counts_type counts{};
            most = 0;
            for (std::size_t path = 0; path < In * Out; ++path) {
                counts[path] = static_cast<std::uint32_t>(design_t::partitions_for(taps[path].size()));
                most         = std::max<std::size_t>(most, counts[path]);
            }
            table.assign(design_t::table_size(counts), bin_t{});
            auto spec = typename stage_t::spec_type{};
            for (std::size_t i = 0; i < In; ++i) {
                for (std::size_t o = 0; o < Out; ++o) {
                    spec = spec.with_response(i, o, taps[i * Out + o]);
                }
            }
            if (in_double) {
                std::vector<catenae::complex<double>> work(design_t::double_workspace_size);
                return *design_t::from_spec_double(
                    spec, catenae::span<bin_t>(table.data(), table.size()),
                    catenae::span<catenae::complex<double>, design_t::double_workspace_size>(work.data(), work.size()));
            }
            return *design_t::from_spec(spec, catenae::span<bin_t>(table.data(), table.size()),
                                        catenae::span<typename design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
        }

        // The table's worst error against the long double transform, re the largest value; over at
        // most `partitions` partitions of each path.
        double table_error(const design_t& d, std::size_t partitions) const {
            long double              worst = 0.0L, peak = 0.0L;
            std::vector<long double> re, im;
            for (std::size_t i = 0; i < In; ++i) {
                for (std::size_t o = 0; o < Out; ++o) {
                    const std::size_t n = d.partitions(i, o);
                    for (std::size_t p = 0; p < n; p += std::max<std::size_t>(1, n / partitions)) {
                        const std::vector<T>& h = taps[i * Out + o];
                        exact_bins(h.data() + p * Hop, std::min(Hop, h.size() - p * Hop), Hop, re, im);
                        const bin_t* const bins = d.partition(i, o, p);
                        for (std::size_t k = 0; k <= Hop; ++k) {
                            worst = std::max(worst, std::fabs(static_cast<long double>(bins[k].re) - re[k]));
                            worst = std::max(worst, std::fabs(static_cast<long double>(bins[k].im) - im[k]));
                            peak  = std::max(peak, std::max(std::fabs(re[k]), std::fabs(im[k])));
                        }
                    }
                }
            }
            return db(worst, peak);
        }

        // The stage's output over `frames` frames, the last `compared` of them against the linear
        // convolution in long double: the worst error re the peak of those frames.
        double output_error(const design_t& d, const std::vector<T>& in, std::size_t frames, std::size_t compared) const {
            stage_t            stage(d);
            std::vector<bin_t> ring(stage.backing_size());
            auto               st = std::make_unique<typename stage_t::state>();
            auto               ws = std::make_unique<typename stage_t::workspace>();
            stage.reset(*st, catenae::span<bin_t>(ring.data(), ring.size()));
            std::vector<T> out(frames * Out);
            const std::size_t written = stage.run(*st, *ws, catenae::span<const T>(in.data(), frames * In),
                                                  catenae::span<T>(out.data(), out.size()));
            if (written != frames) {
                std::printf("FAIL  the stage wrote %zu of %zu frames\n", written, frames);
                std::exit(2);
            }
            const std::vector<long double> lin = mine::linear<T, In, Out>(taps, in, frames, static_cast<std::size_t>(-1), frames - compared);
            long double worst = 0.0L, peak = 0.0L;
            for (std::size_t k = 0; k < compared * Out; ++k) {
                worst = std::max(worst, std::fabs(static_cast<long double>(out[(frames - compared) * Out + k]) - lin[k]));
                peak  = std::max(peak, std::fabs(lin[k]));
            }
            return db(worst, peak);
        }

        void report(const char* what, std::size_t frames, std::size_t compared, std::size_t partitions_checked, std::uint64_t seed) {
            const design_t a = make(own, false);
            const design_t b = make(dbl, true);
            std::size_t    differ = 0;
            long double    largest = 0.0L, gap = 0.0L;
            for (std::size_t k = 0; k < own.size(); ++k) {
                differ += mine::same_bits(own[k].re, dbl[k].re) ? 0u : 1u;
                differ += mine::same_bits(own[k].im, dbl[k].im) ? 0u : 1u;
                largest = std::max(largest, std::max(std::fabs(static_cast<long double>(dbl[k].re)), std::fabs(static_cast<long double>(dbl[k].im))));
                gap     = std::max(gap, std::fabs(static_cast<long double>(own[k].re) - static_cast<long double>(dbl[k].re)));
                gap     = std::max(gap, std::fabs(static_cast<long double>(own[k].im) - static_cast<long double>(dbl[k].im)));
            }
            mine::numbers  from(seed);
            std::vector<T> in(frames * In);
            for (T& v : in) {
                v = static_cast<T>(from.sample() * 0.5);
            }
            std::printf("  %-6s %zu by %zu, Hop %4zu, %s: %zu of %zu table values differ between the designers, by %.1f dB re the "
                        "table's largest value at most; against the long double transform the own-type table is %.1f dB and the "
                        "double designer's %.1f dB; the output's last %zu frames against the long double sum: %.1f dB re the peak "
                        "with the own-type table, %.1f with the double designer's\n",
                        type_name<T>(), In, Out, Hop, what, differ, 2 * own.size(), db(gap, largest), table_error(a, partitions_checked),
                        table_error(b, partitions_checked), compared, output_error(a, in, frames, compared),
                        output_error(b, in, frames, compared));
            std::fflush(stdout);
        }
    };

    template <typename T, std::size_t Hop>
    void matrix_3_by_2(std::uint64_t seed) {
        both<T, 3, 2, Hop> b;
        mine::numbers      from(seed);
        const std::size_t  lengths[6] = {5 * Hop + 9, 3 * Hop, Hop / 2, 7 * Hop + 1, 2 * Hop + 3, Hop};
        for (std::size_t path = 0; path < 6; ++path) {
            b.taps[path].resize(lengths[path]);
            double level = 0.3;
            for (T& v : b.taps[path]) {
                v = static_cast<T>(from.sample() * level);
                level *= std::pow(0.001, 1.0 / static_cast<double>(lengths[path])); // 60 dB over the path
            }
        }
        b.report("six paths of noise falling 60 dB", 20 * Hop, 12 * Hop, 1000, seed + 1);
    }

    // One path of `taps` taps: noise falling 60 dB over its length, or uniform.
    template <typename T, std::size_t Hop>
    void one_path(std::size_t taps, bool falling, std::uint64_t seed) {
        both<T, 1, 1, Hop> b;
        mine::numbers      from(seed);
        b.taps[0].resize(taps);
        double level = falling ? 0.5 : 1.0 / 64.0;
        for (T& v : b.taps[0]) {
            v = static_cast<T>(from.sample() * level);
            if (falling) {
                level *= std::pow(0.001, 1.0 / static_cast<double>(taps));
            }
        }
        const std::size_t frames = ((taps + 1500) / Hop + 1) * Hop;
        b.report(falling ? "one path of 96,000 taps falling 60 dB" : "one path of 96,000 uniform taps", frames, 1500, 24, seed + 1);
    }

    // What the designers refuse.
    void refusals() {
        constexpr std::size_t Hop = 64;
        using stage_t  = sketch2::partitioned_fir<float, 1, 1, Hop>;
        using design_t = stage_t::design_type;
        using bin_t    = mine::bin<float>;
        const float mark = 12345.0f;
        auto attempt = [&](const std::vector<float>& taps, std::size_t table_bins, std::uint32_t most, bool in_double, const char* what) {
            std::vector<bin_t> table(table_bins + 5, bin_t{mark, mark});
            const auto spec = stage_t::spec_type{}.with_most_partitions(most).with_response(0, 0, taps);
            int        status = -1;
            if (in_double) {
                std::vector<catenae::complex<double>> work(design_t::double_workspace_size);
                const auto got = design_t::from_spec_double(
                    spec, catenae::span<bin_t>(table.data(), table_bins),
                    catenae::span<catenae::complex<double>, design_t::double_workspace_size>(work.data(), work.size()));
                status = got ? 0 : static_cast<int>(got.error());
            }
            else {
                const auto got = design_t::from_spec(spec, catenae::span<bin_t>(table.data(), table_bins),
                                                     catenae::span<design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
                status = got ? 0 : static_cast<int>(got.error());
            }
            std::size_t written = 0;
            for (std::size_t k = 0; k < table_bins; ++k) {
                written += table[k].re == mark && table[k].im == mark ? 0u : 1u;
            }
            std::size_t past = 0;
            for (std::size_t k = table_bins; k < table.size(); ++k) {
                past += table[k].re == mark && table[k].im == mark ? 0u : 1u;
            }
            std::printf("  %-74s %s designer: %s (status %d: %s), %zu of %zu bins written, %zu past the table\n", what,
                        in_double ? "double  " : "own-type", status == 0 ? "made" : "refused", status,
                        status == 0 ? "ok" : catenae::status_words(static_cast<catenae::status>(status)), written, table_bins, past);
        };
        const float huge = std::numeric_limits<float>::max();
        const float inf  = std::numeric_limits<float>::infinity();
        const float nan  = std::numeric_limits<float>::quiet_NaN();
        std::vector<float> ok(3 * Hop, 0.1f), with_nan = ok, with_inf = ok;
        with_nan[70] = nan;
        with_inf[191] = inf;
        for (const bool d : {false, true}) {
            attempt(ok, 3 * (Hop + 1), 0, d, "three partitions of 0.1, a table of exactly three:");
            attempt(ok, 3 * (Hop + 1) - 1, 0, d, "the same, the table one bin short:");
            attempt(ok, 3 * (Hop + 1), 2, d, "the same, most_partitions 2, below the path's 3:");
            attempt(with_nan, 3 * (Hop + 1), 0, d, "a tap that is not a number:");
            attempt(with_inf, 3 * (Hop + 1), 0, d, "a tap that is infinite:");
            attempt(std::vector<float>(Hop, huge), Hop + 1, 0, d, "64 taps of float's largest value:");
            attempt(std::vector<float>(Hop, huge / 64.0f), Hop + 1, 0, d, "64 taps of a 64th of it:");
            attempt(std::vector<float>(Hop, huge / 32.0f), Hop + 1, 0, d, "64 taps of a 32nd of it:");
            attempt(std::vector<float>(), 0, 0, d, "no tap at all, no table:");
        }
    }

} // namespace

int main(int argc, char** argv) {
    const bool lengthy = !(argc > 1 && argv[1][0] == 'q');
    std::printf("Section 1: the two designers' tables and the output with each\n");
    matrix_3_by_2<float, 64>(101);
    matrix_3_by_2<float, 256>(102);
    matrix_3_by_2<float, 480>(103);
    matrix_3_by_2<double, 64>(104);
    matrix_3_by_2<double, 256>(105);
    if (lengthy) {
        one_path<float, 64>(96000, true, 201);
        one_path<float, 256>(96000, true, 202);
        one_path<float, 1024>(96000, true, 203);
        one_path<float, 64>(96000, false, 204);
        one_path<float, 256>(96000, false, 205);
    }
    std::printf("\nSection 2: what the designers refuse, and what they write when they do\n");
    refusals();
    return 0;
}
