// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): what an exchange does to a callback's work under
// the third header, in terms (one partition's spectrum times one input spectrum, Hop + 1 bins), not
// instructions: ../together/terms.cpp's method. The stage's kernel is copied here with a count of
// its calls (the arithmetic is ../second/partitioned_fir_kernel2.cpp's, so the program does not
// link that file), and the control side is given its turn on one thread, a design ready each time,
// every response four partitions a path: before the callback that is `phase` callbacks into a hop,
// and, while the stage has not settled, before every callback (which only a third slot lets it
// use). The callback is callbacks3.h's: the exchange's one call, then the run. Printed for the
// stage that does not spread, the one that spreads over the hop less a callback and the one that
// spreads over the hop, fading and stepping: the most terms a callback sums and the most a hop
// sums, with no exchange, with 2 slots and with 3, at each phase. A row fails where a callback
// sums more than twice what the most a callback sums with no exchange is (fade), or more than
// that figure itself (step).

#include <algorithm>

#include "callbacks3.h"

namespace {

    std::size_t g_terms = 0; ///< calls of the kernel's first and add

    template <typename T>
    void first_of(catenae::complex<T>* y, const catenae::complex<T>* h, const catenae::complex<T>* x,
                  std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T a = x[k].re;
            const T b = x[k].im;
            const T c = h[k].re;
            const T d = h[k].im;
            y[k]      = catenae::complex<T>{a * c - b * d, a * d + b * c};
        }
    }

    template <typename T>
    void add_of(catenae::complex<T>* y, const catenae::complex<T>* h, const catenae::complex<T>* x,
                std::size_t bins) noexcept {
        for (std::size_t k = 0; k < bins; ++k) {
            const T a  = x[k].re;
            const T b  = x[k].im;
            const T c  = h[k].re;
            const T d  = h[k].im;
            const T re = a * c - b * d;
            const T im = a * d + b * c;
            y[k]       = catenae::complex<T>{y[k].re + re, y[k].im + im};
        }
    }

    template <typename T>
    void fade_of(T* to, std::size_t stride, const catenae::complex<T>* fresh, std::size_t hop) noexcept {
        const T length = static_cast<T>(hop);
        for (std::size_t n = 0; n < hop; ++n) {
            const T w      = static_cast<T>(n + 1) / length;
            const T now    = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
            const T was    = to[n * stride];
            const T d      = now - was;
            const T m      = d * w;
            to[n * stride] = was + m;
        }
    }

} // namespace

SKETCH2_BEGIN_NAMESPACE


void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h,
                           const catenae::complex<float>* x, std::size_t bins) noexcept {
    ++g_terms;
    first_of(y, h, x, bins);
}

void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h,
                           const catenae::complex<double>* x, std::size_t bins) noexcept {
    ++g_terms;
    first_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const catenae::complex<float>* x,
                         std::size_t bins) noexcept {
    ++g_terms;
    add_of(y, h, x, bins);
}

void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h,
                         const catenae::complex<double>* x, std::size_t bins) noexcept {
    ++g_terms;
    add_of(y, h, x, bins);
}

void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh,
                          std::size_t hop) noexcept {
    fade_of(to, stride, fresh, hop);
}

void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh,
                          std::size_t hop) noexcept {
    fade_of(to, stride, fresh, hop);
}


SKETCH2_END_NAMESPACE

namespace {

    using namespace third;
    using sketch3::change;

    int g_failed = 0;

