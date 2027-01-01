/// @file svf_last_bit.cpp
/// @brief How often, and by how much, a state-variable cut's order asked in the spec of a type of four sections runs
/// apart from its own type in fixed point, over runs far longer than the battery's. Arguments: frames a case.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"

namespace {

    /// White noise of half scale, the same on every host.
    class drawn {
      public:
        template <typename Word>
        Word next(double one) {
            m_state ^= m_state << 13U;
            m_state ^= m_state >> 7U;
            m_state ^= m_state << 17U;
            const double u = static_cast<double>(static_cast<std::int64_t>(m_state >> 11U)) * 0x1p-53 - 0.5;
            return static_cast<Word>(std::nearbyint(u * one));
        }

      private:
        std::uint64_t m_state = 0x9E3779B97F4A7C15U;
    };

    struct counted {
        std::uint64_t frames = 0;
        std::uint64_t apart  = 0;
        std::int64_t  most   = 0;
    };

    /// One cut of `Order` in its own type and in four sections, over the same noise.
    template <typename S, std::size_t Order>
    counted run(catenae::svf_response response, float corner, std::uint64_t frames) {
        using word                   = catenae::storage_t<S>;
        using own                    = catenae::svf<S, 1, (Order + 1) / 2>;
        using wide                   = catenae::svf<S, 1, 4>;
        constexpr std::size_t buffer = 4096;
        const auto            spec   = catenae::svf_spec<S>{}.with_response(response).with_frequency(corner).with_order(
            static_cast<std::uint32_t>(Order));
        const auto a_made = own::design_type::from_spec(spec);
        const auto b_made = wide::design_type::from_spec(spec);
        counted    c;
        if (!a_made || !b_made) {
            return c;
        }
        const own             a(*a_made);
        const wide            b(*b_made);
        typename own::state   a_state{};
        typename wide::state  b_state{};
        catenae::no_workspace none{};
        a.reset(a_state);
        b.reset(b_state);
        std::vector<word> in(buffer);
        std::vector<word> x(buffer);
        std::vector<word> y(buffer);
        drawn             noise;
        const double      one = static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);
        for (; c.frames < frames; c.frames += buffer) {
            for (word& v : in) {
                v = noise.next<word>(one);
            }
            static_cast<void>(a.run(a_state, none, catenae::span<const word>(in), catenae::span<word>(x)));
            static_cast<void>(b.run(b_state, none, catenae::span<const word>(in), catenae::span<word>(y)));
            for (std::size_t n = 0; n < buffer; ++n) {
                const std::int64_t d = std::abs(static_cast<std::int64_t>(x[n]) - static_cast<std::int64_t>(y[n]));
                c.apart += d != 0 ? 1U : 0U;
                c.most = std::max(c.most, d);
            }
        }
        return c;
    }

    template <typename S, std::size_t Order>
    void both(const char* format, std::uint64_t frames, counted& all) {
        const counted high = run<S, Order>(catenae::svf_response::highpass, 100.0F / 48000.0F, frames);
        const counted low  = run<S, Order>(catenae::svf_response::lowpass, 1000.0F / 48000.0F, frames);
        std::printf("%-6s order %zu: of %llu frames a high-pass at 100 Hz of 48 kHz differs in %llu and a low-pass at "
                    "1 kHz in %llu\n",
                    format, Order, static_cast<unsigned long long>(high.frames),
                    static_cast<unsigned long long>(high.apart), static_cast<unsigned long long>(low.apart));
        all.frames += high.frames + low.frames;
        all.apart += high.apart + low.apart;
        all.most = std::max(all.most, std::max(high.most, low.most));
    }

    template <typename S>
    void format(const char* name, std::uint64_t frames) {
        counted all;
        both<S, 1>(name, frames, all);
        both<S, 2>(name, frames, all);
        both<S, 3>(name, frames, all);
        both<S, 4>(name, frames, all);
        both<S, 5>(name, frames, all);
        both<S, 6>(name, frames, all);
        std::printf("%-6s all: %llu of %llu frames, by at most %lld of the last bit\n", name,
                    static_cast<unsigned long long>(all.apart), static_cast<unsigned long long>(all.frames),
                    static_cast<long long>(all.most));
    }

} // namespace


int main(int argc, char** argv) {
    const std::uint64_t frames = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 2097152U;
    format<catenae::q15>("q15", frames);
    format<catenae::q31>("q31", frames);
    format<catenae::q4_27>("Q4.27", frames);
    return 0;
}
