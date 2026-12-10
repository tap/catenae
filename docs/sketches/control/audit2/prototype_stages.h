// The contract reviewer's fixtures for the prototype (prototype.patch): stages with controls, written to
// control.md 3.2 as worded. The reviewer's program, kept as it was run; audit2_checks.py builds with it.
#ifndef CATENAE_SKETCH_CONTROL_AUDIT2_PROTOTYPE_STAGES_H
#define CATENAE_SKETCH_CONTROL_AUDIT2_PROTOTYPE_STAGES_H
#include "catenae/stage.h"

// A level control multiplies every channel: out = in * level. Its held form repeats the last
// level, 1 before any frame. It has run of five arguments and run_held, and no run of four.
template <typename S, std::size_t Ch>
class vca : public catenae::one_to_one_immediate {
  public:
    using value_type    = catenae::storage_t<S>;
    using input_port    = catenae::port<S, Ch, catenae::layout::interleaved>;
    using output_port   = input_port;
    using control_value = typename catenae::control_port_for<S, catenae::unit::level>::value_type;
    using controls      = catenae::control_list<catenae::control_port_for<S, catenae::unit::level>>;
    struct state {
        value_type    last;
        std::uint32_t seen;
    };
    using workspace = catenae::no_workspace;
    static constexpr bool is_in_place = true;

    void reset(state& st) const noexcept {
        st.last = value_type(1);
        st.seen = 0;
    }

    std::size_t run(state& st, workspace&, catenae::span<const value_type> in, catenae::span<value_type> out,
                    catenae::span<const control_value> level) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t f = 0; f < frames; ++f) {
            st.last = level[f];
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = in[f * Ch + c] * st.last;
            }
        }
        st.seen += static_cast<std::uint32_t>(frames);
        return frames;
    }

    std::size_t run_held(state& st, workspace&, catenae::span<const value_type> in,
                         catenae::span<value_type> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] * st.last;
        }
        return in.size() / Ch;
    }
};

template <typename S, std::size_t Ch>
struct catenae::is_stage<vca<S, Ch>> : std::true_type {};

// Two controls of two units: a frequency and a phase; out = in + frequency + 10 * phase.
template <typename S, std::size_t Ch>
class two_controls : public catenae::one_to_one_immediate {
  public:
    using value_type  = catenae::storage_t<S>;
    using input_port  = catenae::port<S, Ch, catenae::layout::interleaved>;
    using output_port = input_port;
    using controls    = catenae::control_list<catenae::control_port_for<S, catenae::unit::frequency>,
                                              catenae::control_port_for<S, catenae::unit::phase>>;
    struct state {
        value_type f;
        value_type p;
    };
    using workspace = catenae::no_workspace;
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true;

    std::size_t run(state& st, workspace&, catenae::span<const value_type> in, catenae::span<value_type> out,
                    catenae::span<const value_type> frequency, catenae::span<const value_type> phase) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t f = 0; f < frames; ++f) {
            st.f = frequency[f];
            st.p = phase[f];
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = in[f * Ch + c] + st.f + value_type(10) * st.p;
            }
        }
        return frames;
    }

    std::size_t run_held(state& st, workspace&, catenae::span<const value_type> in,
                         catenae::span<value_type> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] + st.f + value_type(10) * st.p;
        }
        return in.size() / Ch;
    }
};

template <typename S, std::size_t Ch>
struct catenae::is_stage<two_controls<S, Ch>> : std::true_type {};

#endif