    /// One row: `Slots` 0 is no exchange at all. @return the most terms a callback summed.
    template <std::size_t Spread, change Change, std::size_t Slots>
    std::size_t row(const char* what, std::size_t phase, std::size_t allowed) {
        using stage_type                                      = convolver<Spread, Change>;
        constexpr std::size_t                           k_per = k_hop / k_call;
        constexpr std::array<std::uint32_t, k_in * k_out> full{4, 4, 4, 4};
        std::vector<bin_type>                           tables((Slots == 0 ? 1 : Slots) * k_slot_bins);
        const auto                                      slot = [&tables](std::size_t s) {
            return catenae::span<bin_type>(tables.data() + s * k_slot_bins, k_slot_bins);
        };
        stage_type                                  stage(design_into(slot(0), response_of(0, full)));
        std::vector<typename stage_type::state>     state(1);
        std::vector<typename stage_type::workspace> workspace(1);
        std::vector<bin_type>                       ring(stage.backing_size());
        stage.reset(state[0], ring);
        exchange_type                      through;
        slots_of<(Slots < 2 ? 2 : Slots)>  slots;
        std::array<float, k_call * k_in>   in{};
        std::vector<float>                 out(k_hop * k_out);
        constexpr std::size_t              calls     = 400 * k_per;
        std::size_t                        most_call = 0, most_hop = 0, in_hop = 0, all = 0;
        std::uint32_t                      index = 0;
        std::array<std::size_t, 2 * k_per> shown{}; // the last two hops' callbacks
        for (std::size_t call = 0; call < calls; ++call) {
            if (Slots != 0 && call >= 8 * k_per && (call % k_per == phase || !stage.settled(state[0]))) {
                const std::size_t s = slots.acquire(through);
                if (s != slots.none) {
                    ++index;
                    static_cast<void>(slots.post(through, s, design_into(slot(s), response_of(index, full))));
                }
            }
            input_of(call, in.data());
            g_terms = 0;
            static_cast<void>(callback(stage, state[0], workspace[0], through, in, out));
            if (call >= 8 * k_per) {
                most_call = g_terms > most_call ? g_terms : most_call;
                in_hop += g_terms;
                all += g_terms;
                if (call % k_per == k_per - 1) {
                    most_hop = in_hop > most_hop ? in_hop : most_hop;
                    in_hop   = 0;
                }
            }
            if (call >= calls - 2 * k_per) {
                shown[call - (calls - 2 * k_per)] = g_terms;
            }
        }
        const bool ok = most_call != 0 && (allowed == 0 || most_call <= allowed) && (Slots == 0 || index != 0u);
        std::printf("      %-36s | %-4s | %5zu | %5zu | %5u | %9zu | %8zu | %8.2f | %-4s |", what,
                    Change == change::fade ? "fade" : "step", Slots, phase, static_cast<unsigned>(through.taken()),
                    most_call, most_hop, static_cast<double>(all) / static_cast<double>(calls / k_per - 8),
                    ok ? "" : "FAIL");
        for (const std::size_t t : shown) {
            std::printf(" %zu", t);
        }
        std::printf("\n");
        g_failed += ok ? 0 : 1;
        return most_call;
    }

    /// A placement's rows: no exchange, then 2 slots and 3 at each phase.
    template <std::size_t Spread, change Change>
    void rows(const char* what) {
        const std::size_t steady  = row<Spread, Change, 0>(what, 0, 0);
        const std::size_t allowed = Change == change::fade ? 2 * steady : steady;
        std::size_t       most    = 0;
        for (std::size_t phase = 0; phase < k_hop / k_call; ++phase) {
            most = std::max(most, row<Spread, Change, 2>(what, phase, allowed));
        }
        for (std::size_t phase = 0; phase < k_hop / k_call; ++phase) {
            most = std::max(most, row<Spread, Change, 3>(what, phase, allowed));
        }
        std::printf("      %s, %s: with no exchange a callback sums at most %zu terms; through one, %zu, at any "
                    "phase and either count of slots\n",
                    what, Change == change::fade ? "fade" : "step", steady, most);
    }

} // namespace

int main() {
    constexpr std::size_t spread = k_hop - k_call;
    std::printf("terms, the third header, callback form %d: %zu in and %zu out, every path 4 partitions (12 older "
                "terms a hop and 4 of partition 0), Hop %zu in callbacks of %zu, 392 hops counted\n",
                THIRD_CALLBACK, k_in, k_out, k_hop, k_call);
    std::printf("      %-36s |      | slots | phase | taken | most/call | most/hop | mean/hop |      | the last two "
                "hops' callbacks\n",
                "");
    rows<0, change::fade>("not spread");
    rows<spread, change::fade>("spread over the hop less a callback");
    rows<k_hop, change::fade>("spread over the hop");
    rows<0, change::step>("not spread");
    rows<spread, change::step>("spread over the hop less a callback");
    rows<k_hop, change::step>("spread over the hop");
    std::printf("%d FAIL\n", g_failed);
    return g_failed;
}
