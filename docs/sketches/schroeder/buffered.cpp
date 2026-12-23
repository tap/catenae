// Copyright 2026 Timothy Place
// Finite, zero-extended Q15 inputs. Output storage never aliases input.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "catenae/autocorrelation.h"

CATENAE_BEGIN_NAMESPACE
void check_failed(check) noexcept {
    std::abort();
}
CATENAE_END_NAMESPACE

namespace {
    using sample = std::int16_t;
    using view   = catenae::span<const sample>;
    using sum    = std::int64_t;
    using meter  = catenae::autocorrelation<catenae::q15, 1, 112, 80, 320>;
    using sparse = std::index_sequence<0, 8, 12, 16, 24, 32, 48, 64, 80, 96, 112>;
    using dense  = std::make_index_sequence<113>;
    void require(bool ok) {
        if (!ok)
            std::abort();
    }

    // Rxy(k) = sum x[i+k] y[i]. The caller checks the extent before reduction.
    sum dot(view x, view y, int k) {
        if (k < 0)
            return k < -319 ? 0 : dot(y, x, -k);
        sum total = 0;
        for (std::size_t i = 0; i < y.size() && i + static_cast<unsigned>(k) < x.size(); ++i)
            total += static_cast<sum>(x[i + static_cast<unsigned>(k)]) * y[i];
        return total;
    }
    template <std::size_t... K>
    bool correlate(view x, view y, std::index_sequence<K...>, std::array<sum, sizeof...(K)>& out) {
        static_assert(((K < 320) && ...));
        if (x.empty() || y.empty() || x.size() > 320 || y.size() > 320)
            return false;
        constexpr std::array<std::size_t, sizeof...(K)> lags{K...};
        for (std::size_t i = 0; i < lags.size(); ++i)
            out[i] = dot(x, y, static_cast<int>(lags[i]));
        return true;
    }
    bool window(view x, view w, catenae::span<std::int32_t> out) {
        if (x.empty() || x.size() != w.size() || x.size() != out.size())
            return false;
        for (std::size_t i = 0; i < x.size(); ++i)
            out[i] = x[i] * static_cast<std::int32_t>(w[i]);
        return true;
    }
    template <class F>
    void bench(const char* label, F f) {
        using clock        = std::chrono::steady_clock;
        double       total = 0, high = 0;
        volatile sum sink = 0;
        for (int i = 0; i < 2000; ++i) {
            auto start = clock::now();
            sink       = f(i);
            double ns  = std::chrono::duration<double, std::nano>(clock::now() - start).count();
            total += ns;
            high = std::max(ns, high);
        }
        std::printf("%s mean %.0f max %.0f ns, check %lld\n", label, total / 2000, high, static_cast<long long>(sink));
    }
} // namespace
int main() {
    std::array<sample, 320>       x{};
    std::array<sum, 113>          d{};
    std::array<sum, 11>           s{};
    std::array<std::int32_t, 320> p{};
    const meter                   a{};
    meter::state                  st{};
    for (int mode = 0; mode < 4; ++mode) {
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] = static_cast<sample>(mode == 0   ? 0
                                       : mode == 1 ? -32768
                                       : mode == 2 ? 32767
                                                   : static_cast<int>((i * 7919) % 65536) - 32768);
        st = {};
        a.analyze(st, {x.data(), 79});
        a.analyze(st, {x.data() + 79, 241});
        require(correlate(x, x, dense{}, d) && d == a.result(st)[0]);
        require(correlate(x, x, sparse{}, s));
        std::size_t j = 0;
        for (int k : {0, 8, 12, 16, 24, 32, 48, 64, 80, 96, 112})
            require(s[j++] == d[k]);
        require(window(x, x, p));
        sum energy = 0;
        for (auto v : p)
            energy += v;
        require(energy == d[0] && dot(x, x, 319) == x[0] * x[319]);
    }
    const std::array<sample, 3> u{1, 2, 3};
    const std::array<sample, 2> v{4, 5};
    require(dot(u, v, 0) == 14 && dot(u, v, 1) == 23 && dot(u, v, -1) == 5 && dot(u, v, 2) == 12);
    require(!correlate({}, v, sparse{}, s) && !window(u, v, p));
    std::printf("analyzer state %zu bytes\n", sizeof(st));
    bench("replay", [&](int i) {
        x[0] = static_cast<sample>(i);
        st   = {};
        a.analyze(st, x);
        return a.result(st)[0][i % 113];
    });
    bench("dense", [&](int i) {
        x[0] = static_cast<sample>(i);
        require(correlate(x, x, dense{}, d));
        return d[i % 113];
    });
    bench("selected", [&](int i) {
        x[0] = static_cast<sample>(i);
        require(correlate(x, x, sparse{}, s));
        return s[i % 11];
    });
    bench("stream 80", [&](int i) {
        x[0] = static_cast<sample>(i);
        a.analyze(st, {x.data(), 80});
        return a.result(st)[0][i % 113];
    });
}
