// Copyright 2026 Timothy Place
// The forms looked at for a biquad whose order changes under signal, in float and double: one sketch stage over
// the library's own kernel (detail/biquad_kernel.h), `biquad` at rest in every form, its ramp one of
//
//   form::plain    ramped_biquad's own: each frame's rows from the goal, through the transposed kernel
//   form::bridge   the same ramp between rows taken to one shape where a section's kind changes: a first-order
//                  row as two poles with one cancelled, {b0, b1 + a1 b0, a1 b1, 2 a1, a1^2}, its second state
//                  a1 z1; an idle row as the other end's poles with its numerator its denominator; the plain
//                  row back when the ramp ends, with what it has no state for dropped
//   form::direct   the ramp's frames in direct form I over the last two values of every joint, which the stage
//                  keeps at rest (the last two frames of every call through a kernel that records them), the
//                  transposed states made again from them when the ramp ends: what the fixed-point stage does
//   form::ahead    the transposed kernel, each state's update reading the rows of the frame that state is read
//                  in: the first state's b1 and a1 one frame ahead of the output's b0, the second's b2 and a2
//                  two. In exact arithmetic frame n's output is then b0[n] x[n] + b1[n] x[n-1] + b2[n] x[n-2]
//                  - a1[n] y[n-1] - a2[n] y[n-2], direct form I by the frame's own rows, with no joint kept and
//                  no state converted. The schedule is a line over the ramp's length less two frames, which
//                  the two leads take; a length under 3 is three frames, a step taken a state at a time.
//
// `cancelled()`, the rows of a design with each first-order row written as two poles, one cancelled, at rest
// too (what a spec's order alone could ask for, through form::plain); and `counted_block`, a kernel that runs
// the first `active` sections alone, the count read once a call.
// Throwaway: mono or stereo, no checks, no fixed point.
#ifndef CUTS_CANDIDATES_H
#define CUTS_CANDIDATES_H
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "catenae/compiler.h"
#include "catenae/detail/biquad_kernel.h"

namespace cuts {
namespace cd = catenae::detail;

enum class form { plain, bridge, direct, ahead };
enum class kind { idle, first, pair };

template <typename V>
kind kind_of(const cd::biquad_row<V>& r) {
    const bool one_pole = std::memcmp(&r[2], &r[4], sizeof(V)) == 0 && r[2] == V{0};
    if (!one_pole) {
        return kind::pair;
    }
    return (r[0] == V{1} && r[1] == V{0} && r[3] == V{0}) ? kind::idle : kind::first;
}

/// One frame of one channel through the transposed cascade, every joint's value written to `joints`
/// (K + 1 of them): biquad_cascade_frame's expressions in its order.
template <typename V, std::size_t K>
inline V frame_recorded(const std::array<cd::biquad_row<V>, K>& rows, V* z, V x, V* joints) noexcept {
    V v = x;
    joints[0] = x;
    for (std::size_t i = 0; i < K; ++i) {
        const cd::biquad_row<V>& c = rows[i];
        const V y = c[0] * v + z[i];
        z[i] = c[1] * v - c[3] * y + z[K + i];
        z[K + i] = c[2] * v - c[4] * y;
        v = y;
        joints[i + 1] = y;
    }
    return v;
}

template <typename V, std::size_t K, std::size_t Ch, form F>
class order_ramp {
  public:
    using row = cd::biquad_row<V>;
    using table = std::array<row, K>;

    struct state {
        table current;                              ///< the rows the last frame ran
        table goal;                                 ///< the design it is at or going to
        table to;                                   ///< the ramp's last rows: the goal, in the ramp's shape
        table step;                                 ///< a frame's change
        std::uint32_t remaining;                    ///< frames of ramp left
        std::uint32_t span;                         ///< form::ahead: the schedule's frames
        std::array<V, Ch * 2 * K> z;                ///< the transposed states
        std::array<V, Ch * 2 * (K + 1)> h;          ///< form::direct: each joint's last value, then the one before
    };

    order_ramp(const table& rows, std::uint32_t ramp) noexcept : m_rows(rows), m_ramp(ramp) {}

    void set_design(const table& rows, std::uint32_t ramp) noexcept {
        m_rows = rows;
        m_ramp = ramp;
    }

    void reset(state& st) const noexcept {
        st = state{};
        st.current = m_rows;
        st.goal = m_rows;
        st.to = m_rows;
    }

