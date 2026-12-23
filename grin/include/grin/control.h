// Copyright 2026 Timothy Place
#ifndef GRIN_CONTROL_H
#define GRIN_CONTROL_H
#include <cstring>
#include <limits>

#include "grin/interface.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        enum class unit : byte { unspecified, decibels, hertz, linear };
        enum class range_policy : byte { reject, clamp };
        enum class compatibility : byte { compatible, incompatible, indeterminate };
        struct parameter {
            bytes        path;
            unit         units;
            float        minimum;
            float        maximum;
            float        initial;
            range_policy policy;
            bool         writable;
        };
        constexpr bool finite(float v) noexcept {
            return v >= std::numeric_limits<float>::lowest() && v <= std::numeric_limits<float>::max();
        }
        constexpr bool valid(const parameter& p) noexcept {
            return p.units <= unit::linear && p.policy <= range_policy::clamp && literal(p.path) && finite(p.minimum)
                   && finite(p.maximum) && p.minimum <= p.initial && p.initial <= p.maximum;
        }
        constexpr bool differs(float a, float b) noexcept {
            return a < b || a > b;
        }
        constexpr compatibility compare(const parameter& local, const parameter& peer) noexcept {
            if (!valid(local) || !valid(peer) || !equal(local.path, peer.path) || local.writable != peer.writable
                || local.policy != peer.policy || differs(local.minimum, peer.minimum)
                || differs(local.maximum, peer.maximum) || differs(local.initial, peer.initial)) {
                return compatibility::incompatible;
            }
            if (local.units == unit::unspecified || peer.units == unit::unspecified) {
                return compatibility::indeterminate;
            }
            return local.units == peer.units ? compatibility::compatible : compatibility::incompatible;
        }

        struct snapshot {
            word  session;
            word  revision;
            float value;
        };
        enum class control_result : byte { ok, stale, gap, denied, invalid, rollover };
        struct parameter_state {
            snapshot                     target;
            [[nodiscard]] control_result write(const parameter& p, const message& m, bool authorized) noexcept {
                static_assert(sizeof(float) == sizeof(word) && std::numeric_limits<float>::is_iec559);
                if (!authorized || !p.writable) {
                    return control_result::denied;
                }
                if (!valid(p) || !equal(p.path, m.path) || m.tags.size != 1 || m.tags.data[0] != 'f'
                    || m.payload.size != 4) {
                    return control_result::invalid;
                }
                arguments it{m};
                argument  a{};
                if (!it.next(a)) {
                    return control_result::invalid;
                }
                const auto raw = static_cast<word>(a.bits);
                if ((raw & 0x7f800000U) == 0x7f800000U) {
                    return control_result::invalid;
                }
                float v{};
                std::memcpy(&v, &raw, sizeof(v));
                if (v < p.minimum || v > p.maximum) {
                    if (p.policy == range_policy::reject) {
                        return control_result::invalid;
                    }
                    v = v < p.minimum ? p.minimum : p.maximum;
                }
                if (target.revision == 0x7fffffffU) {
                    return control_result::rollover;
                }
                target = {target.session, target.revision + 1U, v};
                return control_result::ok;
            }
        };

        struct subscription {
            snapshot                     cached;
            word                         watch;
            bool                         initialized;
            bool                         stale;
            [[nodiscard]] control_result receive(word id, snapshot update, bool initial) noexcept {
                if (!watch || watch != id || update.session != cached.session || stale) {
                    return control_result::stale;
                }
                if (!finite(update.value) || update.revision > 0x7fffffffU) {
                    return control_result::invalid;
                }
                if (initialized && (initial || update.revision <= cached.revision)) {
                    return control_result::stale;
                }
                if ((!initialized && !initial) || (initialized && update.revision != cached.revision + 1U)) {
                    stale = true;
                    return control_result::gap;
                }
                cached      = update;
                initialized = true;
                return control_result::ok;
            }
        };

        // Host and remote state are independent aggregates. Single owner, no network I/O.
        template <std::size_t Hosted, std::size_t Watched>
        struct endpoint {
            std::array<parameter_state, Hosted> hosts;
            std::array<subscription, Watched>   remotes;
        };
    } // inline namespace
} // namespace grin
#endif // GRIN_CONTROL_H
