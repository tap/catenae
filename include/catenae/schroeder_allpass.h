/// @file schroeder_allpass.h
/// @brief A fixed Schroeder allpass with one circular line and a reset-only gain.
///
/// H = (g + z^-M)/(1 + g z^-M), following Schlecht et al., ICASSP 2022, equation 1.
/// Changing a configuration requires a fresh reset. No modulation or automatic attenuation.
///
/// | Contract | Description |
/// |----------|-------------|
/// | Ports | float or double interleaved, 1:1, in place, one frame at a time |
/// | State | M frames and a cursor, zero at rest, no workspace |
/// | Latency | DC group delay with a deviation covering the full band |
/// | Tail | From unit-bounded input, a practical bound and a finite drain to zero |
/// | Limits | Near-unit gains and unrepresentable tails refused. Peaks can exceed one. |
///
/// Its requirements, @reqref{CAT-SCHROEDER-001} to @reqref{CAT-SCHROEDER-005}, are in
/// requirements/schroeder_allpass.sdoc. Its limit is @reqref{CAT-SCHROEDER-004}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SCHROEDER_ALLPASS_H
#define CATENAE_SCHROEDER_ALLPASS_H

#include <cmath>

#include "catenae/compiler.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// The coefficient from one reset to the next.
template <typename S>
struct schroeder_allpass_spec {
    S gain = S{0.5};

    /// A copy with this gain.
    constexpr schroeder_allpass_spec with_gain(S value) const noexcept {
        return with(*this, &schroeder_allpass_spec::gain, value);
    }
};


/// Bounds computed outside the audio path. M is an integer delay in frames.
template <typename S, std::size_t M>
class schroeder_allpass_design {
    static_assert(std::is_same_v<S, float> || std::is_same_v<S, double>,
                  "catenae: a Schroeder section needs float or double");
    static_assert(M >= 1 && M <= 0xFFFFFFFFu / 144u, "catenae: Schroeder delay outside the tail range");

  public:
    /// Refuse nonfinite input and poles too close to the unit circle for the arithmetic or the counts.
    static expected<schroeder_allpass_design, status> from_spec(const schroeder_allpass_spec<S>& spec) noexcept {
        const double g = static_cast<double>(spec.gain);
        if (!std::isfinite(g)) {
            return unexpected(status::invalid_argument);
        }
        if (g == 0.) {
            const auto nominal = static_cast<float>(M);
            const auto error   = static_cast<float>(std::abs(static_cast<double>(nominal) - static_cast<double>(M)));
            return schroeder_allpass_design(S{}, stage_latency{nominal, error}, M, M);
        }
        const double a   = std::abs(g);
        const double gap = 1. - a;
        if (gap < 64. * static_cast<double>(std::numeric_limits<S>::epsilon())) {
            return unexpected(status::out_of_range);
        }
        // The rounded zero-input contraction is at most 1-gap/2. In ceil(2/gap)
        // visits each cell decays by at least a factor of e. Reserve 72 such blocks.
        const double visits = std::ceil(2. / gap);
        if (visits > static_cast<double>((0xFFFFFFFFu / 72u) / M)) {
            return unexpected(status::out_of_range);
        }
        const auto   block     = static_cast<std::size_t>(visits) * M;
        const double frames    = static_cast<double>(M);
        const float  dc        = static_cast<float>(frames * (1. - g) / (1. + g));
        const double lo        = frames * gap / (1. + a);
        const double hi        = frames * (1. + a) / gap;
        const double nominal   = static_cast<double>(dc);
        const double margin    = 16. * std::numeric_limits<double>::epsilon() * hi;
        const float  deviation = std::nextafter(static_cast<float>(std::max(hi - nominal, nominal - lo) + margin),
                                                std::numeric_limits<float>::max());
        return schroeder_allpass_design(spec.gain, stage_latency{dc, deviation}, 16 * block, 72 * block);
    }

    /// The fixed feedthrough coefficient.
    constexpr S gain() const noexcept {
        return m_gain;
    }

    /// DC delay and maximum departure, in output frames.
    constexpr stage_latency latency() const noexcept {
        return m_latency;
    }

    /// Silence within a millionth of full scale.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return m_practical;
    }

    /// Frames of silence to drain all cells.
    constexpr std::size_t tail_frames() const noexcept {
        return m_tail;
    }

  private:
    constexpr schroeder_allpass_design(S gain, stage_latency latency, std::size_t practical, std::size_t tail) noexcept
    : m_gain(gain)
    , m_latency(latency)
    , m_practical(practical)
    , m_tail(tail) {}

    S             m_gain;
    stage_latency m_latency;
    std::size_t   m_practical;
    std::size_t   m_tail;
};


/// One Schroeder section per channel with a common immutable design.
template <typename S, std::size_t Ch, std::size_t M>
class schroeder_allpass : public one_to_one {
    static_assert(M >= 1 && M <= 0xFFFFFFFFu / 144u, "catenae: Schroeder delay outside the tail range");
    static_assert(Ch >= 1 && Ch <= (std::numeric_limits<std::size_t>::max() / sizeof(S) - 1) / (M == 0 ? 1 : M),
                  "catenae: Schroeder storage outside the address range");

  public:
    using input_port                        = port<S, Ch>;
    using output_port                       = port<S, Ch>;
    using design_type                       = schroeder_allpass_design<S, M>;
    using workspace                         = no_workspace;
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = false;
    static constexpr bool rests_at_zero     = true;

    /// Each slot is read before it is replaced.
    struct state {
        std::array<S, M * Ch> line;
        std::size_t           at;
    };

    /// Reset every associated state when replacing the design.
    explicit constexpr schroeder_allpass(const design_type& design) noexcept
    : m_design(design) {}

    /// Make a section off the audio path.
    static expected<schroeder_allpass, status> from_spec(const schroeder_allpass_spec<S>& spec) noexcept {
        return made<schroeder_allpass>(design_type::from_spec(spec));
    }

    /// The design held by this section.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// Process whole frames. Suppress only the final minute residue on a zero input.
    std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
        check_audit(out.size() >= in.size(), check::index_out_of_range);
        check_audit(detail::flush_to_zero_as_stated<S>(), check::flush_to_zero);
        const S    g      = m_design.gain();
        const auto frames = in.size() / Ch;
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                S&      slot    = st.line[st.at * Ch + c];
                const S x       = in[f * Ch + c];
                const S y       = g * x + slot;
                const S next    = x - g * y;
                slot            = (x == S{} && std::abs(next) < S{0x1p-96}) ? S{} : next;
                out[f * Ch + c] = y;
            }
            st.at = st.at + 1 == M ? 0 : st.at + 1;
        }
        return frames;
    }

    /// The stored group delay interval.
    constexpr stage_latency latency() const noexcept {
        return m_design.latency();
    }

    /// A bound on the decay to -120 dBFS.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return m_design.practical_tail_frames();
    }

    /// A bound on exact silence.
    constexpr std::size_t tail_frames() const noexcept {
        return m_design.tail_frames();
    }

    /// Zero after the declared drain.
    static constexpr float flush_residue() noexcept {
        return 0.0F;
    }

  private:
    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t M>
struct is_stage<schroeder_allpass<S, Ch, M>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_SCHROEDER_ALLPASS_H