    void run(state& st, const V* in, V* out, std::size_t frames) const noexcept {
        if (std::memcmp(&st.goal, &m_rows, sizeof(table)) != 0) {
            start(st);
        }
        const std::size_t ramping = frames < st.remaining ? frames : st.remaining;
        for (std::size_t f = 0; f < ramping; ++f) {
            ramp_frame(st, in + f * Ch, out + f * Ch);
        }
        const std::size_t rest = frames - ramping;
        in += ramping * Ch;
        out += ramping * Ch;
        if constexpr (F == form::direct) {
            // The last two frames through the kernel that records the joints; the rest through biquad's.
            const std::size_t tail = rest < 2 ? rest : 2;
            cd::biquad_cascade_block<V, K, Ch>(m_rows, st.z.data(), in, rest - tail, out);
            for (std::size_t f = rest - tail; f < rest; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    V joints[K + 1];
                    out[f * Ch + c] = frame_recorded<V, K>(m_rows, st.z.data() + c * 2 * K, in[f * Ch + c], joints);
                    push(st, c, joints);
                }
            }
        }
        else {
            cd::biquad_cascade_block<V, K, Ch>(m_rows, st.z.data(), in, rest, out);
        }
    }

  private:
    static void push(state& st, std::size_t c, const V* joints) noexcept {
        V* const h = st.h.data() + c * 2 * (K + 1);
        for (std::size_t j = 0; j <= K; ++j) {
            h[K + 1 + j] = h[j];
            h[j] = joints[j];
        }
    }

    /// The states a plain row's kind has, from what the ramp's shape left: a first-order row has no second,
    /// an idle row none.
    static void settle(state& st, std::size_t s, kind k) noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            V* const z = st.z.data() + c * 2 * K;
            if (k != kind::pair) {
                z[K + s] = V{0};
            }
            if (k == kind::idle) {
                z[s] = V{0};
            }
        }
    }

    void start(state& st) const noexcept {
        table from = st.current;
        table to = m_rows;
        if constexpr (F == form::ahead) {
            if (st.remaining != 0) {
                // A change of design part way starts from the rows the second state last read.
                const V t2 = static_cast<V>(st.remaining > 2 ? st.remaining - 2 : 0);
                for (std::size_t s = 0; s < K; ++s) {
                    for (std::size_t j = 0; j < 5; ++j) {
                        from[s][j] = st.to[s][j] - st.step[s][j] * t2;
                    }
                }
            }
            const std::uint32_t length = m_ramp < 3 ? 3 : m_ramp;
            const V count = static_cast<V>(length - 2);
            for (std::size_t s = 0; s < K; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    st.step[s][j] = (to[s][j] - from[s][j]) / count;
                }
            }
            st.goal = m_rows;
            st.to = to;
            st.remaining = length;
            st.span = length - 2;
            return;
        }
        if constexpr (F == form::bridge) {
            for (std::size_t s = 0; s < K; ++s) {
                const kind a = st.remaining == 0 ? kind_of(from[s]) : kind::pair; // rows part way are as they are
                const kind b = kind_of(to[s]);
                if (a == b) {
                    continue;
                }
                const row was = from[s];
                const row will = to[s];
                if (a == kind::first && b == kind::pair) {
                    from[s] = {was[0], was[1] + was[3] * was[0], was[3] * was[1], V{2} * was[3], was[3] * was[3]};
                    for (std::size_t c = 0; c < Ch; ++c) {
                        V* const z = st.z.data() + c * 2 * K;
                        z[K + s] = was[3] * z[s];
                    }
                }
                else if (a == kind::idle) {
                    from[s] = {V{1}, will[3], will[4], will[3], will[4]}; // its states are 0 and stay 0 under this row
                }
                if (b == kind::first && a == kind::pair) {
                    to[s] = {will[0], will[1] + will[3] * will[0], will[3] * will[1], V{2} * will[3],
                             will[3] * will[3]};
                }
                else if (b == kind::idle) {
                    to[s] = {V{1}, was[3], was[4], was[3], was[4]};
                }
            }
        }
        st.goal = m_rows;
        st.to = to;
        if (m_ramp == 0) {
            st.current = m_rows;
            st.remaining = 0;
            finish(st);
            return;
        }
        st.current = from;
        const V count = static_cast<V>(m_ramp);
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                st.step[s][j] = (to[s][j] - from[s][j]) / count;
            }
        }
        st.remaining = m_ramp;
    }

    /// What ends a ramp: the goal's own rows, and the states they read.
    void finish(state& st) const noexcept {
        if constexpr (F == form::bridge) {
            for (std::size_t s = 0; s < K; ++s) {
                settle(st, s, kind_of(m_rows[s]));
            }
        }
        if constexpr (F == form::direct) {
            for (std::size_t c = 0; c < Ch; ++c) {
                V* const z = st.z.data() + c * 2 * K;
                const V* const h = st.h.data() + c * 2 * (K + 1);
                for (std::size_t s = 0; s < K; ++s) {
                    const row& r = m_rows[s];
                    const V x0 = h[s], x1 = h[K + 1 + s], y0 = h[s + 1], y1 = h[K + 1 + s + 1];
                    z[s] = r[1] * x0 + r[2] * x1 - r[3] * y0 - r[4] * y1;
                    z[K + s] = r[2] * x0 - r[4] * y0;
                }
            }
        }
        st.current = m_rows;
    }

    void ramp_frame(state& st, const V* in, V* out) const noexcept {
        const std::uint32_t left = --st.remaining;
        if constexpr (F == form::ahead) {
            // What is left of the schedule for the output's b0, for the first state's rows and for the second's.
            const V t0 = static_cast<V>(left < st.span ? left : st.span);
            const V t1 = static_cast<V>(left > 1 ? left - 1 : 0);
            const V t2 = static_cast<V>(left > 2 ? left - 2 : 0);
            const V lead[5] = {t0, t1, t2, t1, t2};
            table rows;
            for (std::size_t s = 0; s < K; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    rows[s][j] = st.to[s][j] - st.step[s][j] * lead[j];
                }
            }
            // The library's own frame, over rows whose columns are of three frames.
            for (std::size_t c = 0; c < Ch; ++c) {
                out[c] = cd::biquad_cascade_frame<V, K>(rows, st.z.data() + c * 2 * K, in[c]);
            }
            if (left == 0) {
                st.current = m_rows;
            }
            return;
        }
        const V to_go = static_cast<V>(left);
        table rows;
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                rows[s][j] = st.to[s][j] - st.step[s][j] * to_go;
            }
        }
        for (std::size_t c = 0; c < Ch; ++c) {
            if constexpr (F == form::direct) {
                V* const h = st.h.data() + c * 2 * (K + 1);
                V joints[K + 1];
                joints[0] = in[c];
                for (std::size_t s = 0; s < K; ++s) {
                    const row& r = rows[s];
                    joints[s + 1] = r[0] * joints[s] + r[1] * h[s] + r[2] * h[K + 1 + s] - r[3] * h[s + 1]
                                    - r[4] * h[K + 1 + s + 1];
                }
                out[c] = joints[K];
                push(st, c, joints);
            }
            else {
                out[c] = cd::biquad_cascade_frame<V, K>(rows, st.z.data() + c * 2 * K, in[c]);
            }
        }
        st.current = rows;
        if (left == 0) {
            finish(st);
        }
    }

    table m_rows;
    std::uint32_t m_ramp;
};

