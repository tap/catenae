// Copyright 2026 Timothy Place
#ifndef GRIN_PICO_DEVICE_H
#define GRIN_PICO_DEVICE_H
#include "grin/framing.h"
#include "grin/session.h"


namespace grin_board {
    using namespace grin;
    template <std::size_t N>
    constexpr bytes view(const byte (&text)[N]) noexcept {
        return {text, N - 1};
    }

    inline constexpr byte gain[] = "/channel/1/gain", pan[] = "/channel/1/pan", frequency[] = "/filter/cutoff",
                          resonance[] = "/filter/q", peak[] = "/meter/peak", encoder[] = "/panel/encoder";
    inline constexpr std::array controls{
        parameter{view(gain), unit::decibels, -96, 12, 0, range_policy::reject, true},
        parameter{view(pan), unit::linear, -1, 1, 0, range_policy::reject, true},
        parameter{view(frequency), unit::hertz, 30, 16000, 1000, range_policy::reject, true},
        parameter{view(resonance), unit::linear, 0.5F, 4, 1, range_policy::reject, true},
        parameter{view(peak), unit::linear, 0, 1, 0, range_policy::reject, false},
        parameter{view(encoder), unit::decibels, -96, 12, 0, range_policy::reject, false}};
    static_assert(controls.size() == 6);
    class device {
        using connection = session<16, controls.size()>;
        connection                                   m_link{1, 0};
        word                                         m_nonce{};
        time_tag                                     m_tick{};
        bool                                         m_online{};
        bool                                         m_muted{};
        byte                                         m_input[1024]{};
        byte                                         m_output[128]{};
        byte                                         m_wire[258]{};
        framer                                       m_rx{};
        std::array<parameter_state, controls.size()> m_targets{};

        bytes slip(bytes body) noexcept {
            bytes result{};
            if (!frame(framing::slip, body, {m_wire, sizeof m_wire}, result)) {
                return {};
            }
            return result;
        }
        bytes connect(bytes raw, const message& m) noexcept {
            constexpr byte tags[] = "i";
            arguments      args{m};
            argument       nonce{};
            if (!equal(m.tags, view(tags)) || !args.next(nonce) || nonce.bits == 0 || nonce.bits > 0x7fffffffU
                || nonce.bits <= m_nonce) {
                return {};
            }
            m_nonce = static_cast<word>(nonce.bits);
            m_link  = connection{1, m_nonce};
            m_tick  = 0;
            for (auto& h : m_targets) {
                h.target.session = m_nonce;
            }
            m_online = true;
            return slip(raw);
        }

        bytes handle(bytes raw) noexcept {
            constexpr byte hello[] = "/grin/connect", get[] = "/grin/get", set[] = "/grin/set";
            message        m{};
            if (!decode(raw, m)) {
                return {};
            }
            if (equal(m.path, view(hello))) {
                return connect(raw, m);
            }
            if (!m_online || (!equal(m.path, view(get)) && !equal(m.path, view(set)))) {
                return {};
            }
            if (m_tick >= std::numeric_limits<time_tag>::max() - 16U) {
                m_online = false;
                return {};
            }
            const auto now = ++m_tick;
            bytes      response{};
            if (m_link.request(1, m_nonce, true, now, now + 16U, controls, m_targets, m, {m_output, sizeof m_output},
                               response)
                != outcome::ok) {
                return {};
            }
            return slip(response);
        }

      public:
        device() noexcept {
            disconnect();
            for (std::size_t i = 0; i < controls.size(); ++i) {
                m_targets[i].target = {0, 0, controls[i].initial};
            }
        }
        void disconnect() noexcept {
            m_rx        = {};
            m_rx.mode   = framing::slip;
            m_rx.buffer = {m_input, sizeof m_input};
            m_online    = false;
        }
        // A returned frame borrows m_wire. Drain before the next input byte.
        [[nodiscard]] bytes receive(byte value) noexcept {
            const auto s = m_rx.advance({&value, 1});
            if (s.state != progress::packet) {
                return {};
            }
            return handle(s.packet);
        }
        [[nodiscard]] bool panel(float db) noexcept {
            if (!finite(db) || db < controls[0].minimum || db > controls[0].maximum
                || m_targets[0].target.revision == 0x7fffffffU || m_targets[5].target.revision == 0x7fffffffU) {
                return false;
            }
            for (std::size_t i : {0U, 5U}) {
                auto& current = m_targets[i].target;
                current.value = db;
                ++current.revision;
            }
            return true;
        }
        // One owner publishes both new targets together after validation.
        [[nodiscard]] bool filter_pair(float hz, float q) noexcept {
            auto first  = m_targets[2].target;
            auto second = m_targets[3].target;
            if (!finite(hz) || !finite(q) || hz < controls[2].minimum || hz > controls[2].maximum
                || q < controls[3].minimum || q > controls[3].maximum || first.revision == 0x7fffffffU
                || second.revision == 0x7fffffffU) {
                return false;
            }
            first.value  = hz;
            second.value = q;
            ++first.revision;
            ++second.revision;
            m_targets[2].target = first;
            m_targets[3].target = second;
            return true;
        }
        [[nodiscard]] bool meter(float linear) noexcept {
            auto& sample = m_targets[4].target;
            if (!finite(linear) || linear < 0.F || linear > 1.F || sample.revision == 0x7fffffffU) {
                return false;
            }
            sample.value = linear;
            ++sample.revision;
            return true;
        }
        void set_mute(bool value) noexcept {
            m_muted = value;
        }
        [[nodiscard]] bool led_on() const noexcept {
            return m_online && !m_muted;
        }
    };
} // namespace grin_board
#endif
