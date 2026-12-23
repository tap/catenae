/// @file schroeder_allpass.h
/// @brief A fixed Schroeder allpass with one circular line and a reset-only gain.
///
/// `H = (g + z^-M)/(1 + g z^-M)`, following Schlecht et al., ICASSP 2022, equation 1.
/// Changing the coefficient requires a new section and a fresh reset of every associated state.
/// With zero gain this copies the input bit for bit after M frames. In the recursion, a zero
/// input clears an updated cell below 2^-96 in magnitude. The thread's flush mode must match
/// CATENAE_FLUSH_TO_ZERO. Audit builds check this where a control bit governs it.
/// For gains close to unity in magnitude, roundoff may accumulate even with a stable pole.
/// Prefer double for long decays. Check the total flush count before composing long tails in
/// a chain. It must fit in 32 unsigned bits, including rate conversion and the other stages.
///
/// | Contract | Description |
/// |----------|-------------|
/// | Ports | float or double, interleaved, 1:1, in place or disjoint, whole frames |
/// | Delay | M from 1 through 14,913,080 frames, with storage representable on the host |
/// | State | M frames and a cursor, zero at rest, no workspace |
/// | Latency | DC group delay with a deviation covering the full band |
/// | Tail | From unit-bounded input, a practical bound and a finite drain to zero |
/// | Limits | Near-unit gains and unrepresentable tails refused. Peaks can exceed one. |
///
/// Its requirements, @reqref{CAT-SCHROEDER-001} to @reqref{CAT-SCHROEDER-006}, are in
/// requirements/schroeder_allpass.sdoc. See the limits @reqref{CAT-SCHROEDER-004},
/// @reqref{CAT-SCHROEDER-005} and @reqref{CAT-SCHROEDER-006}.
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
    S gain = S{0.5}; ///< feedthrough coefficient, +0.5 by default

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
    static_assert(M >= 1 && M <= 0xFFFFFFFFu / 288u, "catenae: Schroeder delay outside the tail range");

  public:
    /// Refuse nonfinite input and poles too close to the unit circle for the arithmetic or the counts.
    static expected<schroeder_allpass_design, status> from_spec(const schroeder_allpass_spec<S>& spec) noexcept {
        using fields = ieee_fields<S>;
        typename fields::bits bits{};
        std::memcpy(&bits, &spec.gain, sizeof(bits));
        if ((bits & fields::exponent) == fields::exponent) {
            return unexpected(status::invalid_argument);
        }
        if ((bits & fields::magnitude) == 0) {
            // The default's 288*M bound also puts M below 2^24, exactly representable.
            return schroeder_allpass_design(S{}, stage_latency{static_cast<float>(M), 0.0f}, M, M);
        }
        const double g   = static_cast<double>(spec.gain);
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
    static_assert(M >= 1 && M <= 0xFFFFFFFFu / 288u, "catenae: Schroeder delay outside the tail range");
    // Reserve the cursor and the largest possible alignment gap before sizing the array.
    static constexpr std::size_t k_room = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max())
                                          - sizeof(std::size_t) - (std::max(alignof(S), alignof(std::size_t)) - 1);
    static_assert(Ch >= 1 && Ch <= k_room / sizeof(S) / (M == 0 ? 1 : M),
                  "catenae: Schroeder storage outside the address range");

  public:
    using input_port                        = port<S, Ch>;  ///< what it reads
    using output_port                       = port<S, Ch>;  ///< what it writes
    using workspace                         = no_workspace; ///< no temporary storage
    static constexpr bool is_in_place       = true;         ///< each input is read first
    static constexpr bool has_exact_latency = false;        ///< phase depends on frequency
    static constexpr bool rests_at_zero     = true;         ///< an empty line is silent

    /// Each slot is read before it is replaced.
    struct state {
        std::array<S, M * Ch> line; ///< interleaved cells of the circular line
        std::size_t           at;   ///< index of the next frame to replace
    };

    /// Reset every associated state when replacing the design.
    explicit constexpr schroeder_allpass(const schroeder_allpass_design<S, M>& design) noexcept
    : m_design(design) {}

    /// Make a section off the audio path.
    static expected<schroeder_allpass, status> from_spec(const schroeder_allpass_spec<S>& spec) noexcept {
        return made<schroeder_allpass>(schroeder_allpass_design<S, M>::from_spec(spec));
    }

    /// The coefficient fixed at construction.
    constexpr S gain() const noexcept {
        return m_design.gain();
    }

    /// Process whole frames. Suppress only the final minute residue on a zero input.
    std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            check_audit(out.size() >= in.size(), check::index_out_of_range);
            check_audit(detail::flush_to_zero_as_stated<S>(), check::flush_to_zero);
        }
        const S    g      = m_design.gain();
        const bool copy   = is_zero(g);
        const auto frames = in.size() / Ch;
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                S&      slot = st.line[st.at * Ch + c];
                const S x    = in[f * Ch + c];
                if (copy) {
                    out[f * Ch + c] = slot;
                    slot            = x;
                    continue;
                }
                const S y       = g * x + slot;
                const S next    = x - g * y;
                slot            = (is_zero(x) && std::abs(next) < S{0x1p-96}) ? S{} : next;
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
    // Inspect either signed zero independently of the thread's treatment of subnormals.
    static bool is_zero(S value) noexcept {
        typename ieee_fields<S>::bits bits{};
        std::memcpy(&bits, &value, sizeof(bits));
        return (bits & ieee_fields<S>::magnitude) == 0;
    }

    schroeder_allpass_design<S, M> m_design;
};


template <typename S, std::size_t Ch, std::size_t M>
struct is_stage<schroeder_allpass<S, Ch, M>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_SCHROEDER_ALLPASS_H