/// A design's rows with each first-order row as two poles, one cancelled: the same response, a shape a pair
/// is ramped to with less of a transient, kept at rest too.
template <typename V, std::size_t K>
std::array<cd::biquad_row<V>, K> cancelled(std::array<cd::biquad_row<V>, K> rows) {
    for (auto& r : rows) {
        if (kind_of(r) == kind::first) {
            r = {r[0], r[1] + r[3] * r[0], r[3] * r[1], V{2} * r[3], r[3] * r[3]};
        }
    }
    return rows;
}

/// biquad_cascade_group's loop with the count of sections it runs a number read once a call: the first
/// `active` of K, the rest, rows that pass their input, not run. One channel at a time.
template <typename V, std::size_t K, std::size_t Ch>
CATENAE_NOINLINE void counted_block(const std::array<cd::biquad_row<V>, K>& sections, std::size_t active, V* state,
                                    const V* in, std::size_t n, V* out) noexcept {
    V cf[K][5];
    for (std::size_t s = 0; s < active; ++s) {
        for (std::size_t j = 0; j < 5; ++j) {
            cf[s][j] = sections[s][j];
        }
    }
    for (std::size_t c = 0; c < Ch; ++c) {
        V z[2 * K];
        for (std::size_t s = 0; s < active; ++s) {
            z[s] = state[c * 2 * K + s];
            z[K + s] = state[c * 2 * K + K + s];
        }
        const V* x = in + c;
        V* o = out + c;
        for (std::size_t f = 0; f < n; ++f, x += Ch, o += Ch) {
            V v = *x;
            for (std::size_t s = 0; s < active; ++s) {
                const V y = cf[s][0] * v + z[s];
                z[s] = cf[s][1] * v - cf[s][3] * y + z[K + s];
                z[K + s] = cf[s][2] * v - cf[s][4] * y;
                v = y;
            }
            *o = v;
        }
        for (std::size_t s = 0; s < active; ++s) {
            state[c * 2 * K + s] = z[s];
            state[c * 2 * K + K + s] = z[K + s];
        }
    }
}

} // namespace cuts
#endif
